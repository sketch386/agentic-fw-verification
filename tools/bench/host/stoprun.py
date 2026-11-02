"""OB-13 / OB-14 / OB-15 (D-FW-2026-11-01-21, -22, -23): CAN host side of the hard-stop runs at the gearbox output (Owner's 90 degree fixture, D-KB-2026-11-01-10). USB-CAN on COM6, board 2 = device 1,
plain master image. Reuses the OB-08 / OB-11 rig (run1112.py): the 0.5 A limit by SWD, SDO 0x254 = 1.000 A go/no-go, the safety poll and the stop rules are the same code.

Commands (all from tools/bench/host; run `runlog.cfg.tmpl` in parallel with `-Elf <plain elf>` for the angle record, see below):
  approach   --dir +1|-1   first contact: VELOCITY mode (0x12), rotor speed --speed (default 0.8 rad/s rotor, never above 1.0) toward the stop, contact = mean |v| of 3 polls under 0.25 rad/s or 3-poll mean iq
                           at 0.40 A in the direction of travel (below the 0.45 A stall level). At contact the velocity target goes to 0, 1 s hold, then IDLE. Logs where the contact is (host position,
                           rotor counts).
  stiffness  --dir +-1     approach, then TORQUE mode (0x11): iq steps 0.05, 0.10 ... 0.35 A up and back down (--dwell 1.5 s each, iq = torque_out / (15 x 0.082)), rotor angle against torque
                           from the SWD logger rows (analyze_run.py stiffness). Never above 0.35 A (below the 0.45 A stall level). --hold-secs N lengthens the 0.35 A step on the way up to N s (the
                           0.35 A hold on the stop). Every step's phase-log row carries the CAN speed polls (vel_rotor_mean / max); the SWD rows give the 1-/2-/3-count shares per step in the analysis.
  backlash   --dir +-1     approach, then a slow reversal in VELOCITY mode: away from the stop at --bl-speed (default 0.35 rad/s rotor, 18 counts per 100 ms row; use runlog_rl.txt = 20 for 4 counts per
                           row), hold, back toward the stop (re-contact detected as above), IDLE. analyze_run.py backlash prints the angle / iq table around each reversal.
  armb       --dir +-1     -12 Arm B on the stop (revised timing, D-KB-2026-11-01-10): approach, hold at velocity 0, read the contact angle (gate against the stop's step 0 rest angle, --contact-tol counts),
                           POSITION mode (0x13) from the hold, entered at zero demand (target = measured), then the target = contact + dir x --pos-offset (default 0.0233 host rad = 0.35 rotor rad: the
                           model in ob12_model.py gives 95 % of the limit within 11 ms of contact and the velocity integrator keeps growing, so the demand is pinned at the limit; 0.2 host rad as in
                           the clamped Arm B would be 3 rotor rad). The reference for the 1.0 to 1.3 s is t_ref = first poll with iq >= 90 % of the limit (0.45 A) and rotor under 2 rad/s (the CAN
                           polls run at about 30 ms; analyze_run.py stall12 --runlog takes the iq target and the stall counter from the SWD rows). Host-side power cut (relay 2) at --cut-at 2.0 s
                           after the first demand if the board has not tripped. 3 trials via --trials, --between s (-1 = wait for the Owner).
  stop0 <velocity|current> --dir +-1   OB-15, step 0 ON THE STOP, UNPRESSED (D-KB-2026-11-01-12): velocity approach to contact (as `approach`), TORQUE mode ramp to 0.05 A toward the stop (0.01 A steps over
                           0.5 s, held 0.5 s), then release to zero demand in the mode under test (VELOCITY 0x12 or CURRENT 0x10), --secs 60 of capture (run the logger 66 s in parallel), IDLE. The rotor rests at the
                           contact side of the backlash. Judge with `analyze_run.py step0 <logger out> --mode velocity|current --clamped --clamp-id "stop, unpressed, <seating>"` (2-count pass / 3-count fail unchanged).
                           The pressed condition is covered by the stiffness steps and the 0.35 A hold (`stiffness --hold-secs`), where a 3-count sample also fails for -12 use.
  Final contact approach is VELOCITY only (0.8 rad/s rotor, never above 1.0). No command here makes a position move; position mode against the stop (armb) only after first contact is characterised.
Units (OB-15): variables and phase-log keys ending _out are output-shaft host units (rad, rad/s, Nm; x15 for torque), _rotor are rotor side (rad, rad/s, A, counts); the torque limit (0.4 Nm = 4.878 A) is rotor-side.
Phase log: stoprun_<cmd>_<timestamp>.json (epoch_ms of every phase and command) next to the CSV of run1112.Rig.

Gates (not in --dry): `release_stop.txt` (the dated Chief Engineer entry that releases stop-based runs: gearbox rating known, first-contact characterisation judged), the Owner types HAND ON SUPPLY
at the prompt, --limit-file (the logger output) reads 0.5 A, SDO 0x254 = 1.000 A before the run and before every mode request, gear 15. armb also needs step0_result.json (stop0 + analyze_run.py step0 ... --clamped
--clamp-id "stop, unpressed, <seating>") passed in both modes and under 2 h old, and the contact angle within --contact-tol counts (default 64, provisional, D-KB-2026-11-01-12: to be replaced by the measured backlash band plus a margin; the
step 0 is unpressed, the contact is pressed at up to 0.4 A). Abort rules on top of the run1112.Rig set (error word, mode, bus 21.5..25 V, phase current above --iabort 1.2 A, winding 60 C
or +20 C): speed 3-poll mean above --vmax (1.2 rad/s rotor) or any poll at 2.0 rad/s or more (the 3-count class) in approach / stiffness / backlash, 5-poll mean |iq| of --iq-stop (0.48 A) or more in approach and backlash, travel beyond
--max-defl rotor rad (default 0.6) from the start of the torque ramp, no contact within --approach-secs, stop.flag, run time.
--dry: every velocity, torque and position demand is multiplied by 0 (the rotor does not move, no contact is expected, the approach ends on its timeout after --dry-secs and the script carries on
as if it had touched), the release file and the prompt are skipped, and the 0x254 verdict is printed but not enforced. It checks the logging, the mode transitions and the timing path."""
import argparse, json, os, sys, time, math, datetime, collections
import run1112 as R
from hostguard import POLL_HZ
from run1112 import Rig, fl, recheck, preconditions

