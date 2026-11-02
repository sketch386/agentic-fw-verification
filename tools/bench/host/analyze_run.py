"""Analysis for the -11 / -12 sessions (OB-08, D-FW-2026-11-01-17).
  analyze_run.py step0 <runlog output file> [--mode velocity|current] [--json step0_result.json]
      Step 0 (D-KB-2026-11-01-05): over the run the peak |tracked velocity| must be at most 2 encoder counts (1 count = 0.698 rad/s, 2 counts = 1.395 rad/s); any sample of 3 counts (2.09 rad/s)
      or more is a fail. Reads the SOAK RLALL / RLW rows of runlog.cfg.tmpl (counts by size over every sample read, about 400 to 1500 per second). Prints the count histogram, RMS, the number of
      2-count samples, the 3-count rule, the mode, and writes the JSON that run1112.py hold11 checks (pass flag + epoch).
      OB-11 additions (D-KB-2026-11-01-08): also prints and stores the raw rest angle (counts) and the share of non-zero counts of every step 0. `--clamped` marks a run on the clamped rotor at the -11 / -12 clamp
      position; without it the result is stored as supporting evidence only (clamped false) and the run gate of run1112.py refuses it. `--clamp-id <text>` is stored. step0_result.json keeps both modes
      (velocity, current) and the rest angle; the 2-count share is recorded, not judged. Repeat both modes after the clamp is re-seated.
      OB-15: `--phases <stoprun_stop0_*.json>` judges only the zero-demand capture (0.5 s after the release to the end of the 60 s), cut out of the 250 ms RLW windows (put 250 in runlog_win.txt),
      and takes the rest angle from the rows of that capture; the unpressed step 0 on the stop (stoprun.py stop0) must be judged this way.
      OB-14 (stop, D-KB-2026-11-01-10): the step 0 on the stop is the same command with `--clamped --clamp-id "stop, <seating>"`; it also prints the count histogram (0/1/2/3+ shares) and, from the
      100 ms rows of the same file, the raw rest angle (median) and the angle histogram around it (counts relative to the median, how often each value occurred), and stores both. The 2-count / 3-count
      rule is unchanged.
  analyze_run.py hold11 <run_hold11_*.csv>
      -11 pass rule (plan, proposed): no error, mode stays TORQUE, 10 s window means of the measured iq within 10 % of 0.350 A after the first 5 s, no stall trip; prints the iq mean/std/min/max, the phase-current peak, the
      bus range, the temperature start/end/rise if a temp column exists. The temperature rise is recorded, not judged.
  analyze_run.py stall12 <stall12_results.json> [--runlog <runlog output made with runlog_win.txt = 250>]
      OB-11: with the runlog, each trial also gets the share of 2-count and 3-count samples over its interval (RLW windows of 250 ms from the demand to the trip, whole windows, so about 0.25 s coarse) and the
      stall-design statement: the 1-in-9 condition (D-FW-2026-11-01-15): the trip is lost when 1 tick in 9 (11.1 %) or more is above the speed threshold (2.0 rad/s, the 3-count class); a sample share at or
      above 11.1 % in the 3-count class is flagged.
      OB-14: when a trial has `epoch_ref_ms` / `trip_s_from_ref` (stoprun.py armb) the 1.0 to 1.3 s window is judged from t_ref (iq >= 90 % of the limit and rotor under 2 rad/s), the time from the demand is printed too.
      -12 pass rule (plan, proposed): trip at 1.0 to 1.3 s from the demand (clamped) or from t_ref (stop), mode IDLE (1), error 0x400000, phase currents after the trip near zero (< 0.3 A), no power cut needed.
  analyze_run.py stiffness <stoprun_stiffness_*.json> <runlog output>   (OB-13) : per iq step the median rotor angle (raw counts, relative to the zero-torque reference), the measured iq, the deflection in counts,
      up and down, the hysteresis, and a least-squares stiffness (rotor Nm/rad from Kt x iq_measured against angle, and x15^2 at the output) over the steps from 0.10 A up.
  analyze_run.py backlash <stoprun_backlash_*.json> <runlog output>   (OB-13) : table of rows around each reversal (time since the command, angle relative to the contact, iq target / measured, speed) and an
      ESTIMATE of the band: angle between the iq zero crossing and the point where iq reaches its steady retreat value (run the logger with runlog_rl.txt = 20 for 4 counts per row at 0.35 rad/s).
      Descriptive only, nothing is judged; the Chief Engineer reads the table.
  analyze_run.py rl <runlog output file>  : timeline of the stall counter and speed from the 100 ms rows (first row at or above 1000 ticks, trip row), for aligning with the CAN-side log by epoch_ms.
"""
import json, re, sys, time, csv, statistics

