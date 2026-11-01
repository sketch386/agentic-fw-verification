"""Owner scope session kit (OB-09, D-FW-2026-11-01-18): arms the CAN side of the -10 DAMPING captures and the -09 relay-2 power cuts, the Owner arms the scope and presses Enter. Board 2 on the PLAIN master image,
supply 22 V with a 1 A limit, nothing clamped, board 1 OFF. USB-CAN adapter COM6, relay Arduino COM5. See docs/run_sheet_owner_session_2026-11-01.md for the scope settings.

  s10_s09_session.py damp rest  request|silence [--n 5]    -10 at rest: VELOCITY 0, outputs live. 'request' = NMT DAMPING (0x02); 'silence' = no frame for 1.6 s (the 1 s host watchdog drops to DAMPING).
  s10_s09_session.py damp spin  request|silence [--n 5]    -10 at 20 rad/s rotor (host 1.3333). Set the current limit to 0.8 A first: run_tcl.ps1 setlimit.cfg.tmpl -Arg 80 -Elf <plain elf>; back to 5 A afterwards (-Arg 500).
  s10_s09_session.py cut --speed 30|40|50|all [--n 3]      -09: spin to the speed in VELOCITY, hold 1.5 s, you arm the scope, relay 2 opens; re-power after 3.5 s; boot check (mode, error, config unchanged).
                                                            After each cut you type the scope's single-shot bus peak (V). Rules of D-KB-2026-11-01-03: stop at 25.6 V or more, no step-up at 26.0 V or more, never above 28.5 V;
                                                            30 -> 40 needs the 30 rad/s worst peak below 24.6 V, 40 -> 50 needs the 40 rad/s worst peak at or below 24.6 V (worst of 3). 72 rad/s is NOT run by this script (needs -10 pass and the 50 rad/s peak at or below 24.0 V).
Options: --yes skips every prompt (script check without a scope: no scope reading is asked, nothing is judged), --out DIR.
Aborts (NMT IDLE, no further trial): stop.flag, bus outside 21.5..25 V before an event, no SDO reply, mode not as commanded, phase current above 3 A (3 polls).
"""
import argparse, os, sys, time, datetime, struct, serial
from hostlib import *

def fl(b): return bitsf32(b) if b is not None else float("nan")

class S:
    def __init__(self, a):
        self.a = a; self.bus = open_bus(a.port); drain(self.bus); self.rel = None
        self.log = open(os.path.join(a.out, "s1009_%s_%s.csv" % (a.cmd, datetime.datetime.now().strftime("%Y%m%d_%H%M%S"))), "w")
        self.log.write("what,trial,detail\n")
    def reopen(self):
        try: self.bus.shutdown()
        except Exception: pass
        time.sleep(0.3); self.bus = open_bus(self.a.port); drain(self.bus)
    def sdo(self, p, t=0.1): return sdo_read(self.bus, p, t)
    def nmt(self, m): send(self.bus, 0x001, [m, 0x01])
    def hb(self): send(self.bus, 0x701, [0])
    def pdo2(self, v): send(self.bus, 0x301, list(struct.pack("<ff", 0.0, v)))
    def relay(self, cmd):
        if self.rel is None:
            self.rel = serial.Serial(self.a.relay_port, 115200, timeout=1.5); self.rel.dtr = False; self.rel.rts = False
            self.rel.write(b"\n"); time.sleep(0.3); self.rel.reset_input_buffer()
            for c in ("HELLO", "TIMEOUT 600000"):
                self.rel.write((c + "\n").encode()); self.rel.readline()
        self.rel.write((cmd + "\n").encode())
        while True:
            l = self.rel.readline().decode().strip()
            if not l.startswith("EVT"): return l
    def note(self, what, trial, detail):
        self.log.write("%s,%s,%s\n" % (what, trial, detail)); self.log.flush(); print(what, trial, detail)

def safe(s, mode):
    if os.path.exists("stop.flag"): return "stop.flag"
    m = s.sdo(0x010)
    if m is None: return "no SDO reply"
    if mode is not None and m != mode: return "mode 0x%02x (expected 0x%02x)" % (m, mode)
    b = fl(s.sdo(0x100))
    if not (21.5 <= b <= 25.0): return "bus %.2f V" % b
    return None

def spin_to(s, rotor_rad_s, mode=0x12):
    host = rotor_rad_s / 15.0
    s.nmt(mode); time.sleep(0.05)
    t0 = time.time(); ok = False
    while time.time() - t0 < 6.0:
        s.pdo2(host); s.hb(); time.sleep(0.05)
        v = fl(s.sdo(0x054, 0.03)) * 15.0
        if v >= 0.95 * rotor_rad_s: ok = True; break
        if os.path.exists("stop.flag"): return False
    return ok

def hold(s, host_v, secs, mode):
    t0 = time.time(); why = None; n = 0
    while time.time() - t0 < secs:
        s.pdo2(host_v); s.hb(); time.sleep(0.05); n += 1
        if n % 4 == 0:
            why = safe(s, mode)
            if why: return why
    return None

def prepare(s):
    m = s.sdo(0x010, 0.5)
    if m is None: sys.exit("no SDO reply")
    e = s.sdo(0x014); b = fl(s.sdo(0x100)); g = fl(s.sdo(0x01C))
    print("mode 0x%02x error %s bus %.2f V gear %.1f; supply must be 22 V / 1 A; board 1 OFF" % (m, hex(e), b, g))
    if m > 1 or (e & ~0x440) or not (21.5 <= b <= 25.0): sys.exit("start state not clean (0x40 = the host-silence flag of the previous trial and 0x400 are tolerated)")
    s.nmt(0x01); time.sleep(0.2); drain(s.bus)

