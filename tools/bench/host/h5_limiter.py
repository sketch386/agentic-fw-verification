"""H5: mode requests out of a velocity-limiter hold and out of a 90 rad/s velocity run, from a real host. Energized, rotor free, no load; a separate monitor logs and aborts (3 A 3-tick peak, 125 rad/s).
usage: h5_limiter.py <prefix>. Spin A: torque mode PDO_3 0.9 host (limiter hold, about 100 rad/s rotor); spin B: velocity mode PDO_2 6.0 host (90 rad/s rotor). Then a request: TORQUE 0, VELOCITY 0, DAMPING, IDLE, CURRENT."""
import sys, time, json
from hostlib import *
bus = open_bus("COM6")
log = []
def mark(name, **kw):
    log.append(dict(t=time.time(), ev=name, **kw)); print(name, kw, flush=True)
def nmt(mode): send(bus, 0x001, [mode, 0x01])
def pdo2(x): send(bus, 0x301, [0, 0, 0, 0] + list(struct.pack("<f", x)))
def pdo3(x): send(bus, 0x401, [0, 0, 0, 0] + list(struct.pack("<f", x)))
def hb(): send(bus, 0x701, [0])
def run(sec, fn):
    end = time.time() + sec
    while time.time() < end:
        fn(); hb(); time.sleep(0.05)
targets = {0x11: lambda: pdo3(0.0), 0x12: lambda: pdo2(0.0), 0x02: lambda: pdo2(0.0), 0x01: lambda: None, 0x10: lambda: pdo3(0.0)}
names = {0x11: "TORQUE0", 0x12: "VEL0", 0x02: "DAMPING", 0x01: "IDLE", 0x10: "CURRENT"}
try:
    drain(bus); nmt(0x01); time.sleep(1.0)
    for src, smode, spin in (("A_limiter", 0x11, lambda: pdo3(0.9)), ("B_vel90", 0x12, lambda: pdo2(6.0))):
        for req in (0x11, 0x12, 0x02, 0x01, 0x10):
            mark("case_start", case=f"{src}->{names[req]}")
            spin(); nmt(smode); mark("nmt_mode", mode=smode)
            run(4.0, spin)
            targets[req](); nmt(req); mark("request", mode=req)
            run(1.5, targets[req]) if req not in (0x01,) else time.sleep(1.5)
            nmt(0x01); mark("idle"); time.sleep(9.0)
finally:
    nmt(0x01); time.sleep(0.1); nmt(0x01)
    bus.shutdown()
    json.dump(log, open(sys.argv[1] + ".events.json", "w"))
