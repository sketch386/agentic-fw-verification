"""OB-30 (D-FW-2026-11-01-36): offline replay of every logged fast iq record (`SOAK IQ,<epoch>,<ms>,<iq target>,<iq measured>` rows of the SWD logger, plain or .gz) against the decided -00 / ramp guards, to count false trips and
report the row rate. The rules replayed (Chief Engineer D-KB-2026-11-02-02 and -04):
  guard     instant guard = `rows` (default 8) CONSECUTIVE rows with |iq measured| at or above the level; levels by step demand (iq target within 15 % of the step): S0 0.35 -> 0.45, S1 0.50 -> 0.675, S2 0.65 -> 0.90,
            S3 0.80 -> 1.08, S4 1.00 -> 1.30 A (min(demand + 0.30, 0.9 L)); and the -00 level 0.45 A on every row whose target magnitude is at most 0.30 A (the -00 demand comes from the position loop, not from a table).
  band      mean of the last 100 ms against the step demand: within max(20 %, 3 sigma = 0.029 A, 0.075 A) on rows of a steady step (target within 15 % of a step value for at least 150 ms).
  max       -00 mean rule: mean of |iq| over 200 ms above 0.35 A on rows whose target magnitude is at most 0.30 A.
For every rule and file it prints the number of rows and the LONGEST run of consecutive rows at or above the level (the guard fires when that run reaches `rows`), the number of trips, and the row rate (median and
largest spacing). `--rows 12` replays with 12. Exit status 1 if any trip occurs at the chosen row count.
    python replay_rules.py FILE [FILE ...] [--rows 8] [--json replay_result.json]"""
import argparse, gzip, json, statistics, sys

STEPS = {0.35: (0.45, "S0"), 0.50: (0.675, "S1"), 0.65: (0.90, "S2"), 0.80: (1.08, "S3"), 1.00: (1.30, "S4")}
MINUS00_LEVEL, MINUS00_MEAN, MINUS00_MAX_TARGET = 0.45, 0.35, 0.30

def read(path):
    op = gzip.open(path, "rt", errors="ignore") if path.endswith(".gz") else open(path, errors="ignore")
    rows = []
    for line in op:
        if not line.startswith("SOAK IQ,"): continue
        f = line.strip().split(",")
        try: rows.append((int(f[1]), float(f[3]), float(f[4])))
        except (ValueError, IndexError): pass
    return rows

def step_of(t):
    a = abs(t)
    for d, (lvl, name) in STEPS.items():
        if abs(a - d) <= 0.15 * d: return d, lvl, name
    return None

def longest(flags):
    best = cur = 0
    for f in flags:
        cur = cur + 1 if f else 0
        best = max(best, cur)
    return best

def trips(flags, n):
    cur = 0; k = 0
    for f in flags:
        cur = cur + 1 if f else 0
        if cur == n: k += 1
    return k