GEAR = 15.0
KT = 0.082
STALL_LEVEL_A = 0.45          # 90 % of the 0.5 A limit (the stall check qualifies a demand from there)
IQ_STEPS = [0.05, 0.10, 0.15, 0.20, 0.25, 0.30, 0.35]

def rotor_counts(pos_out):
    return int(round(pos_out * GEAR / (2 * math.pi) * 4096)) % 4096

def cdiff(a, b):
    d = (a - b) % 4096
    return d - 4096 if d > 2048 else d

class Phases:
    def __init__(self, a):
        self.a = a; self.rows = []
        self.path = os.path.join(a.out, "stoprun_%s_%s.json" % (a.cmd, datetime.datetime.now().strftime("%Y%m%d_%H%M%S")))
    def add(self, name, **kw):
        r = dict(epoch_ms=int(time.time() * 1000), phase=name, **kw); self.rows.append(r); print("  [%s]" % name, {k: v for k, v in kw.items()}); self.save()
    def save(self): json.dump(self.rows, open(self.path, "w"), indent=1)

class Guard:
    """Speed and current checks of the contact runs (on top of Rig.snapshot)."""
    def __init__(self, a, use_iq=True): self.a = a; self.use_iq = use_iq; self.v = collections.deque(maxlen=3); self.q = collections.deque(maxlen=5)
    def check(self, r, direction):
        a = self.a
        if r["vel_out"] != r["vel_out"] or r["iq"] != r["iq"]: return "no telemetry"
        vel_rotor = abs(r["vel_out"]) * GEAR
        self.v.append(vel_rotor)
        if vel_rotor >= 2.0 and not a.dry: return "speed %.2f rad/s rotor (3-count class)" % vel_rotor
        if len(self.v) == 3 and sum(self.v) / 3 > a.vmax and not a.dry: return "3-poll mean speed %.2f rad/s rotor above %.2f" % (sum(self.v) / 3, a.vmax)
        # a single iq poll over SDO has a standard deviation of about 0.19 A at zero demand (OB-11 dry runs): the check is on the mean of 5 polls and only where the demand is not fixed by the script
        self.q.append(abs(r["iq"]))
        if not a.dry and self.use_iq and len(self.q) == 5 and sum(self.q) / 5 >= a.iq_stop: return "5-poll mean |iq| %.3f A at the stall level" % (sum(self.q) / 5)
        return None

