"""OB-25 (D-FW-2026-11-01-33): free-travel test T-2026-11-01-00 between the stops, NO CONTACT (library plan Rev 4, Chief Engineer D-KB-2026-11-01-19 and -11-02-02). CAN host side, USB-CAN on COM6, board 2 = device 1,
plain master image. Reuses the OB-08/-11 rig (run1112.py): 0.5 A limit by SWD, SDO 0x254 = 1.000 A go/no-go, the safety poll. POSITION mode only (velocity mode is not allowed: a held 2 rad/s demand for 983 ms moves
about 7.5 deg output, more than the 5 deg slack).

    python freetravel.py --map endmap.json --limit-file <logger out> --temp-file <winding csv> --housing-file <housing csv> [--supply-file ...] [--stages T1,T2,T3]
    python freetravel.py --dry --dry-map-from-current ...     zero-demand dry run: the setpoint stays at the entry position (all motion x 0), every check runs

What it does (units: host = output shaft rad; rotor = x15):
  window      from endmap.py (endmap.json): the usable window is 10 deg output inside the outermost 2 s hold at each end; the host hard abort is 5 deg output from that hold. The map is only valid in the SAME power session:
              the script refuses to start unless SDO 0x060 equals `last_pos_host_rad` of the map within 0.01 host rad (0.57 deg output: the output was not moved and the board did not reboot since the mapping; after a power cycle
              the position frame restarts at 0 and the old map is meaningless) and the position is inside the window.
  stages      T1 +-5 deg output about the window centre for 2 cycles, T2 +-15 deg for 2 cycles, T3 the full window for 3 cycles (default; --stages picks some). One cycle = centre -> +A (hold 2 s) -> -A (hold 2 s) -> centre (hold 1 s).
              Between stages the script stops at the centre in POSITION mode with the stream going and waits for go_<stage>.txt (review; not in --dry).
  trajectory  host setpoints at --hz 100 (never below 50), minimum-jerk segments, peak rotor speed --vmax rotor rad/s (default 1.0, cap 1.5: 2.0 would equal the 0.20 rad tracking abort, D-KB-2026-11-02-04), peak acceleration --amax 4 rad/s^2 rotor. The firmware has NO
              profile speed limit in position mode (velocity_limit 100 rad/s, velocity_accel_limit 100 rad/s^2, braking cap sqrt(2 x 0.8 x 100 x error)): a 0.1 host rad step would ask for about 15 rad/s, so the
              speed limit is entirely the host's trajectory. Position gain kp = 10 (rad/s)/rad with no velocity feedforward: a ramp at v rad/s rotor is followed with a steady lag of v / kp, i.e. 0.10 rad rotor at 1.0 rad/s
              and 0.20 rad at 2.0 rad/s = the 0.20 rad abort level (OB-26 would measure this on a free rotor; it is skipped while the gearbox is coupled), so the default is 1.0 rad/s and the cap 1.5 rad/s.
  rungs       --rung a|b|c = the -00 iq ladder (D-KB-2026-11-02-04): a L 0.5 A, mean level 0.35 A, 0x254 1.000 A; b L 0.75 A, 0.50 A, 1.125 A; c L 1.0 A, 0.65 A, 1.500 A (only after -10: release_rung_c.txt). Set the live limit before the run
              (`setlimit.cfg.tmpl -Arg 50|75|100`); 0x254 must read the rung's value before the mode request and in every poll. An abort without motion (largest excursion under 17 counts = 0.1 deg output) is recorded as a result.
  start       the setpoint at mode entry is the MEASURED position (the firmware sets target = measured when the mode is entered, PositionController_reset), the host streams that value from the first frame, then moves to
              the window centre with the same trajectory. Positions are absolute in the board's unwrapped multi-turn frame (rotor rad / 15 since power-up; the
              travel of 3.75 rotor turns is 1.57 host rad, so no wrap handling is needed on the host: SDO 0x060 and the PDO position use that frame, the same one the end map is written in).
  aborts      (abort action = zero torque twice carrying the MEASURED position, NMT IDLE, the stream is STOPPED and cannot resume; hostguard.abort_action(pos=...)):
              A1 position within 5 deg output of a contact line   A2 tracking error |setpoint - measured| above 0.20 rad rotor   A3 the SWD logger's -00 iq rule (iqrule.txt "max <level> 200 <instant> <enable> 8": mean of |iq| over 200 ms above
              the rung's level, or 8 consecutive rows at or above the instant level; rung a 0.35 / 0.45 A with L 0.5 A, b 0.50 / 0.675 A with L 0.75 A, c 0.65 / 0.90 A with L 1.0 A, --rung) writes abort.flag   A4 rotor speed above 3 rad/s: the mean over 100 ms from the position samples, or a single SDO velocity sample above 4.5 rad/s (one encoder count is 0.698 rad/s;
              the single-sample velocity noise is about +-1 count)   A5 angle peak-to-peak above 20 counts in a hold (after the first 0.5 s)   A6 any trip, error, mode other than 0x13, SDO 0x254 off 1.000 A, reboot (poll 10 Hz, a
              gap above 0.5 s)   A7 winding 50 C / +15 C, housing 45 C / +10 C   A8 stop.flag (Owner hand-stop)   A9 PDO / stream error.
  pass        (Proposed, the Chief Engineer judges) all stages complete with no abort, peak iq under 0.35 A (from the SWD logger rows), return to the first centre arrival within 10 counts at each cycle end, winding rise at most +5 C.
Gates (not in --dry): release_T00.txt (dated Chief Engineer entry), the Owner types HAND ON SUPPLY, --limit-file reads 0.5 A, 0x254 = 1.000 A before every mode request, thermocouple files.
Outputs: freetravel_ticks_<ts>.csv (every tick), stoprun-style phase log freetravel_<ts>.json, the run1112 Rig CSV, freetravel_result_<ts>.json; analyse with analyze_freetravel.py."""
import argparse, collections, datetime, json, math, os, statistics, sys, time
import run1112 as R
from run1112 import Rig, fl, recheck, limit_gate, preconditions
from hostguard import Stream, StatusPoll, FileTrigger, abort_action, max_line, POLL_HZ, StreamStopped, rule_guard, GUARD_ROWS
from stoprun import Phases

