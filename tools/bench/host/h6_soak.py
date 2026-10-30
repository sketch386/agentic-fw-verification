"""H6: host-driven soak. Velocity mode, random targets (+-4 host = +-60 rad/s rotor) every 0.2..1.0 s, heartbeat every 100 ms, SDO polls at 20 Hz (0x100, 0x240, 0x220), a 100-frame PDO_2 burst every 20 s, an
NMT mode change to TORQUE 0 / back to VELOCITY every 30 s. usage: h6_soak.py <seconds> <seed>. A separate monitor (host_mon) logs and aborts. Prints the board's Rx counters at the end."""
import sys, time, random
from hostlib import *
secs = float(sys.argv[1]); rnd = random.Random(int(sys.argv[2]))
bus = open_bus("COM6")
def nmt(mode): send(bus, 0x001, [mode, 0x01])
def pdo2(x): send(bus, 0x301, [0, 0, 0, 0] + list(struct.pack("<f", x)))
def hb(): send(bus, 0x701, [0])
polls = polled = missed = 0
try:
    drain(bus); nmt(0x01); time.sleep(1.0)
    for _ in range(5): pdo2(0.0)
    nmt(0x12)
    t_end = time.time() + secs
    tgt = 0.0; t_tgt = 0.0; t_hb = 0.0; t_poll = 0.0; t_burst = time.time() + 20; t_mode = time.time() + 30; ncycle = 0
    while time.time() < t_end:
        now = time.time()
        if now >= t_tgt:
            tgt = rnd.uniform(-4.0, 4.0); t_tgt = now + rnd.uniform(0.2, 1.0)
        if now - t_hb >= 0.1: hb(); t_hb = now
        pdo2(tgt)
        if now - t_poll >= 0.05:
            t_poll = now
            for p in (0x100, 0x240, 0x220)[ncycle % 3: ncycle % 3 + 1]:
                polled += 1
                if sdo_read(bus, p, 0.1) is None: missed += 1
            ncycle += 1
        if now >= t_burst:
            for _ in range(100): pdo2(tgt)
            t_burst = now + 20
        if now >= t_mode:
            nmt(0x11); [ (pdo2(0.0), time.sleep(0.02)) for _ in range(5) ]; time.sleep(0.2); nmt(0x12); pdo2(tgt); t_mode = now + 30
        time.sleep(0.01)
    pdo2(0.0); time.sleep(0.5)
    r = {k: sdo_read(bus, p) for k, p in dict(frames=0x20C, callbacks=0x210, drain_cap=0x214, max_drained=0x218, max_fill=0x21C, fifo_lost=0x220, err=0x240, errcount=0x244).items()}
    print("polled", polled, "missed", missed, "bad_lines", TolerantBus.bad_lines, {k: v for k, v in r.items()})
finally:
    nmt(0x01); time.sleep(0.1); nmt(0x01)
    bus.shutdown()