def gates(rig, a, armb=False):
    if a.dry: return
    if a.dir not in (1, -1): sys.exit("--dir +1 or -1 is required (host sign toward the stop)")
    if not os.path.exists("release_stop.txt"): sys.exit("release_stop.txt missing: stop-based runs are released by a dated Chief Engineer entry (gearbox rating known, first contact judged); put its ID in that file")
    print("release:", open("release_stop.txt").read().strip())
    if not a.temp_file: print("WARNING: no --temp-file, the winding temperature is not watched by the script")
    if input("Owner at the bench, hand on the supply switch, fixture free to move toward the stop? type HAND ON SUPPLY: ").strip() != "HAND ON SUPPLY": sys.exit("not confirmed")

def poll(rig, mode, guard, direction):
    why, r = rig.snapshot(mode)
    return why or guard.check(r, direction), r

def hold_loop(rig, a, mode, send, secs, guard, direction):
    """Send the demand + heartbeat every 50 ms and poll every 200 ms for secs; returns (why, last)."""
    t0 = time.time(); tp = 0.0; why = None; last = None
    while time.time() - t0 < secs:
        send(); rig.hb()
        if time.time() - tp >= 1.0 / POLL_HZ:
            tp = time.time(); why, last = poll(rig, mode, guard, direction)
            if why: break
        time.sleep(0.05)
    return why, last

def approach(rig, a, ph, guard):
    """VELOCITY mode toward the stop. Returns (why, contact dict or None)."""
    k = 0.0 if a.dry else 1.0
    speed_rotor = min(a.speed_rotor, 1.0)
    v_out = a.dir * speed_rotor / GEAR * k
    recheck(rig, a)
    rig.nmt(0x12); time.sleep(0.05)
    for _ in range(10): rig.pdo2(0.0, 0.0); rig.hb(); time.sleep(0.05)
    why, r0 = poll(rig, 0x12, guard, a.dir)
    if why: return why, None
    ph.add("approach_start", speed_rotor=round(speed_rotor * k, 3), v_out=round(v_out, 5))
    t0 = time.time(); tp = 0.0; vs = collections.deque(maxlen=3); qs = collections.deque(maxlen=3); last = r0
    tmax = a.dry_secs if a.dry else a.approach_secs
    while time.time() - t0 < tmax:
        rig.pdo2(0.0, v_out); rig.hb()
        if time.time() - tp >= 1.0 / POLL_HZ:
            tp = time.time(); why, last = poll(rig, 0x12, guard, a.dir)
            if why: return why, None
            vs.append(abs(last["vel_out"]) * GEAR); qs.append(last["iq"] * a.dir)
            iq_dir = sum(qs) / len(qs)
            if not a.dry and time.time() - t0 > 1.0 and ((len(vs) == 3 and sum(vs) / 3 < a.contact_v) or (len(qs) == 3 and iq_dir >= a.contact_iq)):
                ph.add("contact", iq_dir=round(iq_dir, 3), v_mean=round(sum(vs) / len(vs), 3), after_s=round(time.time() - t0, 2))
                break
        time.sleep(0.05)
    else:
        if not a.dry: return "no contact within %.0f s" % tmax, None
        ph.add("dry_no_contact", secs=tmax)
    # velocity target 0, hold 1 s, read the contact position
    why, last = hold_loop(rig, a, 0x12, lambda: rig.pdo2(0.0, 0.0), 1.0, guard, a.dir)
    if why: return why, None
    pos_out = fl(rig.sdo(0x060, 0.1))
    c = dict(pos_out=pos_out, counts_rotor=rotor_counts(pos_out), counts=rotor_counts(pos_out), iq=last["iq"] if last else None)
    ph.add("hold_at_contact", **c)
    return None, c

def finish(rig, ph, why, t0):
    rig.idle(); time.sleep(0.1)
    ph.add("end", reason=why or "completed", secs=round(time.time() - t0, 1)); print("end: %s" % (why or "completed"))

def cmd_approach(rig, a):
    preconditions(rig, a, True); gates(rig, a)
    ph = Phases(a); g = Guard(a); t0 = time.time()
    why, c = approach(rig, a, ph, g)
    finish(rig, ph, why, t0)