GEAR = 15.0
COUNT_PER_RAD_ROTOR = 4096 / (2 * math.pi)
DEG = math.pi / 180.0
TRACK_ABORT_ROTOR = 0.20
SPEED_ABORT_ROTOR = 3.0
SPEED_INSTANT_ROTOR = 4.5
RIPPLE_ABORT_COUNTS = 20
RETURN_COUNTS = 10
MOTION_COUNTS = 17               # a rotor excursion under this many counts (0.1 deg output, OB-33 / D-KB-2026-11-02-09) from the entry position counts as no motion
IQ_WIN_MS = 200
VMAX_CAP = 1.5                   # rotor rad/s (Chief Engineer D-KB-2026-11-02-04: 2 rad/s would equal the 0.20 rad tracking abort); default 1.0
# -00 iq ladder (D-KB-2026-11-02-04): rung: (live limit L A, mean level A over 200 ms, expected SDO 0x254 A). Instant level = min(level + 0.30, 0.9 L) on 8 consecutive rows: 0.45 / 0.675 / 0.90 A. Rung c only after -10.
RUNGS = {"a": (0.5, 0.35, 1.000), "b": (0.75, 0.50, 1.125), "c": (1.0, 0.65, 1.500)}
HOLD_END_S, HOLD_CENTRE_S = 2.0, 1.0
STAGES = {"T1": (5.0, 2), "T2": (15.0, 2), "T3": (None, 3)}       # name: (amplitude deg output or None = full window, cycles)

def mj(s):
    """Minimum-jerk position blend 0..1."""
    s = min(1.0, max(0.0, s)); return 10 * s ** 3 - 15 * s ** 4 + 6 * s ** 5

