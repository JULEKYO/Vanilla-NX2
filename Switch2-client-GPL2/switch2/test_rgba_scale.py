"""Exact visible pixels of direct swscale vs staged RGBA+row copy.
Host CPU timings are informational, not console benchmarks."""
import ctypes as C, ctypes.util, random, time, statistics
lib=C.CDLL(ctypes.util.find_library("swscale"))
util=C.CDLL(ctypes.util.find_library("avutil"))
P=C.POINTER(C.c_uint8)
A=P*4
S=C.c_int*4
lib.sws_getContext.argtypes=[C.c_int,C.c_int,C.c_int,C.c_int,C.c_int,C.c_int,C.c_int,C.c_void_p,C.c_void_p,C.c_void_p]
lib.sws_getContext.restype=C.c_void_p
lib.sws_scale.argtypes=[C.c_void_p,C.POINTER(P),C.POINTER(C.c_int),C.c_int,C.c_int,C.POINTER(P),C.POINTER(C.c_int)]
lib.sws_scale.restype=C.c_int
lib.sws_freeContext.argtypes=[C.c_void_p]
util.av_get_pix_fmt.argtypes=[C.c_char_p];util.av_get_pix_fmt.restype=C.c_int
W,H=1280,720
for width,height in [(854,480),(1280,720),(640,480)]:
  rng=random.Random(width)
  Y=C.create_string_buffer(rng.randbytes(width*height)+b"\0"*64)
  U=C.create_string_buffer(rng.randbytes(width*height//4)+b"\0"*64)
  V=C.create_string_buffer(rng.randbytes(width*height//4)+b"\0"*64)
  src=A(C.cast(Y,P),C.cast(U,P),C.cast(V,P),None);ss=S(width,width//2,width//2,0)
  row=W*4;stride=row+64
  for flags,label in [(0x10,"Sharp"),(1,"Smooth"),(2,"Bilinear"),(4,"Bicubic")]:
    ctx=lib.sws_getContext(width,height,util.av_get_pix_fmt(b"yuv420p"),W,H,util.av_get_pix_fmt(b"rgba"),flags,None,None,None)
    assert ctx
    tight=C.create_string_buffer(row*H+64);padded=C.create_string_buffer(stride*H+64);copied=C.create_string_buffer(stride*H+64)
    t=A(C.cast(tight,P),None,None,None);p=A(C.cast(padded,P),None,None,None)
    scale_times=[];copy_times=[]
    for i in range(10):
      assert lib.sws_scale(ctx,src,ss,0,height,p,S(stride,0,0,0))==H
      start=time.perf_counter_ns();assert lib.sws_scale(ctx,src,ss,0,height,t,S(row,0,0,0))==H;scale_times.append((time.perf_counter_ns()-start)/1e6)
      start=time.perf_counter_ns()
      for y in range(H):C.memmove(C.addressof(copied)+y*stride,C.addressof(tight)+y*row,row)
      copy_times.append((time.perf_counter_ns()-start)/1e6)
      for y in range(H):assert padded[y*stride:y*stride+row]==copied[y*stride:y*stride+row]
    lib.sws_freeContext(ctx)
    print(f"PASS: {width}x{height} {label}: all {W*H} visible pixels equal, host scale median {statistics.median(scale_times):.2f}ms, Python row copy median {statistics.median(copy_times):.2f}ms")