def cmd_stiffness(rig, a):
    preconditions(rig, a, True); gates(rig, a)
    ph = Phases(a); g = Guard(a); t0 = time.time()
    why, c = approach(rig, a, ph, g)
    if why: finish(rig, ph, why, t0); return
    g = Guard(a, use_iq=False)      # TORQUE steps: the demand is fixed by the script (0.35 A at most), the SDO iq is too noisy to judge it
    k = 0.0 if a.dry else 1.0
    cur = {"iq": 0.0}
    def torque_out(): rig.pdo3(0.0, a.dir * cur["iq"] * GEAR * KT * k)
    recheck(rig, a)
    rig.nmt(0x11); time.sleep(0.05)
    why, last = hold_loop(rig, a, 0x11, torque_out, 1.0, g, a.dir)
    if why: finish(rig, ph, why, t0); return
    ref_out = fl(rig.sdo(0x060, 0.1))
    ph.add("torque_zero_reference", pos_out=ref_out, counts=rotor_counts(ref_out))
    seq = IQ_STEPS + IQ_STEPS[-2::-1] + [0.0]
    for s in seq:
        cur["iq"] = s
        ph.add("step", iq_cmd=s, torque_out=round(a.dir * s * GEAR * KT * k, 4))
        t1 = time.time(); tp = 0.0; why = None; vpolls = []
        dwell = max(a.dwell, a.hold_secs) if (s == IQ_STEPS[-1] and seq.index(s) < len(IQ_STEPS)) else a.dwell
        while time.time() - t1 < dwell:
            torque_out(); rig.hb()
            if time.time() - tp >= 1.0 / POLL_HZ:
                tp = time.time(); why, last = poll(rig, 0x11, g, a.dir)
                if last is not None and last["vel_out"] == last["vel_out"]: vpolls.append(abs(last["vel_out"]) * GEAR)
                if why: break
                defl_rotor = abs(fl(rig.sdo(0x060, 0.05)) - ref_out) * GEAR
                if defl_rotor > a.max_defl_rotor and not a.dry: why = "travel %.3f rotor rad beyond the stiffness-test limit %.2f" % (defl_rotor, a.max_defl_rotor); break
            time.sleep(0.05)
        pos_out = fl(rig.sdo(0x060, 0.1))
        ph.add("step_end", iq_cmd=s, iq=None if last is None else last["iq"], pos_out=pos_out, counts=rotor_counts(pos_out), dwell_s=round(time.time() - t1, 2),
               vel_rotor_mean=None if not vpolls else round(sum(vpolls) / len(vpolls), 3), vel_rotor_max=None if not vpolls else round(max(vpolls), 3), vel_polls=len(vpolls))
        if why: break
    rig.pdo3(0.0, 0.0)
    finish(rig, ph, why, t0)

def cmd_stop0(rig, a):
    """Step 0 on the stop, unpressed (D-KB-2026-11-01-12): velocity approach, 0.05 A ramp, release to zero demand in the mode under test, capture."""
    preconditions(rig, a, True); gates(rig, a)
    ph = Phases(a); g = Guard(a); t0 = time.time()
    why, c = approach(rig, a, ph, g)
    if why: finish(rig, ph, why, t0); return
    k = 0.0 if a.dry else 1.0
    g = Guard(a, use_iq=False)
    cur = {"iq": 0.0}
    def torque_out(): rig.pdo3(0.0, a.dir * cur["iq"] * GEAR * KT * k)
    recheck(rig, a)
    rig.nmt(0x11); time.sleep(0.05)
    why, last = hold_loop(rig, a, 0x11, torque_out, 0.5, g, a.dir)
    for i in range(1, 6):
        if why: break
        cur["iq"] = 0.01 * i
        why, last = hold_loop(rig, a, 0x11, torque_out, 0.1, g, a.dir)
    if not why:
        ph.add("ramp_0p05A", torque_out=round(a.dir * 0.05 * GEAR * KT * k, 4))
        why, last = hold_loop(rig, a, 0x11, torque_out, 0.5, g, a.dir)
    if why: rig.pdo3(0.0, 0.0); finish(rig, ph, why, t0); return
    mode = {"velocity": 0x12, "current": 0x10}[a.mode]
    cur["iq"] = 0.0
    for _ in range(4): rig.pdo3(0.0, 0.0); rig.hb(); time.sleep(0.05)
    recheck(rig, a)
    rig.nmt(mode); time.sleep(0.05)
    ph.add("released_zero_demand", mode=a.mode, secs=a.secs)
    why, last = hold_loop(rig, a, mode, lambda: rig.pdo2(0.0, 0.0), a.secs, Guard(a, use_iq=False), a.dir)
    pos_out = fl(rig.sdo(0x060, 0.1))
    ph.add("rest_angle", pos_out=pos_out, counts_rotor=rotor_counts(pos_out))
    finish(rig, ph, why, t0)