def replay(path, rows_n):
    r = read(path); out = dict(file=path, rows=len(r))
    if len(r) < 50: out["note"] = "fewer than 50 rows"; return out
    sp = [b[0] - a[0] for a, b in zip(r, r[1:]) if b[0] >= a[0]]
    out["row_rate_per_s"] = round(1000.0 / statistics.mean(sp), 1); out["median_spacing_ms"] = statistics.median(sp); out["largest_spacing_ms"] = max(sp)
    out["rows_per_8"] = round(8 * statistics.mean(sp), 1)          # ms covered by the 8 consecutive rows
    g = {}
    for d, (lvl, name) in STEPS.items():
        sel = [abs(x[2]) >= lvl for x in r if step_of(x[1]) and step_of(x[1])[0] == d]
        n_sel = len(sel)
        if n_sel: g[name] = dict(level=lvl, rows_at_step=n_sel, longest_run=longest(sel), trips=trips(sel, rows_n), share_above=round(sum(sel) / n_sel, 4))
    out["guards"] = g
    low = [abs(x[2]) >= MINUS00_LEVEL for x in r if abs(x[1]) <= MINUS00_MAX_TARGET]
    out["minus00_instant"] = dict(level=MINUS00_LEVEL, rows=len(low), longest_run=longest(low), trips=trips(low, rows_n), share_above=round(sum(low) / len(low), 5) if low else None)
    # 100 ms band mean on steady steps, 200 ms mean for -00 (time windows from the row epochs)
    band_trips = 0; band_windows = 0; worst = 0.0
    j = 0; win = []
    for i, (t, tg, m) in enumerate(r):
        s = step_of(tg)
        if not s: win = []; continue
        win.append((t, m, s[0]))
        while win and win[0][0] < t - 100: win.pop(0)
        if len(win) >= 20 and t - win[0][0] >= 90 and win[0][0] - r[max(0, i - len(win))][0] >= -1:
            steady = all(w[2] == s[0] for w in win)
            if steady and (t - win[0][0]) >= 90:
                mean = statistics.mean(w[1] for w in win); d = s[0]
                band = max(0.2 * d, 3 * 0.0096, 0.075); worst = max(worst, abs(mean - d)); band_windows += 1
                if abs(mean - d) > band: band_trips += 1
    out["band_100ms"] = dict(windows=band_windows, trips=band_trips, worst_deviation_A=round(worst, 4))
    mx = 0; mt = 0; win = []; mwin = 0
    for t, tg, m in r:
        if abs(tg) > MINUS00_MAX_TARGET: win = []; continue
        win.append((t, abs(m)))
        while win and win[0][0] < t - 200: win.pop(0)
        if len(win) >= 20 and t - win[0][0] >= 180:
            mean = statistics.mean(w[1] for w in win); mwin += 1; mx = max(mx, mean)
            if mean > MINUS00_MEAN: mt += 1
    out["minus00_mean_200ms"] = dict(windows=mwin, trips=mt, largest_mean_A=round(mx, 4))
    return out

def main():
    ap = argparse.ArgumentParser(); ap.add_argument("files", nargs="+"); ap.add_argument("--rows", type=int, default=8); ap.add_argument("--json", default=None)
    a = ap.parse_args(); res = [replay(f, a.rows) for f in a.files]; bad = 0
    for o in res:
        print(o["file"], "rows", o["rows"], ("%.0f rows/s, spacing median %s ms largest %s ms, %d rows = %s ms" % (o["row_rate_per_s"], o["median_spacing_ms"], o["largest_spacing_ms"], a.rows, round(a.rows * 1000.0 / o["row_rate_per_s"], 1))) if "row_rate_per_s" in o else o.get("note"))
        for name, g in o.get("guards", {}).items():
            print("   guard %s level %.3f A: %d rows at the step, %.2f %% above, longest run %d, trips at %d rows: %d" % (name, g["level"], g["rows_at_step"], 100 * g["share_above"], g["longest_run"], a.rows, g["trips"])); bad += g["trips"]
        if "minus00_instant" in o:
            m = o["minus00_instant"]; print("   -00 instant 0.45 A on %d rows (target <= 0.30 A): longest run %d, trips %d" % (m["rows"], m["longest_run"], m["trips"])); bad += m["trips"]
            b = o["band_100ms"]; print("   band 100 ms mean: %d windows on steady steps, trips %d, worst deviation %.4f A" % (b["windows"], b["trips"], b["worst_deviation_A"])); bad += b["trips"]
            c = o["minus00_mean_200ms"]; print("   -00 mean 200 ms > 0.35 A on %d windows (target <= 0.30 A): trips %d, largest mean %.4f A" % (c["windows"], c["trips"], c["largest_mean_A"])); bad += c["trips"]
    if a.json: json.dump(res, open(a.json, "w"), indent=1)
    print("TOTAL trips at %d rows: %d" % (a.rows, bad)); sys.exit(1 if bad else 0)

if __name__ == "__main__":
    main()
