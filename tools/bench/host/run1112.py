"""T-2026-10-31-11 / -12 run script (OB-08, D-FW-2026-11-01-17): CAN host side of the clamped-rotor sessions, USB-CAN adapter on COM6, board 2 = device 1, plain master image.

Nothing here powers a clamped rotor by itself. Commands:
  step0   <mode> <secs>     energized at ZERO demand: mode velocity (0x12) or current (0x10), heartbeat + zero PDO_2 every 50 ms. The speed statistics come from the SWD logger
                            (runlog.cfg.tmpl, run in parallel with the same duration + 5 s); `analyze_run.py step0` judges them (peak at most 2 counts, any 3-count sample fails).
  hold11  [--secs 600]      -11: TORQUE mode (0x11), PDO_3 host torque = 0.4305 (iq 0.350 A = 70 % of a 0.5 A limit), 10 min. Refuses unless release file `release_T11.txt` exists and
                            step 0 passed (`step0_result.json`, written by analyze_run.py, not older than 2 h) and the limit read back over SWD is 0.5 A (runlog's first row, `--limit-file`).
  stall12 --arm A|B|C       -12: A = TORQUE host 0.5658 (iq 0.46 A, 92 % of the limit), B = POSITION hold with the target offset by --pos-offset host rad (demand saturates at the limit),
                            C = after the IDLE trip the host re-requests the mode at once, --cycles times with --cooldown s between. 3 trials per arm via --trials, --between s of waiting
                            (the winding must be back at its starting temperature: wait for the Owner's go with --between -1). Host-side power cut (relay 2) at --cut-at 2.0 s after the demand
                            if the board has not tripped. Refuses unless `release_T12.txt` exists.
Dry run (`--dry`): never sends a non-zero torque, velocity or position offset (all demands are multiplied by 0), ignores the release files, shortens nothing else. Use it with the rotor free or the board
in IDLE to check the logging and the timing path. With --dry the stall arms cannot trip; the script reports that and exits normally.
Go/no-go (D-KB-2026-11-01-08, OB-11), every command and every trial, not in --dry (a dry run prints the verdict and carries on): after the SWD setlimit, SDO 0x254 must read 1.000 A (0.5 A limit; a 5 A
limit reads 7.317 A, a board that rebooted reads 0 or 7.317). The script first runs a 0.6 s zero-demand CURRENT session so that the main loop has a tick with the new limit, then reads 0x254. It re-reads 0x254
immediately before every mode request (each step, hold, trial and arm-C cycle) and treats any other value as a reboot or a lost limit: no mode request, exit. During a run the 0x254 value in every poll must stay 1.000.
hold11 / stall12 also need `step0_result.json` with BOTH modes passed on a CLAMPED rotor (analyze_run.py step0 ... --clamped), not older than 2 h, and the rest angle at the start of the run (runlog RLSTART raw=) within
--angle-tol counts (default 4, engineer's choice) of the step-0 rest angle: re-seat the clamp, repeat step 0.
Stop rules (any of them sends NMT IDLE and ends the run with a reason): file stop.flag, error word other than 0 (the latched RX-fault bit 0x400 is ignored), mode other than the commanded one,
bus outside 21.5..25.0 V, phase current above --iabort (default 1.2 A, 3 consecutive polls; the firmware trip is 1.0 A at a 0.5 A limit and single zero-demand polls reach 0.8 A), winding temperature from --temp-file (the Owner's logger CSV, last numeric field
in deg C) at 60 C or +20 C over the first reading (no temp file: the script prints a warning every 60 s and the Owner aborts by hand with stop.flag), run time over the limit.
Units (OB-15, D-KB-2026-11-01-12): variables ending _out are output-shaft host units (rad, rad/s, Nm), _rotor are rotor side; host torque is output-side (x15) while the torque limit is rotor-side (docs/run_sheet_owner_session_2026-11-01.md, units table).
Logs: run_<cmd>_<timestamp>.csv (epoch_ms, t_s, mode, error, bus, ia, ib, ic, iq, id, velocity_out, torque_out, trip_threshold, temp) in --out (default current dir).
"""
import argparse, json, os, sys, time, struct, datetime
import serial
from hostlib import *

TORQUE_OUT_035A = 0.4305      # output-shaft Nm (host unit) for iq 0.350 A: iq = host / (gear 15 x Kt 0.082) (D-FW-2026-11-01-17, frozen-encoder check)
TORQUE_OUT_046A = 0.5658      # iq 0.46 A, 92 % of a 0.5 A limit (above the 90 % stall fraction)
BUS_MIN, BUS_MAX = 21.5, 25.0

