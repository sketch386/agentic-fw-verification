"""OB-17 / OB-18 / OB-19 / OB-23 (D-FW-2026-11-01-26, -25, -27, -31): the staged current ramp against the stop (T-2026-11-01-03, library plan bench_test_plan_2026-11-01_stop_current_ramp.md Rev 2, Chief Engineer
D-KB-2026-11-01-15 and -18) and the 0x254 table check. Called from stoprun.py (`python stoprun.py ramp ...`, `python stoprun.py ltable ...`); same rig, same gates, same units rule (_out = host / output shaft,
_rotor = rotor side).

ltable (OB-18)   For every live limit of the ramp table (0.5, 0.75, 1.0, 1.2, 1.5 A): IDLE, SWD limit change by the logger, TORQUE mode at ZERO torque for 0.6 s (the threshold in SDO 0x254 is only computed by a commutated
                 tick, so the board is energized at zero current demand), read 0x254 five times, compare with 1.000, 1.125, 1.5, 1.8, 2.25 A, IDLE. No motion, no demand. Writes ltable_result.json.
ramp (T-03)      Per trial one end of the travel (--ends +1,-1,... = host sign toward the stop). Approach at L = 0.5 A (velocity only), 0.10 A reference hold (condition 10), then for each step S in --steps (default S1..S4):
                 IDLE, 0x254 must still read the previous threshold (a reboot reads 0 or 7.317), SWD limit change at zero demand (done by the logger), TORQUE mode at zero torque 0.5 s, 0x254 must read the table value, the
                 logger's iq rule is armed, host torque slewed over 1 s (the firmware has NO torque slew in TORQUE mode; 20 steps of 50 ms), dwell 20 s, then back to 0.10 A for 3 s (reference hold, permanent set). Table
                 (demand iq / L / 0x254): S0 0.35/0.5/1.000, S1 0.50/0.75/1.125, S2 0.65/1.0/1.500, S3 0.80/1.2/1.800, S4 1.00/1.5/2.250 (host torque_out = dir x iq x 15 x 0.082 = 0.43, 0.62, 0.80, 0.98, 1.23 Nm).
Stop conditions of plan Rev 2 (the first that fires is recorded as C<n>; every one of C1..C7, C9..C11 runs the ABORT ACTION: zero torque twice, NMT IDLE, the stream is STOPPED and cannot resume; C8 is the Owner):
  C1 ceiling reached (S4 = 1.0 A)   C2 winding 50 C / +15 C or housing 45 C / +10 C (Rig.snapshot)   C3 bus below 21.5 V or above 25 V (supply CC or UV)
  C4 stiffness and creep (S1..S4): the stiffness between consecutive steps, amps per count from the mean angle of the last 5 s of each dwell (rolling, once 7 s into a step), aborts if it falls more than 25 % (warning
     at 15 %) below the previous interval's, only when the step change is at least 4 counts; creep aborts when the mean angle of the last 1 s is more than 8 counts from the mean of the first 1 s of the last 15 s
     (evaluated from 16 s into a step). For S0 only the -01 curve rule: angle above the curve v2 'up' value + hyst + --defl-margin counts.
  C5 speed: outside the edge window (first 2 s of a step: 1 s slew + 1 s settle) any sample of 3 counts (2.09 rad/s) or more; inside it a sample of 5 counts or more, or more than 0.5 s above 2 counts (CAN samples
     at ~1 kHz; the SWD logger records every sample)
  C6 any trip or error word, mode change, reboot, SDO 0x254 off the table. (The 10 s mean of CAN iq polls is only a validity record, not an abort.)   C7 rating: 15 x 0.082 x I above half of rating_nm.txt
  C9 fast iq rule, live in the SWD logger (runlog.cfg.tmpl, iqrule.txt; OB-29, D-KB-2026-11-02-02): the mean measured iq of the last 100 ms outside demand by more than max(20 %, 3 sigma of the 100 ms mean, 0.075 A) (S0 0.075, S1 0.10,
     S2 0.13, S3 0.16, S4 0.20 A) or any single row at demand + 0.30 A / 0.9 L (S0 0.45 ... S4 1.30 A) writes abort.flag, the host aborts on it. Host PDO clamp: any torque PDO above the table demand + 2 % is refused (readback of the encoded frame).
  C10 permanent set: the mean angle of a 0.10 A / 3 s reference hold (last 2 s) must return within 10 counts of the previous reference or the next step is not run.
  C11 mode, error and SDO 0x254 are polled at 10 Hz (POLL_HZ); a gap between completed polls above 0.5 s (minimum 2 Hz), any change or no reply aborts.   C8 stop.flag or the supply switch.
Go/no-go pauses: the ramp stops at zero demand (IDLE) before S3 and before S4 and waits for go_S3.txt / go_S4.txt (the Chief Engineer's dated entry); the script prints the computed criteria (stiffness fall under
15 %, creep at most 4 counts, permanent set at most 5 counts, winding and housing rise at most +5 C); inspection and witness marks are the Owner's. S3 and S4 run on the FIRST end only; a second end needs
release_second_end.txt (dated entry; it must contain S3S4 to allow S3/S4 there). Temperature baselines are taken at the start of the run and the next trial waits until winding and housing are within 2 C of them.
Gates (not in --dry): release_stop.txt and release_T03.txt, rating_nm.txt (Owner's written rated output torque, Nm), --curve (curve file v2: {end, contact_angle, backlash_band, up: [[iq, mean_counts, sd_counts]],
down: [[...]], hyst, interval_stiffness, image_sha256, end_label}), the unpressed step 0 of the stop, HAND ON SUPPLY, the logger running at L = 0.5 A, 0x254 = 1.000 A, thermocouple files.
The limit change is done BY THE LOGGER (a second OpenOCD cannot run while the logger holds the probe): limit_req.txt -> limit_ack.txt (see runlog.cfg.tmpl).
--dry: every demand x 0, release files skipped, the stop conditions still run on the zero-demand data, the table check of 0x254 is enforced, the limit changes ARE written (power-cycle the board afterwards)."""
import json, os, re, sys, time, random, math, collections, statistics
import stoprun as S
from stoprun import GEAR, KT, Phases, Guard, approach, finish, fl, rotor_counts
from hostguard import Stream, TorqueClamp, TorqueLimitExceeded, StatusPoll, FileTrigger, abort_action, band_line, rule_band, rule_guard, POLL_HZ