def seg_time(d_host, vmax_rotor, amax_rotor):
    """Duration of a minimum-jerk move of d_host (host rad): peak speed 1.875 d/T, peak acceleration 5.7735 d/T^2 (rotor values = x15)."""
    d = abs(d_host) * GEAR
    return max(1.875 * d / vmax_rotor, math.sqrt(5.7735 * d / amax_rotor), 0.3) if d > 1e-9 else 0.3

def counts_of(pos_h, ref_h): return (pos_h - ref_h) * GEAR * COUNT_PER_RAD_ROTOR

class Ctx:
    def __init__(self, rig, a, stream, poll, ft, wmap, pos0):
        self.rig, self.a, self.stream, self.poll, self.ft, self.map = rig, a, stream, poll, ft, wmap
        self.k = 0.0 if a.dry else 1.0
        self.entry = pos0                       # measured position at mode entry (host rad)
        self.sp = pos0                          # last commanded setpoint (host rad, before the dry-run scaling)
        self.hist = collections.deque(maxlen=400)       # (t, pos_h)
        self.next_poll = 0.0
        self.t0 = time.time()
        self.ticks = open(os.path.join(a.out, "freetravel_ticks_%s.csv" % datetime.datetime.now().strftime("%Y%m%d_%H%M%S")), "w")
        self.ticks.write("epoch_ms,t_s,stage,seg,sp_h,sent_h,pos_h,vel_rotor,err_rotor\n")
        self.stage = ""; self.seg = ""
        self.worst = dict(err=0.0, vel100=0.0, vel_single=0.0, p2p=0.0, iq_poll=0.0, motion_counts=0.0)
        self.last = dict(pos=pos0)
        self.pos_lo_abort, self.pos_hi_abort = wmap["window"]["abort_lo_pos_host_rad"], wmap["window"]["abort_hi_pos_host_rad"]
        self.hz = a.hz; self.dt = 1.0 / a.hz; self.next_tick = time.perf_counter()
    def sent(self, sp): return self.entry + (sp - self.entry) * self.k
    def close(self): self.ticks.close()

def wait_tick(ctx):
    """Fixed-rate loop: sleep to 2 ms before the tick, then spin (the Windows timer granularity is 15.6 ms)."""
    ctx.next_tick += ctx.dt
    while True:
        rem = ctx.next_tick - time.perf_counter()
        if rem <= 0: break
        if rem > 0.003: time.sleep(rem - 0.002)
    if time.perf_counter() - ctx.next_tick > 0.1: ctx.next_tick = time.perf_counter()     # fell behind (a slow poll): do not burst