Q = 0.698

def joined(path):
    """OpenOCD wraps long output lines; rejoin any continuation (a line that does not start with SOAK)."""
    nl = chr(10)
    txt = open(path, errors="ignore").read().replace(chr(13), "")
    return re.sub(nl + "(?=[^S" + nl + "])", "", txt).split(nl)

def kv(line):
    return {k: v for k, v in re.findall(r"(\w+)=([^,\s]+)", line)}

def step0(path, mode, out, clamped=False, clamp_id="", phases=None):
    allrow = None; wins = []; start = {}
    for l in joined(path):
        if "SOAK RLALL" in l: allrow = kv(l)
        elif "SOAK RLW" in l: wins.append(kv(l))
        elif "SOAK RLSTART" in l: start = kv(l)
    cap = None
    if phases:
        # OB-15: step 0 on the stop is judged over the zero-demand capture only (from 0.5 s after the release to the rest_angle phase), cut out of the 250 ms RLW windows
        # (runlog_win.txt = 250), not over the whole logger run that includes the approach and the 0.05 A ramp
        ph = json.load(open(phases))
        t0 = next((p["epoch_ms"] for p in ph if p["phase"] == "released_zero_demand"), None)
        t1 = next((p["epoch_ms"] for p in ph if p["phase"] == "rest_angle"), None)
        if t0 is None or t1 is None: sys.exit("%s has no released_zero_demand / rest_angle phase: the capture did not complete" % phases)
        t0 += 500
        win = int(start.get("win_ms", "10000"))
        ww = []
        for l in joined(path):
            if "SOAK RLW" in l:
                e = int(l.split(",")[1]); d = kv(l)
                if e - win >= t0 and e <= t1 + 50: ww.append((e, d))
        if not ww: sys.exit("no RLW windows inside the capture: run the logger with runlog_win.txt = 250")
        tn = sum(int(d["n"]) for e, d in ww)
        allrow = dict(n=tn, n0=sum(int(d["n0"]) for e, d in ww), n1=sum(int(d["n1"]) for e, d in ww), n2=sum(int(d["n2"]) for e, d in ww), n3p=sum(int(d["n3p"]) for e, d in ww),
                      peak=max(float(d["peak"]) for e, d in ww), rms=(sum(float(d["rms"]) ** 2 * int(d["n"]) for e, d in ww) / tn) ** 0.5,
                      secs=int(round((ww[-1][0] - (ww[0][0] - win)) / 1000.0)))
        cap = (t0, t1)
        rows_cap = [l.strip().split(",") for l in joined(path) if l.startswith("SOAK RL,")]
        rr = []
        for f in rows_cap:
            try:
                if len(f) > 16 and t0 <= int(f[1]) <= t1: rr.append(int(f[16]))
            except ValueError: pass
        if rr: start = dict(start, raw=str(sorted(rr)[len(rr) // 2]))
        wins = [d for e, d in ww]
    if not allrow:
        sys.exit("no SOAK RLALL row in %s (the logger did not finish)" % path)
    n = int(allrow["n"]); n0, n1, n2, n3p = (int(allrow[k]) for k in ("n0", "n1", "n2", "n3p"))
    peak = float(allrow["peak"]); rms = float(allrow["rms"]); secs = int(allrow["secs"])
    peak_counts = peak / Q
    ok = (n3p == 0) and peak <= 2 * Q + 0.05 and secs >= 55
    print("step 0, mode %s: %d s, %d samples" % (mode, secs, n))
    print("  counts: 0: %d (%.1f %%)  1: %d (%.1f %%)  2: %d (%.4f %%)  3 or more: %d" % (n0, 100 * n0 / n, n1, 100 * n1 / n, n2, 100 * n2 / n, n3p))
    print("  peak |v| %.3f rad/s (%.2f counts), RMS %.3f rad/s, 2-count samples %d, 3-count samples %d" % (peak, peak_counts, rms, n2, n3p))
    print("  mode_end %s err_end %s; windows: %s" % (allrow.get("mode_end"), allrow.get("err_end"), ", ".join("%s" % w.get("peak") for w in wins)))
    nonzero = (n1 + n2 + n3p) / n
    rest = int(start["raw"]) if "raw" in start else None
    print("  rest angle (raw count at the start) %s, end %s, largest excursion %s..%s counts; share of non-zero counts %.2f %% (recorded, 2-count share not judged); %s" % (
          rest, allrow.get("raw_end"), allrow.get("raw_dmin"), allrow.get("raw_dmax"), 100 * nonzero, "CLAMPED run" if clamped else "NOT clamped: supporting evidence only, the run gate refuses it"))
    raws = []
    for l in joined(path):
        if l.startswith("SOAK RL,"):
            f = l.strip().split(",")
            if len(f) > 16:
                try:
                    if cap is None or cap[0] <= int(f[1]) <= cap[1]: raws.append(int(f[16]))
                except ValueError: pass
    angle = None
    if raws:
        med = sorted(raws)[len(raws) // 2]
        rel = [((r - med + 2048) % 4096) - 2048 for r in raws]
        hist = {}
        for r in rel: hist[r] = hist.get(r, 0) + 1
        angle = dict(median=med, rows=len(raws), hist={str(k): hist[k] for k in sorted(hist)})
        print("  rest angle from %d rows (100 ms): median %d, histogram of (raw - median) in counts: %s" % (len(raws), med, ", ".join("%+d:%d" % (k, hist[k]) for k in sorted(hist))))
    if secs < 55: print("  FAIL: the run is shorter than 60 s")
    print("  RESULT:", "PASS" if ok else "FAIL")
    if out:
        try: prev = json.load(open(out))
        except Exception: prev = {}
        modes = prev.get("modes", {}) if prev.get("clamped") == bool(clamped) and prev.get("rest_angle") == rest else {}
        modes[mode] = {"angle": angle, "pass": bool(ok), "epoch": time.time(), "peak": peak, "rms": rms, "n": n, "n1": n1, "n2": n2, "n3p": n3p, "secs": secs, "nonzero_share": nonzero}
        json.dump({"clamped": bool(clamped), "clamp_id": clamp_id, "rest_angle": rest, "modes": modes}, open(out, "w"), indent=1)
    return 0 if ok else 1

def hold11(path):
    rows = list(csv.DictReader(open(path)))
    if not rows: sys.exit("empty log")
    def col(c):
        out = []
        for r in rows:
            try: out.append(float(r[c]))
            except (ValueError, TypeError, KeyError): pass
        return out
    t = col("t_s"); t0 = t[0]
    sel = [r for r in rows if float(r["t_s"]) - t0 >= 5.0]
    iq = [float(r["iq"]) for r in sel]
    errs = {r["error"] for r in rows}; modes = {r["mode"] for r in rows}
    ph = max(max(abs(float(r["ia"])), abs(float(r["ib"])), abs(float(r["ic"]))) for r in rows)
    bus = col("bus")
    print("-11 hold: %d polls over %.0f s; modes %s; error words %s" % (len(rows), t[-1] - t0, modes, errs))
    if iq:
        m = statistics.mean(iq); sd = statistics.pstdev(iq)
        print("  iq (single SDO polls, noisy: the dry run at zero demand shows std 0.19 A) mean %.4f A  std %.4f  min %.4f  max %.4f" % (m, sd, min(iq), max(iq)))
        wm = []
        for k in range(int((t[-1] - t0 - 5.0) // 10)):
            w = [float(r["iq"]) for r in sel if 10 * k <= float(r["t_s"]) - t0 - 5.0 < 10 * (k + 1)]
            if w: wm.append(statistics.mean(w))
        print("  iq mean per 10 s window: %s  (target 0.350, 10 %% band 0.315 to 0.385 on the window means)" % ", ".join("%.3f" % x for x in wm))
        inband = bool(wm) and all(0.315 <= x <= 0.385 for x in wm)
    else:
        inband = False
    print("  phase current peak %.3f A, bus %.2f to %.2f V" % (ph, min(bus), max(bus)))
    tmp = col("temp")
    if tmp: print("  winding temperature start %.1f end %.1f rise %.1f C (recorded, not judged)" % (tmp[0], tmp[-1], tmp[-1] - tmp[0]))
    ok = errs <= {"0x0", "0x400"} and modes == {"17"} and inband
    print("  RESULT:", "PASS" if ok else "FAIL (or incomplete)")
    return 0 if ok else 1

def stall12(path, runlog=None):
    res = json.load(open(path)); bad = 0
    wins = []
    if runlog:
        for l in joined(runlog):
            if "SOAK RLW" in l:
                f = l.split(",")[1]; d = kv(l); d["epoch"] = int(f); wins.append(d)
    print("Stall design note: the trip is lost when 1 tick in 9 (11.1 %) or more is above the speed threshold (2.0 rad/s, the 3-count class); 2-count samples (1.395 rad/s) are below it and count as stopped.")
    for r in res:
        if wins and r.get("epoch_demand_ms") and r.get("epoch_trip_ms"):
            sel = [w for w in wins if (r.get("epoch_ref_ms") or r["epoch_demand_ms"]) <= w["epoch"] <= r["epoch_trip_ms"] + 300]
            tn = sum(int(w["n"]) for w in sel)
            if tn:
                s2 = sum(int(w["n2"]) for w in sel) / tn; s3 = sum(int(w["n3p"]) for w in sel) / tn; s1 = sum(int(w["n1"]) for w in sel) / tn
                r["rates"] = dict(windows=len(sel), samples=tn, one_count=round(s1, 5), two_count=round(s2, 5), three_count_plus=round(s3, 5), one_in_nine_flag=s3 >= 1 / 9)
                print("  trial arm %s trial %s cycle %s: %d windows, %d samples: 1-count %.3f %%, 2-count %.3f %%, 3-count or more %.3f %% (bound 11.1 %%)%s" % (
                      r["arm"], r["trial"], r["cycle"], len(sel), tn, 100 * s1, 100 * s2, 100 * s3, "  <- FLAG: the trip could have been defeated" if s3 >= 1 / 9 else ""))
    for r in res:
        ts = r.get("trip_s_from_ref") if r.get("epoch_ref_ms") else r["trip_s"]
        if r.get("epoch_ref_ms"): print("  trial %s: demand to t_ref %.3f s, t_ref to trip %s s, demand to trip %s s" % (r["trial"], r.get("ref_s_from_demand") or -1, r.get("trip_s_from_ref"), r["trip_s"]))
        ok = ts is not None and 1.0 <= ts <= 1.3 and r["mode"] == 1 and r["error"] is not None and (r["error"] & 0x400000) and not r["power_cut"]
        aft = r.get("after") or {}
        small = all(abs(aft.get(k, 9)) < 0.3 for k in ("ia", "ib", "ic")) if aft else False
        ok = ok and small
        bad += 0 if ok else 1
        print(r, "->", "PASS" if ok else "FAIL")
    print("-12: %d of %d fail" % (bad, len(res)))
    return 1 if bad else 0

def rlrows(path):
    out = []
    for l in joined(path):
        if not l.startswith("SOAK RL,"): continue
        f = l.strip().split(",")
        if len(f) < 17: continue
        try: out.append(dict(epoch=int(f[1]), v=float(f[3]), iqt=float(f[4]), iq=float(f[5]), err=f[12], mode=f[13], raw=int(f[16])))
        except ValueError: pass
    return out

def cdiff(a, b):
    return ((a - b + 2048) % 4096) - 2048

def med(x): x = sorted(x); return x[len(x) // 2]

def stiffness(phases_path, runlog):
    ph = json.load(open(phases_path)); rows = rlrows(runlog)
    if not rows: sys.exit("no SOAK RL rows in %s" % runlog)
    ref_e = next((p["epoch_ms"] for p in ph if p["phase"] == "torque_zero_reference"), None)
    if ref_e is None: sys.exit("no torque_zero_reference phase: the run did not get to the torque ramp")
    z = [r["raw"] for r in rows if ref_e - 600 <= r["epoch"] <= ref_e]
    if not z: sys.exit("no logger rows at the zero-torque reference (start the logger before the run)")
    ref = med(z); print("zero-torque reference: %d counts (%d rows)" % (ref, len(z)))
    steps = [p for p in ph if p["phase"] == "step"]; ends = [p for p in ph if p["phase"] == "step_end"]
    table = []
    for i, st in enumerate(steps):
        if i >= len(ends): break
        e0, e1 = st["epoch_ms"] + 700, ends[i]["epoch_ms"]
        sel = [r for r in rows if e0 <= r["epoch"] <= e1]
        if not sel: continue
        d = med([cdiff(r["raw"], ref) for r in sel]); iq = med([r["iq"] for r in sel])
        cls = [int(min(3, round(abs(r["v"]) / Q))) for r in sel]   # speed class in encoder counts (0, 1, 2, 3 = 3 or more) of the logger rows
        sh = [100.0 * cls.count(c) / len(cls) for c in range(4)]
        table.append(dict(i=i, iq_cmd=st["iq_cmd"], iq_meas=round(iq, 3), defl_counts=d, rows=len(sel), up=(i < len(IQ)), v_shares=sh, v_mean=sum(abs(r["v"]) for r in sel) / len(sel),
                          v_max=max(abs(r["v"]) for r in sel), can_v_max=ends[i].get("vel_rotor_max")))
    print("  step  iq_cmd  iq_meas  deflection(counts)  rows  direction   speed in counts 0/1/2/3+ (% of rows)   mean/max |v| rad/s   CAN max")
    for t in table:
        print("  %3d  %6.2f  %7.3f  %18d  %4d  %-9s  %5.1f/%5.1f/%5.1f/%5.1f   %.3f / %.3f   %s%s" % (t["i"], t["iq_cmd"], t["iq_meas"], t["defl_counts"], t["rows"], "up" if t["up"] else "down",
              *t["v_shares"], t["v_mean"], t["v_max"], t["can_v_max"], "   <- 3-count sample while pressed (fails for -12 use)" if t["v_shares"][3] > 0 and t["iq_cmd"] > 0 else ""))
    for lab, sel in (("up", [t for t in table if t["up"] and t["iq_cmd"] >= 0.1]), ("down", [t for t in table if not t["up"] and t["iq_cmd"] >= 0.1])):
        if len(sel) >= 3:
            x = [t["defl_counts"] * 2 * 3.14159265 / 4096 for t in sel]; y = [0.082 * t["iq_meas"] for t in sel]
            if max(x) != min(x):
                m, b = statistics.linear_regression(x, y)
                print("  %s: stiffness %.3f Nm/rad at the rotor, %.1f Nm/rad (%.0f Nm/deg) at the output (x15^2), %d points" % (lab, m, m * 225, m * 225 * 3.14159265 / 180, len(sel)))
    pairs = [(a, b) for a in table if a["up"] for b in table if (not b["up"]) and abs(a["iq_cmd"] - b["iq_cmd"]) < 1e-6]
    for a, b in pairs: print("  hysteresis at iq %.2f A: up %d, down %d counts (difference %d)" % (a["iq_cmd"], a["defl_counts"], b["defl_counts"], b["defl_counts"] - a["defl_counts"]))
    return 0

IQ = [0.05, 0.10, 0.15, 0.20, 0.25, 0.30, 0.35]

def backlash(phases_path, runlog):
    ph = json.load(open(phases_path)); rows = rlrows(runlog)
    if not rows: sys.exit("no SOAK RL rows in %s" % runlog)
    c = next((p for p in ph if p["phase"] == "hold_at_contact"), None)
    if c is None: sys.exit("no hold_at_contact phase")
    base = [r["raw"] for r in rows if c["epoch_ms"] <= r["epoch"] <= c["epoch_ms"] + 900]
    if not base: sys.exit("no logger rows at the contact hold")
    ref = med(base); print("contact reference (median of %d rows during the hold): %d counts" % (len(base), ref))
    names = [p["phase"] for p in ph]
    for nm in ("retreat", "return"):
        p0 = next((p for p in ph if p["phase"] == nm), None)
        if p0 is None: print(nm, ": phase not reached"); continue
        nxt = [p for p in ph if p["epoch_ms"] > p0["epoch_ms"] and p["phase"] != nm]
        e1 = nxt[0]["epoch_ms"] if nxt else p0["epoch_ms"] + 3000
        sel = [r for r in rows if p0["epoch_ms"] <= r["epoch"] <= e1]
        print("%s (v_out %s, %d rows): t_s  rel_counts  iq_target  iq_meas  v_rotor" % (nm, p0.get("v_out", p0.get("v_host")), len(sel)))
        for r in sel: print("   %6.2f %8d %9.3f %8.3f %8.3f" % ((r["epoch"] - p0["epoch_ms"]) / 1000.0, cdiff(r["raw"], ref), r["iqt"], r["iq"], r["v"]))
        if nm == "retreat" and len(sel) > 8:
            pre = med([r["iq"] for r in rows if p0["epoch_ms"] - 800 <= r["epoch"] < p0["epoch_ms"]] or [0.0])
            sg = 1 if pre >= 0 else -1
            zi = next((i for i, r in enumerate(sel) if r["iq"] * sg <= 0.0), None)
            steady = med([r["iq"] for r in sel[-5:]])
            if zi is not None and abs(steady) > 0.02:
                ei = next((i for i in range(zi, len(sel)) if abs(sel[i]["iq"] - steady) <= 0.15 * abs(steady)), None)
                if ei is not None:
                    step = max(abs(cdiff(sel[j + 1]["raw"], sel[j]["raw"])) for j in range(len(sel) - 1))
                    print("  resolution: up to %d counts between rows (rows are %d ms apart; the estimate is good to about +-2 rows)" % (step, (sel[1]["epoch"] - sel[0]["epoch"])))
                    print("  ESTIMATE of the band: iq crosses zero at %+d counts, reaches its steady retreat value %.3f A (+-15 %%) at %+d counts: %d counts rotor = %.2f deg rotor = %.3f deg at the output (not judged)" % (
                          cdiff(sel[zi]["raw"], ref), steady, cdiff(sel[ei]["raw"], ref), abs(cdiff(sel[ei]["raw"], sel[zi]["raw"])), abs(cdiff(sel[ei]["raw"], sel[zi]["raw"])) * 360 / 4096, abs(cdiff(sel[ei]["raw"], sel[zi]["raw"])) * 360 / 4096 / 15))
    return 0

def rl(path):
    first = trip = None
    for l in joined(path):
        if not l.startswith("SOAK RL,"): continue
        f = l.strip().split(",")
        st = int(f[10]); err = f[12]
        if first is None and st >= 1000: first = (f[1], f[2], st)
        if trip is None and err.lower() not in ("0x0", "0x400"): trip = (f[1], f[2], err, f[13])
    print("stall counter first at or above 1000 ticks: epoch/t_ms/ticks", first); print("first error row: epoch/t_ms/error/mode", trip)

if __name__ == "__main__":
    c = sys.argv[1]
    if c == "step0":
        mode = sys.argv[sys.argv.index("--mode") + 1] if "--mode" in sys.argv else "velocity"
        out = sys.argv[sys.argv.index("--json") + 1] if "--json" in sys.argv else "step0_result.json"
        cid = sys.argv[sys.argv.index("--clamp-id") + 1] if "--clamp-id" in sys.argv else ""
        ph = sys.argv[sys.argv.index("--phases") + 1] if "--phases" in sys.argv else None
        sys.exit(step0(sys.argv[2], mode, out, "--clamped" in sys.argv, cid, ph))
    elif c == "hold11": sys.exit(hold11(sys.argv[2]))
    elif c == "stall12": sys.exit(stall12(sys.argv[2], sys.argv[sys.argv.index("--runlog") + 1] if "--runlog" in sys.argv else None))
    elif c == "stiffness": sys.exit(stiffness(sys.argv[2], sys.argv[3]))
    elif c == "backlash": sys.exit(backlash(sys.argv[2], sys.argv[3]))
    elif c == "rl": rl(sys.argv[2])
