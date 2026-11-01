"""T-2026-10-31-03: CANH-CANL short by relay 3 for SECS seconds (the relay sketch releases relay 3 by itself at 30 s, so 60 s is not possible with the current sketch).
usage: t03_longshort.py <disabled|energized> <secs>. disabled: board 2 in DISABLED. energized: VELOCITY target 0 with heartbeats until the short closes (host silence during the short, as the bus is shorted).
After the release it polls SDO 0x010 (mode) every 20 ms and prints the time to the first reply, then mode, error, RX-fault reason/count, and tests a fresh IDLE -> VELOCITY entry. The board is never reset."""
import sys, time, subprocess
from hostlib import *
case = sys.argv[1]; secs = float(sys.argv[2])
RELAY = r"<FW_REPO_ROOT>\tools\bench\relay\relay.ps1"
def relay(*a): return subprocess.run(["powershell", "-NoProfile", "-File", RELAY, *a], capture_output=True, text=True).stdout.strip()
bus = open_bus("COM6")
def nmt(m): send(bus, 0x001, [m, 0x01])
def pdo2(x): send(bus, 0x301, [0, 0, 0, 0] + list(struct.pack("<f", x)))
def hb(): send(bus, 0x701, [0])
try:
    relay("timeout", "600000")
    drain(bus)
    nmt(0x00 if case == "disabled" else 0x01); time.sleep(0.5)
    if case == "energized":
        nmt(0x12)
        for _ in range(5): pdo2(0.0); hb(); time.sleep(0.02)
    m0 = sdo_read(bus, 0x010); e0 = sdo_read(bus, 0x014)
    print("before mode", m0, "err", e0)
    print("relay on:", relay("on", "can"))
    t0 = time.time()
    while time.time() - t0 < secs:
        time.sleep(0.5)
    print("relay off:", relay("off", "can"))
    t1 = time.time(); first = None
    while time.time() - t1 < 6.0:
        r = sdo_read(bus, 0x010, 0.05)
        if r is not None:
            first = time.time() - t1; break
        time.sleep(0.02)
    time.sleep(0.3)
    m1 = sdo_read(bus, 0x010); e1 = sdo_read(bus, 0x014); rr = sdo_read(bus, 0x240); rc = sdo_read(bus, 0x244)
    print(f"recovery_s={first} mode_after={m1} err_after={None if e1 is None else hex(e1)} rxfault_reason={rr} rxfault_count={rc} short_s={time.time() - t0 - (time.time() - t1):.1f}")
    nmt(0x01); time.sleep(0.3); nmt(0x12)
    for _ in range(10): pdo2(0.0); hb(); time.sleep(0.02)
    m2 = sdo_read(bus, 0x010)
    print("fresh entry mode", m2)
finally:
    nmt(0x01); time.sleep(0.1); nmt(0x01)
    relay("off", "can")
    bus.shutdown()
