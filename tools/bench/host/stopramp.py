"""OB-17 / OB-18 / OB-19 (D-FW-2026-11-01-24..26): the staged current ramp against the stop (T-2026-11-01-03, steps S1 to S4 of the library plan bench_test_plan_2026-11-01_stop_current_ramp.md, Chief Engineer review
D-KB-2026-11-01-15) and the 0x254 table check. Called from stoprun.py (`python stoprun.py ramp ...`, `python stoprun.py ltable ...`); same rig, same gates, same units rule (_out = host / output shaft, _rotor = rotor side).

ltable (OB-18)   For every live limit of the ramp table (0.5, 0.75, 1.0, 1.2, 1.5 A): IDLE, SWD limit change by the logger, TORQUE mode at ZERO torque for 0.6 s (the threshold in SDO 0x254 is only computed by a commutated tick,
                 so the board is energized at zero current demand, the same as the go/no-go primer of OB-11), read 0x254 five times, compare with 1.000, 1.125, 1.5, 1.8, 2.25 A, IDLE. No motion, no demand. --limit-file is the
                 output of the logger `runlog.cfg.tmpl` that is running (it performs the SWD write, see below). Writes ltable_result.json.
ramp (T-03)      Per trial one end of the travel (--ends +1,-1,... = host sign toward the stop; alternate the ends, each trial at one stop; --end-labels CW,CCW is what the Owner calls them). Approach at L = 0.5 A (velocity
                 only), then for each step S in --steps (default S1,S2,S3,S4): IDLE, 0x254 must still read the previous threshold (a reboot reads 0 or 7.317), SWD limit change at zero demand (logger), TORQUE mode at zero
                 torque 0.5 s, 0x254 must read the table value, slew the host torque over 1 s (20 steps of 50 ms; the firmware has NO torque slew in TORQUE mode, torque_target goes straight to the setpoint and the current
                 clamp, so the slew is the host's), dwell 20 s. At the end (or after an abort) release to zero, capture the unload angle (5 s at zero torque in TORQUE mode, else 2 s after IDLE), IDLE.
                 Table (demand iq / live limit L / expected 0x254): S0 0.35/0.5/1.000, S1 0.50/0.75/1.125, S2 0.65/1.0/1.500, S3 0.80/1.2/1.800, S4 1.00/1.5/2.250; host torque_out = dir x iq x 15 x 0.082
                 (0.43, 0.62, 0.80, 0.98, 1.23 Nm). Demand/L is 70, 66.7, 65, 66.7, 66.7 %.
Stop conditions (the first one that fires is recorded as C<n>; every one ends in NMT IDLE):
  C1 ceiling reached (S4 = 1.0 A; no step above it exists)      C2 winding 50 C / +15 C or housing 45 C / +10 C (Rig.snapshot)   C3 bus below 21.5 V (supply CC or UV) or above 25 V
  C4 rotor angle (relative to the zero-torque reference of the step) beyond the -01 up-curve at that torque + the -01 hysteresis + --defl-margin counts (default 10; --curve stiffness_curve.json is required)
  C5 speed: outside the edge window (the first 2 s of each step: 1 s slew + 1 s settle) any sample of 3 counts (2.09 rad/s) or more; inside the edge window a sample of 5 counts (3.5 rad/s) or more, or more than 0.5 s
     in total above 2 counts. Sampled over CAN at about 100 Hz (SDO 0x054); the SWD logger sees every sample (400/s) and its 1-/2-/3-count shares are the record.
  C6 any trip or error word, mode change, reboot, SDO 0x254 off the table, or the mean measured iq of the last 10 s (poll mean, SDO iq has a standard deviation of about 0.19 A per poll) outside 10 % of the demand
  C7 gearbox ceiling: 15 x 0.082 x I above half of the rated output torque in rating_nm.txt (the Owner's written value), the step is not run   C8 stop.flag or the supply switch.
Gates (not in --dry): release_stop.txt and release_T03.txt (dated Chief Engineer entries), rating_nm.txt (rated output torque in Nm, written Owner statement), --curve (the -01 stiffness curve and hysteresis as JSON
{"up": [[iq, counts], ...], "hyst": N}), step0_result.json of the stop (unpressed step 0 passed, both modes, under 2 h), HAND ON SUPPLY, the logger running at L = 0.5 A (first RLSTART row), SDO 0x254 = 1.000 A.
The limit change is done BY THE LOGGER (runlog.cfg.tmpl): a second OpenOCD cannot run while the logger holds the probe. The host writes limit_req.txt = "<nonce> <hundredths of an amp>" and waits for limit_ack.txt;
the logger accepts only 50 75 100 120 150 500 and only in DISABLED / IDLE, writes s_i_limit_base and s_cc.i_limit (the bus-policy code in the main loop sets s_cc.i_limit = s_i_limit_base x scale on every pass, so the base
is the value that counts; writing both avoids a transient mismatch) and reads them back.
--dry: every demand x 0, release files skipped, the stop conditions still run on the zero-demand data, the table check of 0x254 is enforced (it is a read), the limit changes ARE written (0.75 to 1.5 A at zero demand;
power-cycle the board afterwards: a reboot returns 5 A)."""
import json, os, re, sys, time, random, math, collections
import stoprun as S
from stoprun import GEAR, KT, Phases, Guard, approach, finish, poll, hold_loop, fl, recheck, rotor_counts

