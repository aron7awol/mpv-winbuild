"""Verify that the packaged motion worker returns the requested frame pair and flow direction."""
import ctypes as ct
import math
import random
import sys
import time
from pathlib import Path

dll = ct.CDLL(str(Path(sys.argv[1]).resolve()))
dll.motion_flow_create_v1.restype = ct.c_void_p
pair_args = [ct.c_void_p, ct.c_uint64, ct.c_uint64, ct.c_int, ct.c_int]
dll.motion_flow_submit_v1.argtypes = pair_args + [ct.c_void_p, ct.c_void_p]
dll.motion_flow_read_v1.argtypes = pair_args + [ct.c_void_p]
dll.motion_flow_destroy_v1.argtypes = [ct.c_void_p]
context = dll.motion_flow_create_v1()
assert context
try:
    w, h, dx = 128, 72, 3
    rng = random.Random(17)
    a = (ct.c_ubyte * (w*h))(*(rng.randrange(256) for _ in range(w*h)))
    b = (ct.c_ubyte * (w*h))(*(a[y*w + max(0,x-dx)] for y in range(h) for x in range(w)))
    output = (ct.c_float * (4*w*h))()
    assert dll.motion_flow_submit_v1(context, 41, 42, w, h, a, b)
    deadline = time.monotonic() + 10
    while not dll.motion_flow_read_v1(context,41,42,w,h,output):
        if time.monotonic() >= deadline:
            raise RuntimeError("No flow result within ten seconds")
        time.sleep(.005)
    assert not dll.motion_flow_read_v1(context,42,41,w,h,output)
    center = [(y*w+x)*4 for y in range(16,h-16) for x in range(16,w-16)]
    for component, expected in enumerate((dx, 0, -dx, 0)):
        errors = sorted(abs(output[i+component]-expected) for i in center)
        assert all(math.isfinite(v) for v in errors) and errors[len(errors)//2] < .25
    print("Passed forward flow, reverse flow and frame-pair identity")
finally:
    dll.motion_flow_destroy_v1(context)