def tick(ctx, sp, in_hold=False, hold_t0=None, hold_samples=None):
    """One host tick: send the setpoint + heartbeat, read position and velocity, run every per-tick check. Returns None or the abort condition."""
    rig, a = ctx.rig, ctx.a
    wait_tick(ctx)
    sent = ctx.sent(sp)
    try:
        ctx.stream.pdo2(sent, 0.0); ctx.stream.hb()
    except StreamStopped as ex:
        return "A9 stream: %s" % ex
    pos = fl(rig.sdo(0x060, 0.02)); vel = fl(rig.sdo(0x054, 0.02)) * GEAR
    now = time.time()
    if pos != pos or vel != vel: return "A9 no position / velocity reply"
    ctx.last["pos"] = pos; ctx.hist.append((now, pos))
    err = abs(pos - sent) * GEAR
    ctx.worst["motion_counts"] = max(ctx.worst["motion_counts"], abs(counts_of(pos, ctx.entry)))
    ctx.worst["err"] = max(ctx.worst["err"], err); ctx.worst["vel_single"] = max(ctx.worst["vel_single"], abs(vel))
    ctx.ticks.write("%d,%.3f,%s,%s,%.6f,%.6f,%.6f,%.3f,%.4f\n" % (int(now * 1000), now - ctx.t0, ctx.stage, ctx.seg, sp, sent, pos, vel, err))
    if os.path.exists("stop.flag"): return "A8 stop.flag (Owner)"
    f = ctx.ft.fired()
    if f: return "A3 iq rule (SWD logger): " + f
    if pos <= ctx.pos_lo_abort or pos >= ctx.pos_hi_abort: return "A1 position %.4f host rad is within 5 deg output of a contact line (%.4f / %.4f)" % (pos, ctx.pos_lo_abort, ctx.pos_hi_abort)
    if err > TRACK_ABORT_ROTOR: return "A2 tracking error %.3f rad rotor above %.2f" % (err, TRACK_ABORT_ROTOR)
    if abs(vel) > SPEED_INSTANT_ROTOR and not a.dry: return "A4 single velocity sample %.2f rad/s rotor above %.1f" % (abs(vel), SPEED_INSTANT_ROTOR)
    old = [p for t, p in ctx.hist if t <= now - 0.1]
    if old and not a.dry:
        v100 = abs(pos - [p for t, p in ctx.hist if t <= now - 0.1][-1]) * GEAR / 0.1       # sample spacing makes this a 100 to 110 ms mean
        ctx.worst["vel100"] = max(ctx.worst["vel100"], v100)
        if v100 > SPEED_ABORT_ROTOR: return "A4 100 ms mean speed %.2f rad/s rotor above %.1f" % (v100, SPEED_ABORT_ROTOR)
    if in_hold and hold_samples is not None:
        hold_samples.append((now, pos))
        w = [counts_of(p, ctx.entry) for t, p in hold_samples if t - hold_t0 >= 0.5]
        if len(w) >= 10:
            p2p = max(w) - min(w); ctx.worst["p2p"] = max(ctx.worst["p2p"], p2p)
            if p2p > RIPPLE_ABORT_COUNTS: return "A5 angle peak-to-peak %.0f counts above %d in a hold" % (p2p, RIPPLE_ABORT_COUNTS)
    if time.time() >= ctx.next_poll:
        ctx.next_poll = time.time() + 1.0 / POLL_HZ
        why, r = rig.snapshot(0x13)
        if why:
            return ("A7 " + why) if ("winding" in why or "housing" in why) else ("A8 stop.flag" if why == "stop.flag" else "A6 " + why)
        ctx.worst["iq_poll"] = max(ctx.worst["iq_poll"], abs(r["iq"]) if r["iq"] == r["iq"] else 0.0)
        g = ctx.poll.poll(lambda: r["mode"], lambda: r["error"], lambda: r["trip"])
        if g: return "A6 " + g
    return None

def move(ctx, goal, label, vmax_rotor, hold_s=0.0, ph=None):
    """Minimum-jerk move from the last setpoint to goal (host rad), then hold hold_s with the ripple check. Returns (cond, info)."""
    start = ctx.sp; T = seg_time(goal - start, vmax_rotor, ctx.a.amax); ctx.seg = label
    t0 = time.time()
    while True:
        el = time.time() - t0
        if el >= T: break
        sp = start + (goal - start) * mj(el / T)
        c = tick(ctx, sp)
        ctx.sp = sp
        if c: return c, None
    ctx.sp = goal; info = dict(label=label, T=round(T, 2), goal=round(goal, 5))
    samples = []; th0 = time.time(); t_end = th0 + hold_s
    while time.time() < t_end or (hold_s == 0 and not samples):
        c = tick(ctx, goal, in_hold=True, hold_t0=th0, hold_samples=samples)
        if c: return c, None
        if hold_s == 0: break
    if samples:
        late = [counts_of(p, ctx.entry) for t, p in samples if t - th0 >= 0.5] or [counts_of(p, ctx.entry) for t, p in samples]
        info.update(hold_s=hold_s, mean_counts=round(statistics.mean(late), 2), p2p_counts=round(max(late) - min(late), 1), mean_pos_h=round(statistics.mean(p for t, p in samples if t - th0 >= min(0.5, hold_s / 2)), 6))
    return None, info

