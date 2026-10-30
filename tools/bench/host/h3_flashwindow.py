"""H3: what a real host loses during a FUNC_FLASH store (~20 ms with no reception, Rx FIFO 3 deep). Per trial: gear reset to 15, FUNC_FLASH store, then N SDO writes of gear = 100+i, i = 1..N, back to back
after DELAY ms. Read back gear (which write survived last), the Rx frame counter (0x20C) and FIFO-lost counter (0x220) deltas. usage: h3_flashwindow.py [COMn] [trials] [delay_ms ...]
The store persists the config: restore page 62 afterwards (host_pagerestore). Board 2 idle, PWM off."""
import sys, time
from hostlib import *
port = sys.argv[1] if len(sys.argv) > 1 else "COM6"
trials = int(sys.argv[2]) if len(sys.argv) > 2 else 5
delays = [float(x) for x in sys.argv[3:]] or [0.0, 5.0, 15.0, 30.0]
bus = open_bus(port)
def pace(t0, ms):
    while (time.perf_counter() - t0) * 1000 < ms:
        pass
try:
    drain(bus)
    print("delay_ms,N,trial,frames_delta,sent,fifo_lost_delta,final_gear_idx,store_ok")
    for d in delays:
        for N in (1, 2, 3, 4, 6, 10):
            for t in range(trials):
                sdo_write(bus, 0x01C, f32bits(15.0)); time.sleep(0.05)
                f0 = sdo_read(bus, 0x20C); l0 = sdo_read(bus, 0x220)
                t0 = time.perf_counter()
                send(bus, 0x681, [1])
                pace(t0, d)
                for i in range(1, N + 1):
                    sdo_write(bus, 0x01C, f32bits(100.0 + i))
                time.sleep(0.4)
                g = sdo_read(bus, 0x01C); f1 = sdo_read(bus, 0x20C); l1 = sdo_read(bus, 0x220)
                idx = round(bitsf32(g) - 100) if g is not None else None
                print(f"{d},{N},{t},{f1 - f0 if None not in (f0, f1) else None},{N + 2},{l1 - l0 if None not in (l0, l1) else None},{idx},{g is not None}")
finally:
    sdo_write(bus, 0x01C, f32bits(15.0)); time.sleep(0.05)
    bus.shutdown()