Q = 0.698
# name: (iq demand A, live limit L in hundredths of an amp, expected SDO 0x254 A)
STEPS = {"S0": (0.35, 50, 1.000), "S1": (0.50, 75, 1.125), "S2": (0.65, 100, 1.500), "S3": (0.80, 120, 1.800), "S4": (1.00, 150, 2.250)}
REF_IQ = 0.10          # permanent-set reference demand (A), 3 s
EDGE_S = 2.0           # slew 1 s + settle 1 s

def expected_trip(hund):
    """The firmware formula (D-FW-2026-11-01-10): max(1.0 A, 1.5 x min(L, torque-limit current 4.878 A)), never above the 7.5 A ceiling."""
    l = min(hund / 100.0, 0.4 / KT)
    return min(7.5, max(1.0, 1.5 * l))

def set_limit(rig, a, hund):
    """Ask the logger to change the SWD limit (IDLE only); returns the ack line or exits."""
    nonce = "%06d" % random.randint(0, 999999)
    if os.path.exists("limit_ack.txt"): os.remove("limit_ack.txt")
    open("limit_req.txt", "w").write("%s %d" % (nonce, hund))
    t0 = time.time()
    while time.time() - t0 < 12:
        if os.path.exists("limit_ack.txt"):
            txt = open("limit_ack.txt").read().strip()
            if "nonce=%s" % nonce in txt:
                if "LIMREFUSED" in txt: sys.exit("ABORT: the logger refused the limit change: %s" % txt)
                return txt
        time.sleep(0.1)
    sys.exit("ABORT: no acknowledgement from the logger for the limit change (is runlog.cfg.tmpl running with this directory as its working directory?)")

def zero_hold(rig, secs):
    """Zero-torque frames + heartbeat: only at the start of a session (before any demand) or for the unload capture of a trial that was NOT aborted."""
    t0 = time.time()
    while time.time() - t0 < secs:
        rig.pdo3(0.0, 0.0); rig.hb(); time.sleep(0.05)