def cmd_backlash(rig, a):
    preconditions(rig, a, True); gates(rig, a)
    ph = Phases(a); g = Guard(a); t0 = time.time()
    why, c = approach(rig, a, ph, g)
    if why: finish(rig, ph, why, t0); return
    k = 0.0 if a.dry else 1.0
    vel_out = a.bl_speed_rotor / GEAR * k
    for name, sign, secs in (("retreat", -1, a.bl_secs), ("pause", 0, 1.0), ("return", +1, a.bl_secs), ("pause2", 0, 1.0)):
        ph.add(name, v_out=round(sign * a.dir * vel_out, 5))
        if name == "return":
            # contact on the way back: same criterion, ends the phase early
            t1 = time.time(); tp = 0.0; vs = collections.deque(maxlen=3); qs = collections.deque(maxlen=3); why = None
            while time.time() - t1 < secs:
                rig.pdo2(0.0, a.dir * vel_out); rig.hb()
                if time.time() - tp >= 1.0 / POLL_HZ:
                    tp = time.time(); why, last = poll(rig, 0x12, g, a.dir)
                    if why: break
                    vs.append(abs(last["vel_out"]) * GEAR); qs.append(last["iq"] * a.dir)
                    if not a.dry and time.time() - t1 > 1.0 and ((len(vs) == 3 and sum(vs) / 3 < a.contact_v) or (len(qs) == 3 and sum(qs) / 3 >= a.contact_iq)):
                        ph.add("contact_on_return", iq_dir=round(sum(qs) / len(qs), 3)); break
                time.sleep(0.05)
        else:
            why, last = hold_loop(rig, a, 0x12, lambda s=sign: rig.pdo2(0.0, s * a.dir * vel_out), secs, g, a.dir)
        if why: break
    rig.pdo2(0.0, 0.0)
    finish(rig, ph, why, t0)

def cmd_armb(rig, a):
    preconditions(rig, a, True); gates(rig, a, True)
    if not a.dry:
        step0_gate_stop(a)
    ph = Phases(a); results = []; t00 = time.time(); k = 0.0 if a.dry else 1.0
    lim = 0.5
    for trial in range(a.trials):
        g = Guard(a); t0 = time.time()
        why, c = approach(rig, a, ph, g)
        if why: finish(rig, ph, why, t0); break
        if not a.dry:
            try: rest = json.load(open("step0_result.json"))["rest_angle"]
            except Exception: rest = None
            d = abs(cdiff(c["counts"], rest)) if rest is not None else None
            ph.add("contact_angle_gate", contact=c["counts"], step0_rest=rest, diff=d, tol=a.contact_tol)
            if d is None or d > a.contact_tol:
                finish(rig, ph, "contact angle %s counts differs from the step 0 rest angle %s by %s (tol %d)" % (c["counts"], rest, d, a.contact_tol), t0); break
        recheck(rig, a)
        rig.nmt(0x13); time.sleep(0.05)
        pos0_out = fl(rig.sdo(0x060, 0.1))
        for _ in range(10): rig.pdo2(pos0_out, 0.0); rig.hb(); time.sleep(0.05)       # entered at zero demand: target = measured
        why, r = poll(rig, 0x13, Guard(argparse.Namespace(dry=True, vmax=99)), a.dir)
        if why: finish(rig, ph, "not starting: " + why, t0); break
        target_out = pos0_out + a.dir * a.pos_offset_out * k
        t_dem = time.time(); t_ref = None; t_trip = None; tripped = None; cut = False
        ph.add("demand", target_out=round(target_out, 5), offset_out=round(a.dir * a.pos_offset_out * k, 5), offset_rotor=round(a.pos_offset_out * GEAR * k, 3))
        while time.time() - t_dem < a.cut_at + 1.0:
            rig.pdo2(target_out, 0.0); rig.hb()
            m = rig.sdo(0x010, 0.03)
            if m is not None and m != 0x13:
                e = rig.sdo(0x014); t_trip = time.time(); tripped = (t_trip - t_dem, m, e); break
            if t_ref is None:
                iq = fl(rig.sdo(0x0C0, 0.03)); vel_rotor = fl(rig.sdo(0x054, 0.03)) * GEAR
                if iq * a.dir >= 0.9 * lim and abs(vel_rotor) < 2.0: t_ref = time.time()
            if not cut and time.time() - t_dem >= a.cut_at and not a.dry:
                rig.cut_power(); cut = True; print("host-side power cut at %.2f s" % (time.time() - t_dem))
            if os.path.exists("stop.flag"): rig.idle(); print("stop.flag"); return
        row = dict(epoch_demand_ms=int(t_dem * 1000), epoch_ref_ms=None if t_ref is None else int(t_ref * 1000), epoch_trip_ms=None if t_trip is None else int(t_trip * 1000), arm="B", trial=trial, cycle=0,
                   trip_s=None if tripped is None else round(tripped[0], 3),
                   trip_s_from_ref=None if (tripped is None or t_ref is None) else round(t_trip - t_ref, 3),
                   ref_s_from_demand=None if t_ref is None else round(t_ref - t_dem, 3),
                   mode=None if tripped is None else tripped[1], error=None if tripped is None else tripped[2], power_cut=cut, contact_counts=c["counts"])
        if tripped:
            time.sleep(0.2); w, r = rig.snapshot(None)
            row["after"] = dict(ia=r["ia"], ib=r["ib"], ic=r["ic"], mode=r["mode"], error=r["error"])
        results.append(row); print(row); ph.add("trial_end", **{kk: vv for kk, vv in row.items() if kk not in ("after",)})
        json.dump(results, open("stall12_results.json", "w"), indent=1)
        rig.idle()
        if cut: print("power was cut; stopping"); return
        if trial < a.trials - 1:
            if a.between < 0: input("winding back at its starting temperature, fixture re-seated? press Enter for the next trial ")
            else: time.sleep(a.between)
    if a.dry: print("dry run: zero demand, no trip is expected; the logging, the approach timeout, the mode transitions and the timing path ran")

