import socket,struct,threading,subprocess,time,statistics
stop=threading.Event();errors=[];packets=[];neutral=[];bye=[]
def packet(t,p=b''):return b'WSU1'+bytes([1,t])+b'\0\0'+p
def server(port):
    try:
        s=socket.socket(socket.AF_INET,socket.SOCK_DGRAM);s.bind(('127.0.0.1',port));s.settimeout(.2)
        while not stop.is_set():
            try:d,a=s.recvfrom(65536)
            except socket.timeout:continue
            assert d[:5]==b'WSU1\x01';t=d[5];p=d[8:]
            if t==1:
                s.sendto(packet(2,b'\0\xff'),a)
                if port==4406:
                    s.sendto(packet(3,struct.pack('>HHBBBBH',128,72,60,0,70,0,0)),a)
                    frame=b'\xff\xd8abcd\xff\xd9'
                    s.sendto(packet(4,struct.pack('>IIBHHH',1,123,1,0,1,len(frame))+frame),a)
            elif t==9:s.sendto(packet(10,p),a)
            elif t==7:
                assert port==4404 and len(p)==31
                button=struct.unpack_from('>I',p,7)[0]
                if button==1:
                    assert p[6]==1
                    x,y=struct.unpack_from('>HH',p,21);assert x<=4095 and y==2500
                    packets.append((time.monotonic(),x))
                else:assert button==0 and p[6]==0;neutral.append(True)
            elif t==11:bye.append(port)
    except BaseException as ex:errors.append(repr(ex));stop.set()
    finally:s.close()
t=[threading.Thread(target=server,args=(port,)) for port in (4404,4406)]
for th in t:th.start()
time.sleep(.1)
r=subprocess.run(['./test_fast_input'],capture_output=True,text=True,timeout=10)
print(r.stdout,r.stderr)
time.sleep(.1);stop.set()
for th in t:th.join()
assert r.returncode==0 and not errors,errors
assert len(packets)>=40 and len(set(x for _,x in packets))>=40
assert neutral and sorted(bye)==[4404,4406]
duration=packets[-1][0]-packets[0][0];hz=(len(packets)-1)/duration
print(f'PASS: {len(packets)} unique input/touch packets during 650ms video stall, {hz:.1f} Hz observed on Linux, neutral release')
assert hz>=60
