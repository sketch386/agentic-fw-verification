"""OB-31 (D-FW-2026-11-01-37): breakaway pulse ladder for the COUPLED actuator at mid-travel (Chief Engineer D-KB-2026-11-02-04: free-rotor data cannot set the coupled breakaway). CAN host side, board 2 = device 1,
plain master image, SWD logger running in the same directory (it performs the live-limit change and records the iq).

    python ladder.py run --limit-file <logger out> [--rungs a,b,c] [--n 3] [--all-rungs] [--image-sha ...]      live (gated)
    python ladder.py run --dry ...                                                                              every demand x 0 (limit changes ARE done, power-cycle afterwards)
    python ladder.py analyze ladder_result_<ts>.json [--runlog <logger out>]                                    table per rung and direction, breakaway estimate, peak iq

Rungs (iq demand for 30 ms / live limit L / SDO 0x254 that must read before the rung): a 0.35 A / 0.50 A / 1.000 A, b 0.50 A / 0.75 A / 1.125 A, c 0.65 A / 1.00 A / 1.500 A (host torque = iq x 15 x 0.082 = 0.43, 0.62, 0.80 Nm).
Per rung: IDLE, SWD limit change by the logger (limit_req.txt / limit_ack.txt), zero-torque TORQUE entry 0.6 s, SDO 0x254 median of 3 must equal the rung's value (else NO-GO, nothing is pulsed), then `--n` pulses in each
direction, alternating + and - (net travel about zero; the pulses only run where the Owner placed the output, at mid-travel), each pulse: new Stream and TorqueClamp (demand + 2 %), 0x254 re-read before the mode request,
TORQUE mode, 0.3 s zero torque, position read (SDO 0x060), 30 ms at the demand streamed every 10 ms, abort action (zero torque twice, IDLE, stream stopped), position read 100 ms after the pulse end, then a 0.9 s rest and a second read
(recorded only). Thresholds (Chief Engineer D-KB-2026-11-02-09, OB-33): motion = net settled displacement of 0.1 deg output (17 counts) or more IN THE PULSE DIRECTION, angle 100 ms after minus angle before; it is evaluated on the second
and later pulses of a same-direction series (per rung and direction; the first pulse of each series only conditions the contact, so --n is at least 2); a rung moved when every evaluated pulse moved. The ladder stops at the first rung
that moved (--all-rungs runs the rest); it stops with a recorded result 'NO MOTION' after the last rung if nothing moved ('if 0.65 A shows no motion, stop and the Chief Engineer decides'). Abort without motion is a result, not a failure.
Stop rules: a single pulse moving the output more than 1.0 deg (about 171 counts), net drift from the start beyond 3 deg, any error word, mode other than IDLE after the abort action, 0x254 mismatch (reboot or lost limit), bus outside
21.5..25 V, stop.flag. Start check (before any prompt): a usable FRESH hand map (--map endmap.json from endmap.py analyze: map_ok, start_ready, SDO 0x060 within --start-tol host rad of the map's last position, i.e. the same power
session and the output not moved since the mapping), the start within 5 deg output of the hand-map mid-point (middle of the two outermost holds) and at least 25 deg output from either extreme; otherwise REFUSED.
Gates (not in --dry): release_ladder.txt (dated Chief Engineer entry), the Owner types OUTPUT MID-TRAVEL then HAND ON SUPPLY (output placed by hand at mid-travel, hands and clothing clear), --limit-file.
--dry-map-from-current (with --dry) uses a synthetic map centred on the current position.
After the ladder the SWD limit stays at the last rung's value: set it back with setlimit.cfg.tmpl -Arg 50 (no power cycle needed). The ladder moves the output by up to 3 deg: the -00 run's own start check (0.01 host rad = 0.57 deg of the
map's last position) will refuse and ask for a new hand map. Writes ladder_result_<ts>.json."""
import argparse, datetime, json, math, os, statistics, sys, time
import run1112 as R
from run1112 import Rig, fl, recheck
from hostguard import Stream, TorqueClamp, TorqueLimitExceeded, abort_action, StreamStopped
import stopramp as SR

GEAR, KT = 15.0, 0.082
DEG = math.pi / 180.0
RUNGS = {"a": (0.35, 50, 1.000), "b": (0.50, 75, 1.125), "c": (0.65, 100, 1.500)}
PULSE_MS = 30
MOVED_DEG = 0.1                  # output deg = 17 rotor counts (OB-33, D-KB-2026-11-02-09)
READ_AFTER_S = 0.1               # the angle after the pulse is read this long after the pulse end
MAX_PULSE_DEG, MAX_NET_DEG = 1.0, 3.0
START_MID_DEG, START_END_DEG = 5.0, 25.0
MIN_N = 2                        # pulses per direction and rung: the first of a series is not evaluated