def fl(b): return bitsf32(b) if b is not None else float("nan")

class Rig:
    def __init__(self, a):
        self.a = a
        self.bus = open_bus(a.port); drain(self.bus)
        self.t0 = time.time()
        self.rel = None
        self.temp0 = None
        self.house0 = None
        self.expect_trip = 1.0            # SDO 0x254 value the safety poll requires (OB-17: the -03 ramp changes it with the live limit)
        self.enforce_trip = False         # also enforce it in --dry
        self.last_warn = 0.0
        self.csv = open(os.path.join(a.out, "run_%s_%s.csv" % (a.cmd, datetime.datetime.now().strftime("%Y%m%d_%H%M%S"))), "w")
        self.csv.write("epoch_ms,t_s,mode,error,bus,ia,ib,ic,iq,id,velocity_out,torque_out,trip_threshold,temp,housing,supply_v,supply_a\n")
        self.ocount = 0
    def sdo(self, p, t=0.05): return sdo_read(self.bus, p, t)
    def hb(self): send(self.bus, 0x701, [0])
    def nmt(self, m): send(self.bus, 0x001, [m, 0x01])
    def pdo2(self, pos, vel): send(self.bus, 0x301, list(struct.pack("<ff", pos, vel)))
    def pdo3(self, pos, tq): send(self.bus, 0x401, list(struct.pack("<ff", pos, tq)))
    def idle(self): self.nmt(0x01)
    @staticmethod
    def _nums(f, n=1):
        """Last n numeric fields of the last line of a logger CSV (the Owner's thermocouple or supply logger), None if there is no file or no number."""
        if not f or not os.path.exists(f): return [None] * n
        try:
            last = open(f).read().strip().splitlines()[-1].replace(";", ",").split(",")
            out = []
            for tok in reversed(last):
                try: out.append(float(tok))
                except ValueError: pass
                if len(out) == n: break
            out.reverse()
            return out if len(out) == n else [None] * n
        except Exception: return [None] * n
    def temp(self): return self._nums(self.a.temp_file)[0]
    def housing(self): return self._nums(getattr(self.a, "housing_file", None))[0]
    def supply(self): return tuple(self._nums(getattr(self.a, "supply_file", None), 2))
    def snapshot(self, expect_mode):
        """One poll of the safety set; returns (stop_reason or None, row dict)."""
        r = dict(mode=self.sdo(0x010), error=self.sdo(0x014), bus=fl(self.sdo(0x100)), ia=fl(self.sdo(0x080)), ib=fl(self.sdo(0x084)), ic=fl(self.sdo(0x088)),
                 iq=fl(self.sdo(0x0C0)), id=fl(self.sdo(0x0C4)), vel_out=fl(self.sdo(0x054)), torque_out=fl(self.sdo(0x048)), trip=fl(self.sdo(0x254)), temp=self.temp(), house=self.housing(), supply=self.supply())
        t = time.time()
        self.csv.write("%d,%.3f,%s,%s,%.2f,%.3f,%.3f,%.3f,%.3f,%.3f,%.4f,%.4f,%.3f,%s,%s,%s,%s\n" % (int(t * 1000), t - self.t0, r["mode"], None if r["error"] is None else hex(r["error"]), r["bus"], r["ia"], r["ib"], r["ic"], r["iq"], r["id"], r["vel_out"], r["torque_out"], r["trip"], r["temp"], r["house"], r["supply"][0], r["supply"][1]))
        self.csv.flush()
        why = None
        if os.path.exists("stop.flag"): why = "stop.flag"
        elif r["mode"] is None: why = "no SDO reply"
        elif r["error"] is not None and (r["error"] & ~0x400) != 0: why = "error word 0x%x" % r["error"]
        elif expect_mode is not None and r["mode"] != expect_mode: why = "mode 0x%02x (expected 0x%02x)" % (r["mode"], expect_mode)
        elif not (BUS_MIN <= r["bus"] <= BUS_MAX): why = "bus %.2f V" % r["bus"]
        elif self.expect_trip is not None and (self.enforce_trip or not self.a.dry) and not (abs(r["trip"] - self.expect_trip) <= 0.005): why = "trip threshold SDO 0x254 = %.3f A, not %.3f (limit lost or board rebooted)" % (r["trip"], self.expect_trip)
        else:
            m = max(abs(r["ia"]), abs(r["ib"]), abs(r["ic"]))
            self.ocount = self.ocount + 1 if m > self.a.iabort else 0
            if self.ocount >= 3: why = "phase current %.2f A" % m
        tmp = r["temp"]
        wabs, wrise = getattr(self.a, "temp_abs", 60.0), getattr(self.a, "temp_rise", 20.0)       # clamp -11: 60 C / +20 C; stop runs 50 C / +15 C (D-KB-2026-11-01-15)
        if tmp is not None:
            if self.temp0 is None: self.temp0 = tmp
            if tmp >= wabs or tmp >= self.temp0 + wrise: why = why or "winding %.1f C (start %.1f, limits %.0f C / +%.0f C)" % (tmp, self.temp0, wabs, wrise)
        hs = r["house"]
        if hs is not None:       # housing: 45 C or +10 C over the start, whichever first (stop runs)
            if self.house0 is None: self.house0 = hs
            if hs >= getattr(self.a, "house_abs", 45.0) or hs >= self.house0 + getattr(self.a, "house_rise", 10.0): why = why or "housing %.1f C (start %.1f)" % (hs, self.house0)
        elif not self.a.temp_file and t - self.last_warn > 60:
            print("WARNING: no --temp-file, the winding temperature is NOT watched by this script (60 C or +20 C: touch stop.flag)"); self.last_warn = t
        return why, r
    def cut_power(self):
        if self.rel is None:
            self.rel = serial.Serial(self.a.relay_port, 115200, timeout=1.5); self.rel.dtr = False; self.rel.rts = False
            self.rel.write(b"\n"); time.sleep(0.3); self.rel.reset_input_buffer()
            for c in ("HELLO", "TIMEOUT 600000"):
                self.rel.write((c + "\n").encode()); self.rel.readline()
        self.rel.write(b"OFF 2\n")
    def close(self):
        try: self.idle()
        except Exception: pass
        self.csv.close()

