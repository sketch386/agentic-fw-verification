"""T-2026-10-31-08: repeat of T-2026-10-30-T1 with the verdict taken from CAN only (no SWD probe attached): relay-2 power cut at a random delay after a CAN FUNC_FLASH store request (board 2 in IDLE),
then re-power and judge the boot from SDO replies. usage: t08_storecut.py <trials> <lo_ms> <hi_ms> <seed> <csv>   delay d in [lo, hi] ms: d >= 0 cuts d ms AFTER the store request; d < 0 sends the cut first and the store request |d| ms later.
The power really drops about 28 ms after the relay command (T-2026-10-31-07 boundary), so useful d is about -35 to +5; run 1 (d 0..45, 150 trials) never reached the store window: all 150 stores completed.
Per trial: wait for the first SDO reply (hang if none within 5 s, adapter reopened every trial because it does not recover from the cut's bus errors), settle 1 s, read the record sequence (0x250), NMT IDLE,
FUNC_FLASH store (ID 0x681 data [1]), cut at the delay, wait 3.3 s, power up, reopen, first reply time, settle 1 s, read 0x250 / 0x24C (defaulted) / 0x010 / 0x014 / 0x13C.
Verdict: new (sequence + 1), previous (same), DEFAULTED, other, HANG. The relay is on at the end. The page changes: restore it with host_pagerestore afterwards."""
import sys, time, random, serial
from hostlib import *
trials = int(sys.argv[1]); lod = float(sys.argv[2]); hid = float(sys.argv[3]); rnd = random.Random(int(sys.argv[4])); out = open(sys.argv[5], "w")
rel = serial.Serial("COM5", 115200, timeout=1.5); rel.dtr = False; rel.rts = False
rel.write(b"\n"); time.sleep(0.3); rel.reset_input_buffer()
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
out.write("trial,delay_ms,seq_before,seq_after,defaulted,mode,flux_raw,err,boot_reply_s,verdict\n")
try:
    power_on(); reopen(); wait_reply(5); time.sleep(1.0)
    for i in range(trials):
        pre = state()
        send(bus, 0x001, [0x01, 0x01]); time.sleep(0.2); drain(bus)
        d = rnd.uniform(lod, hid)
        if d >= 0:
            send(bus, 0x681, [1]); t0 = time.perf_counter()
            while (time.perf_counter() - t0) * 1000 < d: pass
            rcmd("OFF 2")
        else:
            rcmd("OFF 2"); t0 = time.perf_counter()
            while (time.perf_counter() - t0) * 1000 < -d: pass
            try: send(bus, 0x681, [1])
            except Exception: pass
        time.sleep(3.3)
        power_on(); reopen()
        tb = wait_reply(5)
        sb = pre["seq"] & 0xFFFFFF if pre["seq"] is not None else None
        if tb is None:
            out.write(f"{i},{d:.1f},{sb},None,None,None,None,None,None,HANG\n"); out.flush(); print(i, round(d, 1), "HANG"); continue
        time.sleep(1.0)
        post = state()
        sa = post["seq"] & 0xFFFFFF if post["seq"] is not None else None
        if post["defaulted"]: v = "DEFAULTED"
        elif sb is not None and sa == sb + 1: v = "new"
        elif sa == sb: v = "previous"
        else: v = f"other({sb}->{sa})"
        out.write(f"{i},{d:.1f},{sb},{sa},{post['defaulted']},{post['mode']},{post['flux']},{post['err']},{tb:.2f},{v}\n"); out.flush()
        print(i, round(d, 1), sb, sa, v)
finally:
    try: send(bus, 0x001, [0x01, 0x01])
    except Exception: pass
    bus.shutdown(); rcmd("ON 2"); rel.close()