Q = 0.698
# name: (iq demand A, live limit L in hundredths of an amp, expected SDO 0x254 A)
STEPS = {"S0": (0.35, 50, 1.000), "S1": (0.50, 75, 1.125), "S2": (0.65, 100, 1.500), "S3": (0.80, 120, 1.800), "S4": (1.00, 150, 2.250)}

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
        rig.hb()
        if os.path.exists("limit_ack.txt"):
            txt = open("limit_ack.txt").read().strip()
            if "nonce=%s" % nonce in txt:
                if "LIMREFUSED" in txt: sys.exit("ABORT: the logger refused the limit change: %s" % txt)
                return txt
        time.sleep(0.1)
    sys.exit("ABORT: no acknowledgement from the logger for the limit change (is runlog.cfg.tmpl running with this directory as its working directory?)")

def zero_hold(rig, a, mode, secs, torque=True):
    """Zero-demand frames + heartbeat for secs."""
    t0 = time.time()
    while time.time() - t0 < secs:
        if torque: rig.pdo3(0.0, 0.0)
        else: rig.pdo2(0.0, 0.0)
        rig.hb(); time.sleep(0.05)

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
        zero_hold(rig, a, 0x11, 0.1)
        rig.nmt(0x11); time.sleep(0.05)
        zero_hold(rig, a, 0x11, 0.6)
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

def load_curve(a):
    if a.dry and not os.path.exists(a.curve):
        return dict(up=[[0.0, 0], [1.0, 40]], hyst=0, dry=True)
    try:
        c = json.load(open(a.curve)); assert c["up"] and "hyst" in c; return c
    except Exception as ex:
        sys.exit("--curve %s: %s (the -01 stiffness curve and hysteresis, set by dated entry)" % (a.curve, ex))

def curve_limit(c, iq, margin):
    pts = sorted(c["up"])
    if iq <= pts[0][0]: v = pts[0][1]
    elif iq >= pts[-1][0]: v = pts[-1][1] + (pts[-1][1] - pts[-2][1]) * (iq - pts[-1][0]) / max(1e-9, pts[-1][0] - pts[-2][0]) if len(pts) > 1 else pts[-1][1]
    else:
        for (x0, y0), (x1, y1) in zip(pts, pts[1:]):
            if x0 <= iq <= x1: v = y0 + (y1 - y0) * (iq - x0) / (x1 - x0); break
    return abs(v) + c["hyst"] + margin