def now_ms(): return int(time.time() * 1000)

def load_map(a, pos0):
    if a.dry and getattr(a, "dry_map_from_current", False):
        h = 45.0 * DEG
        return dict(map_ok=True, start_ready=True, last_pos_host_rad=pos0, ends=dict(low=dict(pos_host_rad=pos0 - h + 0.05, extreme_pos_host_rad=pos0 - h), high=dict(pos_host_rad=pos0 + h - 0.05, extreme_pos_host_rad=pos0 + h))), True
    try:
        m = json.load(open(a.map))
        for k in ("low", "high"):
            float(m["ends"][k]["pos_host_rad"]); float(m["ends"][k]["extreme_pos_host_rad"])
        float(m["last_pos_host_rad"])
    except Exception as ex:
        sys.exit("--map %s: %s (write it with endmap.py analyze from the fresh hand map, same power session)" % (a.map, ex))
    return m, False

def start_check(m, pos0, tol, dry_synthetic=False):
    """Returns (problem or None, numbers). OB-33: usable fresh map, same session, within 5 deg of the mid-point, 25 deg or more from either extreme."""
    e = m["ends"]; mid = 0.5 * (float(e["low"]["pos_host_rad"]) + float(e["high"]["pos_host_rad"]))
    ex = sorted((float(e["low"]["extreme_pos_host_rad"]), float(e["high"]["extreme_pos_host_rad"])))
    d_mid = abs(pos0 - mid) / DEG; d_end = min(pos0 - ex[0], ex[1] - pos0) / DEG
    nums = dict(mid_host_rad=round(mid, 5), start_host_rad=round(pos0, 5), from_mid_deg_out=round(d_mid, 2), from_nearest_extreme_deg_out=round(d_end, 2), map_last_pos=m.get("last_pos_host_rad"))
    if not m.get("map_ok"): return "the hand map is not usable (map_ok false): %s" % m.get("messages"), nums
    if not m.get("start_ready"): return "the hand map does not end at rest inside the window (start_ready false): make a fresh hand map", nums
    if not dry_synthetic and abs(pos0 - float(m["last_pos_host_rad"])) > tol: return "SDO 0x060 = %.5f differs from the map's last position %.5f by more than %.3f host rad: the output was moved since the mapping or the board rebooted: make a fresh hand map" % (pos0, float(m["last_pos_host_rad"]), tol), nums
    if d_mid > START_MID_DEG: return "the start is %.1f deg output from the hand-map mid-point (limit %.0f deg): place the output at mid-travel and remap" % (d_mid, START_MID_DEG), nums
    if d_end < START_END_DEG: return "the start is %.1f deg output from the nearest extreme (minimum %.0f deg)" % (d_end, START_END_DEG), nums
    return None, nums

def read_pos(rig):
    vals = [fl(rig.sdo(0x060, 0.1)) for _ in range(3)]
    vals = [v for v in vals if v == v]
    return statistics.median(vals) if vals else float("nan")

def pulse(rig, a, rung, iq, sign, k, series_idx=1):
    st = Stream(rig); demand_out = iq * GEAR * KT; clamp = TorqueClamp(st, demand_out)
    recheck(rig, a)
    rig.nmt(0x11); time.sleep(0.02)
    t = time.time()
    while time.time() - t < 0.3: st.pdo3(0.0, 0.0); st.hb(); time.sleep(0.02)
    why, r = rig.snapshot(0x11)
    if why: return dict(error="pre-pulse snapshot: " + why)
    p0 = read_pos(rig); t_pulse = now_ms(); t_end = time.time() + PULSE_MS / 1000.0
    while time.time() < t_end:
        clamp.send(sign * demand_out * k); st.hb(); time.sleep(0.01)
    ab = abort_action(st, "ladder pulse end")
    time.sleep(max(0.0, t_end + READ_AFTER_S - time.time()))
    p1 = read_pos(rig); t_read = time.time() - t_end
    time.sleep(0.9)
    p2 = read_pos(rig); mode = rig.sdo(0x010, 0.2); err = rig.sdo(0x014, 0.2)
    disp = (p1 - p0) * sign / DEG
    return dict(rung=rung, iq=iq, sign=sign, series_idx=series_idx, evaluated=series_idx >= 1, epoch_pulse_ms=t_pulse, epoch_trigger_ms=int(ab["t_trigger"] * 1000), pos_before=p0, pos_after=p1, pos_settled=p2, read_after_s=round(t_read, 3),
                disp_deg_out=round(disp, 3), disp_counts_rotor=round((p1 - p0) * sign * GEAR * 4096 / (2 * math.pi), 1), disp_settled_deg_out=round((p2 - p0) * sign / DEG, 3), moved=bool(disp >= MOVED_DEG and k),
                mode_after=mode, error_after=err, clamp_max_sent_out=clamp.max_sent, dry=not k)