def preconditions(rig, a, need_limit):
    m = rig.sdo(0x010, 0.5)
    if m is None: sys.exit("no SDO reply from the board")
    e = rig.sdo(0x014); b = fl(rig.sdo(0x100)); g = fl(rig.sdo(0x01C)); d = rig.sdo(0x24C)
    print("mode 0x%02x error %s bus %.2f V host gear %.1f defaulted %s" % (m, hex(e), b, g, d))
    if m > 1: sys.exit("mode must be DISABLED or IDLE at the start")
    if e & ~0x400: sys.exit("error word 0x%x at the start" % e)
    if not (BUS_MIN <= b <= BUS_MAX): sys.exit("bus %.2f V" % b)
    if abs(g - 15.0) > 1e-3: sys.exit("host gear ratio %.2f, the torque constants assume 15" % g)
    if d: sys.exit("board booted on the config defaults (SDO 0x24C), closed loop is refused")
    if need_limit and not a.dry:
        if not a.limit_file or not os.path.exists(a.limit_file): sys.exit("--limit-file (the runlog output) is required: the current limit must read 0.5 A over SWD")
        lim = [l for l in open(a.limit_file, errors="ignore") if "RLSTART" in l or "SOAK RL," in l]
        import re
        v = re.findall(r"limit=([\d.]+)", lim[0]) if lim and "RLSTART" in lim[0] else re.findall(r"[^,]*$", lim[0].strip())
        if not v or abs(float(v[0]) - getattr(a, "limit_a", 0.5)) > 0.01: sys.exit("limit read back from %s is %s, not %.2f A" % (a.limit_file, v, getattr(a, "limit_a", 0.5)))
    rig.nmt(0x01); time.sleep(0.2); drain(rig.bus)
    limit_gate(rig, a, True)

def limit_gate(rig, a, prime):
    """OB-11 go/no-go: SDO 0x254 must read 1.000 A (+-0.005) at the 0.5 A limit. prime: a 0.6 s zero-demand CURRENT session first, so the threshold shown belongs to a tick with the current limit."""
    if prime:
        rig.nmt(0x10)
        t = time.time()
        while time.time() - t < 0.6:
            rig.pdo2(0.0, 0.0); rig.hb(); time.sleep(0.05)
        rig.nmt(0x01); time.sleep(0.3)
    v = fl(rig.sdo(0x254, 0.2)); want = getattr(a, "expect_trip", 1.0)
    ok = abs(v - want) <= 0.005
    print("go/no-go: SDO 0x254 = %.3f A (required %.3f A at a %.2f A limit): %s%s" % (v, want, getattr(a, "limit_a", 0.5), "GO" if ok else "NO-GO", "" if ok or not a.dry else "  [dry run: carrying on]"))
    if not ok and not a.dry:
        sys.exit("NO-GO: set the limit (setlimit.cfg.tmpl -Arg 50 -Elf <plain elf>) and check it; a 5 A limit reads 7.317 A, a rebooted board 0 or 7.317 A")
    return ok

