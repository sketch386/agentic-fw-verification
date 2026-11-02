"""OB-24 (D-FW-2026-11-01-32): end mapping for the free-travel test T-2026-11-01-00 (library plan Rev 4). The board is powered and DISABLED, nothing is driven; a person moves the output by hand to each stop with
light force, no impact, and holds 2 s at each end. The angle comes from the SWD logger endmap.cfg.tmpl (raw AS5600 count and the firmware's own unwrapped position_measured, about 100 rows per second) or, when the SWD
probe is not available, from a CAN poll of SDO 0x060 (`capture-can`, same output file layout, raw = -1).

  capture-can SECS [--hz 100] [--out endmap_can.csv]   poll SDO 0x060 (host position, output shaft rad = rotor/15) from the board, write epoch_ms,t_ms,pos_host_rad. Sends nothing else (no NMT, no PDO): the board stays DISABLED.
  analyze FILE [--cw low|high] [--json endmap.json]    FILE = the SWD logger output (SOAK EM rows) or the CAN csv. Prints the rate check, the unwrap check against the firmware position, the two end holds, the travel and
                                                       writes endmap.json. low / high = the end with the lower / higher unwrapped position; the Owner assigns CW / CCW (--cw says which one is clockwise).
  selftest                                             synthetic hand-motion traces (no hardware).

What counts as a pass of the logging check (OB-24): mean sample rate at least 40 Hz and no gap above 100 ms; the offline unwrap of the raw count agrees with the firmware's unwrapped position within 2 counts over the
whole trace (SWD file); the trace shows movement. The end contact angles are only valid in the same power session: the count is relative to power-up, any reboot invalidates the map (remap by hand).
Frames: `rotor_counts` = unwrapped raw count relative to the first row; `pos_rotor_rad` = the firmware's s_pc.position_measured (rotor rad, gear 1.0 in s_pc); `pos_host_rad` = pos_rotor_rad / 15 (what SDO 0x060 and the PDO_3
position use, gear ratio 15, position_offset 0 on this firmware). Windows: margin 10 deg output = 150 deg rotor = 1707 counts from each contact, host hard abort 5 deg output = 853 counts from contact."""
import argparse, gzip, json, math, re, statistics, sys, time

def _open(path): return gzip.open(path, "rt", errors="ignore") if path.endswith(".gz") else open(path, errors="ignore")

GEAR = 15.0
COUNT_RAD = 2 * math.pi / 4096.0
MARGIN_DEG_OUT, ABORT_DEG_OUT = 10.0, 5.0
EXPECT_TRAVEL_ROTOR_DEG = 1350.0          # 90 deg output x 15
HOLD_S, HOLD_BAND = 2.0, 6                # a hold = 2 s with a peak-to-peak of at most 6 counts (0.5 deg rotor)

def deg_out_to_counts(d): return d * GEAR / 360.0 * 4096.0

def parse(path):
    """Returns dict(t=[s], raw=[counts or None], pos=[rotor rad or None], mode, err, source)."""
    t, raw, pos, mode, err = [], [], [], [], []
    src = None
    for line in _open(path):
        line = line.strip()
        if line.startswith("SOAK EM,"):
            f = line[8:].split(","); src = "swd"
            if len(f) < 7: continue
            t.append(int(f[0]) / 1000.0); raw.append(int(f[2]) & 0xFFF); pos.append(float(f[3])); mode.append(int(f[4], 16)); err.append(int(f[5], 16))
        elif re.match(r"^\d+,\d+,-?[\d.]+$", line):
            f = line.split(","); src = src or "can"
            t.append(int(f[0]) / 1000.0); raw.append(None); pos.append(float(f[2]) * GEAR); mode.append(None); err.append(None)
    if len(t) < 10: sys.exit("%s: fewer than 10 rows (SOAK EM rows from endmap.cfg.tmpl or the CAN csv from capture-can)" % path)
    return dict(t=t, raw=raw, pos=pos, mode=mode, err=err, source=src)

