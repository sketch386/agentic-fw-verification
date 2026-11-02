"""OB-27 (D-FW-2026-11-01-34): analysis of a free-travel run (T-2026-11-01-00, freetravel.py): iq versus angle (friction baseline for -01 and -03), cycle-to-cycle repeatability, tracking error, return to the start, temperature
rise and the proposed pass criteria of plan Rev 4.

    python analyze_freetravel.py run --ticks freetravel_ticks_<ts>.csv --result freetravel_result_<ts>.json --runlog <SWD logger output with runlog_rl.txt = 20> [--bin 100] [--out freetravel_analysis.json] [--csv iq_vs_angle.csv]
    python analyze_freetravel.py selftest

Inputs: the tick CSV (every 10 ms: setpoint, sent, measured position host rad, rotor velocity, tracking error rotor rad, stage and segment names), the result JSON (stage returns, worst values, temperatures, abort
condition) and the SWD logger output of runlog.cfg.tmpl (`SOAK RL` rows every 20 ms with the measured iq, the iq target, the rotor speed and the raw AS5600 count; start the logger before the run with
`echo 20 > runlog_rl.txt`, `-Arg` = run time + 30 s, the plain elf).
iq versus angle: the raw count of the logger rows is unwrapped to rotor counts relative to the first row; rows are cut into the motion segments of the tick CSV (stage / segment label, in time) and binned by angle
(--bin counts, default 100 = 8.8 deg rotor = 0.59 deg output) separately for the positive and the negative direction of motion (sign of the rotor speed, rows with |speed| under 0.3 rad/s are the holds and are reported
apart). Per bin: the mean of the measured iq, sign-corrected so that friction is positive (iq x direction). Repeatability = for every bin and direction visited in at least two cycles of the same stage, the spread
(max - min) of the per-cycle bin means; reported as the RMS and the maximum over bins, and as a share of the median |iq|. The first full-window stage (T3, 3 cycles) is the reference; others are printed too.
Pass criteria (Proposed in the plan, the Chief Engineer judges): no abort; peak iq under 0.35 A (the largest mean of 200 ms of |iq| is the figure; the largest single row is reported with it); every cycle returns to the
first centre arrival within 10 counts; winding rise at most +5 C."""
import argparse, csv, gzip, json, math, statistics, sys, collections

def _open(path): return gzip.open(path, "rt", errors="ignore") if path.endswith(".gz") else open(path, errors="ignore")

DEG = math.pi / 180.0
GEAR = 15.0

def parse_runlog(path):
    rows = []
    for line in _open(path):
        if not line.startswith("SOAK RL,"): continue
        f = line.strip()[8:].split(",")
        if len(f) < 16: continue
        try: rows.append(dict(epoch=int(f[0]) / 1000.0, v=float(f[2]), iqt=float(f[3]), iqm=float(f[4]), raw=int(f[15]) & 0xFFF))
        except ValueError: pass
    if len(rows) < 20: sys.exit("%s: fewer than 20 SOAK RL rows (start the logger with runlog_rl.txt = 20)" % path)
    c = 0; prev = rows[0]["raw"]
    for r in rows:
        d = (r["raw"] - prev) % 4096
        if d > 2048: d -= 4096
        c += d; r["counts"] = c; prev = r["raw"]
    return rows

def parse_ticks(path):
    out = []
    for r in csv.DictReader(_open(path)):
        out.append(dict(epoch=int(r["epoch_ms"]) / 1000.0, stage=r["stage"], seg=r["seg"], pos=float(r["pos_h"]), sent=float(r["sent_h"]), vel=float(r["vel_rotor"]), err=float(r["err_rotor"])))
    return out

def segments(ticks):
    """[(stage, seg label, t0, t1)] in order of appearance."""
    segs = []; cur = None
    for t in ticks:
        key = (t["stage"], t["seg"])
        if cur is None or cur[0] != key: cur = [key, t["epoch"], t["epoch"]]; segs.append(cur)
        cur[2] = t["epoch"]
    return [(k[0], k[1], a, b) for k, a, b in segs]