def load_map(a, pos0):
    if a.dry and a.dry_map_from_current:
        return dict(map_ok=True, last_pos_host_rad=pos0, window=dict(lo_pos_host_rad=pos0 - 0.45, hi_pos_host_rad=pos0 + 0.45, abort_lo_pos_host_rad=pos0 - 0.55, abort_hi_pos_host_rad=pos0 + 0.55, width_out_deg=0.9 / DEG)), True
    try:
        m = json.load(open(a.map))
        w = m["window"]
        for k in ("lo_pos_host_rad", "hi_pos_host_rad", "abort_lo_pos_host_rad", "abort_hi_pos_host_rad", "width_out_deg"): float(w[k])
        float(m["last_pos_host_rad"])
    except Exception as ex:
        sys.exit("--map %s: %s (write it with endmap.py analyze, same power session)" % (a.map, ex))
    if not m.get("map_ok"): sys.exit("the end map is not usable (map_ok false): %s" % m.get("messages"))
    return m, False

def main():
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument("--map", default="endmap.json"); p.add_argument("--stages", default="T1,T2,T3"); p.add_argument("--dry", action="store_true"); p.add_argument("--dry-map-from-current", action="store_true", dest="dry_map_from_current")
    p.add_argument("--rung", choices=sorted(RUNGS), default="a", help="-00 iq ladder rung: a L 0.5 A / mean level 0.35 A, b L 0.75 / 0.50 A, c L 1.0 / 0.65 A (only after -10; needs release_rung_c.txt)")
    p.add_argument("--hz", type=float, default=100.0); p.add_argument("--vmax", type=float, default=1.0, help="peak rotor speed rad/s (cap 1.5, Chief Engineer D-KB-2026-11-02-04)"); p.add_argument("--amax", type=float, default=4.0, help="peak rotor acceleration rad/s^2")
    p.add_argument("--port", default="COM6"); p.add_argument("--relay-port", default="COM5"); p.add_argument("--out", default=".")
    p.add_argument("--limit-file"); p.add_argument("--temp-file"); p.add_argument("--housing-file"); p.add_argument("--supply-file")
    p.add_argument("--temp-abs", type=float, default=50.0, dest="temp_abs"); p.add_argument("--temp-rise", type=float, default=15.0, dest="temp_rise")
    p.add_argument("--house-abs", type=float, default=45.0, dest="house_abs"); p.add_argument("--house-rise", type=float, default=10.0, dest="house_rise")
    p.add_argument("--iabort", type=float, default=1.2); p.add_argument("--start-tol", type=float, default=0.01, dest="start_tol"); p.add_argument("--image-sha", default="", dest="image_sha")
    a = p.parse_args(); a.cmd = "freetravel"
    if a.hz < 50.0: sys.exit("--hz below 50: the plan requires a host trajectory of 50 Hz or more")
    if a.vmax > VMAX_CAP: sys.exit("--vmax above %.1f rad/s rotor is not allowed (D-KB-2026-11-02-04: 2 rad/s equals the 0.20 rad tracking-error abort)" % VMAX_CAP)
    a.limit_a, level_a, a.expect_trip = RUNGS[a.rung]; instant_a = rule_guard(level_a, a.limit_a)
    stages = [s.strip() for s in a.stages.split(",") if s.strip()]
    for s in stages:
        if s not in STAGES: sys.exit("unknown stage %s (T1 T2 T3)" % s)
    if not a.dry:
        if not os.path.exists("release_T00.txt"): sys.exit("release_T00.txt missing: -00 is released by a dated Chief Engineer entry after OB-24..OB-29 (put its ID in that file)")
        print("release -00:", open("release_T00.txt").read().strip())
        if a.rung == "c" and not os.path.exists("release_rung_c.txt"): sys.exit("rung c (L 1.0 A, mean level 0.65 A, trip 1.5 A) needs -10 passed: release_rung_c.txt (the Chief Engineer's dated entry) is missing")
        if not (a.temp_file and a.housing_file): sys.exit("--temp-file and --housing-file are required (winding 50 C / +15 C, housing 45 C / +10 C)")
        if input("Owner at the bench, hand on the supply switch, output NOT touched since the end mapping, eye protection on? type HAND ON SUPPLY: ").strip() != "HAND ON SUPPLY": sys.exit("not confirmed")
    rig = Rig(a); rig.expect_trip = a.expect_trip; res = dict(rung=a.rung, limit_a=a.limit_a, mean_level_a=level_a, instant_a=instant_a, guard_rows=GUARD_ROWS, expect_trip=a.expect_trip, started_epoch_ms=int(time.time() * 1000), dry=a.dry, image_sha256=a.image_sha or "not given", vmax_rotor=a.vmax, amax_rotor=a.amax, hz=a.hz, stages={}, condition=None)
    ctx = None
    try:
        preconditions(rig, a, need_limit=True)
        pos0 = fl(rig.sdo(0x060, 0.2)); m, synthetic = load_map(a, pos0); w = m["window"]
        centre = 0.5 * (w["lo_pos_host_rad"] + w["hi_pos_host_rad"]); half = 0.5 * (w["hi_pos_host_rad"] - w["lo_pos_host_rad"])
        print("start position %.5f host rad; window %.4f .. %.4f (centre %.4f, half width %.1f deg output); abort lines %.4f / %.4f" % (pos0, w["lo_pos_host_rad"], w["hi_pos_host_rad"], centre, half / DEG, w["abort_lo_pos_host_rad"], w["abort_hi_pos_host_rad"]))
        if abs(pos0 - float(m["last_pos_host_rad"])) > a.start_tol and not a.dry: sys.exit("REFUSED: SDO 0x060 = %.5f differs from the end-map's last position %.5f by more than %.3f host rad: the output was moved since the mapping or the board rebooted. Remap by hand (Chief Engineer entry)." % (pos0, m["last_pos_host_rad"], a.start_tol))
        if not (w["lo_pos_host_rad"] <= pos0 <= w["hi_pos_host_rad"]): sys.exit("REFUSED: the start position %.5f is outside the window %.4f .. %.4f: move the output by hand to the middle after the mapping, then remap/continue under the same power" % (pos0, w["lo_pos_host_rad"], w["hi_pos_host_rad"]))
        res.update(map=a.map, map_synthetic=synthetic, window=w, pos_start_h=pos0)
        ph = Phases(a); stream = Stream(rig); poll = StatusPoll(0x13, a.expect_trip); ft = FileTrigger(); ft.clear()
        ctx = Ctx(rig, a, stream, poll, ft, m, pos0)
        for tag, f in (("winding", rig.temp()), ("housing", rig.housing())): res["start_" + tag] = f
        # mode entry: 0x254 re-read, then POSITION; the first frames carry the measured position
        recheck(rig, a)
        rig.nmt(0x13); time.sleep(0.02)
        open("iqrule.txt", "w").write(max_line(level_a, IQ_WIN_MS, instant_a, int(time.time() * 1000) + 1500))
        ctx.stage, ctx.seg = "entry", "entry"
        for _ in range(int(0.5 * a.hz)):
            c = tick(ctx, pos0)
            if c: raise Abort(c)
        ph.add("mode_entry_position", pos_h=ctx.last["pos"], counts=0)
        c, info = move(ctx, centre, "to_centre", a.vmax, 1.0)
        if c: raise Abort(c)
        c0 = info["mean_counts"]; first_centre = info["mean_pos_h"]; ph.add("centre_reached", **info)
        run_stages(ctx, ph, res, stages, centre, half, c0)
        res["condition"] = None
        raise Done()
    except Done:
        ph.add("done", worst=ctx.worst)
    except Abort as ab:
        res["condition"] = str(ab)
        res["abort_without_motion"] = bool(ctx is not None and ctx.worst["motion_counts"] < MOTION_COUNTS)
        if res["abort_without_motion"]: print("RESULT: abort WITHOUT motion (largest excursion %.0f counts rotor from the entry position): an informative result at rung %s, the Chief Engineer decides the next rung" % (ctx.worst["motion_counts"], a.rung))
        print("ABORT:", ab)
        if ctx is not None:
            res["abort"] = abort_action(ctx.stream, str(ab), pos=ctx.last["pos"])
    finally:
        if os.path.exists("iqrule.txt"): os.remove("iqrule.txt")
        if ctx is not None:
            if not ctx.stream.stopped:
                try: rig.pdo3(ctx.last["pos"], 0.0); rig.idle()
                except Exception: pass
            res.update(worst=ctx.worst, poll_worst_gap_s=round(ctx.poll.worst_gap, 3), polls=ctx.poll.polls, end_winding=rig.temp(), end_housing=rig.housing(), ended_epoch_ms=int(time.time() * 1000))
            ctx.close()
            path = os.path.join(a.out, "freetravel_result_%s.json" % datetime.datetime.now().strftime("%Y%m%d_%H%M%S"))
            json.dump(res, open(path, "w"), indent=1, default=str); print("result:", path)
            print("worst: tracking error %.3f rad rotor, 100 ms speed %.2f rad/s, single velocity %.2f rad/s, hold p2p %.0f counts, CAN iq poll %.3f A; condition: %s" % (ctx.worst["err"], ctx.worst["vel100"], ctx.worst["vel_single"], ctx.worst["p2p"], ctx.worst["iq_poll"], res.get("condition")))
        rig.close()
    sys.exit(0 if (ctx is not None and res.get("condition") is None) else 1)

