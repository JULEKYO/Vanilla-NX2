"""Vanilla's Cemu mode: WSU1 JPEG + state to local DSU, no virtual driver.
Only the explicitly trusted Switch may connect. Capture only Cemu GamePad HWND.
"""
import argparse, io, ipaddress, os, select, socket, struct, time, zlib, threading
from dataclasses import dataclass
from PIL import Image, ImageDraw, ImageGrab, ImageOps

WSU_INPUT, WSU_VIDEO, DSU = 4404, 4406, 26760
SIZE=(854,480)
FPS=30
SLICE=1200
MAC=b'\x02\x56\x41\x4e\x00\x01'
VERSION=1001
def lan_ip(s, loopback=False):
    a=ipaddress.IPv4Address(s)
    if loopback and a.is_loopback:return str(a)
    if not any(a in ipaddress.ip_network(n) for n in ('10.0.0.0/8','172.16.0.0/12','192.168.0.0/16')):
        raise ValueError("Use a private LAN IPv4 address.")
    return str(a)

@dataclass
class State:
    buttons:int=0;lx:int=0;ly:int=0;rx:int=0;ry:int=0
    touching:bool=False;tx:int=0;ty:int=0
    @classmethod
    def parse(cls,b):
        if len(b)!=31 or b[4:6]!=b'\x01\x00':return None
        buttons,lx,ly,rx,ry=struct.unpack_from('>Ihhhh',b,7)
        tx,ty=struct.unpack_from('>HH',b,21)
        return cls(buttons&0x3ffff,lx,ly,rx,ry,bool(b[6]&1 and tx<=4095 and ty<=4095),min(tx,4095),min(ty,4095))

def dsu_packet(kind,payload=b'',magic=b'DSUS',uid=0x56414e31):
    b=bytearray(struct.pack('<4sHHIII',magic,VERSION,4+len(payload),0,uid,kind)+payload)
    struct.pack_into('<I',b,8,zlib.crc32(b)&0xffffffff)
    return bytes(b)
def dsu_decode(b):
    if len(b)<20 or b[:4]!=b'DSUC':return None
    version,n,crc,uid,kind=struct.unpack_from('<HHIII',b,4)
    if version!=VERSION or n!=len(b)-16:return None
    if zlib.crc32(b[:8]+b'\0'*4+b[12:])&0xffffffff!=crc:return None
    return kind,b[20:]
def info(index):
    return struct.pack('<BBBB6sBB',index,2 if index==0 else 0,2 if index==0 else 0,1 if index==0 else 0,MAC if index==0 else b'\0'*6,5 if index==0 else 0,1 if index==0 else 0)
def u8axis(v, invert=False):
    return max(0,min(255,round(((32767-v) if invert else (v+32768))*255/65535)))
