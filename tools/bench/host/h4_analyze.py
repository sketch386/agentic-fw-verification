import json, re, sys
ev = json.load(open(sys.argv[1] + ".events.json"))
rows = []
for l in open(sys.argv[2]):
    m = re.match(r"SOAK MON,(\d+),0x(\w+),([-\d.]+),([-\d.]+),([-\d.]+),0x(\w+),([-\d.]+)", l)
    if m: rows.append((int(m[1]) / 1000, int(m[2], 16), float(m[3]), float(m[4]), float(m[5]), int(m[6], 16), float(m[7])))
T0 = ev[0]["t"]
# one global offset from the first mode request (rows are printed on a mode change, so the first row with the requested mode is within ~50 ms)
first = next(e for e in ev if e["ev"].startswith("nmt_mode"))
r0 = next(x for x in rows if x[1] == first["mode"])
off = r0[0] - (first["t"] - T0)
def mon(t): return t - T0 + off
case = None
for i, e in enumerate(ev):
    if e["ev"] == "case_start": case = e["case"]; req = None
    if e["ev"].startswith("nmt_mode"): req = e
    if e["ev"] == "last_frame" and req:
        lf = mon(e["t"]); st = mon(req["t"])
        drop = next((x for x in rows if x[0] >= lf - 0.05 and x[1] == 0x02), None)
        end = (drop[0] + 1.5) if drop else lf + 3
        win = [x for x in rows if st <= x[0] <= end]
        pk = max((x[4] for x in win), default=0); vmax = max((abs(x[2]) for x in win), default=0)
        d = f"DAMPING at +{drop[0]-lf:.2f}s err=0x{drop[5]:x}" if drop else "no DAMPING row"
        print(f"{case:12s} {req['ev']:9s} {d:34s} peak_ipk3={pk:.2f} A vmax={vmax:.1f} rad/s")