def analyze(ticks_path, result_path, runlog_path, binw=100, out_json=None, out_csv=None, quiet=False):
    ticks = parse_ticks(ticks_path); res = json.load(open(result_path)); rl = parse_runlog(runlog_path)
    out = dict(ticks=len(ticks), runlog_rows=len(rl), condition=res.get("condition"), dry=res.get("dry"))
    # tracking error and speed per stage
    st = collections.defaultdict(list)
    for t in ticks: st[t["stage"]].append(t)
    out["tracking"] = {s: dict(max_err_rotor=round(max(x["err"] for x in v), 4), rms_err_rotor=round(math.sqrt(statistics.mean(x["err"] ** 2 for x in v)), 4), max_speed_rotor=round(max(abs(x["vel"]) for x in v), 3)) for s, v in st.items() if s not in ("entry", "")}
    # iq vs angle
    segs = [s for s in segments(ticks) if s[1] and s[1].split("_")[0] in STAGE_NAMES]
    tbl = collections.defaultdict(lambda: collections.defaultdict(dict))        # (stage, dir) -> (bin) -> {cycle: [iq]}
    holds = []; used = 0; i0 = 0
    for stage, label, a, b in segs:
        cyc = int(label.split("_")[1][1:]) if "_c" in label else 0
        rows = [r for r in rl if a <= r["epoch"] <= b]
        for r in rows:
            if abs(r["v"]) < 0.3: holds.append(r["iqm"]); continue
            d = 1 if r["v"] > 0 else -1
            tbl[(stage, d)][int(math.floor(r["counts"] / binw))].setdefault(cyc, []).append(r["iqm"] * d); used += 1
    out["rows_in_motion"] = used; out["hold_iq_mean"] = round(statistics.mean(holds), 4) if holds else None; out["hold_iq_sd"] = round(statistics.pstdev(holds), 4) if len(holds) > 2 else None
    prof = []; rep = {}
    for (stage, d), bins in sorted(tbl.items()):
        spreads = []; meds = []
        for bn, cyc in sorted(bins.items()):
            means = {c: statistics.mean(v) for c, v in cyc.items() if len(v) >= 3}
            if not means: continue
            m = statistics.mean(means.values()); meds.append(abs(m))
            prof.append(dict(stage=stage, dir=d, bin_counts=bn * binw, iq_friction_A=round(m, 4), cycles=len(means)))
            if len(means) >= 2: spreads.append(max(means.values()) - min(means.values()))
        if meds:
            rep["%s%+d" % (stage, d)] = dict(bins=len(meds), median_abs_iq=round(statistics.median(meds), 4), peak_iq=round(max(p["iq_friction_A"] for p in prof if p["stage"] == stage and p["dir"] == d), 4),
                                              bins_with_repeats=len(spreads), spread_rms=round(math.sqrt(statistics.mean(x * x for x in spreads)), 4) if spreads else None, spread_max=round(max(spreads), 4) if spreads else None,
                                              spread_share_of_median=round(math.sqrt(statistics.mean(x * x for x in spreads)) / max(1e-9, statistics.median(meds)), 3) if spreads else None)
    out["repeatability"] = rep
    if out_csv:
        with open(out_csv, "w", newline="") as f:
            w = csv.writer(f); w.writerow(["stage", "dir", "bin_counts", "iq_friction_A", "cycles"]); [w.writerow([p["stage"], p["dir"], p["bin_counts"], p["iq_friction_A"], p["cycles"]]) for p in prof]
    # peak iq: 200 ms means and the single rows
    t_lo, t_hi = (ticks[0]["epoch"], ticks[-1]["epoch"]) if ticks else (0, 0)
    run_rows = [r for r in rl if t_lo <= r["epoch"] <= t_hi]
    if run_rows:
        w = []; peak200 = 0.0; k = 0
        for j, r in enumerate(run_rows):
            while run_rows[k]["epoch"] < r["epoch"] - 0.2: k += 1
            if r["epoch"] - run_rows[k]["epoch"] >= 0.18: peak200 = max(peak200, statistics.mean(abs(x["iqm"]) for x in run_rows[k:j + 1]))
        out["iq_peak_200ms_mean_A"] = round(peak200, 4); out["iq_peak_row_A"] = round(max(abs(r["iqm"]) for r in run_rows), 4)
    # returns, temperatures
    rets = [x for s in res.get("stages", {}).values() for x in s.get("returns", [])]
    out["returns_counts"] = rets; out["worst_return_counts"] = max((abs(x) for x in rets), default=None)
    w0, w1 = res.get("start_winding"), res.get("end_winding")
    out["winding_rise_C"] = round(w1 - w0, 2) if (w0 is not None and w1 is not None) else None
    crit = {}
    crit["no abort"] = res.get("condition") is None
    crit["stages complete"] = all(len(s.get("cycles", [])) >= STAGE_CYCLES.get(n, 1) for n, s in res.get("stages", {}).items()) and bool(res.get("stages"))
    crit["peak iq 200 ms mean under 0.35 A"] = out.get("iq_peak_200ms_mean_A") is not None and out["iq_peak_200ms_mean_A"] < 0.35
    crit["every return within 10 counts"] = out["worst_return_counts"] is not None and out["worst_return_counts"] <= 10
    crit["winding rise at most +5 C"] = None if out["winding_rise_C"] is None else out["winding_rise_C"] <= 5.0
    out["criteria"] = crit
    out["verdict"] = "PASS (proposed)" if all(v is True for v in crit.values()) else ("INCOMPLETE (a criterion could not be evaluated)" if all(v is not False for v in crit.values()) else "FAIL")
    if out_json: json.dump(dict(out, profile=prof), open(out_json, "w"), indent=1)
    if not quiet:
        print("ticks %d, logger rows %d, rows in motion %d, hold iq mean %s sd %s" % (out["ticks"], out["runlog_rows"], used, out["hold_iq_mean"], out["hold_iq_sd"]))
        for s, v in out["tracking"].items(): print("  %s: tracking error max %.3f rms %.3f rad rotor, peak speed %.2f rad/s rotor" % (s, v["max_err_rotor"], v["rms_err_rotor"], v["max_speed_rotor"]))
        for k, v in rep.items(): print("  iq vs angle %s: %d bins, median |iq| %.3f A, peak %.3f A; repeats in %d bins: spread rms %s A max %s A (%s of the median)" % (k, v["bins"], v["median_abs_iq"], v["peak_iq"], v["bins_with_repeats"], v["spread_rms"], v["spread_max"], v["spread_share_of_median"]))
        print("peak iq: 200 ms mean %s A, largest row %s A; returns %s counts; winding rise %s C; condition %s" % (out.get("iq_peak_200ms_mean_A"), out.get("iq_peak_row_A"), rets, out["winding_rise_C"], res.get("condition")))
        for k, v in crit.items(): print("  %-40s %s" % (k, v))
        print("VERDICT:", out["verdict"], "(the Chief Engineer judges by dated entry)")
    return out

