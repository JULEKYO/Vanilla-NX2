"""Vanilla Cemu v05: low latency H264 with capability-negotiated JPEG fallback."""
import os,sys,io,time,threading,struct,select,socket,zlib,subprocess,array,collections
from fractions import Fraction
from pathlib import Path
import bridge_hd_capture_v20 as base
from PIL import Image,ImageOps,ImageDraw,ImageFilter
sys.path.insert(0,str(Path(__file__).parent/'runtime'/'av-vendor'))
import av
SIZE=(1280,720) if os.environ.get('VANILLA_STREAM_RES')=='720' else (854,480)
W,H=SIZE
FPS=60
JPEG_FPS=30
LIMIT=1200*768
def scale_frame(im):
    if im.mode!='RGB':im=im.convert('RGB')
    w,h=im.size
    if im.size==SIZE:return im
    # Do not reuse a crop inferred from an earlier dark frame: content can
    # reach the edges later without the window changing size. Only discard
    # currently black bars; preserve the full image when they are not black.
    rect=(0,0,w,h);target=W/H
    if os.environ.get('VANILLA_KEEP_BARS')!='1':
        if w/h>target+0.006:
            n=max(0,int((w-h*target)/2)-1)
            if n>0 and max(v[1] for v in im.crop((0,0,n,h)).getextrema())<=12 and max(v[1] for v in im.crop((w-n,0,w,h)).getextrema())<=12:rect=(n,0,w-n,h)
        elif w/h<target-0.006:
            n=max(0,int((h-w/target)/2)-1)
            if n>0 and max(v[1] for v in im.crop((0,0,w,n)).getextrema())<=12 and max(v[1] for v in im.crop((0,h-n,w,h)).getextrema())<=12:rect=(0,n,w,h-n)
    if rect!=(0,0,w,h):im=im.crop(rect)
    method=Image.Resampling.NEAREST if os.environ.get('VANILLA_SMOOTH')!='1' else Image.Resampling.BILINEAR
    return ImageOps.pad(im,SIZE,method,color=(0,0,0))
base.jpeg_image=lambda im:im
base.FPS=240
def encode_jpeg(im):
    im=scale_frame(im)
    for q,sub in [(91,0),(88,0),(85,2),(75,2),(65,2)]:
        s=io.BytesIO();im.save(s,'JPEG',quality=q,subsampling=sub,optimize=False); data=s.getvalue()
        if len(data)<=120000:return data
    return data
class H264Encoder:
    def __init__(self):
        c=av.CodecContext.create('libx264','w')
        c.width,c.height=SIZE;c.pix_fmt='yuv420p';c.time_base=Fraction(1,FPS);c.framerate=Fraction(FPS,1)
        c.options={'preset':'superfast','tune':'zerolatency','crf':'17','x264-params':'repeat-headers=1:annexb=1:keyint=12:min-keyint=12:scenecut=0:bframes=0:threads=3:vbv-maxrate=3500:vbv-bufsize=500'}
        c.open();self.ctx=c;self.seq=0
    def encode(self,im):
        f=av.VideoFrame.from_image(scale_frame(im));f.pts=self.seq;self.seq+=1
        packets=self.ctx.encode(f)
        if not packets:return None
        return (b''.join(bytes(p) for p in packets),any(p.is_keyframe for p in packets))
class HighResDelay:
    def __init__(self):
        self.handle=None
        if os.name=='nt':
            import ctypes as c
            from ctypes import wintypes as w
            self.c=c;self.k=c.WinDLL('kernel32');self.k.CreateWaitableTimerExW.argtypes=[c.c_void_p,w.LPCWSTR,w.DWORD,w.DWORD];self.k.CreateWaitableTimerExW.restype=w.HANDLE
            self.k.SetWaitableTimer.argtypes=[w.HANDLE,c.POINTER(c.c_longlong),w.LONG,c.c_void_p,c.c_void_p,w.BOOL];self.k.WaitForSingleObject.argtypes=[w.HANDLE,w.DWORD];self.k.CloseHandle.argtypes=[w.HANDLE]
            self.handle=self.k.CreateWaitableTimerExW(None,None,2,0x1F0003)
    def wait(self,s):
        if self.handle:
            due=self.c.c_longlong(-max(1,int(s*10_000_000)))
            if self.k.SetWaitableTimer(self.handle,self.c.byref(due),0,None,None,False):self.k.WaitForSingleObject(self.handle,0xFFFFFFFF);return
        time.sleep(s)
    def close(self):
        if self.handle:self.k.CloseHandle(self.handle);self.handle=None
