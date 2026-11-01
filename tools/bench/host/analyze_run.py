"""Analysis for the -11 / -12 sessions (OB-08, D-FW-2026-11-01-17).
  analyze_run.py step0 <runlog output file> [--mode velocity|current] [--json step0_result.json]
      Step 0 (D-KB-2026-11-01-05): over the run the peak |tracked velocity| must be at most 2 encoder counts (1 count = 0.698 rad/s, 2 counts = 1.395 rad/s); any sample of 3 counts (2.09 rad/s)
      or more is a fail. Reads the SOAK RLALL / RLW rows of runlog.cfg.tmpl (counts by size over every sample read, about 400 to 1500 per second). Prints the count histogram, RMS, the number of
      2-count samples, the 3-count rule, the mode, and writes the JSON that run1112.py hold11 checks (pass flag + epoch).
  analyze_run.py hold11 <run_hold11_*.csv>
      -11 pass rule (plan, proposed): no error, mode stays TORQUE, 10 s window means of the measured iq within 10 % of 0.350 A after the first 5 s, no stall trip; prints the iq mean/std/min/max, the phase-current peak, the
      bus range, the temperature start/end/rise if a temp column exists. The temperature rise is recorded, not judged.
  analyze_run.py stall12 <stall12_results.json>
      -12 pass rule (plan, proposed): trip at 1.0 to 1.3 s from the demand, mode IDLE (1), error 0x400000, phase currents after the trip near zero (< 0.3 A), no power cut needed.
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

def step0(path, mode, out):
    allrow = None; wins = []
    for l in joined(path):
        if "SOAK RLALL" in l: allrow = kv(l)
        elif "SOAK RLW" in l: wins.append(kv(l))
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
    if secs < 55: print("  FAIL: the run is shorter than 60 s")
    print("  RESULT:", "PASS" if ok else "FAIL")
    if out:
        json.dump(dict(**{"pass": bool(ok)}, epoch=time.time(), mode=mode, peak=peak, rms=rms, n=n, n2=n2, n3p=n3p, secs=secs), open(out, "w"))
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

def stall12(path):
    res = json.load(open(path)); bad = 0
    for r in res:
        ok = r["trip_s"] is not None and 1.0 <= r["trip_s"] <= 1.3 and r["mode"] == 1 and r["error"] is not None and (r["error"] & 0x400000) and not r["power_cut"]
        aft = r.get("after") or {}
        small = all(abs(aft.get(k, 9)) < 0.3 for k in ("ia", "ib", "ic")) if aft else False
        ok = ok and small
        bad += 0 if ok else 1
        print(r, "->", "PASS" if ok else "FAIL")
    print("-12: %d of %d fail" % (bad, len(res)))
    return 1 if bad else 0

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
        sys.exit(step0(sys.argv[2], mode, out))
    elif c == "hold11": sys.exit(hold11(sys.argv[2]))
    elif c == "stall12": sys.exit(stall12(sys.argv[2]))
    elif c == "rl": rl(sys.argv[2])