STAGE_NAMES = ("T1", "T2", "T3")
STAGE_CYCLES = {"T1": 2, "T2": 2, "T3": 3}

# ------------------------------------------------------------------ self test
def selftest():
    import os, random, tempfile
    random.seed(5); d = tempfile.mkdtemp(); ok = True
    def check(label, cond):
        nonlocal ok; ok &= bool(cond); print("%-72s %s" % (label, "OK" if cond else "WRONG"))
    def build(repeat_error=0.0, big_iq=0.0, drift=0.0, abort=None):
        t0 = 1_700_000_000.0; hz = 100; ticks = []; rl = []; pos = 0.0; t = 0.0
        # 3 cycles of a stage T3: centre -> +A (counts +3000) hold -> -A hold -> centre; friction iq = 0.10 + 0.02 sin(2 pi counts / 700) (times direction), plus a per-cycle offset (repeat_error)
        path = [("T3", "T3_c%d_+A", 3000.0, 6.0), ("T3", "T3_c%d_-A", -3000.0, 12.0), ("T3", "T3_c%d_centre", 0.0, 6.0)]
        counts = 0.0; raw0 = 1234
        for cy in range(1, 4):
            for stage, lab, goal, dur in path:
                start = counts; n = int(dur * hz); lab_ = lab % cy
                for i in range(n + hz):
                    s = min(1.0, i / n); cnt = start + (goal - start) * (10 * s ** 3 - 15 * s ** 4 + 6 * s ** 5) + (drift * cy if lab.endswith("centre") and i > n else 0.0)
                    v = (cnt - counts) / 0.01 * (2 * math.pi / 4096) if i else 0.0     # rotor rad/s
                    counts = cnt
                    d_ = 1 if v > 0.3 else (-1 if v < -0.3 else 0)
                    iq = (0.10 + 0.02 * math.sin(2 * math.pi * cnt / 700.0) + repeat_error * cy) * d_ + random.gauss(0, 0.05) + (big_iq if (cy == 2 and i == 50) else 0.0)
                    t += 1.0 / hz
                    ticks.append(dict(epoch=t0 + t, stage=stage, seg=lab_, pos=cnt * 2 * math.pi / 4096 / GEAR, sent=cnt * 2 * math.pi / 4096 / GEAR, vel=v, err=abs(random.gauss(0.05, 0.01))))
                    if i % 2 == 0: rl.append((t0 + t, v, iq, int(round(raw0 + cnt)) % 4096))
        return ticks, rl
    def write(ticks, rl, cond=None, returns=(0.5, -0.3, 1.0)):
        tp, rp, jp, lp = [os.path.join(d, x) for x in ("t.csv", "r.json", "run.json", "rl.out")]
        with open(tp, "w") as f:
            f.write("epoch_ms,t_s,stage,seg,sp_h,sent_h,pos_h,vel_rotor,err_rotor\n")
            for x in ticks: f.write("%d,0,%s,%s,%.6f,%.6f,%.6f,%.3f,%.4f\n" % (int(x["epoch"] * 1000), x["stage"], x["seg"], x["sent"], x["sent"], x["pos"], x["vel"], x["err"]))
        with open(lp, "w") as f:
            for e, v, iq, raw in rl: f.write("SOAK RL,%d,0,%.3f,0.100,%.3f,0.000,0,0,0,0,0,0x0,0x13,22.00,0.500,%d\n" % (int(e * 1000), v, iq, raw))
        json.dump(dict(condition=cond, dry=False, start_winding=30.0, end_winding=33.5, stages={"T3": dict(cycles=[{}, {}, {}], returns=list(returns))}), open(jp, "w"))
        return tp, jp, lp
    ticks, rl = build(); tp, jp, lp = write(ticks, rl)
    r = analyze(tp, jp, lp, quiet=True)
    rep = r["repeatability"]
    check("iq vs angle found for both directions of the stage", "T3+1" in rep and "T3-1" in rep)
    check("friction level recovered (median |iq| 0.08 to 0.12 A)", all(0.08 < v["median_abs_iq"] < 0.12 for v in rep.values()))
    check("repeatability spread small for identical cycles (rms under 0.06 A, the bin-mean noise)", all(v["spread_rms"] is not None and v["spread_rms"] < 0.06 for v in rep.values()))
    check("criteria: all pass, peak iq 200 ms mean under 0.35 A", r["verdict"].startswith("PASS") and r["iq_peak_200ms_mean_A"] < 0.35)
    ticks, rl = build(repeat_error=0.05); tp, jp, lp = write(ticks, rl); r = analyze(tp, jp, lp, quiet=True)
    check("a 0.05 A change per cycle shows as a repeatability spread of about 0.1 A", all(v["spread_rms"] > 0.07 for v in r["repeatability"].values()))
    ticks, rl = build(big_iq=1.0); tp, jp, lp = write(ticks, rl); r = analyze(tp, jp, lp, quiet=True)
    check("a single row of 1.0 A is reported as the largest row but not as a 200 ms mean", r["iq_peak_row_A"] > 0.9 and r["iq_peak_200ms_mean_A"] < 0.35)
    ticks, rl = build(); tp, jp, lp = write(ticks, rl, returns=(2.0, 14.0, 1.0)); r = analyze(tp, jp, lp, quiet=True)
    check("a return of 14 counts fails the criterion", r["verdict"] == "FAIL" and r["criteria"]["every return within 10 counts"] is False)
    tp, jp, lp = write(ticks, rl, cond="A2 tracking error"); r = analyze(tp, jp, lp, quiet=True)
    check("an abort fails the run", r["verdict"] == "FAIL")
    print("ALL OK" if ok else "FAILURES"); return 0 if ok else 1

if __name__ == "__main__":
    ap = argparse.ArgumentParser(); ap.add_argument("cmd", choices=["run", "selftest"]); ap.add_argument("--ticks"); ap.add_argument("--result"); ap.add_argument("--runlog"); ap.add_argument("--bin", type=int, default=100)
    ap.add_argument("--out", default="freetravel_analysis.json"); ap.add_argument("--csv", default="iq_vs_angle.csv")
    a = ap.parse_args()
    if a.cmd == "selftest": sys.exit(selftest())
    analyze(a.ticks, a.result, a.runlog, a.bin, a.out, a.csv)