class VideoWorker:
    def __init__(self,capture):
        self.capture=capture; self.lock=threading.Lock();self.mode=None;self.gen=0;self.out=[];self.stop=False
        self.thread=threading.Thread(target=self.run,daemon=True); self.thread.start()
    def configure(self,mode,force=False):
        with self.lock:
            if mode!=self.mode or force:
                self.mode=mode;self.gen+=1;self.out=[]
    def take(self):
        with self.lock:
            return self.out.pop(0) if self.out else None
    def run(self):
        enc=None;previous=-1;next_frame=0;delay=HighResDelay();stats=time.monotonic();nframes=0;enc_ms=0.;cap_ms=0.;peak=0.;last_source_stamp=-1.;last_emit_time=-1.;fresh_count=0;repeat_count=0;source_age_sum=0.
        while not self.stop:
            with self.lock: mode,gen,pending=self.mode,self.gen,len(self.out)>=2
            if mode is None:
                if previous!=-1:
                    enc=None;previous=-1;self.capture.close()
                delay.wait(.015);continue
            if gen!=previous:
                enc=H264Encoder() if mode==2 else None;previous=gen;next_frame=0;last_source_stamp=-1.;last_emit_time=-1.
            now=time.monotonic()
            if now<next_frame or (mode==2 and pending):
                delay.wait(min(.001,max(.0002,next_frame-now)));continue
            period=1/(FPS if mode==2 else JPEG_FPS)
            try:
                t0=time.perf_counter();im=self.capture.frame();t1=time.perf_counter()
                if not isinstance(im,Image.Image):
                    next_frame=now+.004;continue
                source_time=time.monotonic();is_live=False
                with self.capture.lock:
                    # Snapshot image and timestamp together. If WGC just handed off
                    # a fresher complete image, use the new image instead of the old one.
                    if self.capture.latest is not None and self.capture.last_frame and (self.capture.latest is im or getattr(self.capture,'mode','')=='Windows Graphics Capture' and isinstance(im,Image.Image) and im is not getattr(self.capture,'missing',None)):
                        if isinstance(self.capture.latest,Image.Image) and now-self.capture.last_frame<2.0:
                            im=self.capture.latest;source_time=self.capture.last_frame;is_live=True
                if mode==2 and is_live and last_source_stamp==source_time:
                    # Avoid encoding the same compositor frame while a newer one is
                    # imminent. Static screens still get periodic refresh frames.
                    if now-last_emit_time<.045:
                        delay.wait(.001);continue
                if mode==2 and is_live:
                    next_frame=now+.0155
                    if source_time==last_source_stamp:repeat_count+=1
                    else:fresh_count+=1
                    source_age_sum+=max(0.,(now-source_time)*1000)
                    last_source_stamp=source_time;last_emit_time=now
                else:
                    next_frame=max(now-period,next_frame)+period
                out=enc.encode(im) if mode==2 else (encode_jpeg(im),True)
                t2=time.perf_counter();nframes+=1;cap_ms+=(t1-t0)*1000;enc_ms+=(t2-t1)*1000;peak=max(peak,(t2-t0)*1000)
                if time.monotonic()-stats>=2 and nframes:
                    print('ENCODE avg {:.1f}ms + capture {:.1f}ms, peak {:.1f}ms; fresh {} repeats {}; source age {:.1f}ms'.format(enc_ms/nframes,cap_ms/nframes,peak,fresh_count,repeat_count,source_age_sum/max(1,fresh_count+repeat_count)),flush=True);stats=time.monotonic();nframes=0;enc_ms=cap_ms=peak=0.;fresh_count=repeat_count=0;source_age_sum=0.
                if out is None:continue
                if len(out[0])>LIMIT:
                    if mode==2:enc=H264Encoder()
                    continue
                with self.lock:
                    if gen==self.gen:
                        record=(out[0],out[1],int(source_time*1000)&0xffffffff)
                        if mode==2:self.out.append(record)
                        else:self.out=[record]
            except Exception as exc:
                print('VideoWorker:',repr(exc),flush=True);time.sleep(.05)
                if mode==2:enc=H264Encoder()
        delay.close()
    def close(self):
        self.stop=True;self.thread.join(3);self.capture.close()
