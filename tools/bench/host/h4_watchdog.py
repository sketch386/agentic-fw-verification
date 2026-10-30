"""H4: host watchdog (1 s) from a real host. Energized, rotor free, no load. Cases drive the board over CAN (NMT mode, PDO_2 0x301 / PDO_3 0x401 targets in host units, gear 15, heartbeat 0x701) and then
stop. A separate OpenOCD monitor (host_mon.cfg.tmpl) logs mode / error / speed / 3-tick peak and aborts to IDLE. usage: h4_watchdog.py <monitor_log> ; start the monitor first.
Prints one line per case: python wall time of the last host frame and of the NMT mode request; the analysis script aligns them with the monitor rows."""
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
def run(sec, pdo=None, heartbeat=True, period=0.05):
    end = time.time() + sec
    while time.time() < end:
        if pdo: pdo()
        if heartbeat: hb()
        time.sleep(period)
def silence(sec):
    mark("last_frame")
    time.sleep(sec)
def rest(sec=4.0):
    nmt(0x01); mark("idle"); time.sleep(sec)
cases = [
 ("W1_vel0",        0x12, lambda: pdo2(0.0),     2.0, True,  2.5),
 ("W2_vel15",       0x12, lambda: pdo2(1.0),     2.0, True,  2.5),
 ("W3_torque",      0x11, lambda: pdo3(0.5),     1.5, True,  2.5),
 ("W4_pos0",        0x13, lambda: pdo2(0.0),     2.0, True,  2.5),
 ("W5_hb_only",     0x12, None,                  3.0, True,  2.5),
 ("W6_pdo_only",    0x12, lambda: pdo2(0.0),     3.0, False, 2.5),
]
try:
    drain(bus)
    rest(1.0)
    for name, mode, pdo, run_s, heartbeat, sil in cases:
        mark("case_start", case=name)
        if name == "W5_hb_only":
            for _ in range(3): pdo2(0.0); time.sleep(0.02)
        elif pdo: pdo()
        nmt(mode); mark("nmt_mode", case=name, mode=mode)
        run(run_s, pdo, heartbeat)
        silence(sil)
        rest(5.0)
    # recovery after a watchdog drop: drop, then a new mode request with PDOs
    mark("case_start", case="W7_recover")
    pdo2(0.0); nmt(0x12); mark("nmt_mode", case="W7_recover", mode=0x12)
    run(1.0, lambda: pdo2(0.0), True); silence(1.6)
    pdo2(0.0); nmt(0x12); mark("nmt_mode2", case="W7_recover", mode=0x12)
    run(2.0, lambda: pdo2(0.0), True)
    mark("last_frame"); time.sleep(0.3); rest(2.0)
finally:
    nmt(0x01); time.sleep(0.1); nmt(0x01)
    bus.shutdown()
    json.dump(log, open(sys.argv[1] + ".events.json", "w"))