def run_step(rig, a, ph, name, dirn, ref_out, curve, k):
    """One step: slew 1 s, dwell. Returns (condition or None, record dict)."""
    iq, hund, table = STEPS[name]
    demand_out = dirn * iq * GEAR * KT * k
    rec = dict(step=name, iq_demand=iq, limit_A=hund / 100.0, table_A=table, torque_out=round(demand_out, 4))
    a.iabort = 0.9 * table
    t_start = time.time(); next_pdo = 0.0; next_poll = 0.0
    n_cls = collections.Counter(); above2 = 0.0; last_t = t_start
    iqs = collections.deque(maxlen=50); vmax = 0.0
    defl_max = 0
    lim_counts = curve_limit(curve, iq, a.defl_margin)
    cond = None
    ph.add("step_start", step=name, iq_demand=iq, L=hund / 100.0, torque_out=round(demand_out, 4), defl_limit_counts=round(lim_counts, 1))
    while True:
        now = time.time(); el = now - t_start
        if el >= 1.0 + a.ramp_dwell: break
        if now >= next_pdo:
            frac = min(1.0, el / 1.0)
            rig.pdo3(0.0, demand_out * frac); rig.hb(); next_pdo = now + 0.05
        v = fl(rig.sdo(0x054, 0.01))
        if v == v:
            vr = abs(v) * GEAR; cls = int(round(vr / Q)); n_cls[min(cls, 5)] += 1; vmax = max(vmax, vr)
            dt = now - last_t
            edge = el < 2.0
            if not edge and cls >= 3 and not a.dry_ignore_speed: cond = "C5 speed: sample of %d counts (%.2f rad/s rotor) outside the edge window at %.1f s" % (cls, vr, el)
            if edge:
                if cls >= 5 and not a.dry_ignore_speed: cond = "C5 speed: sample of %d counts (%.2f rad/s) inside the edge window at %.1f s" % (cls, vr, el)
                if cls > 2: above2 += dt
                if above2 > 0.5 and not a.dry_ignore_speed: cond = "C5 speed: %.2f s above 2 counts inside the edge window" % above2
        last_t = now
        if cond: break
        if now >= next_poll:
            next_poll = now + 0.2
            why, r = rig.snapshot(0x11)
            if why:
                cond = "C2 winding/housing: " + why if ("winding" in why or "housing" in why) else ("C3 bus: " + why if why.startswith("bus") else "C8 stop.flag" if why == "stop.flag" else "C6 " + why)
                break
            iqs.append(r["iq"] * dirn)
            if k and el > 12.0 and len(iqs) >= 40:
                mean = sum(iqs) / len(iqs)
                if abs(mean - iq) > 0.10 * iq: cond = "C6 measured iq mean %.3f A (last %d polls) outside 10 %% of the %.2f A demand" % (mean, len(iqs), iq); break
            pos_out = fl(rig.sdo(0x060, 0.05))
            if pos_out == pos_out:
                defl = (pos_out - ref_out) * GEAR / (2 * math.pi) * 4096 * dirn
                defl_max = max(defl_max, defl)
                if defl > lim_counts and k: cond = "C4 deflection %.0f counts above the %.0f count limit (curve + hysteresis + margin) at %.1f s" % (defl, lim_counts, el); break
    rec.update(dwell_s=round(time.time() - t_start, 2), speed_counts={str(c): n_cls[c] for c in sorted(n_cls)}, vel_rotor_max=round(vmax, 3), above2_edge_s=round(above2, 3),
               iq_poll_mean=None if not iqs else round(sum(iqs) / len(iqs), 3), defl_max_counts=round(defl_max, 1), condition=cond)
    pos_out = fl(rig.sdo(0x060, 0.1))
    ph.add("step_end", photo_supply_now=True, pos_out=pos_out, counts_rotor=rotor_counts(pos_out), **rec)
    print("\a  >>> step end %s: read / photograph the supply V and A now (and the IR spot on the ring housing near the output pin holes)" % name)
    return cond, rec