def wait_rest(s, secs=15):
    t0 = time.time()
    while time.time() - t0 < secs:
        if abs(fl(s.sdo(0x054, 0.05)) * 15.0) < 2.0: return True
        time.sleep(0.2)
    return False

def prompt(s, text):
    if s.a.yes: return ""
    return input(text)

def cmd_damp(s, a):
    prepare(s)
    rotor = 20.0 if a.where == "spin" else 0.0
    for k in range(a.n):
        s.nmt(0x01); time.sleep(0.3)
        if not wait_rest(s): s.note("abort", k, "rotor not at rest"); return
        if a.where == "spin":
            if not spin_to(s, rotor): s.note("abort", k, "did not reach 20 rad/s"); s.nmt(0x01); return
        else:
            s.nmt(0x12); time.sleep(0.05)
        why = hold(s, rotor / 15.0, 1.0, 0x12)
        if why: s.note("abort", k, why); s.nmt(0x01); return
        prompt(s, "trial %d/%d: scope single-shot ARMED? press Enter to %s -> DAMPING " % (k + 1, a.n, "send NMT 0x02" if a.how == "request" else "go silent for 1.6 s"))
        t = time.time()
        if a.how == "request":
            s.nmt(0x02)
        else:
            time.sleep(1.6)                       # no frame at all: the watchdog drops to DAMPING at about 1 s
        time.sleep(0.3)
        m = s.sdo(0x010); e = s.sdo(0x014)
        s.note("event", k, "how=%s where=%s epoch_ms=%d mode_after=%s error=%s" % (a.how, a.where, int(t * 1000), m, None if e is None else hex(e)))
        s.nmt(0x01); time.sleep(0.5)
        if a.where == "spin": wait_rest(s)

def cmd_cut(s, a):
    prepare(s)
    speeds = [30, 40, 50] if a.speed == "all" else [int(a.speed)]
    worst = {}
    for sp in speeds:
        if sp > 50: sys.exit("72 rad/s is not run by this script")
        if sp == 40 and worst.get(30, 0) >= 24.6: print("STOP: 30 rad/s worst peak %.2f V is not below 24.6 V, no step-up" % worst[30]); return
        if sp == 50 and worst.get(40, 0) > 24.6: print("STOP: 40 rad/s worst peak %.2f V is above 24.6 V, no step-up" % worst[40]); return
        for k in range(a.n):
            s.nmt(0x01); time.sleep(0.3)
            if not wait_rest(s): s.note("abort", k, "rotor not at rest"); return
            seq0 = s.sdo(0x250)
            if not spin_to(s, float(sp)): s.note("abort", k, "did not reach %d rad/s" % sp); s.nmt(0x01); return
            why = hold(s, sp / 15.0, 1.5, 0x12)
            if why: s.note("abort", k, why); s.nmt(0x01); return
            b0 = fl(s.sdo(0x100))
            prompt(s, "%d rad/s trial %d/%d: bus %.2f V, scope single-shot ARMED (trigger falling through 21 V)? Enter to open relay 2 " % (sp, k + 1, a.n, b0))
            t = time.time(); r = s.relay("OFF 2")
            time.sleep(3.5); s.relay("ON 2"); s.reopen()
            t1 = time.time(); m = None
            while time.time() - t1 < 6 and m is None: m = s.sdo(0x010, 0.1)
            time.sleep(1.5)
            m = s.sdo(0x010); e = s.sdo(0x014); seq1 = s.sdo(0x250); d = s.sdo(0x24C)
            boot_ok = (m is not None and m <= 1 and (e & ~0x400) == 0 and d == 0 and seq1 == seq0)
            peak = None
            if not a.yes:
                txt = input("scope peak of the bus (V, blank = not read): ").strip()
                peak = float(txt) if txt else None
            s.note("cut", "%d_%d" % (sp, k), "speed=%d relay=%s bus_before=%.2f mode=%s error=%s defaulted=%s seq=%s->%s boot_ok=%s scope_peak=%s epoch_ms=%d" % (sp, r, b0, m, None if e is None else hex(e), d, seq0, seq1, boot_ok, peak, int(t * 1000)))
            if not boot_ok: print("STOP: boot check failed"); return
            if peak is not None:
                worst[sp] = max(worst.get(sp, 0), peak)
                if peak >= 25.6: print("STOP AND REVIEW: peak %.2f V is at or above 25.6 V" % peak); return
                if peak > 28.5: print("PEAK ABOVE 28.5 V"); return
        if sp in worst: print("%d rad/s worst of %d: %.2f V%s" % (sp, a.n, worst[sp], "  (>= 26.0 V: no step-up)" if worst[sp] >= 26.0 else ""))
    if 50 in worst: print("72 rad/s would need the 50 rad/s worst peak at or below 24.0 V (now %.2f V) AND -10 passed: not run here" % worst[50])

def main():
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    sub = p.add_subparsers(dest="cmd", required=True)
    d = sub.add_parser("damp"); d.add_argument("where", choices=["rest", "spin"]); d.add_argument("how", choices=["request", "silence"]); d.add_argument("--n", type=int, default=5)
    c = sub.add_parser("cut"); c.add_argument("--speed", default="all"); c.add_argument("--n", type=int, default=3)
    for q in (d, c):
        q.add_argument("--yes", action="store_true"); q.add_argument("--port", default="COM6"); q.add_argument("--relay-port", default="COM5"); q.add_argument("--out", default=".")
    a = p.parse_args()
    s = S(a)
    try:
        {"damp": cmd_damp, "cut": cmd_cut}[a.cmd](s, a)
    finally:
        try: s.nmt(0x01)
        except Exception: pass
        if s.rel: s.relay("ON 2")
        s.log.close()

if __name__ == "__main__":
    main()