def dsu_state(s,packet_idx):
    bit=lambda n: bool(s.buttons&(1<<n))
    # Cemu DSU names: Share/L3/R3/Options/Up/Right/Down/Left,
    # L2/R2/L1/R1/Triangle/Circle/Cross/Square.
    state1=sum(int(bit(n))<<i for i,n in enumerate([13,15,16,12,4,7,5,6]))
    state2=sum(int(bit(n))<<i for i,n in enumerate([10,11,8,9,2,0,1,3]))
    pressures=bytes(255 if bit(n) else 0 for n in [6,5,7,4,3,1,0,2,9,8,11,10])
    home=int(bit(14))
    # Cemu ignores PS, but exposes touch-click as a bindable button 16.
    # Touch click is used only for HOME; actual touchscreen uses tpad1.
    touch=struct.pack('<BBhh',int(s.touching),1,round(s.tx*1920/4095),round(s.ty*942/4095))
    motion=struct.pack('<Q6f',time.monotonic_ns()//1000,0.,0.,1.,0.,0.,0.)
    body=info(0)+struct.pack('<IBBBBBBBB',packet_idx,state1,state2,home,home,
        u8axis(s.lx),u8axis(s.ly,True),u8axis(s.rx),u8axis(s.ry,True))+pressures+touch+b'\0'*6+motion
    b=dsu_packet(0x100002,body);assert len(b)==100
    return b

def jpeg_image(im):
    # Crop only the captured client area, maintaining the actual 854:480
    # render aspect; Cemu letterboxes its GamePad in non-16:9 windows.
    im=ImageOps.pad(im.convert('RGB'),SIZE,Image.Resampling.LANCZOS,color=(0,0,0))
    for quality, subsampling in ((97,0),(94,0),(90,0),(90,2)):
        buf=io.BytesIO();im.save(buf,'JPEG',quality=quality,optimize=False,subsampling=subsampling)
        data=buf.getvalue()
        if len(data)<=220000:return data
    return data
def placeholder(text="Waiting for Cemu GamePad View"):
    im=Image.new('RGB',SIZE,(230,242,235));d=ImageDraw.Draw(im)
    d.text((40,200),"VANILLA / CEMU",fill=(41,75,65),font=ImageFontDefault(28))
    d.text((40,245),text,fill=(41,75,65),font=ImageFontDefault(20))
    return jpeg_image(im)
def ImageFontDefault(size):
    from PIL import ImageFont
    return ImageFont.load_default(size=size)

class Pattern:
    def __init__(self):self.im=Image.new('RGB',SIZE,(35,63,90))
    def frame(self):
        im=self.im.copy();d=ImageDraw.Draw(im);x=int(time.monotonic()*90)%750
        d.rectangle((x,100,x+100,200),fill=(255,175,55))
        d.text((40,40),"CEMU TEST PATTERN (not actual game)",fill='white')
        return jpeg_image(im)
    def close(self):pass

class WinCapture:
    def __init__(self):
        import ctypes as c
        from ctypes import wintypes as w
        self.c,self.w=c,w
        self.user=c.WinDLL('user32',use_last_error=True)
        self.kernel=c.WinDLL('kernel32',use_last_error=True)
        self.dwm=c.WinDLL('dwmapi',use_last_error=True)
        self.user.SetProcessDpiAwarenessContext(c.c_void_p(-4))
        self.user.GetWindowTextW.argtypes=[w.HWND,w.LPWSTR,c.c_int]
        self.user.GetWindowThreadProcessId.argtypes=[w.HWND,c.POINTER(w.DWORD)]
        self.user.GetClientRect.argtypes=[w.HWND,c.POINTER(w.RECT)]
        self.user.ClientToScreen.argtypes=[w.HWND,c.POINTER(w.POINT)]
        self.user.GetWindowRect.argtypes=[w.HWND,c.POINTER(w.RECT)]
        self.user.IsIconic.argtypes=[w.HWND]
        self.user.IsWindow.argtypes=[w.HWND]
        self.user.IsWindowVisible.argtypes=[w.HWND]
        self.kernel.OpenProcess.argtypes=[w.DWORD,w.BOOL,w.DWORD]
        self.kernel.OpenProcess.restype=w.HANDLE
        self.kernel.QueryFullProcessImageNameW.argtypes=[w.HANDLE,w.DWORD,w.LPWSTR,c.POINTER(w.DWORD)]
        self.kernel.CloseHandle.argtypes=[w.HANDLE]
        self.dwm.DwmGetWindowAttribute.argtypes=[w.HWND,w.DWORD,c.c_void_p,w.DWORD]
        self.hwnd=None;self.control=None;self.latest=None;self.last_scan=0;self.last_frame=0;self.mode='waiting';self.last_capture=0
        self.lock=threading.Lock()
        self.missing=placeholder("Open Options > Separate GamePad view in Cemu")
    def find(self):
        c,w=self.c,self.w;found=[]
        CB=c.WINFUNCTYPE(w.BOOL,w.HWND,w.LPARAM)
        @CB
        def cb(hwnd,lparam):
            if not self.user.IsWindowVisible(hwnd):return True
            title=c.create_unicode_buffer(512);self.user.GetWindowTextW(hwnd,title,512)
            if 'gamepad' not in title.value.lower():return True
            pid=w.DWORD();self.user.GetWindowThreadProcessId(hwnd,c.byref(pid))
            proc=self.kernel.OpenProcess(0x1000,False,pid.value)
            if not proc:return True
            try:
                path=c.create_unicode_buffer(2048);size=w.DWORD(len(path))
                if self.kernel.QueryFullProcessImageNameW(proc,0,path,c.byref(size)) and os.path.basename(path.value).lower()=='cemu.exe':
                    found.append(int(hwnd))
            finally:self.kernel.CloseHandle(proc)
            return True
        self.user.EnumWindows.argtypes=[CB,w.LPARAM]
        self.user.EnumWindows(cb,0)
        return found[0] if len(found)==1 else None
    def crop(self,im,hwnd):
        c,w=self.c,self.w
        client=w.RECT();p=w.POINT(0,0)
        if not self.user.GetClientRect(hwnd,c.byref(client)) or not self.user.ClientToScreen(hwnd,c.byref(p)):return None
        cw,ch=client.right,client.bottom
        if cw<16 or ch<16:return None
        # The WGC frame is either the visible DWM extended frame or the Win32
        # window rectangle. Pick a matching coordinate system before cropping.
        if (cw,ch)==im.size:return im
        candidates=[]
        r=w.RECT()
        if self.dwm.DwmGetWindowAttribute(hwnd,9,c.byref(r),c.sizeof(r))==0:candidates.append((r.left,r.top,r.right,r.bottom))
        if self.user.GetWindowRect(hwnd,c.byref(r)):candidates.append((r.left,r.top,r.right,r.bottom))
        for l,t,r,b in sorted(candidates,key=lambda x:abs(x[2]-x[0]-im.width)+abs(x[3]-x[1]-im.height)):
            x,y=p.x-l,p.y-t
            if abs(r-l-im.width)<=4 and abs(b-t-im.height)<=4 and x>=0 and y>=0 and x+cw<=im.width and y+ch<=im.height:
                return im.crop((x,y,x+cw,y+ch))
        return None
    def start(self,hwnd):
        self.hwnd=hwnd;self.latest=None;self.last_frame=time.monotonic()
        # Raw native WGC module from the MIT-licensed windows-capture wheel.
        # Avoid its unrelated numpy/OpenCV wrappers and use Pillow for JPEG.
        try:
            from windows_capture import NativeWindowsCapture
            def got(frame,buf_len,width,height,stop_list,timespan):
                now=time.monotonic()
                if now-self.last_capture<1/FPS:return
                self.last_capture=now
                try:
                    stride=int(frame.bytes_per_row)
                    if width<=0 or height<=0 or width>4096 or height>4096 or stride<width*4 or buf_len!=stride*height:return
                    im=Image.frombytes("RGB",(width,height),bytes(frame.buffer_view()),"raw","BGRX",stride,1)
                    im=self.crop(im,hwnd)
                    if im is None:return
                    data=jpeg_image(im)
                    with self.lock:self.latest=data;self.last_frame=now
                except Exception:pass
            def closed():
                with self.lock:self.latest=None
            # Request a low capture interval for this window session only. Older
            # Windows builds can reject MinUpdateInterval; retry the default.
            try:
                self.capture=NativeWindowsCapture(got,closed,False,None,None,4,None,None,None,hwnd)
                self.control=self.capture.start_free_threaded()
            except Exception:
                self.capture=NativeWindowsCapture(got,closed,False,None,None,None,None,None,None,hwnd)
                self.control=self.capture.start_free_threaded()
            self.mode='Windows Graphics Capture'
            print('Capturing Cemu GamePad with Windows Graphics Capture.')
        except Exception as exc:
            self.mode='PrintWindow only'
            print('WGC unavailable; trying window-only capture:',exc)
    def close(self):
        if self.control:
            try:self.control.stop();self.control.wait()
            except Exception:pass
        self.control=None;self.hwnd=None;self.latest=None
    def frame(self):
        now=time.monotonic()
        if self.hwnd and now-self.last_scan>=1.0:
            self.last_scan=now
            if self.find()!=self.hwnd:self.close();return self.missing
        if not self.hwnd or not self.user.IsWindow(self.hwnd):
            if now-self.last_scan<1:return self.missing
            self.last_scan=now;self.close();hwnd=self.find()
            if not hwnd:return self.missing
            self.start(hwnd)
        if self.user.IsIconic(self.hwnd):return self.missing
        with self.lock:
            data=self.latest;last=self.last_frame
        if data and (now-last)<2:return data
        # Pillow's window=HWND capture uses PrintWindow, never whole-desktop.
        if now-last>1.0 or not self.control:
            try:
                if self.find()!=self.hwnd:return self.missing
                im=ImageGrab.grab(window=self.hwnd)
                im=self.crop(im,self.hwnd)
                if im and im.getbbox():return jpeg_image(im)
            except Exception:pass
        return self.missing

class Bridge:
    def __init__(self,host,allowed,capture):
        self.capture=capture;self.allowed=allowed;self.state=State();self.input_time=0;self.peers={};self.subs={}
        self.seq=0;self.frame_seq=0;self.dsu_seq=0;self.config_time=0
        self.sockets={}
        for port,addr in [(WSU_INPUT,host),(WSU_VIDEO,host),(DSU,'127.0.0.1')]:
            s=socket.socket(socket.AF_INET,socket.SOCK_DGRAM);s.bind((addr,port));s.setblocking(False)
            self.sockets[port]=s
        self.next_video=0;self.next_dsu=0
    def send(self,port,kind,payload=b''):
        peer=self.peers.get(port)
        if peer is None:return
        try:self.sockets[port].sendto(b'WSU1'+bytes([1,kind])+struct.pack('>H',self.seq&65535)+payload,peer[0])
        except OSError:pass
        self.seq+=1
    def recv_wsu(self,port,b,a,t):
        if a[0]!=self.allowed or len(b)<8 or b[:5]!=b'WSU1\x01':return
        typ=b[5];p=b[8:]
        peer=self.peers.get(port)
        if typ==1 and len(p)==18 and p[0]==1:
            if peer and peer[0]!=a and t-peer[1]<5:return
            self.peers[port]=(a,t);self.send(port,2,b'\0\xff')
            if port==WSU_VIDEO:self.config_time=0
            return
        if not peer or a!=peer[0]:return
        self.peers[port]=(a,t)
        if typ==9 and len(p)==4:self.send(port,10,p)
        elif typ==7 and port==WSU_INPUT:
            state=State.parse(p)
            if state is not None:self.state=state;self.input_time=t
        elif typ==11 and len(p)==1:
            self.peers.pop(port,None)
            if port==WSU_INPUT:self.state=State()
    def recv_dsu(self,b,a,t):
        d=dsu_decode(b)
        if not d:return
        kind,p=d
        s=self.sockets[DSU]
        if kind==0x100000 and not p:s.sendto(dsu_packet(kind,struct.pack('<Hxx',VERSION)),a)
        elif kind==0x100001 and len(p)>=4:
            count=min(struct.unpack_from('<I',p)[0],4,len(p)-4)
            for i in p[4:4+count]:
                if i<4:s.sendto(dsu_packet(kind,info(i)),a)
        elif kind==0x100002 and len(p)==8:
            flags,index=p[:2]
            if ((not flags) or (flags&1 and index==0) or (flags&2 and p[2:]==MAC)):
                self.subs[a]=t
    def pump(self,timeout=0.005):
        t=time.monotonic()
        for s in select.select(list(self.sockets.values()),[],[],timeout)[0]:
            port=s.getsockname()[1]
            for _ in range(128):
                try:b,a=s.recvfrom(65536)
                except (BlockingIOError,ConnectionResetError):break
                if port==DSU:self.recv_dsu(b,a,t)
                else:self.recv_wsu(port,b,a,t)
        for port,(a,last) in list(self.peers.items()):
            if t-last>5:self.peers.pop(port,None)
        if t-self.input_time>.3:self.state=State()
        if t>=self.next_dsu:
            self.next_dsu=t+.008;self.dsu_seq=(self.dsu_seq+1)&0xffffffff
            data=dsu_state(self.state,self.dsu_seq)
            for a,last in list(self.subs.items()):
                if t-last>5:self.subs.pop(a,None)
                else:
                    try:self.sockets[DSU].sendto(data,a)
                    except OSError:pass
        if WSU_VIDEO in self.peers:
            if t-self.config_time>1:
                self.send(WSU_VIDEO,3,struct.pack('>HHBBBBH',*SIZE,FPS,0,72,0,0))
                self.config_time=t
            if t>=self.next_video:
                self.next_video=t+1/FPS
                data=self.capture.frame()
                if data and len(data)<=1200*768:
                    self.frame_seq=(self.frame_seq+1)&0xffffffff
                    n=(len(data)+SLICE-1)//SLICE
                    for i in range(n):
                        p=data[i*SLICE:(i+1)*SLICE]
                        self.send(WSU_VIDEO,4,struct.pack('>IIBHHH',self.frame_seq,int(t*1000)&0xffffffff,1,i,n,len(p))+p)
    def close(self):
        self.state=State()
        for port in list(self.peers):self.send(port,11,b'\0')
        data=dsu_state(self.state,(self.dsu_seq+1)&0xffffffff)
        for a in list(self.subs):
            try:self.sockets[DSU].sendto(data,a)
            except OSError:pass
        for s in self.sockets.values():s.close()
        self.capture.close()

def main():
    parser=argparse.ArgumentParser()
    parser.add_argument('--host');parser.add_argument('--switch');parser.add_argument('--test-pattern',action='store_true');parser.add_argument('--loopback-test',action='store_true')
    a=parser.parse_args()
    print('VANILLA CEMU BRIDGE / PC TV + Switch GamePad')
    candidates=[]
    for item in socket.getaddrinfo(socket.gethostname(),None,socket.AF_INET):
        ip=item[4][0]
        try:
            if lan_ip(ip) not in candidates:candidates.append(ip)
        except ValueError:pass
    if candidates:print("PC LAN addresses:",', '.join(candidates))
    host=lan_ip(a.host or input("PC IP (choose your Wi-Fi/Ethernet IP): ").strip(),a.loopback_test)
    allowed=lan_ip(a.switch or input("Trusted Switch IP from Vanilla menu: ").strip(),a.loopback_test)
    if not a.test_pattern and os.name!='nt':raise SystemExit('GamePad window capture runs on Windows; --test-pattern is host test only.')
    capture=Pattern() if a.test_pattern else WinCapture()
    b=Bridge(host,allowed,capture)
    print(f"On Switch use Cemu mode > Set address > {host} > Connect\nCemu DSU controller: 127.0.0.1:{DSU}. Press Ctrl+C to stop.")
    try:
        while True:b.pump()
    except KeyboardInterrupt:pass
    finally:b.close()
if __name__=='__main__':main()