def step0_gate_stop(a):
    try:
        r = json.load(open("step0_result.json")); ms = r["modes"]
        if not (ms["velocity"]["pass"] and ms["current"]["pass"]): raise ValueError("a mode did not pass")
        if not r.get("clamped") or "stop" not in r.get("clamp_id", "").lower(): raise ValueError("step 0 was not run on the stop (analyze_run.py step0 ... --clamped --clamp-id \"stop, ...\")")
        if time.time() - min(ms["velocity"]["epoch"], ms["current"]["epoch"]) > 7200: raise ValueError("older than 2 h")
    except Exception as ex:
        sys.exit("step 0 gate (stop): %s" % ex)

def write_meta(rig, a):
    """OB-19: run metadata next to the CSV: image hash, config page state, supply / thermocouple channels, the physical configuration (photo, print material, infill, attachment) and the end of travel (per trial in the phase log)."""
    meta = dict(epoch_ms=int(time.time() * 1000), cmd=a.cmd, dry=a.dry, image_sha256=a.image_sha or "not given", sdo_0x24C_booted_on_defaults=rig.sdo(0x24C, 0.2), sdo_0x250_config_slot=rig.sdo(0x250, 0.2),
                gear_ratio=fl(rig.sdo(0x01C, 0.2)), print_material=a.print_material, infill=a.infill, photo=a.photo, fixture_attachment=a.attachment, note=a.note,
                winding_thermocouple_file=a.temp_file, housing_thermocouple_file=a.housing_file, supply_readback_file=a.supply_file,
                supply_readback="file" if a.supply_file else "none: photograph the supply display at each step end (the ramp prints a bell and a prompt line)",
                limits=dict(winding_abs=a.temp_abs, winding_rise=a.temp_rise, housing_abs=a.house_abs, housing_rise=a.house_rise), ends=a.ends, end_labels=a.end_labels)
    path = os.path.join(a.out, "stoprun_meta_%s_%s.json" % (a.cmd, datetime.datetime.now().strftime("%Y%m%d_%H%M%S")))
    json.dump(meta, open(path, "w"), indent=1); print("meta:", path)
    if not a.dry and (not a.image_sha or not a.print_material or not a.photo): print("WARNING: --image-sha, --print-material and --photo are empty in the run metadata")