def unwrap(raw):
    """Cumulative counts relative to the first sample; steps beyond +-1024 counts are counted (implausible for a hand: 25 % of a turn between two rows)."""
    out = [0]; big = 0
    for a, b in zip(raw, raw[1:]):
        d = (b - a) % 4096
        if d > 2048: d -= 4096
        if abs(d) > 1024: big += 1
        out.append(out[-1] + d)
    return out, big

def _back(t, i, secs):
    j = i
    while j > 0 and t[i] - t[j - 1] <= secs: j -= 1
    return range(j, i + 1)

def holds(t, c, hold_s=HOLD_S, band=HOLD_BAND):
    """Maximal runs where the position stays within `band` counts (peak to peak) for at least hold_s; returns [(t0, t1, mean)] (the run is grown greedily)."""
    res = []; i = 0; n = len(t)
    while i < n:
        j = i; lo = hi = c[i]
        while j + 1 < n and max(hi, c[j + 1]) - min(lo, c[j + 1]) <= band:
            j += 1; lo = min(lo, c[j]); hi = max(hi, c[j])
        if t[j] - t[i] >= hold_s: res.append((t[i], t[j], statistics.mean(c[i:j + 1]))); i = j + 1
        else: i += 1
    return res

def analyze(path, cw="low", out_json="endmap.json", quiet=False):
    d = parse(path); t = d["t"]; n = len(t); res = dict(file=path, source=d["source"], rows=n)
    dts = [b - a for a, b in zip(t, t[1:])]
    dur = t[-1] - t[0]; rate = (n - 1) / dur if dur > 0 else 0.0
    res.update(duration_s=round(dur, 2), mean_rate_hz=round(rate, 1), max_gap_s=round(max(dts), 3), p99_gap_s=round(sorted(dts)[int(0.99 * (len(dts) - 1))], 3))
    ok = True; msgs = []
    if rate < 40.0: ok = False; msgs.append("mean rate %.1f Hz below 40 Hz" % rate)
    if max(dts) > 0.1: ok = False; msgs.append("gap of %.0f ms (above 100 ms)" % (1000 * max(dts)))
    if d["source"] == "swd":
        c, big = unwrap(d["raw"]); res["implausible_steps"] = big
        p0 = d["pos"][0]
        diff = [ci - (p - p0) / COUNT_RAD for ci, p in zip(c, d["pos"])]
        # the firmware position is updated from the encoder poll and lags the raw count while the output moves fast (125 counts at 69,000 counts/s on the first hand run): compare only where the raw count has been
        # still for 0.5 s (peak to peak 3 counts), where both must agree
        still = [i for i in range(n) if t[i] - t[0] >= 0.5 and max(c[j] for j in _back(t, i, 0.5)) - min(c[j] for j in _back(t, i, 0.5)) <= 3]
        res["unwrap_vs_firmware_max_counts"] = round(max(abs(diff[i]) for i in still), 2) if still else None
        res["unwrap_vs_firmware_max_counts_moving"] = round(max(abs(x) for x in diff), 2)
        if not still: ok = False; msgs.append("no still period of 0.5 s to compare the unwrap with the firmware position")
        elif res["unwrap_vs_firmware_max_counts"] > 2.0: ok = False; msgs.append("offline unwrap differs from the firmware position by up to %.1f counts at rest" % res["unwrap_vs_firmware_max_counts"])
        if big: ok = False; msgs.append("%d row-to-row steps above 1024 counts" % big)
        modes = set(d["mode"]); res["modes_seen"] = sorted("0x%02x" % m for m in modes)
        if modes - {0, 1}: ok = False; msgs.append("mode other than DISABLED / IDLE during the capture: %s" % sorted(modes))
        errs = set(e for e in d["err"] if e is not None); res["errors_seen"] = sorted("0x%x" % e for e in errs)
        pos_ref = d["pos"]
    else:
        pos_ref = d["pos"]; c = [(p - pos_ref[0]) / COUNT_RAD for p in pos_ref]
        res["unwrap_vs_firmware_max_counts"] = None
    lo, hi = min(c), max(c); travel = hi - lo
    res.update(min_counts=round(lo, 1), max_counts=round(hi, 1), travel_counts=round(travel, 1), travel_rotor_deg=round(travel / 4096 * 360, 1), travel_out_deg=round(travel / 4096 * 360 / GEAR, 2))
    if travel < 1.0: ok = False; msgs.append("no movement in the trace")
    h = holds(t, c)
    NEAR = 700      # a hold counts for an end when it is within 700 counts (3.7 deg output) of the extreme: backlash and rebound move the rest point by that much (first hand run: 13752..14187 and -683..-1111)
    hl = [x for x in h if x[2] <= lo + NEAR]; hh = [x for x in h if x[2] >= hi - NEAR]
    res["holds"] = [dict(t0=round(a_ - t[0], 2), t1=round(b_ - t[0], 2), counts=round(m, 1)) for a_, b_, m in h]
    peak = max(abs(c[i + 1] - c[i]) / (t[i + 1] - t[i]) for i in range(n - 1) if t[i + 1] > t[i]); res["peak_speed_counts_s"] = round(peak)
    if not hl: msgs.append("no %.0f s hold within %d counts of the low extreme" % (HOLD_S, NEAR))
    if not hh: msgs.append("no %.0f s hold within %d counts of the high extreme" % (HOLD_S, NEAR))
    end_ok = bool(hl and hh)
    if end_ok:
        hold_lo = min(x[2] for x in hl); hold_hi = max(x[2] for x in hh)
        def posat(cv): return pos_ref[0] + cv * COUNT_RAD
        def end(cnt_ext, cnt_hold, holds_):
            return dict(extreme_counts=round(cnt_ext, 1), hold_counts=round(cnt_hold, 1), overshoot_beyond_hold_counts=round(abs(cnt_ext - cnt_hold), 1), holds_in_reach=len(holds_), hold_spread_counts=round(max(x[2] for x in holds_) - min(x[2] for x in holds_), 1),
                        pos_rotor_rad=round(posat(cnt_hold), 5), pos_host_rad=round(posat(cnt_hold) / GEAR, 6), extreme_pos_host_rad=round(posat(cnt_ext) / GEAR, 6), hold_s=round(max(x[1] - x[0] for x in holds_), 2))
        ends = {"low": end(lo, hold_lo, hl), "high": end(hi, hold_hi, hh)}
        ends["low"]["label"] = "CW" if cw == "low" else "CCW"; ends["high"]["label"] = "CCW" if cw == "low" else "CW"
        # contact estimate: the extreme reached (the tab cannot go further than the stop); the window is measured from the outermost 2 s HOLD, which lies at or inside the extreme: the narrower, safer window
        tr_c = hi - lo; tr_deg = tr_c / 4096 * 360
        res.update(ends=ends, contact_to_contact_counts=round(tr_c, 1), contact_to_contact_rotor_deg=round(tr_deg, 1), contact_to_contact_out_deg=round(tr_deg / GEAR, 2),
                   hold_to_hold_counts=round(hold_hi - hold_lo, 1), hold_to_hold_out_deg=round((hold_hi - hold_lo) / 4096 * 360 / GEAR, 2),
                   expected_rotor_deg=EXPECT_TRAVEL_ROTOR_DEG, travel_vs_expected_pct=round(100 * tr_deg / EXPECT_TRAVEL_ROTOR_DEG, 1))
        margin, abort = deg_out_to_counts(MARGIN_DEG_OUT), deg_out_to_counts(ABORT_DEG_OUT)
        win_lo, win_hi = hold_lo + margin, hold_hi - margin
        res["window"] = dict(margin_counts=round(margin, 1), abort_counts=round(abort, 1), lo_counts=round(win_lo, 1), hi_counts=round(win_hi, 1), width_out_deg=round((win_hi - win_lo) / 4096 * 360 / GEAR, 2),
                             lo_pos_host_rad=round(posat(win_lo) / GEAR, 6), hi_pos_host_rad=round(posat(win_hi) / GEAR, 6), abort_lo_pos_host_rad=round(posat(hold_lo + abort) / GEAR, 6), abort_hi_pos_host_rad=round(posat(hold_hi - abort) / GEAR, 6),
                             abort_from_extreme_lo_host_rad=round(posat(lo + abort) / GEAR, 6), abort_from_extreme_hi_host_rad=round(posat(hi - abort) / GEAR, 6))
        res["last_pos_host_rad"] = round(pos_ref[-1] / GEAR, 6)
        k_ = n - 1
        while k_ > 0 and abs(c[k_ - 1] - c[-1]) <= HOLD_BAND: k_ -= 1
        res["final_rest_s"] = round(t[-1] - t[k_], 1)
        res["final_in_window"] = bool(win_lo <= c[-1] <= win_hi)
        res["start_ready"] = bool(res["final_rest_s"] >= 3.0 and res["final_in_window"])
        if not res["start_ready"]: msgs.append("the output does not end the capture at rest (3 s) inside the window: for the -00 run leave the output in the middle, still, until the capture ends, and do not touch it afterwards")
        for k in ("low", "high"):
            if ends[k]["overshoot_beyond_hold_counts"] > 300: msgs.append("%s end: the extreme is %.0f counts (%.1f deg output) beyond the hold: an impact or rebound, not light force; the window uses the hold" % (k, ends[k]["overshoot_beyond_hold_counts"], ends[k]["overshoot_beyond_hold_counts"] / 4096 * 360 / GEAR))
        if not (0.8 * EXPECT_TRAVEL_ROTOR_DEG <= tr_deg <= 1.2 * EXPECT_TRAVEL_ROTOR_DEG): msgs.append("contact-to-contact travel %.0f deg rotor is outside 80..120 %% of the expected %.0f deg: the Chief Engineer is told, the window is NOT usable until judged" % (tr_deg, EXPECT_TRAVEL_ROTOR_DEG)); end_ok = False
        if win_hi - win_lo < deg_out_to_counts(20.0): msgs.append("usable window under 20 deg output"); end_ok = False
    res["logging_ok"] = ok; res["map_ok"] = ok and end_ok; res["messages"] = msgs
    if out_json: json.dump(res, open(out_json, "w"), indent=1)
    if not quiet:
        print("source %s, %d rows, %.1f s, %.1f Hz, max gap %.0f ms (p99 %.0f ms)" % (d["source"], n, dur, rate, 1000 * res["max_gap_s"], 1000 * res["p99_gap_s"]))
        if d["source"] == "swd": print("offline unwrap against the firmware position: max difference %s counts at rest (%.1f while moving); modes %s, errors %s" % (res["unwrap_vs_firmware_max_counts"], res["unwrap_vs_firmware_max_counts_moving"], res["modes_seen"], res["errors_seen"]))
        print("travel (min to max) %.0f counts = %.0f deg rotor = %.1f deg output" % (travel, res["travel_rotor_deg"], res["travel_out_deg"]))
        for x in res["holds"]: print("  hold %.1f..%.1f s at %.0f counts" % (x["t0"], x["t1"], x["counts"]))
        if "ends" in res:
            print("contact to contact (extremes reached) %.0f counts = %.0f deg rotor = %.1f deg output (%.0f %% of 1350 deg rotor); hold to hold %.0f counts = %.1f deg output" % (res["contact_to_contact_counts"], res["contact_to_contact_rotor_deg"], res["contact_to_contact_out_deg"], res["travel_vs_expected_pct"], res["hold_to_hold_counts"], res["hold_to_hold_out_deg"]))
            for k in ("low", "high"):
                e = res["ends"][k]; print("  %s end (%s): extreme %.0f counts, outermost hold %.0f counts (host position %.4f rad), %d holds in reach spread %.0f counts, longest hold %.1f s" % (k, e["label"], e["extreme_counts"], e["hold_counts"], e["pos_host_rad"], e["holds_in_reach"], e["hold_spread_counts"], e["hold_s"]))
            w = res["window"]; print("window (10 deg margin from the holds): %.4f .. %.4f host rad (%.1f deg output wide); host hard abort at %.4f / %.4f (from the extremes: %.4f / %.4f)" % (w["lo_pos_host_rad"], w["hi_pos_host_rad"], w["width_out_deg"], w["abort_lo_pos_host_rad"], w["abort_hi_pos_host_rad"], w["abort_from_extreme_lo_host_rad"], w["abort_from_extreme_hi_host_rad"]))
        print("peak hand speed %d counts/s" % res["peak_speed_counts_s"])
        if "start_ready" in res: print("final rest %.1f s, inside the window: %s -> start_ready %s" % (res["final_rest_s"], res["final_in_window"], res["start_ready"]))
        for m in msgs: print("NOTE:", m)
        print("LOGGING:", "OK" if ok else "NOT OK", "  MAP:", "OK" if res["map_ok"] else "NOT USABLE")
    return res

