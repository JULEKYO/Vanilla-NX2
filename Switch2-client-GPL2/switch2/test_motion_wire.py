import socket,select,struct,subprocess,time,pathlib
root=pathlib.Path(__file__).parent
exe=root/'test_motion_wire'
subprocess.run(['cc','-D_POSIX_C_SOURCE=200809L','-DLAN_HOST_TEST','-std=c11','-O2','-Wall','-Wextra','-Werror','-pthread',str(root/'lan_client.c'),str(root/'test_motion_wire.c'),'-o',str(exe)],check=True)
socks=[socket.socket(socket.AF_INET,socket.SOCK_DGRAM) for _ in range(2)]
for s,port in zip(socks,(4404,4406)):
    s.bind(('127.0.0.1',port))
    s.setblocking(False)
p=subprocess.Popen([str(exe)])
old=valid=invalid=gyro=0;seq=0
end=time.monotonic()+5
try:
    while time.monotonic()<end:
        ready,_,_=select.select(socks,[],[],.01)
        for s in ready:
            d,a=s.recvfrom(1024)
            assert d[:5]==b'WSU1\x01'
            typ,b=d[5],d[8:]
            if typ==1:
                s.sendto(b'WSU1\x01\x02'+struct.pack('>H',seq)+b'\0\xff',a);seq+=1
            elif typ==9:
                s.sendto(b'WSU1\x01\x0a'+struct.pack('>H',seq)+b,a);seq+=1
            elif typ==7:
                assert len(b)==31 and b[4:6]==b'\x01\0'
                if b[6]&2:
                    assert struct.unpack_from('>hhh',b,25)==(-1600,3200,-4800)
                    assert b[6]&1;gyro+=1
                else:
                    assert b[25:31]==bytes(6);old+=1
            elif typ==13:
                assert len(b)==22
                slot,flags,t,a1,a2,a3,g1,g2,g3=struct.unpack('>BBQ6h',b)
                assert slot==0
                if flags==1:
                    assert (t,a1,a2,a3,g1,g2,g3)==(0x0102030405060708,-2048,1024,-500,-1600,3200,-4800);valid+=1
                else:
                    assert flags==0 and b[2:]==bytes(20);invalid+=1
            elif typ!=11: raise AssertionError(typ)
        if p.poll() is not None and not ready:break
    assert p.wait(timeout=2)==0
    assert min(old,valid,invalid,gyro)>0,(old,valid,invalid,gyro)
    print(f'PASS: exact legacy 31b payload, kind13 22b timestamp/flags/axis values ({old=} {valid=} {invalid=} {gyro=})')
finally:
    if p.poll() is None:p.kill();p.wait()
    for s in socks:s.close()
    exe.unlink(missing_ok=True)
