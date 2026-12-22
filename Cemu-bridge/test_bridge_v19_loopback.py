"""Isolated localhost-only integration test, no actual Cemu, desktop capture or Switch needed."""
import socket,struct,time,threading,select,zlib,math
import bridge_v19_fresh as bridge
from test_fresh_video_v19 import FakeCapture
base=bridge.base
socks=[socket.socket(socket.AF_INET,socket.SOCK_DGRAM) for _ in range(3)]
for s in socks:s.bind(('127.0.0.1',0))
base.WSU_INPUT,base.WSU_VIDEO,base.DSU=[s.getsockname()[1] for s in socks]
for s in socks:s.close()
class TestPCM:
 def __init__(self):self.proc=None;self.dropped=0;self.idx=0;self.next=0.
 def reset_stream(self):self.idx=0;self.next=0.
 def stop(self):pass
 def ensure(self,cap,t):
  if not self.next:self.next=t
 def take(self):
  t=time.monotonic()
  if not self.next or self.next>t:return None
  ts=int(self.next*1000)&0xffffffff;self.next+=256/48000;idx=self.idx;self.idx+=256
  values=[round(5000*math.sin(2*math.pi*440*(idx+j)/48000)) for j in range(256) for _ in range(2)]
  return ts,idx,struct.pack('>512h',*values)
class RestartableFakeCapture(FakeCapture):
 def close(self):pass  # source stays live across test sessions, just like reopening WGC
cap=RestartableFakeCapture();b=bridge.Bridge('127.0.0.1','127.0.0.1',cap); b.audio=TestPCM();b.audio_enabled=True
stop=threading.Event()
def run():
 while not stop.is_set():b.pump()
t=threading.Thread(target=run,daemon=True);t.start()
def pkt(k,p=b''):return b'WSU1'+bytes([1,k])+b'\0\1'+p
def valid_dsu(p):return len(p)==100 and p[:4]==b'DSUS' and struct.unpack_from('<I',p,8)[0]==zlib.crc32(p[:8]+b'\0'*4+p[12:])&0xffffffff
def trial():
 vs,ins,ds=[socket.socket(socket.AF_INET,socket.SOCK_DGRAM) for _ in range(3)]
 for s,port in zip((vs,ins,ds),(base.WSU_VIDEO,base.WSU_INPUT,base.DSU)):
  s.connect(('127.0.0.1',port));s.setblocking(False)
 try:
  hello=pkt(1,bytes([1,7])+bytes(16));vs.send(hello);ins.send(hello)
  ds.send(base.dsu_packet(0x100002,b'\x01\x00'+bytes(6),b'DSUC',11))
  ping=b'ABCD';vs.send(pkt(9,ping));got_pong=False;got_cfg=False;got_input=False
  state=bytearray(31);state[4:7]=b'\x01\x00\x01';struct.pack_into('>Ihhhh',state,7,1|(1<<14),-10000,15000,0,0);struct.pack_into('>HH',state,21,2048,2048)
  dec=bridge.av.CodecContext.create('h264','r');chunks={};count=0;pcm_count=0;last_pcm=-256;key_count=0;start=time.monotonic();last_send=0
  while time.monotonic()-start<3.0:
   now=time.monotonic()
   if now-last_send>=.014:
    ins.send(pkt(7,state));ins.send(pkt(13,struct.pack('>BBQ6h',0,1,int(now*1e6),0,0,2048,16,32,48)));last_send=now
   for s in select.select([vs,ins,ds],[],[],.003)[0]:
    for _ in range(64):
     try:p=s.recv(65535)
     except BlockingIOError:break
     if s==ds:
      if valid_dsu(p) and p[37]&32 and p[38] and p[56] and abs(struct.unpack_from('<f',p,len(p)-12)[0]-1.)<.1:got_input=True
      continue
     if p[:5]!=b'WSU1\x01':continue
     k=p[5];body=p[8:]
     if s==vs and k==10 and len(body)==8 and body[:4]==ping:got_pong=True
     elif s==vs and k==3:
      w,h,fps,c,q,a,hz=struct.unpack('>HHBBBBH',body);assert (w,h,fps,c,a,hz)==(854,480,60,2,1,48000);got_cfg=True
     elif s==vs and k==4:
      fid,stamp,key,index,total,n=struct.unpack('>IIBHHH',body[:15]);assert len(body[15:])==n and index<total
      a=chunks.setdefault(fid,{});a[index]=body[15:]
      if len(a)==total:
       data=b''.join(a[j] for j in range(total));del chunks[fid];out=dec.decode(bridge.av.Packet(data));count+=len(out);key_count+=key
       assert all((f.width,f.height)==(854,480) for f in out)
     elif s==vs and k==14:
      ts,idx,n=struct.unpack('>IIH',body[:10]);assert n==1024 and len(body[10:])==n
      assert idx>last_pcm and idx%256==0;last_pcm=idx;pcm_count+=1
  assert got_cfg and got_pong and got_input and count>=140 and pcm_count>=500 and key_count>=10,(got_cfg,got_pong,got_input,count,pcm_count,key_count)
  ins.send(pkt(11,b'\0'));vs.send(pkt(11,b'\0'));neutral=False;t0=time.monotonic()
  while time.monotonic()-t0<.5:
   if select.select([ds],[],[],.02)[0]:
    p=ds.recv(1024)
    if valid_dsu(p) and p[36:40]==bytes(4) and not p[56]:neutral=True;break
  assert neutral;print('PASS H264',count,'keyframes',key_count,'PCM',pcm_count,'clock, buttons, sticks, touch, gyro, DSU CRC, neutral release',flush=True)
 finally:
  for s in (vs,ins,ds):s.close()
try:
 trial();time.sleep(.12);trial();print('PASS reconnect two complete sessions',flush=True)
finally:
 stop.set();t.join(2);b.close();FakeCapture.close(cap)