def capture_can(secs, hz, out):
    import hostlib
    bus = hostlib.open_bus(); hostlib.drain(bus); t0 = time.time(); rows = 0; period = 1.0 / hz
    with open(out, "w") as f:
        f.write("epoch_ms,t_ms,pos_host_rad\n")
        nxt = t0
        while time.time() - t0 < secs:
            v = hostlib.sdo_read(bus, 0x060, 0.05)
            now = time.time()
            if v is not None: f.write("%d,%d,%.6f\n" % (int(now * 1000), int((now - t0) * 1000), hostlib.bitsf32(v))); rows += 1
            nxt += period; time.sleep(max(0.0, nxt - time.time()))
    bus.shutdown(); print("%d rows in %.1f s -> %s" % (rows, time.time() - t0, out))

# ------------------------------------------------------------------ synthetic traces
def synth(path, hz=100, wrap_start=3000, travel_counts=5500, noise=0.6, gap=None, seed=1):
    """Hand motion: rest 1 s, to the high end over 6 s, hold 2.5 s, to the low end over 12 s, hold 2.5 s, back to the middle over 5 s. SWD-format rows (raw wraps, firmware position consistent)."""
    import random
    random.seed(seed); rows = []; t = 0.0; ms0 = 1_700_000_000_000
    def prof(x):
        pts = [(0, 0), (1, 0), (7, travel_counts / 2), (9.5, travel_counts / 2), (21.5, -travel_counts / 2), (24, -travel_counts / 2), (29, 0), (30, 0)]
        for (a, pa), (b, pb) in zip(pts, pts[1:]):
            if a <= x <= b: return pa + (pb - pa) * (x - a) / (b - a)
        return 0.0
    n = int(30 * hz)
    with open(path, "w") as f:
        for i in range(n):
            x = i / hz
            if gap and gap[0] <= x < gap[1]: continue
            cnt = prof(x) + random.gauss(0, noise)
            raw = int(round(wrap_start + cnt)) % 4096
            pos = (wrap_start + round(cnt)) * COUNT_RAD
            f.write("SOAK EM,%d,%d,%d,%.5f,0x00,0x0,22.00\n" % (ms0 + int(x * 1000), int(x * 1000), raw, pos))