class Motion:
    def __init__(self):self.stamp=0;self.acc=(0.,0.,0.);self.gyro=(0.,0.,0.);self.received=0.;self.samples=0;self.last_stamp=0
    def parse(self,p,t):
        if len(p)!=22:return False
        slot,flags,stamp,ax,ay,az,gp,gy,gr=struct.unpack('>BBQ6h',p)
        if slot!=0 or flags&~1:return False
        if not flags&1:
            self.stamp=0;self.received=0.;return True
        if not stamp:return False
        self.stamp=stamp;self.acc=(ax/2048,ay/2048,az/2048);self.gyro=(gp/16,gy/16,gr/16);self.received=t
        if self.last_stamp!=stamp:self.samples+=1;self.last_stamp=stamp
        return True
    def reset(self):self.stamp=0;self.received=0.;self.last_stamp=0;self.acc=(0.,0.,0.); self.gyro=(0.,0.,0.)
    def packet(self,state,seq,t):
        b=bytearray(base.dsu_state(state,seq))
        if self.stamp and t-self.received<=.25:
            struct.pack_into('<Q6f',b,len(b)-32,self.stamp,*self.acc,*self.gyro)
        else:struct.pack_into('<Q6f',b,len(b)-32,0,0.,0.,0.,0.,0.,0.)
        struct.pack_into('<I',b,8,0);struct.pack_into('<I',b,8,zlib.crc32(b)&0xffffffff);return bytes(b)
def audio_payload(caps,ts,idx,pcm):
    return (14,struct.pack('>IIH',ts,idx,len(pcm))+pcm) if caps&2 else (5,struct.pack('>IH',ts,len(pcm))+pcm)
