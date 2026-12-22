import sys,time,statistics,threading,random,importlib
from PIL import Image,ImageDraw
W,H=854,480
frames=[]
for i in range(120):
 im=Image.new('RGB',(W,H),(32,44,63));d=ImageDraw.Draw(im)
 for j in range(18):d.text((20,30+j*22),f'Input {j}: {(i*31+j*11)%10000:04d} ---- CONTROL / MOTION / NETWORK',fill=(234,235,241))
 for n in range(45):
  x=(n*89+i*3)%760;y=60+(n*53)%380;d.line((x,y,x+70,y+22),fill=(100+n%75,165,220),width=2)
 frames.append(im)
class FakeCapture:
 def __init__(self):
  self.mode='Windows Graphics Capture'; self.lock=threading.Lock();self.latest=None;self.last_frame=0.;self.missing=frames[0];self.stop=False;self.count=0;self.freeze=False;self.thread=threading.Thread(target=self.run,daemon=True);self.thread.start()
 def run(self):
  rng=random.Random(43);n=0;t=time.monotonic()
  while not self.stop:
   wait=t-time.monotonic()
   if wait>0:time.sleep(min(wait,.001));continue
   if not self.freeze:
    with self.lock:self.latest=frames[n%120];self.last_frame=time.monotonic();self.count+=1
   n+=1;t+=1/60+rng.uniform(-.001,.001)
 def frame(self):
  with self.lock:return self.latest or self.missing
 def close(self):self.stop=True;self.thread.join(1)
def run(mod):
 m=importlib.import_module(mod);capture=FakeCapture();worker=m.VideoWorker(capture);worker.configure(2);start=time.monotonic();ages=[];stamps=[];frames_received=0;bytes_out=0;static_count=0;resume_count=0
 try:
  while time.monotonic()-start<9:
   elapsed=time.monotonic()-start;capture.freeze=6<=elapsed<7.5
   o=worker.take()
   if o:
    data,key,stamp=o
    if elapsed<6:
     ages.append(((int(time.monotonic()*1000)&0xffffffff)-stamp)&0xffffffff);stamps.append(stamp);bytes_out+=len(data);frames_received+=1
    elif elapsed<7.5:static_count+=1
    else:resume_count+=1
   else:time.sleep(.0005)
 finally:worker.close()
 ages=sorted(ages[20:]); result={'name':mod,'fps':round(frames_received/6,2),'median_ms':statistics.median(ages),'p95_ms':ages[int(.95*(len(ages)-1))],'max_ms':max(ages),'duplicates':sum(a==b for a,b in zip(stamps,stamps[1:])),'mbps':round(bytes_out*8/6/1e6,2),'static_frames':static_count,'resume_frames':resume_count};print('RESULT',result,flush=True);return result
if __name__=='__main__':
 old=run('bridge_v15_jitter');new=run('bridge_v19_fresh');assert new['fps']>=55 and new['resume_frames']>=75 and new['static_frames']<old['static_frames'];print('PASS: capture resumes; static refresh reduced; video stays >=55 FPS in synthetic test')