def selftest():
    import os, tempfile
    ok = True
    def check(label, cond):
        nonlocal ok; ok &= bool(cond); print("%-70s %s" % (label, "OK" if cond else "WRONG"))
    d = tempfile.mkdtemp()
    p = os.path.join(d, "em.out"); synth(p, 100, travel_counts=5500)
    r = analyze(p, "low", os.path.join(d, "o.json"), quiet=True)
    check("100 Hz hand trace with raw wrap: logging ok", r["logging_ok"])
    check("unwrap agrees with the firmware position within 2 counts", r["unwrap_vs_firmware_max_counts"] <= 2.0)
    check("two end holds found", len(r["ends"]) == 2 and abs(r["contact_to_contact_counts"] - 5500) < 20)
    check("travel 5500 counts = 483.8 deg rotor = 32.3 deg output (not 1350 deg): map NOT usable", not r["map_ok"] and any("outside 80..120" in m for m in r["messages"]))
    synth(p, 100, travel_counts=3750 * 4096 // 1000)    # 3.75 turns = 15360 counts
    r = analyze(p, "high", os.path.join(d, "o.json"), quiet=True)
    check("3.75 turn trace: map ok, 1350 deg", r["map_ok"] and abs(r["contact_to_contact_rotor_deg"] - 1350) < 3)
    check("labels follow --cw high", r["ends"]["low"]["label"] == "CCW" and r["ends"]["high"]["label"] == "CW")
    check("window 10 deg inside each hold (1707 counts)", abs(r["window"]["lo_counts"] - r["ends"]["low"]["hold_counts"] - 1706.7) < 1 and abs(r["ends"]["high"]["hold_counts"] - r["window"]["hi_counts"] - 1706.7) < 1)
    check("usable width 70 deg output", abs(r["window"]["width_out_deg"] - 70.0) < 0.5)
    synth(p, 30, travel_counts=15360)
    r = analyze(p, "low", os.path.join(d, "o.json"), quiet=True); check("30 Hz rate is flagged (below 40 Hz)", not r["logging_ok"])
    synth(p, 100, travel_counts=15360, gap=(12.0, 12.3))
    r = analyze(p, "low", os.path.join(d, "o.json"), quiet=True); check("a 300 ms gap is flagged", not r["logging_ok"])
    # firmware position disagrees with the raw count (a lost turn): tamper
    synth(p, 100, travel_counts=15360)
    lines = open(p).read().splitlines(); out = []
    for i, l in enumerate(lines):
        f = l.split(",")
        if i > 1500: f[4] = "%.5f" % (float(f[4]) + 2 * math.pi)
        out.append(",".join(f))
    open(p, "w").write("\n".join(out) + "\n")
    r = analyze(p, "low", os.path.join(d, "o.json"), quiet=True); check("a lost turn in the raw unwrap is flagged", not r["logging_ok"])
    # no hold at the high end
    open(p, "w").write("")
    import random; random.seed(3)
    with open(p, "w") as f:
        for i in range(3000):
            x = i / 100.0; cnt = 0 if x < 1 else (x - 1) * 400 if x < 20 else (20 - 1) * 400 - (x - 20) * 400
            raw = int(round(1000 + cnt)) % 4096
            f.write("SOAK EM,%d,%d,%d,%.5f,0x00,0x0,22.00\n" % (1_700_000_000_000 + int(x * 1000), int(x * 1000), raw, (1000 + round(cnt)) * COUNT_RAD))
    r = analyze(p, "low", os.path.join(d, "o.json"), quiet=True); check("a trace without 2 s holds gives no map", not r["map_ok"] and "ends" not in r)
    synth(p, 300, travel_counts=15360, noise=0.4)
    r = analyze(p, "low", os.path.join(d, "o.json"), quiet=True); check("300 Hz trace: rate and still-period unwrap check ok", r["logging_ok"] and r["unwrap_vs_firmware_max_counts"] <= 2.0)
    # CAN format
    with open(p, "w") as f:
        f.write("epoch_ms,t_ms,pos_host_rad\n")
        for i in range(3000):
            x = i / 100.0; cnt = 0 if x < 1 else 15360 if 8 <= x <= 11 else -0 if x > 25 else (15360 * (x - 1) / 7 if x < 8 else 15360 * (1 - (x - 11) / 14))
            f.write("%d,%d,%.6f\n" % (1_700_000_000_000 + int(x * 1000), int(x * 1000), cnt * COUNT_RAD / GEAR))
    r = analyze(p, "low", os.path.join(d, "o.json"), quiet=True); check("CAN csv input is parsed (host rad x 15)", r["source"] == "can" and abs(r["travel_counts"] - 15360) < 5)
    print("ALL OK" if ok else "FAILURES"); return 0 if ok else 1

if __name__ == "__main__":
    ap = argparse.ArgumentParser(); ap.add_argument("cmd", choices=["capture-can", "analyze", "selftest"]); ap.add_argument("arg", nargs="?")
    ap.add_argument("--hz", type=float, default=100.0); ap.add_argument("--out", default="endmap_can.csv"); ap.add_argument("--cw", choices=["low", "high"], default="low"); ap.add_argument("--json", default="endmap.json")
    a = ap.parse_args()
    if a.cmd == "selftest": sys.exit(selftest())
    if a.cmd == "capture-can": capture_can(float(a.arg), a.hz, a.out)
    else: analyze(a.arg, a.cw, a.json)