class ProcessAudio:
    def __init__(self):self.proc=None;self.pid=None;self.lock=threading.Lock();self.queue=collections.deque(maxlen=6);self.reader=None;self.next_scan=0;self.blocks=0;self.dropped=0;self.sample_index=0
    def reset_stream(self):
        with self.lock:self.queue.clear();self.sample_index=0
    def stop(self):
        p=self.proc;self.proc=None;self.pid=None
        if p:
            if p.poll() is None:p.terminate()
            try:p.wait(2)
            except subprocess.TimeoutExpired:p.kill();p.wait(2)
        if self.reader:self.reader.join(.5);self.reader=None
        with self.lock:self.queue.clear()
    def ensure(self,capture,t):
        if t<self.next_scan:return
        self.next_scan=t+.25
        hwnd=capture.hwnd
        if not hwnd:
            if self.proc:self.stop()
            return
        pid=capture.w.DWORD();capture.user.GetWindowThreadProcessId(hwnd,capture.c.byref(pid));pid=int(pid.value)
        if self.proc and self.pid==pid and self.proc.poll() is None:return
        self.stop()
        helper=Path(__file__).parent/'cemu-audio-loopback.exe'
        if not helper.is_file() or pid<=0:return
        try:
            p=subprocess.Popen([str(helper),str(pid),'--seconds','3600'],stdout=subprocess.PIPE,stderr=subprocess.DEVNULL,bufsize=0,creationflags=subprocess.CREATE_NO_WINDOW)
        except OSError as exc:print('Audio helper unavailable:',exc,flush=True);return
        self.proc=p;self.pid=pid;print('Cemu-only audio capture active',flush=True)
        def read():
            buf=bytearray()
            while self.proc is p:
                chunk=p.stdout.read(1024-len(buf))
                if not chunk:break
                buf.extend(chunk)
                if len(buf)==1024:
                    pcm=array.array('h');pcm.frombytes(bytes(buf));pcm.byteswap();data=pcm.tobytes();buf.clear()
                    with self.lock:
                        if len(self.queue)==self.queue.maxlen:self.dropped+=1
                        idx=self.sample_index;self.sample_index=(self.sample_index+len(data)//4)&0xffffffff;self.queue.append((int(time.monotonic()*1000)&0xffffffff,idx,data));self.blocks+=1
        self.reader=threading.Thread(target=read,daemon=True);self.reader.start()
    def take(self):
        with self.lock:return self.queue.popleft() if self.queue else None
class Bridge(base.Bridge):
    def __init__(self,host,allowed,capture):
        self.timer=None
        if os.name=='nt':
            import ctypes
            winmm=ctypes.WinDLL('winmm');self.timer=winmm if winmm.timeBeginPeriod(1)==0 else None
        try: super().__init__(host,allowed,capture)
        except Exception:
            if self.timer:self.timer.timeEndPeriod(1);self.timer=None
            raise
        self.worker=VideoWorker(capture);self.codec=0;self.t_stats=time.monotonic();self.rx_count=0;self.touch_count=0;self.touch_changes=0;self.last_touch=None;self.dsu_sent=0;self.last_fps_seq=0;self.video_bytes=0;self.motion=Motion();self.video_pending=None;self.peak_au=0;self.sent_slices=0;self.audio=ProcessAudio();self.audio_enabled=os.environ.get("VANILLA_AUDIO","1")=="1";self.audio_sent=0;self.caps=0
    def clear_session(self,port):
        if port==base.WSU_INPUT:
            self.state=base.State();self.input_time=0;self.motion.reset();self.last_touch=None;self.next_dsu=0
        elif port==base.WSU_VIDEO:
            self.video_pending=None;self.audio.reset_stream();self.worker.configure(None);self.caps=0
    def recv_wsu(self,port,b,a,t):
        old=self.peers.get(port)
        if old is not None and t-old[1]>5:
            self.peers.pop(port,None);self.clear_session(port);old=None
        if port==base.WSU_VIDEO and self.caps&4 and old and old[0]==a and len(b)==12 and b[:6]==b'WSU1\x01\x09':
            self.peers[port]=(a,t);self.send(port,10,b[8:]+struct.pack('>I',int(time.monotonic()*1000)&0xffffffff));return
        super().recv_wsu(port,b,a,t)
        new=self.peers.get(port)
        # Release session state immediately, including when BYE and the next
        # HELLO are received in the same pump. Do not retain motion or old
        # access units across peers or an expired session.
        changed=(new is None and old is not None) or (new is not None and (old is None or old[0]!=new[0]))
        if changed:self.clear_session(port)
        if port==base.WSU_INPUT and a[0]==self.allowed and self.peers.get(port,(None,))[0]==a and len(b)==30 and b[:6]==b'WSU1\x01\x0d':
            if self.motion.parse(b[8:],t):self.next_dsu=0
        if port==base.WSU_INPUT and a[0]==self.allowed and len(b)==39 and b[:6]==b'WSU1\x01\x07' and self.peers.get(port,(None,))[0]==a:
            state=base.State.parse(b[8:])
            if state is not None:
                self.rx_count+=1;self.next_dsu=0
                if state.touching:
                    self.touch_count+=1
                    xy=(state.tx,state.ty)
                    if xy!=self.last_touch:self.touch_changes+=1
                    self.last_touch=xy
                else:self.last_touch=None
        if port==base.WSU_VIDEO and a[0]==self.allowed and len(b)==26 and b[:6]==b'WSU1\x01\x01' and b[8]==1 and self.peers.get(port,(None,))[0]==a:
            codec=2 if b[9]&1 else 0;self.caps=b[9]
            self.worker.configure(codec,force=changed)
            if codec!=self.codec or changed:self.video_pending=None;print('Negotiated', 'H264' if codec==2 else 'JPEG fallback',flush=True)
            self.codec=codec
    def pump(self,timeout=.002):
        # With no peer or DSU consumer, sleep on sockets longer. Incoming
        # datagrams still wake select immediately; active pacing is unchanged.
        if timeout==.002 and not self.peers and not self.subs:timeout=.015
        readable=select.select(list(self.sockets.values()),[],[],timeout)[0]
        t=time.monotonic()
        for s in readable:
            port=s.getsockname()[1]
            for _ in range(128):
                try:b,a=s.recvfrom(65536)
                except (BlockingIOError,ConnectionResetError):break
                if port==base.DSU:self.recv_dsu(b,a,t)
                else:self.recv_wsu(port,b,a,t)
        t=time.monotonic()
        for port,(a,last) in list(self.peers.items()):
            if t-last>5:self.peers.pop(port,None);self.clear_session(port)
        if self.input_time and t-self.input_time>.3:self.state=base.State();self.motion.reset();self.input_time=0;self.last_touch=None
        # Keep motion neutral on timeout as before, including motion sent
        # without the accompanying input heartbeat.
        if not self.input_time and self.motion.stamp:self.motion.reset()
        if t>=self.next_dsu:
            self.next_dsu=t+.004
            for a,last in list(self.subs.items()):
                if t-last>5:self.subs.pop(a,None)
            if self.subs:
                self.dsu_seq=(self.dsu_seq+1)&0xffffffff
                data=self.motion.packet(self.state,self.dsu_seq,t)
                for a in list(self.subs):
                    try:self.sockets[base.DSU].sendto(data,a);self.dsu_sent+=1
                    except OSError:pass
        if t-self.t_stats>=2.0:
            dt=t-self.t_stats
            if self.rx_count or self.dsu_sent:print('RATE input {:.1f}/s; touch {:.1f}/s (change {:.1f}/s); DSU {:.1f}/s'.format(self.rx_count/dt,self.touch_count/dt,self.touch_changes/dt,self.dsu_sent/dt),flush=True)
            print('VIDEO {:.1f} fps {:.2f} Mbit/s peak AU {}B packets {:.1f}/s'.format((self.frame_seq-self.last_fps_seq)/dt,8*self.video_bytes/dt/1e6,self.peak_au,self.sent_slices/dt),flush=True) if self.frame_seq!=self.last_fps_seq else None
            if self.motion.samples:print("MOTION {:.1f}/s accel {} gyro {}".format(self.motion.samples/dt,tuple(round(x,2) for x in self.motion.acc),tuple(round(x,1) for x in self.motion.gyro)),flush=True)
            if self.audio_sent:print('AUDIO {:.1f} packets/s, dropped {}'.format(self.audio_sent/dt,self.audio.dropped),flush=True)
            self.audio_sent=0;self.motion.samples=0;self.last_fps_seq=self.frame_seq;self.video_bytes=0;self.peak_au=self.sent_slices=0;self.t_stats=t;self.rx_count=self.touch_count=self.touch_changes=self.dsu_sent=0
        if base.WSU_VIDEO not in self.peers:
            self.worker.configure(None);self.video_pending=None;self.audio.stop() if self.audio.proc else None;return
        if t-self.config_time>1:
            self.send(base.WSU_VIDEO,3,struct.pack('>HHBBBBH',*SIZE,FPS if self.codec==2 else JPEG_FPS,self.codec,91,1 if self.audio_enabled else 0,48000 if self.audio_enabled else 0))
            self.config_time=t
        if self.audio_enabled:
            self.audio.ensure(self.capture,t)
            for _ in range(4):
                a=self.audio.take()
                if not a:break
                ts,idx,pcm=a
                typ,body=audio_payload(self.caps,ts,idx,pcm);self.send(base.WSU_VIDEO,typ,body);self.audio_sent+=1
        if self.video_pending is None:
            out=self.worker.take()
            if out:
                data,key,source_stamp=out; self.video_bytes+=len(data);self.peak_au=max(self.peak_au,len(data));self.frame_seq=(self.frame_seq+1)&0xffffffff
                n=(len(data)+base.SLICE-1)//base.SLICE
                self.video_pending=(data,key,self.frame_seq,source_stamp if self.caps&4 else int(t*1000)&0xffffffff,n,0)
        if self.video_pending:
            data,key,seq,stamp,n,i=self.video_pending
            # Bound bursts to 12 packets (~15k) before input polling again.
            end=min(n,i+12)
            for k in range(i,end):
                p=data[k*base.SLICE:(k+1)*base.SLICE]
                self.send(base.WSU_VIDEO,4,struct.pack('>IIBHHH',seq,stamp,int(key),k,n,len(p))+p);self.sent_slices+=1
            self.video_pending=None if end==n else (data,key,seq,stamp,n,end)
    def close(self):
        try:
            self.audio.stop();self.worker.close();super().close()
        finally:
            if self.timer:self.timer.timeEndPeriod(1);self.timer=None
WinCapture=base.WinCapture

def main():
    import argparse
    p=argparse.ArgumentParser(description='Low latency Vanilla Cemu GamePad bridge')
    p.add_argument('--host');p.add_argument('--switch');p.add_argument('--seconds',type=int,default=0)
    p.add_argument('--keep-bars',action='store_true',help='Preserve the full GamePad capture including black bars')
    a=p.parse_args()
    if a.keep_bars:os.environ['VANILLA_KEEP_BARS']='1'
    host=base.lan_ip(a.host or input('PC LAN IP: ').strip());allowed=base.lan_ip(a.switch or input('Trusted Switch IP: ').strip())
    b=Bridge(host,allowed,WinCapture());end=time.monotonic()+a.seconds if a.seconds>0 else None
    print('Ready: Cemu DSU 127.0.0.1:26760; Switch Cemu mode ->',host,flush=True)
    try:
        while end is None or time.monotonic()<end:b.pump()
    except KeyboardInterrupt:pass
    finally:b.close()
if __name__=='__main__':main()
