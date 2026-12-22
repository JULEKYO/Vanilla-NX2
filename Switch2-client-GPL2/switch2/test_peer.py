import socket,struct,threading,subprocess,time
stop=threading.Event(); errors=[]; got_input=[]; got_bye=[]
def packet(t,p=b''):return b'WSU1'+bytes([1,t])+b'\0\0'+p
def server(port):
 try:
  s=socket.socket(socket.AF_INET,socket.SOCK_DGRAM);s.bind(('127.0.0.1',port));s.settimeout(.2)
  while not stop.is_set():
   try:d,a=s.recvfrom(65536)
   except socket.timeout:continue
   assert d[:5]==b'WSU1\x01'
   t=d[5];p=d[8:]
   if t==1:
    assert p[0]==1 and len(p)==18
    s.sendto(packet(2,b'\0\xff'),a)
    if port==4406:
     s.sendto(packet(3,struct.pack('>HHBBBBH',428,240,20,0,70,1,48000)),a)
     # Minimal symbolic JPEG envelopes, distinct frames, out-of-order and duplicate slices.
     for fid in [9,10]:
      frame=b'\xff\xd8'+bytes([fid])*2200+b'\xff\xd9'
      for i in [1,1,0]:
       v=frame[i*1200:(i+1)*1200];s.sendto(packet(4,struct.pack('>IIBHHH',fid,123,1,i,2,len(v))+v),a)
     s.sendto(packet(5,struct.pack('>IHhhhh',123,8,1234,-5678,32767,-32768)),a)
   elif t==9:s.sendto(packet(10,p),a)
   elif t==7:
    assert port==4404 and len(p)==31 and p[4]==1 and p[5]==0
    b=struct.unpack_from('>Ihhhh',p,7)
    if b[0]:assert b==(0x1052,-12345,23456,123,-456) and p[6]==1 and struct.unpack_from('>HH',p,21)==(1023,4095)
    got_input.append(b[0])
   elif t==11:got_bye.append(port)
 except BaseException as ex:errors.append(repr(ex));stop.set()
 finally:s.close()
threads=[threading.Thread(target=server,args=(port,)) for port in (4404,4406)]
for t in threads:t.start()
time.sleep(.1)
r=subprocess.run(['./test_lan_client'],capture_output=True,text=True,timeout=10);print(r.stdout,r.stderr);time.sleep(.3);stop.set()
for t in threads:t.join()
assert r.returncode==0 and not errors,errors
assert 0x1052 in got_input and 0 in got_input and sorted(got_bye)==[4404,4406],(got_input,got_bye)
print('PASS: actual UDP peer, duplicate/out-of-order, endian PCM, input and neutral disconnect')