def read_trip(rig, n=5):
    v = sorted(fl(rig.sdo(0x254, 0.2)) for _ in range(n))
    return v[len(v) // 2], v

def cmd_ltable(rig, a):
    m = rig.sdo(0x010, 0.5)
    if m is None: sys.exit("no SDO reply from the board")
    e = rig.sdo(0x014)
    print("mode 0x%02x error %s bus %.2f V host gear %.1f defaulted %s" % (m, hex(e), fl(rig.sdo(0x100)), fl(rig.sdo(0x01C)), rig.sdo(0x24C)))
    if m > 1 or (e & ~0x400): sys.exit("mode must be DISABLED or IDLE with no error at the start")
    if not a.limit_file or not os.path.exists(a.limit_file): sys.exit("--limit-file (the running logger's output) is required: the logger performs the SWD limit change")
    ph = Phases(a); rows = []; ok_all = True
    rig.nmt(0x01); time.sleep(0.3)
    for name in ("S0", "S1", "S2", "S3", "S4"):
        iq, hund, table = STEPS[name]
        rig.nmt(0x01); time.sleep(0.3)
        ack = set_limit(rig, a, hund)
        zero_hold(rig, 0.1)
        rig.nmt(0x11); time.sleep(0.05)
        zero_hold(rig, 0.6)
        med, vals = read_trip(rig)
        rig.pdo3(0.0, 0.0); rig.idle()
        ok = abs(med - table) <= 0.005 and abs(med - expected_trip(hund)) <= 0.005
        ok_all &= ok
        rows.append(dict(step=name, limit_A=hund / 100.0, table_A=table, formula_A=round(expected_trip(hund), 4), read_median_A=round(med, 4), reads=[round(x, 4) for x in vals], ok=ok, ack=ack))
        ph.add("ltable", **{k: v for k, v in rows[-1].items() if k != "ack"})
    print("L(A)   table  formula  read(median of 5)   result")
    for r in rows: print("%5.2f  %5.3f  %6.3f   %7.4f            %s" % (r["limit_A"], r["table_A"], r["formula_A"], r["read_median_A"], "OK" if r["ok"] else "MISMATCH"))
    json.dump(rows, open("ltable_result.json", "w"), indent=1)
    rig.idle()
    print("RESULT:", "PASS" if ok_all else "FAIL", "(the SWD limits stay at 1.5 A until the board is power-cycled: do that before anything else)")
    return 0 if ok_all else 1

# ------------------------------------------------------------------ curve file v2
CURVE_KEYS = ("end", "contact_angle", "backlash_band", "up", "down", "hyst", "interval_stiffness", "image_sha256", "end_label")

def load_curve(a):
    if a.dry and not os.path.exists(a.curve):
        return dict(up=[[0.0, 0, 0], [0.35, 14, 1]], down=[], hyst=0, interval_stiffness=[], end_label="?", dry=True)
    try:
        c = json.load(open(a.curve))
        miss = [k for k in CURVE_KEYS if k not in c]
        assert not miss, "missing keys %s" % miss
        assert c["up"] and all(len(p) == 3 for p in c["up"]), "up must be [[iq, mean_counts, sd_counts], ...]"
        return c
    except Exception as ex:
        sys.exit("--curve %s: %s (curve file v2 of D-KB-2026-11-01-18, written from the -01 result)" % (a.curve, ex))

def curve_limit(c, iq, margin):
    """S0 only: the -01 up-curve at that torque + hysteresis + margin (counts)."""
    pts = sorted(c["up"])
    if iq <= pts[0][0]: v = pts[0][1]
    elif iq >= pts[-1][0]:
        v = pts[-1][1] + ((pts[-1][1] - pts[-2][1]) * (iq - pts[-1][0]) / max(1e-9, pts[-1][0] - pts[-2][0]) if len(pts) > 1 else 0.0)
    else:
        v = pts[0][1]
        for (x0, y0, _), (x1, y1, _) in zip(pts, pts[1:]):
            if x0 <= iq <= x1: v = y0 + (y1 - y0) * (iq - x0) / (x1 - x0); break
    return abs(v) + c["hyst"] + margin

def previous_point(c, iq_now):
    """(iq, mean counts, interval stiffness A/count) of the last curve point below iq_now: the starting reference of the first step."""
    pts = sorted(p for p in c["up"] if p[0] < iq_now - 1e-9)
    if not pts: return 0.0, 0.0, None
    k = None
    if len(pts) > 1 and abs(pts[-1][1] - pts[-2][1]) >= 4: k = (pts[-1][0] - pts[-2][0]) / (pts[-1][1] - pts[-2][1])
    return pts[-1][0], pts[-1][1], k

# ------------------------------------------------------------------ one hold: slew, dwell, all continuous checks
class Ctx:
    """Everything one hold needs. Angle samples are rotor counts relative to the zero-torque reference of the step, signed so that pressing toward the stop is positive."""
    def __init__(self, rig, a, stream, clamp, ft, poll, ref_out, dirn, k):
        self.rig, self.a, self.stream, self.clamp, self.ft, self.poll, self.ref_out, self.dirn, self.k = rig, a, stream, clamp, ft, poll, ref_out, dirn, k

def hold(ctx, name, iq_from, iq_to, slew_s, hold_s, stiff=None, curve_s0=None, mean_last=5.0):
    """Slew the demand from iq_from to iq_to (A) over slew_s, then hold; returns (condition or None, record dict). stiff = dict(iq_prev, m_prev, k_prev) enables the C4 stiffness and creep rules (S1..S4);
    curve_s0 = (curve, margin) enables the S0 curve rule. Every condition runs the abort action before it returns."""
    a, rig = ctx.a, ctx.rig
    t_start = time.time(); next_pdo = 0.0; next_poll = 0.0; next_pos = 0.0; last_t = t_start
    ctx.poll.last_ok = t_start      # the gap rule counts from the start of this hold (the zero-torque entry before it is not a dwell)
    n_cls = collections.Counter(); above2 = 0.0; vmax = 0.0; samples = []; iqs = collections.deque(maxlen=50)
    cond = None; warn = None; worst_fall = None; creep_max = 0.0; k_now = None
    total = slew_s + hold_s
    out_from, out_to = ctx.dirn * iq_from * GEAR * KT * ctx.k, ctx.dirn * iq_to * GEAR * KT * ctx.k
    while True:
        now = time.time(); el = now - t_start
        if el >= total: break
        if now >= next_pdo:
            frac = 1.0 if slew_s <= 0 else min(1.0, el / slew_s)
            try:
                ctx.clamp.send(out_from + (out_to - out_from) * frac); ctx.stream.hb()
            except TorqueLimitExceeded as ex:
                cond = "C9 PDO clamp: %s" % ex; break
            next_pdo = now + 0.05
        v = fl(rig.sdo(0x054, 0.01))
        dt = now - last_t; last_t = now
        if v == v:
            vr = abs(v) * GEAR; cls = int(round(vr / Q)); n_cls[min(cls, 5)] += 1; vmax = max(vmax, vr)
            if not a.dry_ignore_speed:
                if el >= EDGE_S and cls >= 3: cond = "C5 speed: sample of %d counts (%.2f rad/s rotor) outside the edge window at %.1f s" % (cls, vr, el)
                if el < EDGE_S:
                    if cls >= 5: cond = "C5 speed: sample of %d counts (%.2f rad/s) inside the edge window at %.1f s" % (cls, vr, el)
                    if cls > 2: above2 += dt
                    if above2 > 0.5: cond = "C5 speed: %.2f s above 2 counts inside the edge window" % above2
        if cond: break
        f = ctx.ft.fired()
        if f: cond = "C9 fast iq rule (SWD logger): " + f; break
        if now >= next_pos:
            next_pos = now + 0.05
            p = fl(rig.sdo(0x060, 0.02))
            if p == p: samples.append((el, (p - ctx.ref_out) * GEAR / (2 * math.pi) * 4096 * ctx.dirn))
        if now >= next_poll:
            next_poll = now + 1.0 / POLL_HZ
            why, r = rig.snapshot(0x11)
            if why:
                cond = ("C2 winding/housing: " + why) if ("winding" in why or "housing" in why) else ("C3 bus: " + why) if why.startswith("bus") else "C8 stop.flag" if why == "stop.flag" else "C6 " + why
                break
            gap = ctx.poll.poll(lambda: r["mode"], lambda: r["error"], lambda: r["trip"])
            if gap: cond = "C11 " + gap; break
            iqs.append(r["iq"] * ctx.dirn)
            # C4 stiffness: rolling mean of the last 5 s, once 7 s into the hold
            if stiff and ctx.k and el >= 7.0:      # a dry run (k = 0) has no torque, so the curve comparison is skipped
                w = [c for t, c in samples if el - 5.0 <= t <= el]
                if len(w) >= 20:
                    m_now = statistics.mean(w)
                    if abs(m_now - stiff["m_prev"]) >= 4 and stiff.get("k_prev"):
                        k_now = (iq_to - stiff["iq_prev"]) / (m_now - stiff["m_prev"])
                        fall = 1.0 - k_now / stiff["k_prev"]
                        worst_fall = fall if worst_fall is None else max(worst_fall, fall)
                        if fall > 0.25: cond = "C4 stiffness fell %.0f %% (%.4f A/count against %.4f A/count) at %.1f s" % (100 * fall, k_now, stiff["k_prev"], el); break
                        if fall > 0.15 and not warn: warn = "stiffness fell %.0f %% (warning at 15 %%)" % (100 * fall); print("  WARNING:", warn)
            # C4 creep: the last 15 s of the dwell, mean of the first and the last 1 s
            if stiff and el >= 16.0:
                first = [c for t, c in samples if el - 15.0 <= t <= el - 14.0]; last = [c for t, c in samples if el - 1.0 <= t <= el]
                if len(first) >= 5 and len(last) >= 5:
                    drift = statistics.mean(last) - statistics.mean(first); creep_max = max(creep_max, abs(drift))
                    if abs(drift) > 8.0: cond = "C4 creep: %.1f counts over the last 15 s at %.1f s" % (drift, el); break
            if curve_s0 and el >= 2.0 and samples:
                lim = curve_limit(curve_s0[0], iq_to, curve_s0[1])
                if samples[-1][1] > lim: cond = "C4 (S0 curve rule) deflection %.0f counts above the %.0f count limit at %.1f s" % (samples[-1][1], lim, el); break
    t_end = time.time() - t_start
    tail = [c for t, c in samples if t >= t_end - mean_last]
    rec = dict(hold=name, iq_from=iq_from, iq_to=iq_to, torque_out=round(out_to, 4), dwell_s=round(t_end, 2), speed_counts={str(c): n_cls[c] for c in sorted(n_cls)}, vel_rotor_max=round(vmax, 3),
               above2_edge_s=round(above2, 3), iq_poll_mean=None if not iqs else round(sum(iqs) / len(iqs), 3), n_pos=len(samples), stiffness_k_now=k_now, stiffness_worst_fall=worst_fall,
               creep_max_counts=round(creep_max, 2), warning=warn, condition=cond, mean_last_s=mean_last, poll_worst_gap_s=round(ctx.poll.worst_gap, 3), poll_count=ctx.poll.polls,
               mean_counts_last=round(statistics.mean(tail), 2) if len(tail) >= 5 else None, sd_counts_last=round(statistics.pstdev(tail), 2) if len(tail) >= 5 else None)
    if cond:
        rec["abort"] = abort_action(ctx.stream, cond)
    return cond, rec

def cooldown(rig, a, base_w, base_h, timeout=3600):
    """Wait until winding and housing are within 2 C of the baselines."""
    t0 = time.time()
    while time.time() - t0 < timeout:
        w, h = rig.temp(), rig.housing()
        if w is None and h is None: print("cool-down: no thermocouple readings, continuing (dry or unwatched)"); return True
        okw = w is None or base_w is None or w <= base_w + 2.0
        okh = h is None or base_h is None or h <= base_h + 2.0
        print("cool-down: winding %s (baseline %s), housing %s (baseline %s)" % (w, base_w, h, base_h))
        if okw and okh: return True
        if os.path.exists("stop.flag"): return False
        time.sleep(5.0)
    return False

def wait_go(name, a, summary):
    """Pause at zero demand (the board is in IDLE) for the Chief Engineer's dated entry go_<name>.txt."""
    print("PAUSE before %s: go/no-go entry required (go_%s.txt). Computed criteria: %s" % (name, name, summary))
    print("Owner: power-off rock-and-inspect of tab root, output pin holes and brass inserts, witness marks unmoved, no cracks; the Chief Engineer writes the dated entry into go_%s.txt" % name)
    if a.dry: print("[dry run: continuing]"); return True
    f = "go_%s.txt" % name
    while True:
        if os.path.exists("stop.flag"): return False
        if os.path.exists(f) and open(f).read().strip(): print("go entry:", open(f).read().strip()); return True
        time.sleep(2.0)

def cmd_ramp(rig, a):
    steps = [s.strip() for s in a.steps.split(",") if s.strip()]
    for s in steps:
        if s not in STEPS: sys.exit("unknown step %s (S0..S4)" % s)
    ends = [int(x) for x in a.ends.split(",")]
    labels = a.end_labels.split(",") if a.end_labels else ["?"] * len(ends)
    k = 0.0 if a.dry else 1.0
    rating = None; second_end = ""
    if not a.dry:
        for f in ("release_stop.txt", "release_T03.txt", "rating_nm.txt"):
            if not os.path.exists(f): sys.exit("%s missing (-03 is released by a dated Chief Engineer entry; rating_nm.txt = the Owner's written rated output torque in Nm)" % f)
        print("release -03:", open("release_T03.txt").read().strip()); rating = float(open("rating_nm.txt").read().split()[0])
        print("rated output torque %.2f Nm: ceiling %.3f A (half of it, stop condition C7)" % (rating, rating / 2.0 / (GEAR * KT)))
        if len(ends) > 1:
            if not os.path.exists("release_second_end.txt"): sys.exit("a second end needs release_second_end.txt (dated Chief Engineer entry after inspection); S3 and S4 run on the first end only")
            second_end = open("release_second_end.txt").read()
        if not (a.temp_file and a.housing_file): sys.exit("--temp-file and --housing-file are required for the stop ramp (winding 50 C / +15 C, housing 45 C / +10 C)")
    curve = load_curve(a)
    a.dir = ends[0]
    S.preconditions(rig, a, True); S.gates(rig, a)
    if not a.dry: S.step0_gate_stop(a)
    if not a.limit_file or not os.path.exists(a.limit_file): sys.exit("--limit-file (the running logger's output) is required for the limit changes")
    ph = Phases(a); results = []; cur_hund = 50; prev_trip = 1.0
    rig.expect_trip = 1.0; rig.enforce_trip = True
    base_w, base_h = rig.temp(), rig.housing(); ph.add("baseline", winding=base_w, housing=base_h)
    ft = FileTrigger()
    for trial, dirn in enumerate(ends):
        label = labels[trial] if trial < len(labels) else "?"
        if "end_label" in curve and not curve.get("dry") and curve["end_label"] != label:
            sys.exit("curve file end_label %r does not match this trial's end %r" % (curve["end_label"], label))
        if trial > 0 and not cooldown(rig, a, base_w, base_h): finish(rig, ph, "C2 cool-down to within 2 C of the baseline not reached / stop.flag", time.time()); break
        a.dir = dirn; a.approach_secs = max(a.approach_secs, 60.0)
        g = Guard(a); t0 = time.time()
        if cur_hund != 50:
            rig.pdo3(0.0, 0.0); rig.idle(); time.sleep(0.3); rig.expect_trip = None
            ack = set_limit(rig, a, 50); cur_hund = 50
            ph.add("limit_change", L=0.5, ack=ack, reason="back to 0.5 A for the approach")
            zero_hold(rig, 0.1); rig.nmt(0x11); time.sleep(0.05); zero_hold(rig, 0.6)
            med, vals = read_trip(rig, 3)
            rig.pdo3(0.0, 0.0); rig.idle(); time.sleep(0.3)
            if abs(med - 1.0) > 0.005: finish(rig, ph, "C6 SDO 0x254 reads %.3f A after returning to 0.5 A" % med, t0); break
            prev_trip = 1.0
        rig.expect_trip = 1.0
        why, c = approach(rig, a, ph, g)
        if why: finish(rig, ph, why, t0); break
        side = "high" if dirn > 0 else "low"
        ph.add("end_of_travel", trial=trial, dir=dirn, host_position_side=side, label=label, contact_pos_out=c["pos_out"], contact_counts_rotor=c["counts_rotor"])
        trial_rec = dict(trial=trial, dir=dirn, end_label=label, host_position_side=side, contact_pos_out=c["pos_out"], steps=[], references=[], first_condition=None, last_held=None, abort=None)
        cond = None; prev_pt = None; prev_ref = None; stream = None
        todo = [s for s in steps if not (trial > 0 and s in ("S3", "S4") and "S3S4" not in second_end)]
        for si, name in enumerate(todo):
            iq, hund, table = STEPS[name]
            if rating is not None and iq * GEAR * KT > rating / 2.0 + 1e-9:
                cond = "C7 gearbox ceiling: %.2f Nm at %.2f A is above half of the rated %.2f Nm" % (iq * GEAR * KT, iq, rating); break
            if name in ("S3", "S4"):
                crit = "; ".join("%s: stiffness fall %s, creep %s counts" % (r["step"], "n/a" if r["stiffness_worst_fall"] is None else "%.0f %%" % (100 * r["stiffness_worst_fall"]), r["creep_max_counts"]) for r in trial_rec["steps"]) or "no steps yet"
                crit += "; permanent set %s counts" % [r["set_counts"] for r in trial_rec["references"] if r.get("set_counts") is not None]
                crit += "; rise winding %s C housing %s C" % (None if rig.temp() is None or base_w is None else round(rig.temp() - base_w, 1), None if rig.housing() is None or base_h is None else round(rig.housing() - base_h, 1))
                rig.pdo3(0.0, 0.0); rig.idle()
                if not wait_go(name, a, crit): cond = "C8 stop.flag during the pause"; break
            # new session for the step: IDLE, previous-threshold check, limit change, zero-torque entry, table check
            rig.pdo3(0.0, 0.0); rig.hb(); rig.idle(); time.sleep(0.3)
            rig.expect_trip = None
            v_old, _ = read_trip(rig, 3)
            if abs(v_old - prev_trip) > 0.005:
                cond = "C6 SDO 0x254 reads %.3f A before the limit change, expected the previous %.3f A (reboot or lost limit)" % (v_old, prev_trip); break
            if hund != cur_hund:
                ack = set_limit(rig, a, hund); cur_hund = hund
                ph.add("limit_change", L=hund / 100.0, ack=ack)
            stream = Stream(rig); clamp = TorqueClamp(stream, max(iq, REF_IQ) * GEAR * KT); poll_ = StatusPoll(0x11, table)
            zero_hold(rig, 0.1)
            rig.nmt(0x11); time.sleep(0.05)
            zero_hold(rig, 0.5)
            med, vals = read_trip(rig, 3)
            ph.add("table_check", step=name, L=hund / 100.0, expected=table, read=round(med, 4))
            if abs(med - table) > 0.005:
                cond = "C6 SDO 0x254 reads %.3f A, the table says %.3f A for L = %.2f A" % (med, table, hund / 100.0); break
            prev_trip = table; rig.expect_trip = table; rig.a.iabort = 0.9 * table
            ref_out = fl(rig.sdo(0x060, 0.1))
            ph.add("zero_torque_reference", pos_out=ref_out, counts_rotor=rotor_counts(ref_out))
            ctx = Ctx(rig, a, stream, clamp, ft, poll_, ref_out, dirn, k)
            ft.clear()
            if os.path.exists("iqrule.txt"): os.remove("iqrule.txt")
            if prev_ref is None:      # reference hold before the first step of the trial (condition 10)
                cond, rec = hold(ctx, "reference_pre", 0.0, REF_IQ, 0.5, 3.0, mean_last=2.0)
                trial_rec["references"].append(dict(rec, which="pre"))
                if cond: break
                prev_ref = rec["mean_counts_last"]
                ph.add("reference_hold", which="pre", mean_counts=prev_ref)
            # arm the logger's iq rule from the end of the slew + settle (a dry run arms it at a demand of 0)
            open("iqrule.txt", "w").write(band_line(dirn * iq * k, a.iq_sigma, int(time.time() * 1000) + 1500, hund / 100.0))
            pi, pm, pk = previous_point(curve, iq) if prev_pt is None else prev_pt
            stiff = dict(iq_prev=pi, m_prev=pm, k_prev=pk) if name != "S0" else None
            ph.add("step_start", step=name, iq_demand=iq, L=hund / 100.0, torque_out=round(dirn * iq * GEAR * KT * k, 4), k_prev=pk)
            cond, rec = hold(ctx, name, REF_IQ, iq, 1.0, a.ramp_dwell, stiff=stiff, curve_s0=(curve, a.defl_margin) if name == "S0" else None)
            if os.path.exists("iqrule.txt"): os.remove("iqrule.txt")
            rec.update(step=name, limit_A=hund / 100.0, table_A=table)
            trial_rec["steps"].append(rec)
            pos_out = float("nan") if cond else fl(rig.sdo(0x060, 0.1))
            ph.add("step_end", photo_supply_now=True, pos_out=pos_out, **{kk: vv for kk, vv in rec.items() if kk != "abort"})
            print("\a  >>> step end %s: read / photograph the supply V and A now (and the IR spot on the ring housing near the output pin holes)" % name)
            if cond: break
            trial_rec["last_held"] = name
            m_last = rec["mean_counts_last"]
            if m_last is not None: prev_pt = (iq, m_last, None if abs(m_last - pm) < 4 else (iq - pi) / (m_last - pm))
            cond, rref = hold(ctx, "reference_post_" + name, iq, REF_IQ, 0.5, 3.0, mean_last=2.0)     # permanent set (condition 10)
            if cond: trial_rec["references"].append(dict(rref, which="post " + name)); break
            mref = rref["mean_counts_last"]; dset = None if (mref is None or prev_ref is None) else round(mref - prev_ref, 2)
            rref.update(which="post " + name, set_counts=dset); trial_rec["references"].append(rref)
            ph.add("reference_hold", which="post " + name, mean_counts=mref, set_counts=dset)
            if dset is not None and abs(dset) > 10 and not a.dry_ignore_speed:
                cond = "C10 permanent set %.1f counts after %s (limit 10): the next step is not allowed" % (dset, name); rref["abort"] = abort_action(stream, cond); break
            prev_ref = mref if mref is not None else prev_ref
        aborted = cond is not None
        if cond is None: cond = "C1 ceiling reached, not limited (last step %s)" % (todo[-1] if todo else "-")
        trial_rec["first_condition"] = cond
        trial_rec["abort"] = next((r.get("abort") for r in trial_rec["steps"] + trial_rec["references"] if r.get("abort")), None)
        print("TRIAL %d (%s end, host side %s): last held %s, first limiting condition: %s" % (trial, label, side, trial_rec["last_held"], cond))
        # unload angle: 5 s at zero torque only if nothing aborted (an aborted run never streams again), else IDLE and a read after 2 s
        if not aborted and stream is not None and not stream.stopped:
            t_un = time.time()
            while time.time() - t_un < 5.0:
                stream.pdo3(0.0, 0.0); stream.hb(); time.sleep(0.05)
        else:
            try: rig.idle()
            except Exception: pass
            time.sleep(2.0)
        pos_out = fl(rig.sdo(0x060, 0.2))
        trial_rec["unload_pos_out"] = pos_out; trial_rec["unload_counts_rotor"] = rotor_counts(pos_out) if pos_out == pos_out else None
        trial_rec["unload_minus_contact_counts"] = None if pos_out != pos_out else round((pos_out - c["pos_out"]) * GEAR / (2 * math.pi) * 4096 * dirn, 1)
        ph.add("unload", end=label, **{kk: vv for kk, vv in trial_rec.items() if kk.startswith("unload")})
        rig.idle(); results.append(trial_rec)
        json.dump(results, open("ramp_results.json", "w"), indent=1, default=str)
        if aborted: break
        if trial < len(ends) - 1: input("next trial is at the other end (%s): press Enter when ready (the script then waits for the cool-down to within 2 C) " % (labels[trial + 1] if trial + 1 < len(labels) else "?"))
    rig.idle()
    if os.path.exists("iqrule.txt"): os.remove("iqrule.txt")
    print("L is still %.2f A in RAM: power-cycle the board (a reboot returns 5 A) before anything else" % (cur_hund / 100.0))
    return 0
