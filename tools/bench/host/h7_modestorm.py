"""H7: CAN-borne mode storm. Random NMT requests (IDLE, DAMPING, CURRENT, TORQUE, VELOCITY, POSITION) every 2..30 ms with fresh PDO_2/PDO_3 targets (velocity +-4 host, torque +-0.01 Nm host),
heartbeat every 100 ms, SDO poll every 100 ms. usage: h7_modestorm.py <seconds> <seed>. A separate monitor (host_mon) logs and aborts. Prints the board's Rx counters and error word at the end."""
import sys, time, random
from hostlib import *
secs = float(sys.argv[1]); rnd = random.Random(int(sys.argv[2]))
bus = open_bus("COM6")
def nmt(mode): send(bus, 0x001, [mode, 0x01])
def pdo2(x): send(bus, 0x301, [0, 0, 0, 0] + list(struct.pack("<f", x)))
def pdo3(x): send(bus, 0x401, [0, 0, 0, 0] + list(struct.pack("<f", x)))
def hb(): send(bus, 0x701, [0])
modes = [0x01, 0x02, 0x10, 0x11, 0x12, 0x12, 0x12, 0x13]
n = polled = missed = 0
try:
    drain(bus); nmt(0x01); time.sleep(1.0)
    for _ in range(5): pdo2(0.0)
    t_end = time.time() + secs; t_hb = 0.0; t_poll = 0.0
    while time.time() < t_end:
        now = time.time()
        if now - t_hb >= 0.1: hb(); t_hb = now
        pdo2(rnd.uniform(-4.0, 4.0)); pdo3(rnd.uniform(-0.01, 0.01))
        nmt(rnd.choice(modes)); n += 1
        if now - t_poll >= 0.1:
            t_poll = now; polled += 1
            if sdo_read(bus, 0x240, 0.1) is None: missed += 1
        time.sleep(rnd.uniform(0.002, 0.03))
    time.sleep(0.2)
    r = {k: sdo_read(bus, p) for k, p in dict(frames=0x20C, callbacks=0x210, fifo_lost=0x220, err=0x240, errcount=0x244, reason=0x248).items()}
    print("requests", n, "polled", polled, "missed", missed, "bad_lines", TolerantBus.bad_lines, r)
finally:
    nmt(0x01); time.sleep(0.1); nmt(0x01)
    bus.shutdown()