def main():
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument("cmd", choices=["approach", "stiffness", "backlash", "armb", "stop0", "ramp", "ltable"])
    p.add_argument("mode", nargs="?", choices=["velocity", "current"], default="velocity"); p.add_argument("--secs", type=int, default=60)
    p.add_argument("--dir", type=int, choices=[1, -1], default=0); p.add_argument("--dry", action="store_true")
    p.add_argument("--port", default="COM6"); p.add_argument("--relay-port", default="COM5"); p.add_argument("--out", default=".")
    p.add_argument("--limit-file"); p.add_argument("--temp-file"); p.add_argument("--iabort", type=float, default=1.2)
    p.add_argument("--speed", type=float, default=0.8, dest="speed_rotor"); p.add_argument("--bl-speed", type=float, default=0.35, dest="bl_speed_rotor"); p.add_argument("--bl-secs", type=float, default=2.5, dest="bl_secs")
    p.add_argument("--contact-v", type=float, default=0.25, dest="contact_v"); p.add_argument("--contact-iq", type=float, default=0.40, dest="contact_iq")
    p.add_argument("--vmax", type=float, default=1.2); p.add_argument("--iq-stop", type=float, default=0.48, dest="iq_stop"); p.add_argument("--max-defl", type=float, default=0.6, dest="max_defl_rotor"); p.add_argument("--dwell", type=float, default=1.5); p.add_argument("--hold-secs", type=float, default=0.0, dest="hold_secs")
    p.add_argument("--approach-secs", type=float, default=40.0, dest="approach_secs"); p.add_argument("--dry-secs", type=float, default=3.0, dest="dry_secs")
    p.add_argument("--trials", type=int, default=3); p.add_argument("--between", type=float, default=-1); p.add_argument("--cut-at", type=float, default=2.0, dest="cut_at")
    p.add_argument("--pos-offset", type=float, default=0.0233, dest="pos_offset_out"); p.add_argument("--contact-tol", type=int, default=64, dest="contact_tol")
    p.add_argument("--steps", default="S1,S2,S3,S4"); p.add_argument("--iq-sigma", type=float, default=0.010, dest="iq_sigma", help="sigma of the 100 ms mean of the SWD iq (A); OB-29 measures it"); p.add_argument("--ramp-dwell", type=float, default=20.0, dest="ramp_dwell"); p.add_argument("--ends", default="+1"); p.add_argument("--end-labels", default="", dest="end_labels")
    p.add_argument("--curve", default="stiffness_curve.json"); p.add_argument("--defl-margin", type=float, default=10.0, dest="defl_margin"); p.add_argument("--dry-ignore-speed", action="store_true", dest="dry_ignore_speed")
    p.add_argument("--housing-file"); p.add_argument("--supply-file"); p.add_argument("--temp-abs", type=float, default=50.0, dest="temp_abs"); p.add_argument("--temp-rise", type=float, default=15.0, dest="temp_rise")
    p.add_argument("--house-abs", type=float, default=45.0, dest="house_abs"); p.add_argument("--house-rise", type=float, default=10.0, dest="house_rise")
    p.add_argument("--print-material", default=""); p.add_argument("--infill", default=""); p.add_argument("--photo", default=""); p.add_argument("--attachment", default=""); p.add_argument("--image-sha", default=""); p.add_argument("--note", default="")
    a = p.parse_args()
    if a.speed_rotor > 1.0: sys.exit("--speed above 1.0 rad/s rotor at contact is not allowed (D-KB-2026-11-01-10)")
    if a.cmd == "stiffness" and a.dry: a.dry_secs = min(a.dry_secs, 3.0)
    if a.cmd == "ramp": a.dir = int(a.ends.split(",")[0])
    if not a.dry and a.cmd != "ltable":
        if a.dir not in (1, -1): sys.exit("--dir +1 or -1 is required (host sign toward the stop)")
        if not os.path.exists("release_stop.txt"): sys.exit("release_stop.txt missing: stop-based runs are released by a dated Chief Engineer entry (gearbox rating known, first contact judged); put its ID in that file")
    rig = Rig(a)
    try:
        write_meta(rig, a)
        if a.cmd in ("ramp", "ltable"):
            import stopramp
            sys.exit({"ramp": stopramp.cmd_ramp, "ltable": stopramp.cmd_ltable}[a.cmd](rig, a))
        {"approach": cmd_approach, "stiffness": cmd_stiffness, "backlash": cmd_backlash, "armb": cmd_armb, "stop0": cmd_stop0}[a.cmd](rig, a)
    finally:
        rig.close()

if __name__ == "__main__":
    main()
