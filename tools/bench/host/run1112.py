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
Stop rules (any of them sends NMT IDLE and ends the run with a reason): file stop.flag, error word other than 0 (the latched RX-fault bit 0x400 is ignored), mode other than the commanded one,
bus outside 21.5..25.0 V, phase current above --iabort (default 1.2 A, 3 consecutive polls; the firmware trip is 1.0 A at a 0.5 A limit and single zero-demand polls reach 0.8 A), winding temperature from --temp-file (the Owner's logger CSV, last numeric field
in deg C) at 60 C or +20 C over the first reading (no temp file: the script prints a warning every 60 s and the Owner aborts by hand with stop.flag), run time over the limit.
Logs: run_<cmd>_<timestamp>.csv (epoch_ms, t_s, mode, error, bus, ia, ib, ic, iq, id, velocity_host, torque_host, trip_threshold, temp) in --out (default current dir).
"""
import argparse, json, os, sys, time, struct, datetime
import serial
from hostlib import *

HOST_TORQUE_035A = 0.4305      # host Nm for iq 0.350 A: iq = host / (gear 15 x Kt 0.082) (D-FW-2026-11-01-17, frozen-encoder check)
HOST_TORQUE_046A = 0.5658      # iq 0.46 A, 92 % of a 0.5 A limit (above the 90 % stall fraction)
BUS_MIN, BUS_MAX = 21.5, 25.0

def fl(b): return bitsf32(b) if b is not None else float("nan")

class Rig:
    def __init__(self, a):
        self.a = a
        self.bus = open_bus(a.port); drain(self.bus)
        self.t0 = time.time()
        self.rel = None
        self.temp0 = None
        self.last_warn = 0.0
        self.csv = open(os.path.join(a.out, "run_%s_%s.csv" % (a.cmd, datetime.datetime.now().strftime("%Y%m%d_%H%M%S"))), "w")
        self.csv.write("epoch_ms,t_s,mode,error,bus,ia,ib,ic,iq,id,velocity_host,torque_host,trip_threshold,temp\n")
        self.ocount = 0
    def sdo(self, p, t=0.05): return sdo_read(self.bus, p, t)
    def hb(self): send(self.bus, 0x701, [0])
    def nmt(self, m): send(self.bus, 0x001, [m, 0x01])
    def pdo2(self, pos, vel): send(self.bus, 0x301, list(struct.pack("<ff", pos, vel)))
    def pdo3(self, pos, tq): send(self.bus, 0x401, list(struct.pack("<ff", pos, tq)))
    def idle(self): self.nmt(0x01)
    def temp(self):
        f = self.a.temp_file
        if not f or not os.path.exists(f): return None
        try:
            last = open(f).read().strip().splitlines()[-1].replace(";", ",").split(",")
            for tok in reversed(last):
                try: return float(tok)
                except ValueError: pass
        except Exception: pass
        return None
    def snapshot(self, expect_mode):
        """One poll of the safety set; returns (stop_reason or None, row dict)."""
        r = dict(mode=self.sdo(0x010), error=self.sdo(0x014), bus=fl(self.sdo(0x100)), ia=fl(self.sdo(0x080)), ib=fl(self.sdo(0x084)), ic=fl(self.sdo(0x088)),
                 iq=fl(self.sdo(0x0C0)), id=fl(self.sdo(0x0C4)), vel=fl(self.sdo(0x054)), tq=fl(self.sdo(0x048)), trip=fl(self.sdo(0x254)), temp=self.temp())
        t = time.time()
        self.csv.write("%d,%.3f,%s,%s,%.2f,%.3f,%.3f,%.3f,%.3f,%.3f,%.4f,%.4f,%.3f,%s\n" % (int(t * 1000), t - self.t0, r["mode"], None if r["error"] is None else hex(r["error"]), r["bus"], r["ia"], r["ib"], r["ic"], r["iq"], r["id"], r["vel"], r["tq"], r["trip"], r["temp"]))
        self.csv.flush()
        why = None
        if os.path.exists("stop.flag"): why = "stop.flag"
        elif r["mode"] is None: why = "no SDO reply"
        elif r["error"] is not None and (r["error"] & ~0x400) != 0: why = "error word 0x%x" % r["error"]
        elif expect_mode is not None and r["mode"] != expect_mode: why = "mode 0x%02x (expected 0x%02x)" % (r["mode"], expect_mode)
        elif not (BUS_MIN <= r["bus"] <= BUS_MAX): why = "bus %.2f V" % r["bus"]
        else:
            m = max(abs(r["ia"]), abs(r["ib"]), abs(r["ic"]))
            self.ocount = self.ocount + 1 if m > self.a.iabort else 0
            if self.ocount >= 3: why = "phase current %.2f A" % m
        tmp = r["temp"]
        if tmp is not None:
            if self.temp0 is None: self.temp0 = tmp
            if tmp >= 60.0 or tmp >= self.temp0 + 20.0: why = why or "winding %.1f C (start %.1f)" % (tmp, self.temp0)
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
        if not v or abs(float(v[0]) - 0.5) > 0.01: sys.exit("limit read back from %s is %s, not 0.5 A" % (a.limit_file, v))
    rig.nmt(0x01); time.sleep(0.2); drain(rig.bus)

def run_mode(rig, a, mode, send_demand, secs, tag):
    """Common loop: send the demand (scaled by 0 in a dry run) + heartbeat every 50 ms, poll the safety set every 200 ms."""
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
        try:
            r = json.load(open("step0_result.json"))
            if not r.get("pass") or time.time() - r.get("epoch", 0) > 7200: raise ValueError
        except Exception: sys.exit("step0_result.json missing, not a pass, or older than 2 h")
    preconditions(rig, a, True)
    k = 0.0 if a.dry else 1.0
    tq = HOST_TORQUE_035A * k
    print("-11 hold: TORQUE host %.4f Nm (iq %.3f A), %d s%s" % (tq, tq / (15 * 0.082), a.secs, "  [DRY: zero demand]" if a.dry else ""))
    why, dt, last = run_mode(rig, a, 0x11, lambda: rig.pdo3(0.0, tq), a.secs, "hold11")
    rig.pdo3(0.0, 0.0); rig.idle(); print("end: %s after %.1f s" % (why or "completed", dt))

def cmd_stall12(rig, a):
    if not a.dry and not os.path.exists("release_T12.txt"): sys.exit("release_T12.txt missing: -12 is held")
    preconditions(rig, a, True)
    k = 0.0 if a.dry else 1.0
    results = []
    for trial in range(a.trials):
        for cyc in range(a.cycles if a.arm == "C" else 1):
            mode = 0x13 if a.arm == "B" else 0x11
            pos0 = fl(rig.sdo(0x060)) if a.arm == "B" else 0.0
            def demand(on, kk=k):
                if a.arm == "B": rig.pdo2(pos0 + (a.pos_offset * kk if on else 0.0), 0.0)
                else: rig.pdo3(0.0, HOST_TORQUE_046A * kk if on else 0.0)
            rig.nmt(mode); time.sleep(0.05)
            for _ in range(10): demand(False); rig.hb(); time.sleep(0.05)       # entered at zero demand
            why, _ = rig.snapshot(mode)
            if why: print("not starting:", why); rig.idle(); return
            t_dem = time.time(); tripped = None; cut = False
            while time.time() - t_dem < a.cut_at + 1.0:
                demand(True); rig.hb()
                m = rig.sdo(0x010, 0.03)
                if m is not None and m != mode:
                    e = rig.sdo(0x014); tripped = (time.time() - t_dem, m, e); break
                if not cut and time.time() - t_dem >= a.cut_at and not a.dry:
                    rig.cut_power(); cut = True; print("host-side power cut at %.2f s" % (time.time() - t_dem))
                if os.path.exists("stop.flag"): rig.idle(); print("stop.flag"); return
            row = dict(arm=a.arm, trial=trial, cycle=cyc, trip_s=None if tripped is None else round(tripped[0], 3), mode=None if tripped is None else tripped[1],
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
    p.add_argument("--pos-offset", type=float, default=0.2, dest="pos_offset")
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
