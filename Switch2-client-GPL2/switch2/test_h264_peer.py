"""Generate real x264 access units, send via WSU UDP, prove gate recovery.
   Output stream is independently decoded by the host FFmpeg executable."""
import re,socket,struct,threading,subprocess,time,tempfile,pathlib,sys
reorder=len(sys.argv)>1 and sys.argv[1]=="reorder"
with tempfile.TemporaryDirectory() as td:
    dest=pathlib.Path(td)/"received.h264"
    source=subprocess.check_output(['ffmpeg','-hide_banner','-loglevel','error','-f','lavfi','-i','testsrc2=size=128x72:rate=10','-frames:v','12','-c:v','libx264','-preset','ultrafast','-tune','zerolatency','-x264-params','keyint=3:min-keyint=3:scenecut=0:repeat-headers=1:aud=1:bframes=0','-f','h264','pipe:1'])
    marks=[m.start() for m in re.finditer(rb'\x00\x00\x00?\x01\x09',source)]
    assert len(marks)==12,marks
    aus=[source[a:b] for a,b in zip(marks,marks[1:]+[len(source)])]
    seq=[0,2,1,3,5,4,6,8,7,9,11,10] if reorder else [1,2,3,5,6,7,8,9,10,11] # start P frames; gap at 4; fake decode error after 7
    expected=list(range(12)) if reorder else [3,6,7,9,10,11]
    stop=threading.Event();errors=[]
    def packet(t,p=b''):return b'WSU1'+bytes([1,t])+b'\0\0'+p
    def server(port):
        try:
            s=socket.socket(socket.AF_INET,socket.SOCK_DGRAM);s.bind(('127.0.0.1',port));s.settimeout(.2)
            sent=False
            while not stop.is_set():
                try:d,a=s.recvfrom(65536)
                except socket.timeout:continue
                assert d[:5]==b'WSU1\x01';t=d[5];p=d[8:]
                if t==1:
                    assert len(p)==18 and p[0]==1
                    assert p[1]==(7 if port==4406 else 0)
                    s.sendto(packet(2,b'\0\xff'),a)
                    if port==4406 and not sent:
                        sent=True
                        s.sendto(packet(3,struct.pack('>HHBBBBH',128,72,10,2,0,0,0)),a)
                        for i in seq:
                            frame=aus[i];n=(len(frame)+1199)//1200
                            # reverse fragments and duplicate last fragment
                            order=list(range(n-1,-1,-1))
                            if n>1:order.insert(0,n-1)
                            for j in order:
                                v=frame[j*1200:(j+1)*1200]
                                s.sendto(packet(4,struct.pack('>IIBHHH',i,123,1,j,n,len(v))+v),a)
                            time.sleep(.001 if reorder and i in (2,5,8,11) else .025)
                elif t==9:s.sendto(packet(10,p),a)
        except BaseException as ex:errors.append(repr(ex));stop.set()
        finally:s.close()
    threads=[threading.Thread(target=server,args=(port,)) for port in (4404,4406)]
    for t in threads:t.start()
    time.sleep(.1)
    r=subprocess.run(['./test_h264_client',str(dest)]+(['reorder'] if reorder else []),capture_output=True,text=True,timeout=10)
    print(r.stdout,r.stderr)
    stop.set()
    for t in threads:t.join()
    assert r.returncode==0 and not errors,errors
    assert dest.read_bytes()==b''.join(aus[i] for i in expected)
    # Verify the exact recovered bitstream remains decodable; all IDRs carry SPS/PPS.
    decoded=subprocess.check_output(['ffmpeg','-hide_banner','-loglevel','error','-err_detect','explode','-f','h264','-i',str(dest),'-f','rawvideo','-pix_fmt','rgb24','pipe:1'])
    assert len(decoded)==128*72*3*len(expected),len(decoded)
    print(f'PASS: actual {len(expected)} decoded H264 frames after {"cross-frame reordering" if reorder else "packet losses and recovery"}')
