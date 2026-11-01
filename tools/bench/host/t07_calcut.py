"""T-2026-10-31-07 (and the host side of -08): relay-2 power cut at a chosen delay after a calibration request, then re-power and read what the board booted with.
usage: t07_calcut.py measure <n>                      n uncut calibrations: time from the NMT_CALIBRATION frame to the config record sequence (SDO 0x250) changing; the mode SDO is stale while the main loop is blocked by the calibration
       t07_calcut.py cut <trials> <lo_ms> <hi_ms> <seed> <csv>   cut at a random delay in [lo, hi] ms after the request
Board 2 only, USB-CAN adapter on COM6, relay board on COM5 (direct serial, no PowerShell, so the cut time is millisecond-accurate). Each completed calibration stores a record: restore the page afterwards (host_pagerestore).
Per trial: power up, wait for the first SDO reply (hang if none in 5 s), settle 2.5 s (current offsets), read 0x250/0x24C, NMT IDLE, NMT CALIBRATION at t0, cut at t0+delay, wait 3.3 s, power up, first SDO reply time,
settle 2.5 s, read 0x250 (record sequence/slot), 0x24C (defaults), 0x010 (mode), 0x13C (flux offset), 0x014 (error). Verdict: new (sequence + 1), previous (same), defaulted (0x24C != 0) = FAIL, hang = FAIL."""
import sys, time, random, serial
from hostlib import *
mode = sys.argv[1]
def open_relay():
    s = serial.Serial("COM5", 115200, timeout=1.5); s.dtr = False; s.rts = False
    s.write(b"\n"); time.sleep(0.3); s.reset_input_buffer(); return s
rel = open_relay()
def rcmd(c):
    rel.write((c + "\n").encode())
    while True:
        l = rel.readline().decode().strip()
        if not l.startswith("EVT"): return l
rcmd("HELLO"); rcmd("TIMEOUT 600000")
bus = open_bus("COM6")
def reopen():
    global bus
    try: bus.shutdown()
    except Exception: pass
    time.sleep(0.3); bus = open_bus("COM6"); drain(bus)
def nmt(m): send(bus, 0x001, [m, 0x01])
def power_on():
    for _ in range(40):
        r = rcmd("ON 2")
        if r.startswith("OK"): return r
        time.sleep(0.25)
    return r
def wait_reply(limit):
    t = time.time()
    while time.time() - t < limit:
        v = sdo_read(bus, 0x010, 0.05)
        if v is not None: return time.time() - t
    return None
def state():
    return dict(seq=sdo_read(bus, 0x250), defaulted=sdo_read(bus, 0x24C), mode=sdo_read(bus, 0x010), flux=sdo_read(bus, 0x13C), err=sdo_read(bus, 0x014))
try:
    drain(bus)
    if mode == "measure":
        n = int(sys.argv[2]); power_on(); wait_reply(5); time.sleep(2.5)
        for i in range(n):
            nmt(0x01); time.sleep(0.5); drain(bus)
            s0 = sdo_read(bus, 0x250)
            send(bus, 0x001, [0x05, 0x01]); t0 = time.perf_counter(); tidle = None
            while time.perf_counter() - t0 < 8.0:
                m = sdo_read(bus, 0x250, 0.02)
                if m is not None and m != s0: tidle = time.perf_counter() - t0; break
            print(f"measure {i}: record sequence changed after {None if tidle is None else round(tidle * 1000)} ms ({s0} -> {m})")
            time.sleep(1.0)
    else:
        trials = int(sys.argv[2]); lo = float(sys.argv[3]); hi = float(sys.argv[4]); rnd = random.Random(int(sys.argv[5])); out = open(sys.argv[6], "w")
        out.write("trial,delay_ms,seq_before,seq_after,defaulted,mode,flux_raw,err,boot_reply_s,verdict\n")
        power_on(); tb = wait_reply(5); time.sleep(2.5)
        for i in range(trials):
            pre = state()
            nmt(0x01); time.sleep(0.5); drain(bus)
            d = rnd.uniform(lo, hi)
            send(bus, 0x001, [0x05, 0x01]); t0 = time.perf_counter()
            while (time.perf_counter() - t0) * 1000 < d: pass
            rcmd("OFF 2")
            time.sleep(3.3)
            r = power_on()
            reopen()   # the adapter does not recover from the bus errors of the cut by itself (run 1: 47 false HANG rows)
            tb = wait_reply(5)
            if tb is None:
                out.write(f"{i},{d:.1f},{pre['seq']},None,None,None,None,None,None,HANG\n"); out.flush(); print(i, round(d), "HANG"); continue
            time.sleep(2.5)
            post = state()
            sb = pre["seq"] & 0xFFFFFF if pre["seq"] is not None else None
            sa = post["seq"] & 0xFFFFFF if post["seq"] is not None else None
            if post["defaulted"]: v = "DEFAULTED"
            elif sa == sb + 1: v = "new"
            elif sa == sb: v = "previous"
            else: v = f"other({sb}->{sa})"
            out.write(f"{i},{d:.1f},{sb},{sa},{post['defaulted']},{post['mode']},{post['flux']},{post['err']},{tb:.2f},{v}\n"); out.flush()
            print(i, round(d), sb, sa, v)
finally:
    try: nmt(0x01)
    except Exception: pass
    bus.shutdown(); rcmd("ON 2"); rel.close()