def cmd_ramp(rig, a):
    steps = [s.strip() for s in a.steps.split(",") if s.strip()]
    for s in steps:
        if s not in STEPS: sys.exit("unknown step %s (S0..S4)" % s)
    ends = [int(x) for x in a.ends.split(",")]
    labels = a.end_labels.split(",") if a.end_labels else ["?"] * len(ends)
    k = 0.0 if a.dry else 1.0
    rating = None
    if not a.dry:
        for f in ("release_stop.txt", "release_T03.txt", "rating_nm.txt"):
            if not os.path.exists(f): sys.exit("%s missing (-03 is released by a dated Chief Engineer entry; rating_nm.txt = the Owner's written rated output torque in Nm)" % f)
        print("release -03:", open("release_T03.txt").read().strip()); rating = float(open("rating_nm.txt").read().split()[0])
        print("rated output torque %.2f Nm: ceiling %.3f A (half of it, stop condition C7)" % (rating, rating / 2.0 / (GEAR * KT)))
    curve = load_curve(a)
    a.dir = ends[0]
    S.preconditions(rig, a, True); S.gates(rig, a)
    if not a.dry: S.step0_gate_stop(a)
    if not a.limit_file or not os.path.exists(a.limit_file): sys.exit("--limit-file (the running logger's output) is required for the limit changes")
    ph = Phases(a); results = []; cur_hund = 50; prev_trip = 1.0
    rig.expect_trip = 1.0; rig.enforce_trip = True
    for trial, dirn in enumerate(ends):
        label = labels[trial] if trial < len(labels) else "?"
        g = Guard(a); t0 = time.time()
        a.dir = dirn
        a.approach_secs = max(a.approach_secs, 60.0)
        if cur_hund != 50:
            # every approach is made at L = 0.5 A (0x254 = 1.000 A): back to 0.5 A at zero demand first, confirmed by a zero-torque tick
            rig.pdo3(0.0, 0.0); rig.idle(); time.sleep(0.3)
            rig.expect_trip = None
            ack = set_limit(rig, a, 50); cur_hund = 50
            ph.add("limit_change", L=0.5, ack=ack, reason="back to 0.5 A for the approach")
            zero_hold(rig, a, 0x11, 0.1); rig.nmt(0x11); time.sleep(0.05); zero_hold(rig, a, 0x11, 0.6)
            med, vals = read_trip(rig, 3)
            rig.pdo3(0.0, 0.0); rig.idle(); time.sleep(0.3)
            if abs(med - 1.0) > 0.005: finish(rig, ph, "C6 SDO 0x254 reads %.3f A after returning to 0.5 A" % med, t0); break
            prev_trip = 1.0
        rig.expect_trip = 1.0
        why, c = approach(rig, a, ph, g)
        if why: finish(rig, ph, why, t0); break
        ph.add("end_of_travel", trial=trial, dir=dirn, host_position_side="high" if dirn > 0 else "low", label=label, contact_pos_out=c["pos_out"], contact_counts_rotor=c["counts_rotor"])
        trial_rec = dict(trial=trial, dir=dirn, end_label=label, host_position_side="high" if dirn > 0 else "low", contact_pos_out=c["pos_out"], steps=[], first_condition=None, last_held=None)
        cond = None
        for name in steps:
            iq, hund, table = STEPS[name]
            if rating is not None and iq * GEAR * KT > rating / 2.0 + 1e-9:
                cond = "C7 gearbox ceiling: %.2f Nm at %.2f A is above half of the rated %.2f Nm" % (iq * GEAR * KT, iq, rating); break
            rig.pdo3(0.0, 0.0); rig.hb(); rig.idle(); time.sleep(0.3)
            rig.expect_trip = None
            v_old, _ = read_trip(rig, 3)
            if abs(v_old - prev_trip) > 0.005:
                cond = "C6 SDO 0x254 reads %.3f A before the limit change, expected the previous %.3f A (reboot or lost limit)" % (v_old, prev_trip); break
            if hund != cur_hund:
                ack = set_limit(rig, a, hund); cur_hund = hund
                ph.add("limit_change", L=hund / 100.0, ack=ack)
            zero_hold(rig, a, 0x11, 0.1)
            rig.nmt(0x11); time.sleep(0.05)
            zero_hold(rig, a, 0x11, 0.5)
            med, vals = read_trip(rig, 3)
            ph.add("table_check", step=name, L=hund / 100.0, expected=table, read=round(med, 4))
            if abs(med - table) > 0.005:
                cond = "C6 SDO 0x254 reads %.3f A, the table says %.3f A for L = %.2f A" % (med, table, hund / 100.0); break
            prev_trip = table; rig.expect_trip = table
            ref_out = fl(rig.sdo(0x060, 0.1))
            ph.add("zero_torque_reference", pos_out=ref_out, counts_rotor=rotor_counts(ref_out))
            cond, rec = run_step(rig, a, ph, name, dirn, ref_out, curve, k)
            trial_rec["steps"].append(rec)
            if cond: break
            trial_rec["last_held"] = name
        if cond is None: cond = "C1 ceiling reached, not limited (last step %s)" % (steps[-1] if steps else "-")
        trial_rec["first_condition"] = cond
        print("TRIAL %d (%s end, host side %s): last held %s, first limiting condition: %s" % (trial, label, trial_rec["host_position_side"], trial_rec["last_held"], cond))
        # unload: zero torque 5 s if the board is still in TORQUE mode, else IDLE and a read after 2 s
        m = rig.sdo(0x010, 0.2)
        if m == 0x11 and not cond.startswith(("C2", "C3", "C6", "C8")):
            zero_hold(rig, a, 0x11, 5.0)
        else:
            rig.pdo3(0.0, 0.0); rig.idle(); time.sleep(2.0)
        pos_out = fl(rig.sdo(0x060, 0.2))
        trial_rec["unload_pos_out"] = pos_out; trial_rec["unload_counts_rotor"] = rotor_counts(pos_out) if pos_out == pos_out else None
        trial_rec["unload_minus_contact_counts"] = None if pos_out != pos_out else round((pos_out - c["pos_out"]) * GEAR / (2 * math.pi) * 4096 * dirn, 1)
        ph.add("unload", **{kk: vv for kk, vv in trial_rec.items() if kk.startswith("unload")}, end=label)
        rig.idle(); results.append(trial_rec)
        json.dump(results, open("ramp_results.json", "w"), indent=1)
        if cond.startswith(("C2", "C3", "C6", "C8")): break
        if trial < len(ends) - 1: input("next trial is at the other end (%s): press Enter when the winding and housing are back at their start temperature " % (labels[trial + 1] if trial + 1 < len(labels) else "?"))
    rig.idle()
    print("L is still %.2f A in RAM: power-cycle the board (a reboot returns 5 A) before anything else" % (cur_hund / 100.0))
    return 0
