"""Synthetic frame and localhost session regressions: no real Cemu or console."""
import os, socket, struct, time
from PIL import Image, ImageDraw
os.environ.pop("VANILLA_STREAM_RES", None)
os.environ.pop("VANILLA_SMOOTH", None)
import bridge_v19_fresh as bridge
base=bridge.base

def test_crop():
    os.environ.pop('VANILLA_KEEP_BARS',None)
    width,height=1000,480
    blank=Image.new('RGB',(width,height))
    bars=blank.copy();ImageDraw.Draw(bars).rectangle((74,0,925,479),fill=(150,150,150))
    assert bridge.scale_frame(bars).getpixel((5,240))==(150,150,150)
    content=Image.new('RGB',(width,height),(20,150,20))
    d=ImageDraw.Draw(content);d.rectangle((0,0,55,height-1),fill=(240,0,0));d.rectangle((945,0,width-1,height-1),fill=(0,0,240))
    bridge.scale_frame(blank)
    full=bridge.scale_frame(content)
    assert full.getpixel((1,240))==(240,0,0), 'left content cropped'
    assert full.getpixel((852,240))==(0,0,240), 'right content cropped'
    os.environ['VANILLA_KEEP_BARS']='1'
    padded=bridge.scale_frame(bars)
    assert padded.getpixel((5,240))==(0,0,0), 'keep bars must preserve source boundaries'
    os.environ.pop('VANILLA_KEEP_BARS')
    native=Image.new('RGB',bridge.SIZE,(14,24,33));assert bridge.scale_frame(native) is native
    print('PASS crop revalidated, left/right edges retained, keep-bars option, native no-copy path')

class Capture:
    def close(self):pass

def pkt(k,p=b''):return b'WSU1'+bytes([1,k])+b'\0\1'+p

def test_sessions():
    holders=[socket.socket(socket.AF_INET,socket.SOCK_DGRAM) for _ in range(3)]
    for sock in holders:sock.bind(('127.0.0.1',0))
    base.WSU_INPUT,base.WSU_VIDEO,base.DSU=[sock.getsockname()[1] for sock in holders]
    for sock in holders:sock.close()
    b=bridge.Bridge('127.0.0.1','127.0.0.1',Capture());b.audio_enabled=False
    # Stop worker for tiny deterministic session test; real worker/decode
    # exercised separately by test_bridge_v19_loopback.py.
    b.worker.close()
    a=('127.0.0.1',12345);a2=('127.0.0.1',12346);t=time.monotonic()
    hello=pkt(1,bytes([1,7])+bytes(16))
    try:
        b.recv_wsu(base.WSU_INPUT,hello,a,t)
        state=bytearray(31);state[4:7]=b'\x01\x00\x01';struct.pack_into('>Ihhhh',state,7,17,100,200,300,400)
        b.recv_wsu(base.WSU_INPUT,pkt(7,state),a,t+.001)
        b.recv_wsu(base.WSU_INPUT,pkt(13,struct.pack('>BBQ6h',0,1,1,0,0,2048,16,32,48)),a,t+.002)
        assert b.state.buttons==17 and b.motion.stamp==1
        b.recv_wsu(base.WSU_INPUT,pkt(11,b'\0'),a,t+.003)
        b.recv_wsu(base.WSU_INPUT,hello,a,t+.004)
        assert b.state.buttons==0 and b.motion.stamp==0 and b.input_time==0 and b.next_dsu==0, 'old input/gyro survived immediate reconnect'
        b.recv_wsu(base.WSU_VIDEO,hello,a,t)
        b.video_pending=(b'old',False,123,1,1,0);b.audio.sample_index=1024
        b.recv_wsu(base.WSU_VIDEO,pkt(11,b'\0'),a,t+.002)
        assert b.video_pending is None and b.audio.sample_index==0 and b.worker.mode is None
        b.recv_wsu(base.WSU_VIDEO,hello,a,t+.003)
        assert b.worker.mode==2 and b.video_pending is None
        b.video_pending=(b'old',False,123,1,1,0);b.audio.sample_index=2048;gen=b.worker.gen
        b.recv_wsu(base.WSU_VIDEO,hello,a2,t+6)
        assert b.peers[base.WSU_VIDEO][0]==a2 and b.video_pending is None and b.audio.sample_index==0 and b.worker.gen>gen
        # A late ping must not revive the expired session; require HELLO.
        b.recv_wsu(base.WSU_VIDEO,pkt(9,b'ABCD'),a2,t+12)
        assert base.WSU_VIDEO not in b.peers and b.worker.mode is None
        # No subscribers -> no DSU packet generated; subscribed active path
        # remains covered by the full wire test.
        b.peers.clear();b.subs.clear();b.next_dsu=0
        old_seq=b.dsu_seq;b.pump(0);assert old_seq==b.dsu_seq
        print('PASS same-cycle BYE/HELLO neutral input and gyro, old access unit and PCM cleared, expired peer replacement, idle DSU not serialized')
    finally:b.close()

if __name__=='__main__':
    test_crop();test_sessions()
