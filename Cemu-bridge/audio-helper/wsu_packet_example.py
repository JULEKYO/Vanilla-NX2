"""Pure packet formatting (no network, no process launch)."""
import struct

def wsu_audio(seq, timestamp_ms, pcm_s16le):
    if len(pcm_s16le) != 1024:
        raise ValueError('expected 256 interleaved stereo samples')
    pcm_be = bytearray(len(pcm_s16le))
    pcm_be[::2] = pcm_s16le[1::2]
    pcm_be[1::2] = pcm_s16le[::2]
    return struct.pack('>4sBBHIH', b'WSU1', 1, 5, seq & 0xffff, timestamp_ms & 0xffffffff, len(pcm_be)) + pcm_be

if __name__ == '__main__':
    raw=struct.pack('<hh',-32768,32767)*256
    packet=wsu_audio(0xffff,0x12345678,raw)
    assert len(packet)==1038
    assert packet[:14] == bytes.fromhex('575355310105ffff123456780400')
    assert struct.unpack_from('>hh',packet,14)==(-32768,32767)
    print('PASS WSU1 packet header, signed stereo endianness and exact length')
