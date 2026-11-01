"""OB-04 (D-FW-2026-11-01-14): range and readback of the stall-threshold SDOs 0x258 (fraction), 0x25C (speed rad/s), 0x260 (time ms) over real CAN, board 2 in IDLE.
Each write is checked after 60 ms: accepted values read back, rejected ones revert to the previous applied value and raise RX-fault reason 21 (0x240) with the count (0x244) one higher."""
import struct, time
from hostlib import *
def fl(b): return struct.unpack("<f", struct.pack("<I", b))[0]
bus = open_bus("COM6"); drain(bus)
send(bus, 0x001, [0x01, 0x01]); time.sleep(0.3); drain(bus)
sdo_write(bus, 0x230, 1); time.sleep(0.1)
def state(): return (fl(sdo_read(bus, 0x258)), fl(sdo_read(bus, 0x25C)), sdo_read(bus, 0x260))
def rf(): return (sdo_read(bus, 0x240), sdo_read(bus, 0x244))
print("defaults", state(), "rxfault", rf())
bad = 0
def trial(label, pid, bits, expect_ok):
    global bad
    before = state(); c0 = rf()[1]
    sdo_write(bus, pid, bits); time.sleep(0.06)
    after = state(); r = rf()
    ok_applied = after != before or (struct.pack("<I", bits) == struct.pack("<I", {0x258: struct.unpack("<I", struct.pack("<f", before[0]))[0], 0x25C: struct.unpack("<I", struct.pack("<f", before[1]))[0], 0x260: before[2]}[pid]))
    rejected = (r[1] == c0 + 1 and r[0] == 21)
    verdict = ("ok" if (not rejected and ok_applied) else "MISMATCH") if expect_ok else ("ok" if (rejected and after == before) else "MISMATCH")
    if verdict != "ok": bad += 1
    print(f"{label:28s} before={before} after={after} rx_reason={r[0]} count_delta={r[1]-c0} -> {verdict}")
F = f32bits
trial("frac 0.40 (low)", 0x258, F(0.40), False)
trial("frac 1.01 (high)", 0x258, F(1.01), False)
trial("frac NaN", 0x258, 0x7FC00000, False)
trial("frac +inf", 0x258, 0x7F800000, False)
trial("frac -0.9", 0x258, F(-0.9), False)
trial("frac 0.50 (edge)", 0x258, F(0.50), True)
trial("frac 1.00 (edge)", 0x258, F(1.00), True)
trial("speed 0.49 (low)", 0x25C, F(0.49), False)
trial("speed 20.1 (high)", 0x25C, F(20.1), False)
trial("speed NaN", 0x25C, 0x7FC00000, False)
trial("speed 0.50 (edge)", 0x25C, F(0.50), True)
trial("speed 20.0 (edge)", 0x25C, F(20.0), True)
trial("time 99 (low)", 0x260, 99, False)
trial("time 10001 (high)", 0x260, 10001, False)
trial("time 0", 0x260, 0, False)
trial("time 0xFFFFFFFF", 0x260, 0xFFFFFFFF, False)
trial("time 100 (edge)", 0x260, 100, True)
trial("time 10000 (edge)", 0x260, 10000, True)
# defaults back
sdo_write(bus, 0x258, F(0.9)); time.sleep(0.06); sdo_write(bus, 0x25C, F(2.0)); time.sleep(0.06); sdo_write(bus, 0x260, 1000); time.sleep(0.06)
print("restored", state(), "mismatches", bad)
sdo_write(bus, 0x230, 1); time.sleep(0.1)
print("error word", sdo_read(bus, 0x014), "mode", sdo_read(bus, 0x010))
bus.shutdown()