def cmd_run(rig, a):
    k = 0.0 if a.dry else 1.0
    rungs = [x.strip() for x in a.rungs.split(",") if x.strip()]
    for x in rungs:
        if x not in RUNGS: sys.exit("unknown rung %s" % x)
    m = rig.sdo(0x010, 0.5); e = rig.sdo(0x014)
    if m is None or m > 1 or (e & ~0x400): sys.exit("mode/error not clean at the start: %s %s" % (m, e))
    if abs(fl(rig.sdo(0x01C)) - 15.0) > 1e-3: sys.exit("gear ratio is not 15")
    if not a.limit_file or not os.path.exists(a.limit_file): sys.exit("--limit-file (the running logger's output) is required: the logger performs the SWD limit change")
    if a.n < MIN_N: sys.exit("--n %d: at least %d pulses per direction and rung (the first of a series is not evaluated)" % (a.n, MIN_N))
    pos0 = read_pos(rig); m, synthetic = load_map(a, pos0)
    problem, nums = start_check(m, pos0, getattr(a, "start_tol", 0.01), dry_synthetic=synthetic)
    print("start check: %s" % nums)
    if problem: sys.exit("REFUSED: " + problem)
    if not a.dry:
        if not os.path.exists("release_ladder.txt"): sys.exit("release_ladder.txt missing: the ladder is released by a dated Chief Engineer entry")
        print("release ladder:", open("release_ladder.txt").read().strip())
        if input("Output placed BY HAND at mid-travel, hands and clothing clear of the flange and tab? type OUTPUT MID-TRAVEL: ").strip() != "OUTPUT MID-TRAVEL": sys.exit("not confirmed")
        if input("Hand on the supply switch, eye protection on? type HAND ON SUPPLY: ").strip() != "HAND ON SUPPLY": sys.exit("not confirmed")
    start = read_pos(rig); res = dict(started_epoch_ms=now_ms(), dry=a.dry, image_sha256=a.image_sha or "not given", pulse_ms=PULSE_MS, rungs=[], start_pos=start, stop_reason=None, start_check=nums, map=a.map if not synthetic else "synthetic", thresholds=dict(moved_deg=MOVED_DEG, read_after_s=READ_AFTER_S, max_pulse_deg=MAX_PULSE_DEG, max_net_deg=MAX_NET_DEG))
    net = 0.0
    try:
        for name in rungs:
            iq, hund, table = RUNGS[name]
            rig.nmt(0x01); time.sleep(0.3)
            ack = SR.set_limit(rig, a, hund)
            a.expect_trip = table; a.limit_a = hund / 100.0; rig.expect_trip = table
            SR.zero_hold(rig, 0.1); rig.nmt(0x11); time.sleep(0.05); SR.zero_hold(rig, 0.6)
            med, vals = SR.read_trip(rig, 3)
            rig.pdo3(0.0, 0.0); rig.idle(); time.sleep(0.3)
            print("rung %s: L %.2f A, SDO 0x254 reads %.4f A (required %.3f A)" % (name, hund / 100.0, med, table))
            rec = dict(rung=name, iq=iq, limit_A=hund / 100.0, table_A=table, read_0x254=round(med, 4), ack=ack, pulses=[])
            res["rungs"].append(rec)
            if abs(med - table) > 0.005: res["stop_reason"] = "NO-GO: 0x254 reads %.4f A at rung %s, expected %.3f A (limit lost or board rebooted)" % (med, name, table); break
            for i in range(a.n * 2):
                sign = 1.0 if i % 2 == 0 else -1.0
                if os.path.exists("stop.flag"): res["stop_reason"] = "stop.flag"; break
                try: p = pulse(rig, a, name, iq, sign, k, series_idx=i // 2)
                except TorqueLimitExceeded as ex: p = dict(error="PDO clamp: %s" % ex)
                rec["pulses"].append(p); print("   %s" % {kk: p.get(kk) for kk in ("sign", "disp_deg_out", "moved", "error")})
                if p.get("error"): res["stop_reason"] = p["error"]; break
                if p["mode_after"] != 1 or (p["error_after"] & ~0x400): res["stop_reason"] = "mode %s error %s after the abort action" % (p["mode_after"], p["error_after"]); break
                net = (p["pos_after"] - start) / DEG
                if abs(p["disp_deg_out"]) > MAX_PULSE_DEG: res["stop_reason"] = "a single pulse moved the output %.2f deg (limit %.1f deg)" % (p["disp_deg_out"], MAX_PULSE_DEG); break
                if abs(net) > MAX_NET_DEG: res["stop_reason"] = "net drift %.2f deg beyond %.0f deg" % (net, MAX_NET_DEG); break
            if res["stop_reason"]: break
            ev = [p for p in rec["pulses"] if p["evaluated"]]
            mv = [p["moved"] for p in ev]
            rec["evaluated_pulses"] = len(ev); rec["moved_pulses"] = sum(mv); rec["all_moved"] = bool(mv) and all(mv)
            if rec["all_moved"] and not a.all_rungs and not a.dry: res["stop_reason"] = "rung %s moved the output in every pulse, both directions: breakaway found, higher rungs not run" % name; break
        else:
            if not a.dry and not any(r.get("moved_pulses") for r in res["rungs"]): res["stop_reason"] = "NO MOTION at any rung (highest %s): stop, the Chief Engineer decides" % rungs[-1]
    finally:
        rig.nmt(0x01)
        res["ended_epoch_ms"] = now_ms(); res["end_pos"] = read_pos(rig)
        path = "ladder_result_%s.json" % datetime.datetime.now().strftime("%Y%m%d_%H%M%S")
        json.dump(res, open(path, "w"), indent=1, default=str); print("result:", path, "| stop reason:", res["stop_reason"])
        print("The SWD limit now reads the last rung's value: set it back with setlimit.cfg.tmpl -Arg 50. The output may have moved: make the -00 hand map after this.")
    return 0

def iq_rows(path):
    import gzip
    op = gzip.open(path, "rt", errors="ignore") if path.endswith(".gz") else open(path, errors="ignore")
    rows = []
    for line in op:
        if line.startswith("SOAK IQ,"):
            f = line.strip().split(",")
            try: rows.append((int(f[1]), float(f[3]), float(f[4])))
            except (ValueError, IndexError): pass
    return rows

def cmd_analyze(path, runlog=None):
    res = json.load(open(path)); rows = iq_rows(runlog) if runlog else []
    print("ladder%s: start %.5f host rad, end %.5f, stop reason: %s" % (" (dry)" if res.get("dry") else "", res.get("start_pos", float("nan")), res.get("end_pos", float("nan")), res.get("stop_reason")))
    first = None
    for r in res["rungs"]:
        print(" rung %s  iq %.2f A  L %.2f A  0x254 %.4f (table %.3f)" % (r["rung"], r["iq"], r["limit_A"], r["read_0x254"], r["table_A"]))
        for sgn in (1.0, -1.0):
            ps = [p for p in r["pulses"] if p.get("sign") == sgn and "disp_deg_out" in p]
            if not ps: continue
            pk = None
            if rows:
                pk = max((max(abs(x[2]) for x in rows if p["epoch_pulse_ms"] + 5 <= x[0] <= p["epoch_trigger_ms"]) for p in ps if any(p["epoch_pulse_ms"] + 5 <= x[0] <= p["epoch_trigger_ms"] for x in rows)), default=None)
            print("   %s: %d pulses (%d evaluated), moved %d of the evaluated, displacement %s deg, peak iq row %s" % ("+" if sgn > 0 else "-", len(ps), sum(1 for p in ps if p.get("evaluated", True)), sum(1 for p in ps if p["moved"] and p.get("evaluated", True)), [p["disp_deg_out"] for p in ps], None if pk is None else round(pk, 3)))
        if first is None and r.get("all_moved"): first = r["rung"]
    print("BREAKAWAY: lowest rung where every evaluated pulse (second and later of a series) in both directions moved the output: %s" % (first or "none in this run"))

def main():
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument("cmd", choices=["run", "analyze"]); p.add_argument("file", nargs="?"); p.add_argument("--dry", action="store_true"); p.add_argument("--rungs", default="a,b,c"); p.add_argument("--n", type=int, default=3)
    p.add_argument("--all-rungs", action="store_true", dest="all_rungs"); p.add_argument("--limit-file"); p.add_argument("--runlog"); p.add_argument("--image-sha", default="", dest="image_sha")
    p.add_argument("--map", default="endmap.json"); p.add_argument("--start-tol", type=float, default=0.01, dest="start_tol"); p.add_argument("--dry-map-from-current", action="store_true", dest="dry_map_from_current")
    p.add_argument("--port", default="COM6"); p.add_argument("--relay-port", default="COM5"); p.add_argument("--out", default="."); p.add_argument("--temp-file"); p.add_argument("--housing-file"); p.add_argument("--supply-file")
    a = p.parse_args()
    if a.cmd == "analyze": cmd_analyze(a.file, a.runlog); return
    a.iabort = 1.2; a.cmd = "ladder"; a.temp_abs, a.temp_rise, a.house_abs, a.house_rise = 50.0, 15.0, 45.0, 10.0
    rig = Rig(a)
    try: sys.exit(cmd_run(rig, a))
    finally:
        try: rig.idle()
        except Exception: pass
        rig.csv.close()

if __name__ == "__main__":
    main()
