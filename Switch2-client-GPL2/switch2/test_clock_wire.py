"""Actual UDP clock extension across an artificial 1234567ms monotonic offset."""
import socket,struct,threading,subprocess,time
stop=threading.Event();errors=[]
def packet(kind,p):return b'WSU1'+bytes([1,kind])+b'\0\0'+p
def server_ms():return (int(time.monotonic()*1000)+1234567)&0xffffffff
def serve(port):
 s=socket.socket(socket.AF_INET,socket.SOCK_DGRAM);s.bind(('127.0.0.1',port));s.settimeout(.2)
 try:
  sent=False
  while not stop.is_set():
   try:d,a=s.recvfrom(65536)
   except TimeoutError:continue
   p=d[8:];kind=d[5]
   if kind==1:
    assert p[1]==(7 if port==4406 else 0)
    s.sendto(packet(2,b'\0\xff'),a)
   elif kind==9:
    s.sendto(packet(10,p+struct.pack('>I',server_ms()) if port==4406 else p),a)
    if port==4406 and not sent:
     sent=True;time.sleep(.025)
     s.sendto(packet(3,struct.pack('>HHBBBBH',128,72,60,0,0,0,0)),a)
     ts=(server_ms()-15)&0xffffffff
     s.sendto(packet(4,struct.pack('>IIBHHH',0,ts,1,0,1,4)+b'\xff\xd8\xff\xd9'),a)
 except BaseException as e:errors.append(str(e));stop.set()
 finally:s.close()
ts=[threading.Thread(target=serve,args=(p,)) for p in (4404,4406)]
for t in ts:t.start()
try:
 time.sleep(.05);subprocess.run(['/tmp/test-clock-wire'],check=True,timeout=10)
finally:
 stop.set()
 for t in ts:t.join()
assert not errors,errors