def recheck(rig, a):
    """Before every mode request: the limit must still be there. A reboot returns the 5 A limit (7.317 A) or reads 0 until the first commutated tick."""
    v = fl(rig.sdo(0x254, 0.2))
    if abs(v - getattr(a, "expect_trip", 1.0)) > 0.005:
        print("limit check before the mode request: SDO 0x254 = %.3f A (expected %.3f A)" % (v, getattr(a, "expect_trip", 1.0)))
        if not a.dry:
            rig.close(); sys.exit("ABORT: limit lost or board rebooted (0x254 = %.3f A), no mode request sent" % v)

def step0_gate(a, runlog_text):
    """hold11 / stall12 need step 0 passed in both modes on a clamped rotor, under 2 h old, and the same rest angle (re-seated clamp = repeat step 0)."""
    try:
        r = json.load(open("step0_result.json"))
        ms = r["modes"]
        if not (ms["velocity"]["pass"] and ms["current"]["pass"]): raise ValueError("a mode did not pass")
        if not r.get("clamped"): raise ValueError("step 0 was not run clamped (analyze_run.py step0 ... --clamped)")
        if time.time() - min(ms["velocity"]["epoch"], ms["current"]["epoch"]) > 7200: raise ValueError("older than 2 h")
    except Exception as ex:
        sys.exit("step 0 gate: %s" % ex)
    import re
    m = re.search(r"raw=(\d+)", runlog_text or "")
    if not m: sys.exit("step 0 gate: the runlog has no RLSTART raw= angle")
    d = abs(int(m.group(1)) - r["rest_angle"]); d = min(d, 4096 - d)
    print("rest angle now %s, step 0 %s: difference %d counts (tolerance %d)" % (m.group(1), r["rest_angle"], d, a.angle_tol))
    if d > a.angle_tol: sys.exit("step 0 gate: the rest angle moved by %d counts since step 0: re-seat means repeat step 0" % d)

def run_mode(rig, a, mode, send_demand, secs, tag):
    """Common loop: send the demand (scaled by 0 in a dry run) + heartbeat every 50 ms, poll the safety set every 200 ms."""
    recheck(rig, a)
    rig.nmt(mode); time.sleep(0.05)
    t_start = time.time(); t_poll = 0.0; why = None; last = None
    while time.time() - t_start < secs:
        send_demand(); rig.hb()
        if time.time() - t_poll >= 0.2:
            t_poll = time.time()
            why, last = rig.snapshot(mode)
            if why: break
        time.sleep(0.05)
    return why, time.time() - t_start, last

def cmd_step0(rig, a):
    preconditions(rig, a, False)
    mode = {"velocity": 0x12, "current": 0x10}[a.mode]
    print("step 0: %s mode, zero demand, %d s (run runlog.cfg.tmpl for %d s in parallel)" % (a.mode, a.secs, a.secs + 5))
    why, dt, last = run_mode(rig, a, mode, lambda: rig.pdo2(0.0, 0.0), a.secs, "step0")
    rig.idle(); print("end: %s after %.1f s" % (why or "completed", dt))

def cmd_hold11(rig, a):
    if not a.dry:
        if not os.path.exists("release_T11.txt"): sys.exit("release_T11.txt missing: -11 is released by a dated Chief Engineer entry, put its ID in that file")
        pass
    preconditions(rig, a, True)
    if not a.dry: step0_gate(a, open(a.limit_file, errors="ignore").read())
    k = 0.0 if a.dry else 1.0
    torque_out = TORQUE_OUT_035A * k
    print("-11 hold: TORQUE host (output) %.4f Nm (iq %.3f A rotor), %d s%s" % (torque_out, torque_out / (15 * 0.082), a.secs, "  [DRY: zero demand]" if a.dry else ""))
    why, dt, last = run_mode(rig, a, 0x11, lambda: rig.pdo3(0.0, torque_out), a.secs, "hold11")
    rig.pdo3(0.0, 0.0); rig.idle(); print("end: %s after %.1f s" % (why or "completed", dt))