def run_stages(ctx, ph, res, stages, centre, half, c0):
    """The staged cycles; raises Abort(condition) on any abort condition. c0 = mean counts of the first centre arrival (the return-to-start reference)."""
    a = ctx.a
    for si, name in enumerate(stages):
        amp_deg, cycles = STAGES[name]
        amp = half if amp_deg is None else min(amp_deg * DEG, half)
        if si > 0 and not a.dry:
            print("PAUSE before %s: review the previous stage, then the Chief Engineer's go in go_%s.txt (Owner: hand on supply, stream keeps going at the centre)" % (name, name))
            ctx.seg = "pause"
            while True:
                c = tick(ctx, centre)
                if c: raise Abort(c)
                if os.path.exists("go_%s.txt" % name) and open("go_%s.txt" % name).read().strip(): print("go entry:", open("go_%s.txt" % name).read().strip()); break
        ctx.stage = name; res["stages"][name] = dict(amplitude_deg=round(amp / DEG, 2), cycles=[], returns=[])
        for cy in range(cycles):
            recs = []
            for label, goal, hold in (("+A", centre + amp, HOLD_END_S), ("-A", centre - amp, HOLD_END_S), ("centre", centre, HOLD_CENTRE_S)):
                c, info = move(ctx, goal, "%s_c%d_%s" % (name, cy + 1, label), a.vmax, hold)
                if c: raise Abort(c)
                recs.append(info); ph.add("seg", stage=name, cycle=cy + 1, **info)
            ret = recs[-1]["mean_counts"] - c0
            res["stages"][name]["cycles"].append(dict(segs=recs)); res["stages"][name]["returns"].append(round(ret, 2))
            print("  %s cycle %d: return to the first centre %+.1f counts (limit %d)" % (name, cy + 1, ret, RETURN_COUNTS))
            if abs(ret) > RETURN_COUNTS and not a.dry:
                raise Abort("pass criterion: return to the start %+.1f counts above %d (judged by the Chief Engineer; the run stops here)" % (ret, RETURN_COUNTS))


class Abort(Exception):
    pass

class Done(Exception):
    pass

if __name__ == "__main__":
    main()
