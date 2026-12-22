"""A/B test of the actual Cemu GamePad test-window capture over localhost only. No desktop capture, no Switch."""
import socket,struct,time,threading,select,statistics,os,importlib
os.environ['VANILLA_AUDIO']='0'
def ports():
 ss=[socket.socket(socket.AF_INET,socket.SOCK_DGRAM) for _ in range(3)]
 for s in ss:s.bind(('127.0.0.1',0))
 p=[s.getsockname()[1] for s in ss]
 for s in ss:s.close()
 return p
def pkt(k,p=b''):return b'WSU1'+bytes([1,k])+b'\0\1'+p
def trial(name):
 m=importlib.import_module(name);base=m.base;base.WSU_INPUT,base.WSU_VIDEO,base.DSU=ports();cap=m.WinCapture()
 if not cap.find():raise RuntimeError('Exactly one visible Cemu GamePad View is required; no capture')
 b=m.Bridge('127.0.0.1','127.0.0.1',cap); stop=threading.Event()
 def pump():
  while not stop.is_set():b.pump()
 t=threading.Thread(target=pump,daemon=True);t.start();s=socket.socket(socket.AF_INET,socket.SOCK_DGRAM);s.connect(('127.0.0.1',base.WSU_VIDEO));s.setblocking(False);s.send(pkt(1,bytes([1,5])+bytes(16)))
 frames={};d=m.av.CodecContext.create('h264','r');ages=[];rx=[];keys=0;started=time.monotonic();last_ping=0;live=False;total=0;bytes_out=0
 try:
  while time.monotonic()-started<7:
   now=time.monotonic(); elapsed=now-started
   if now-last_ping>1:s.send(pkt(9,struct.pack('>I',int(now*1000)&0xffffffff)));last_ping=now
   with cap.lock:live=live or (cap.latest is not None and cap.mode=='Windows Graphics Capture')
   if not select.select([s],[],[],.003)[0]:continue
   for _ in range(64):
    try:p=s.recv(65535)
    except BlockingIOError:break
    if p[:6]!=b'WSU1\x01\x04':continue
    body=p[8:];fid,stamp,key,index,total_parts,n=struct.unpack('>IIBHHH',body[:15]);a=frames.setdefault(fid,{});a[index]=body[15:]
    if len(a)==total_parts:
     data=b''.join(a[j] for j in range(total_parts));del frames[fid];out=d.decode(m.av.Packet(data));assert all((f.width,f.height)==(854,480) for f in out)
     if elapsed>1.5 and live:
      total+=len(out);keys+=key;bytes_out+=len(data);rx.append(time.monotonic());age=((int(time.monotonic()*1000)&0xffffffff)-stamp)&0xffffffff;ages.append(age)
 finally:
  s.send(pkt(11,b'\0'));s.close();stop.set();t.join(2);b.close()
 if not live or not ages:raise RuntimeError('Actual WGC capture unavailable; do not score placeholder')
 ages.sort();gaps=[(z-a)*1000 for a,z in zip(rx,rx[1:])];gaps.sort();print('REAL WINDOW',name,'frames',total,'fps',round(total/5.5,2),'age median',statistics.median(ages),'P95',ages[int(.95*(len(ages)-1))],'max',max(ages),'frame gap P95',round(gaps[int(.95*(len(gaps)-1))],2),'Mbit',round(bytes_out*8/5.5/1e6,2),'keys',keys,flush=True)
if __name__=='__main__':
 trial('bridge_v15_jitter');trial('bridge_v19_fresh')