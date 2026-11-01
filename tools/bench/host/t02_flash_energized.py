"""T-2026-10-31-02: FUNC_FLASH store requested while energized at rest (VELOCITY mode, target 0, heartbeats running), with N PDO_2 frames sent after DELAY ms (the H3 grid).
Per trial: NMT IDLE, NMT VELOCITY, 5 PDO_2 zero frames, baseline reads (mode 0x010, error 0x014, config slot 0x250, FIFO lost 0x220), FUNC_FLASH store, the frames, 300 ms of PDO/heartbeat,
then read back. Expected (code reading, D-FW-2026-11-01-01): store refused with ERROR_FLASH_FAULT 0x4000, mode kept 0x12, config slot word unchanged, no frame lost.
usage: t02_flash_energized.py [trials]. The config page must not change; check SDO 0x250 and the page afterwards."""
import sys, time
from hostlib import *
trials = int(sys.argv[1]) if len(sys.argv) > 1 else 3
bus = open_bus("COM6")
def nmt(m): send(bus, 0x001, [m, 0x01])
def pdo2(x): send(bus, 0x301, [0, 0, 0, 0] + list(struct.pack("<f", x)))
def hb(): send(bus, 0x701, [0])
def pace(t0, ms):
    while (time.perf_counter() - t0) * 1000 < ms: pass
bad = 0
try:
    drain(bus)
    print("delay_ms,N,trial,mode_before,mode_after,err_before,err_after,slot_before,slot_after,lost_delta,verdict")
    for d in (0.0, 10.0, 30.0):
        for N in (1, 3, 10):
            for t in range(trials):
                nmt(0x01); time.sleep(0.3); nmt(0x12)
                for _ in range(5): pdo2(0.0); hb(); time.sleep(0.02)
                m0 = sdo_read(bus, 0x010); e0 = sdo_read(bus, 0x014); s0 = sdo_read(bus, 0x250); l0 = sdo_read(bus, 0x220)
                t0 = time.perf_counter()
                send(bus, 0x681, [1])
                pace(t0, d)
                for _ in range(N): pdo2(0.0)
                tend = time.time() + 0.3
                while time.time() < tend:
                    pdo2(0.0); hb(); time.sleep(0.02)
                m1 = sdo_read(bus, 0x010); e1 = sdo_read(bus, 0x014); s1 = sdo_read(bus, 0x250); l1 = sdo_read(bus, 0x220)
                ok = (m1 == 0x12 and e1 is not None and (e1 & 0x4000) and (e1 & ~0x4000) == 0 and s0 == s1 and None not in (l0, l1) and l1 == l0)
                if not ok: bad += 1
                f = lambda v: "None" if v is None else hex(v)
                print(f"{d},{N},{t},{f(m0)},{f(m1)},{f(e0)},{f(e1)},{f(s0)},{f(s1)},{None if None in (l0, l1) else l1 - l0},{'ok' if ok else 'FAIL'}")
    print("SUMMARY failures", bad)
finally:
    nmt(0x01); time.sleep(0.1); nmt(0x01)
    bus.shutdown()