def cmd_stall12(rig, a):
    if not a.dry and not os.path.exists("release_T12.txt"): sys.exit("release_T12.txt missing: -12 is held")
    preconditions(rig, a, True)
    if not a.dry: step0_gate(a, open(a.limit_file, errors="ignore").read())
    k = 0.0 if a.dry else 1.0
    results = []
    for trial in range(a.trials):
        for cyc in range(a.cycles if a.arm == "C" else 1):
            mode = 0x13 if a.arm == "B" else 0x11
            pos0_out = fl(rig.sdo(0x060)) if a.arm == "B" else 0.0
            def demand(on, kk=k):
                if a.arm == "B": rig.pdo2(pos0_out + (a.pos_offset_out * kk if on else 0.0), 0.0)
                else: rig.pdo3(0.0, TORQUE_OUT_046A * kk if on else 0.0)
            recheck(rig, a)
            rig.nmt(mode); time.sleep(0.05)
            for _ in range(10): demand(False); rig.hb(); time.sleep(0.05)       # entered at zero demand
            why, _ = rig.snapshot(mode)
            if why: print("not starting:", why); rig.idle(); return
            t_dem = time.time(); tripped = None; cut = False; t_trip = None
            while time.time() - t_dem < a.cut_at + 1.0:
                demand(True); rig.hb()
                m = rig.sdo(0x010, 0.03)
                if m is not None and m != mode:
                    e = rig.sdo(0x014); t_trip = time.time(); tripped = (t_trip - t_dem, m, e); break
                if not cut and time.time() - t_dem >= a.cut_at and not a.dry:
                    rig.cut_power(); cut = True; print("host-side power cut at %.2f s" % (time.time() - t_dem))
                if os.path.exists("stop.flag"): rig.idle(); print("stop.flag"); return
            row = dict(epoch_demand_ms=int(t_dem * 1000), epoch_trip_ms=None if t_trip is None else int(t_trip * 1000), arm=a.arm, trial=trial, cycle=cyc, trip_s=None if tripped is None else round(tripped[0], 3), mode=None if tripped is None else tripped[1],
                       error=None if tripped is None else tripped[2], power_cut=cut)
            if tripped:
                time.sleep(0.2); w, r = rig.snapshot(None)
                row["after"] = dict(ia=r["ia"], ib=r["ib"], ic=r["ic"], mode=r["mode"], error=r["error"])
            results.append(row); print(row)
            if a.arm == "C" and cyc < a.cycles - 1: time.sleep(a.cooldown)
            elif a.arm != "C": rig.idle()
            if cut: print("power was cut; stopping"); json.dump(results, open("stall12_results.json", "w")); return
        rig.idle()
        if trial < a.trials - 1:
            if a.between < 0: input("winding back at its starting temperature? press Enter for the next trial ")
            else: time.sleep(a.between)
    json.dump(results, open("stall12_results.json", "w"), indent=1)
    if a.dry: print("dry run: zero demand, no trip is expected; the logging and timing path ran")

def main():
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument("cmd", choices=["step0", "hold11", "stall12"])
    p.add_argument("mode", nargs="?", choices=["velocity", "current"], default="velocity")
    p.add_argument("--secs", type=int, default=60); p.add_argument("--dry", action="store_true")
    p.add_argument("--port", default="COM6"); p.add_argument("--relay-port", default="COM5"); p.add_argument("--out", default=".")
    p.add_argument("--limit-file"); p.add_argument("--temp-file"); p.add_argument("--iabort", type=float, default=1.2)
    p.add_argument("--arm", choices=["A", "B", "C"], default="A"); p.add_argument("--trials", type=int, default=3); p.add_argument("--cycles", type=int, default=3)
    p.add_argument("--cooldown", type=float, default=0.0); p.add_argument("--between", type=float, default=-1); p.add_argument("--cut-at", type=float, default=2.0, dest="cut_at")
    p.add_argument("--pos-offset", type=float, default=0.2, dest="pos_offset_out"); p.add_argument("--angle-tol", type=int, default=4, dest="angle_tol")
    a = p.parse_args()
    if a.cmd == "hold11" and a.secs == 60: a.secs = 600
    if a.cmd == "stall12": a.iabort = max(a.iabort, 1.2)
    rig = Rig(a)
    try:
        {"step0": cmd_step0, "hold11": cmd_hold11, "stall12": cmd_stall12}[a.cmd](rig, a)
    finally:
        rig.close()

if __name__ == "__main__":
    main()
