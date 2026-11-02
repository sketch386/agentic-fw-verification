"""OB-20 / OB-21 / OB-22 measurements (D-FW-2026-11-01-28..30), FREE ROTOR, nothing coupled, 0.5 A limit by SWD (setlimit.cfg.tmpl -Arg 50 -Elf <plain elf>), board 2, USB-CAN on COM6.
Needs the SWD logger running in the same directory with `echo 1 > runlog_iqfast.txt` made BEFORE it starts (fast iq record, see runlog.cfg.tmpl), `-Arg` long enough for the whole command.

  sigma     SECS            TORQUE mode at zero torque for SECS: the SWD iq sigma at zero demand (the analysis reports mean / sigma of the measured iq, SWD and CAN poll).
  pulses    --n 20 --iq 0.35 --ms 50 [--trigger host|rule]   N short torque pulses (iq demand `--iq`, `--ms` long, streamed every ~10 ms) each followed by the abort action (zero torque twice, NMT IDLE, stream stopped).
            host: the host decides at the end of the pulse (trigger = the moment before the first zero frame). rule: the host streams `--iq` (0.35 A) while the logger's iq rule expects `--rule-demand` (default 0 A, i.e. a
            0.35 A current is a violation of the band max(20 %, 3 x sigma 0.097 A) = 0.29 A): the logger writes abort.flag after 100 ms outside the band and the host aborts on the file (the live fast-rule path); the trigger
            is the moment the host sees the file.
            rule0 (OB-29): the host streams ZERO torque while the logger's rule expects --rule-demand (0.35 A) with the Chief Engineer's band: the logger sees the mean 0.35 A below demand for 100 ms and writes abort.flag. No motion, so it is allowed with the gearbox coupled.
            With the gearbox coupled (default) host pulses are 30 ms or less, 700 ms in all, one direction (--away +1|-1 = away from the stop), --free-rotor lifts that.
  timeout   --iq 0.20 --stream-ms 500 --watch 3.0   OB-21: TORQUE mode, stream the demand for stream-ms, then STOP all PDO / heartbeat frames and watch mode, error, iq, speed for `--watch` s by SDO polls only.
  reboot    --iq 0.20   OB-21: BLIND streaming of torque PDOs + heartbeats (no guard) while relay 2 opens at 1.5 s and closes again at 6 s; the host keeps streaming until 14 s and then reads the state. Run bootcheck.cfg.tmpl
            (started by hand ~7 s after the relay closes) in the same window. Evidence for 'no drive and no auto-resend' on the board side; the guarded host variant is covered by the unit tests (Stream cannot send after a stop).
  analyze   <phase json> <logger out>   pulses: per pulse the rise, steady iq mean / sigma, and trigger-to-iq-below-10%-of-demand (target and measured) with the worst case over all pulses.
All demands are real torque in this script (free rotor): a pulse of 0.35 A for 50 ms accelerates the rotor to about 17 rad/s, timeout 0.20 A for 0.5 s plus up to 1 s of watchdog hold reaches about 70 rad/s at most."""
import argparse, json, os, re, struct, sys, time, datetime, statistics, math
import run1112 as R
from run1112 import Rig, fl, recheck, limit_gate
from hostguard import Stream, TorqueClamp, abort_action, StatusPoll, FileTrigger, StreamStopped, band_line, rule_band

GEAR, KT = 15.0, 0.082
F_DEG = 3.141592653589793 / 180.0

def now_ms(): return int(time.time() * 1000)

def mkrig(a):
    a.cmd = "ob20_" + a.cmd; a.dry = False; a.temp_file = None; a.iabort = 1.2
    return Rig(a)

def precheck(rig, a):
    m = rig.sdo(0x010, 0.5); e = rig.sdo(0x014)
    if m is None or m > 1 or (e & ~0x400): sys.exit("mode/error not clean at the start: %s %s" % (m, e))
    if abs(fl(rig.sdo(0x01C)) - 15.0) > 1e-3: sys.exit("gear ratio is not 15")
    rig.nmt(0x01); time.sleep(0.2)
    limit_gate(rig, a, True)

def enter_torque_zero(rig, st, secs=0.3):
    recheck(rig, rig.a)
    rig.nmt(0x11); time.sleep(0.02)
    t = time.time()
    while time.time() - t < secs:
        st.pdo3(0.0, 0.0); st.hb(); time.sleep(0.02)

def cmd_sigma(rig, a):
    precheck(rig, a); st = Stream(rig); ph = []
    enter_torque_zero(rig, st, 0.5)
    t0 = now_ms(); ph.append(dict(phase="zero_start", epoch_ms=t0)); polls = []
    while time.time() - t0 / 1000.0 < a.secs:
        st.pdo3(0.0, 0.0); st.hb()
        polls.append(fl(rig.sdo(0x0C0, 0.02))); time.sleep(0.02)
    ph.append(dict(phase="zero_end", epoch_ms=now_ms(), can_iq_polls_n=len(polls), can_iq_mean=statistics.mean(polls), can_iq_sd=statistics.pstdev(polls)))
    abort_action(st, "end of sigma run")
    json.dump(ph, open("ob20_sigma_phases.json", "w"), indent=1); print(ph[-1])

def cmd_pulses(rig, a):
    precheck(rig, a); ph = []; rows = []
    demand_out = a.iq * GEAR * KT
    ft = FileTrigger()
    if a.trigger == "rule" and not a.free_rotor: sys.exit("trigger rule with a real demand runs the rotor for 100 ms or more (26 deg output at 0.35 A): only with --free-rotor; use --trigger rule0 (zero torque streamed, the rule expects --rule-demand) with the gearbox coupled")
    if a.trigger == "host" and not a.free_rotor and (a.ms > 30.0 or a.n * a.ms > 700): sys.exit("gearbox coupled (OB-29, Owner 2026-11-02): host pulses are limited to 30 ms each and 700 ms in all (about 0.7 deg output each, direction away from the stop); --free-rotor lifts the limit")
    if a.trigger == "host" and not a.free_rotor and a.away not in (1, -1): sys.exit("--away +1|-1 is required with the gearbox coupled: the host sign of the direction AWAY from the stop the output rests on (the pulses all go that way, nothing alternates)")
    sign = float(a.away) if (not a.free_rotor and a.away) else 1.0
    first_disp = None; cum_deg = 0.0; recent = []
    for n in range(a.n):
        st = Stream(rig); clamp = TorqueClamp(st, demand_out)
        ft.clear()
        if os.path.exists("iqrule.txt"): os.remove("iqrule.txt")
        enter_torque_zero(rig, st, 0.3)
        t_pulse = now_ms(); pos_before = fl(rig.sdo(0x060, 0.2))
        sent_out = sign * a.iq * GEAR * KT if a.trigger != "rule0" else 0.0
        if a.trigger in ("rule", "rule0"):
            open("iqrule.txt", "w").write(band_line(a.rule_demand, a.sigma, t_pulse + 30, a.limit_a))
        t_end = time.time() + (a.ms / 1000.0 if a.trigger == "host" else 1.5)
        why = None
        while time.time() < t_end:
            clamp.send(sent_out); st.hb()
            if a.trigger in ("rule", "rule0"):
                f = ft.fired()
                if f: why = "iq rule: " + f; break
            time.sleep(0.01)
        t = abort_action(st, why or "pulse end")
        t["trigger_kind"] = a.trigger; t["epoch_pulse_ms"] = t_pulse
        t["epoch_trigger_ms"] = int(t["t_trigger"] * 1000); t["epoch_idle_ms"] = int(t["t_idle"] * 1000); t["demand_iq"] = a.iq
        t["rule_demand_iq"] = a.rule_demand if a.trigger in ("rule", "rule0") else None; t["rule_line"] = open("iqrule.txt").read() if os.path.exists("iqrule.txt") else None; t["sign"] = sign; t["clamp_max_sent_out"] = clamp.max_sent
        time.sleep(1.5)
        pos_after = fl(rig.sdo(0x060, 0.2)); disp = (pos_after - pos_before) * sign / F_DEG if (pos_after == pos_after and pos_before == pos_before) else float("nan")
        t["pos_before_h"], t["pos_after_h"], t["disp_deg_out_in_pulse_direction"] = pos_before, pos_after, disp
        t["mode_after"] = rig.sdo(0x010, 0.2); t["error_after"] = rig.sdo(0x014, 0.2)
        try: st.pdo3(0.0, 0.0); t["send_after_stop_raised"] = False
        except StreamStopped: t["send_after_stop_raised"] = True
        ph.append(t); print(n, {k: t[k] for k in ("epoch_pulse_ms", "epoch_trigger_ms", "mode_after", "reason", "send_after_stop_raised")}); json.dump(ph, open("ob20_pulses_%s_phases.json" % a.trigger, "w"), indent=1, default=str)
        if os.path.exists("iqrule.txt"): os.remove("iqrule.txt")
        if t["mode_after"] != 1: sys.exit("ABORT: mode %s after the abort action (expected IDLE)" % t["mode_after"])
        if a.trigger == "host" and not a.free_rotor and a.iq >= 0.3:
            if first_disp is None: first_disp = disp
            cum_deg += disp; recent.append(disp); recent[:] = recent[-3:]
            # stick-slip: a single pulse at 0.35 A may not break the output loose (0.0 to 1.6 deg per pulse on the first run); three pulses in a row with under 0.3 deg in all may be a stop in this direction
            if len(recent) == 3 and sum(abs(x) for x in recent) < 0.3 and not a.no_stuck_guard: json.dump(ph, open("ob20_pulses_%s_phases.json" % a.trigger, "w"), indent=1, default=str); sys.exit("ABORT: the last three pulses moved the output %.2f deg in all: it may be at a stop in this direction" % sum(recent))
            if cum_deg > a.max_travel_deg: sys.exit("ABORT: cumulative travel %.1f deg output above %.0f deg" % (cum_deg, a.max_travel_deg))
            print("   displacement %.2f deg output, cumulative %.1f deg" % (disp, cum_deg))
        time.sleep(0.5)
    json.dump(ph, open("ob20_pulses_%s_phases.json" % a.trigger, "w"), indent=1, default=str)

def cmd_timeout(rig, a):
    precheck(rig, a); st = Stream(rig); ph = []
    demand_out = a.iq * GEAR * KT
    enter_torque_zero(rig, st, 0.3)
    t0 = time.time(); ph.append(dict(phase="stream_start", epoch_ms=now_ms(), iq=a.iq, torque_out=demand_out))
    while time.time() - t0 < a.stream_ms / 1000.0:
        st.pdo3(0.0, demand_out); st.hb(); time.sleep(0.01)
    t_stop = time.time(); ph.append(dict(phase="stream_stopped", epoch_ms=int(t_stop * 1000)))
    rows = []
    while time.time() - t_stop < a.watch:
        m = rig.sdo(0x010, 0.02); e = rig.sdo(0x014, 0.02); v = fl(rig.sdo(0x054, 0.02)) * GEAR; iq = fl(rig.sdo(0x0C0, 0.02))
        rows.append(dict(epoch_ms=now_ms(), t_since_stop=round(time.time() - t_stop, 3), mode=m, error=e, vel_rotor=round(v, 2), iq=round(iq, 3)))
        time.sleep(0.04)
    for r in rows[::5]: print(r)
    ph.append(dict(phase="watch_end", epoch_ms=now_ms(), rows=rows))
    rig.idle(); time.sleep(0.2)
    json.dump(ph, open("ob21_timeout_phases.json", "w"), indent=1)

def relay(rig, cmd):
    rig.cut_power() if cmd == "off" else None
    if cmd == "on":
        rig.rel.write(b"ON 2\n")

def cmd_reboot(rig, a):
    precheck(rig, a); st = Stream(rig); ph = []
    demand_out = a.iq * GEAR * KT
    enter_torque_zero(rig, st, 0.3)
    t0 = time.time(); ph.append(dict(phase="blind_stream_start", epoch_ms=now_ms(), iq=a.iq))
    cut = on = False; frames = 0
    while time.time() - t0 < 14.0:
        el = time.time() - t0
        try:
            rig.pdo3(0.0, demand_out); rig.hb(); frames += 1
        except Exception as ex:
            ph.append(dict(phase="send_error", epoch_ms=now_ms(), error=str(ex))); break
        if not cut and el > 1.5: relay(rig, "off"); cut = True; ph.append(dict(phase="relay_off", epoch_ms=now_ms())); print("RELAY OFF", flush=True)
        if cut and not on and el > 6.0: relay(rig, "on"); on = True; ph.append(dict(phase="relay_on", epoch_ms=now_ms())); print("RELAY ON", flush=True)
        time.sleep(0.01)
    ph.append(dict(phase="stream_end", epoch_ms=now_ms(), frames_sent=frames))
    time.sleep(0.5)
    state = dict(mode=rig.sdo(0x010, 0.3), error=rig.sdo(0x014, 0.3), iq=fl(rig.sdo(0x0C0, 0.3)), vel_rotor=fl(rig.sdo(0x054, 0.3)) * GEAR, rx_frames=rig.sdo(0x20C, 0.3), defaulted=rig.sdo(0x24C, 0.3), trip=fl(rig.sdo(0x254, 0.3)))
    ph.append(dict(phase="state_after_streaming_through_reboot", epoch_ms=now_ms(), **state)); print(state)
    json.dump(ph, open("ob21_reboot_phases.json", "w"), indent=1)

# ---------------------------------------------------------------- analysis
def iq_rows(path):
    txt = open(path, errors="ignore").read().replace("\r", "")
    txt = re.sub("\n(?=[^S\n])", "", txt)
    rows = []
    for l in txt.split("\n"):
        if l.startswith("SOAK IQ,"):
            f = l.split(",")
            try: rows.append((int(f[1]), float(f[3]), float(f[4])))
            except (ValueError, IndexError): pass
    return rows

def cmd_analyze(path_ph, path_log, quiet=False):
    ph = json.load(open(path_ph)); rows = iq_rows(path_log)
    if not rows: sys.exit("no SOAK IQ rows in %s (start the logger with runlog_iqfast.txt present)" % path_log)
    dts = [b[0] - a[0] for a, b in zip(rows, rows[1:])]
    print("%d iq samples, median spacing %.1f ms, worst gap %d ms" % (len(rows), statistics.median(dts), max(dts)))
    res = []
    for i, p in enumerate(ph):
        d = p["demand_iq"]; tt = p["epoch_trigger_ms"]; ts = p["epoch_pulse_ms"]
        pre = [r for r in rows if ts + 20 <= r[0] < tt]
        post = [r for r in rows if r[0] >= tt]
        rise = next((r[0] - ts for r in rows if r[0] >= ts and abs(r[1]) >= 0.9 * d), None)
        lat_t = next((r[0] - tt for r in post if abs(r[1]) < 0.1 * d), None)
        # measured iq: the SWD sigma at zero demand is ~0.097 A, so single samples cannot resolve 10 % of 0.35 A (0.035 A): forward means of 20 samples (about 48 ms), three windows 5 samples apart must all be below 10 % of the demand
        lat_m = None; k = 20
        for j in range(len(post) - k - 10):
            if all(abs(statistics.mean([x[2] for x in post[j + m:j + m + k]])) < 0.1 * d for m in (0, 5, 10)):
                lat_m = post[j][0] - tt; break
        rule = {}
        m_ = re.match(r"iq rule: (\d+) ", p.get("reason") or "")
        if m_:
            fl_ = int(m_.group(1)); en_ = ts + 30
            rule = dict(rule_detect_ms=fl_ - en_, host_react_ms=tt - fl_, rule_end_to_end_ms=int(p["t_idle"] * 1000) - en_ if "t_idle" in p else None, abort_steps_ms=int((p["t_idle"] - p["t_trigger"]) * 1000))
        res.append(dict(i=i, trigger=p["trigger_kind"], **rule, demand=d, rise_ms=rise, iqm_mean=statistics.mean([r[2] for r in pre]) if pre else None, iqm_sd=statistics.pstdev([r[2] for r in pre]) if len(pre) > 2 else None,
                        n_pre=len(pre), latency_target_ms=lat_t, latency_measured_ms=lat_m, pulse_to_trigger_ms=tt - ts, reason=p.get("reason")))
    for r in res: print(r)
    lt = [r["latency_target_ms"] for r in res if r["latency_target_ms"] is not None]; lm = [r["latency_measured_ms"] for r in res if r["latency_measured_ms"] is not None]
    summ = dict(n=len(res), worst_target_ms=max(lt) if lt else None, median_target_ms=statistics.median(lt) if lt else None, worst_measured_ms=max(lm) if lm else None, median_measured_ms=statistics.median(lm) if lm else None,
                iqm_sd_under_pulse_mean=statistics.mean([r["iqm_sd"] for r in res if r["iqm_sd"] is not None]) if any(r["iqm_sd"] is not None for r in res) else None,
                unresolved=sum(1 for r in res if r["latency_measured_ms"] is None))
    rd = [r["rule_detect_ms"] for r in res if "rule_detect_ms" in r]; re2 = [r["rule_end_to_end_ms"] for r in res if r.get("rule_end_to_end_ms") is not None]; hr = [r["host_react_ms"] for r in res if "host_react_ms" in r]
    if rd: summ.update(rule_detect_worst_ms=max(rd), rule_detect_median_ms=statistics.median(rd), host_react_worst_ms=max(hr), rule_end_to_end_worst_ms=max(re2) if re2 else None, rule_pulses=len(rd))
    print("SUMMARY", summ)
    if rd: print("rule path (enable to abort action done): detect worst %d ms, host reaction worst %d ms, end to end worst %s ms against the 250 ms limit" % (max(rd), max(hr), max(re2) if re2 else None))
    print("limit 250 ms (plan Rev 2): %s" % ("MET" if summ["worst_measured_ms"] is not None and summ["worst_measured_ms"] <= 250 and summ["unresolved"] == 0 else "NOT MET / not resolved"))
    json.dump(dict(pulses=res, summary=summ), open(path_ph.replace("_phases.json", "_analysis.json"), "w"), indent=1)
    return summ

def sigma_analysis(path_ph, path_log):
    ph = json.load(open(path_ph)); rows = iq_rows(path_log)
    t0 = ph[0]["epoch_ms"]; t1 = ph[1]["epoch_ms"]
    sel = [r[2] for r in rows if t0 + 300 <= r[0] <= t1]
    selt = [r[1] for r in rows if t0 + 300 <= r[0] <= t1]
    out = dict(n=len(sel), iqm_mean=statistics.mean(sel), iqm_sd=statistics.pstdev(sel), iqt_mean=statistics.mean(selt), iqt_sd=statistics.pstdev(selt), can_poll_sd=ph[1].get("can_iq_sd"), can_poll_n=ph[1].get("can_iq_polls_n"))
    # OB-29: sigma of the 100 ms MEAN. Sliding windows (step 20 ms) over the zero-demand record, and non-overlapping windows; N_eff compares with the sample sigma / sqrt(n per window)
    sw = [(r[0], r[2]) for r in rows if t0 + 300 <= r[0] <= t1]; means = []; i = 0
    while i < len(sw):
        j = i
        while j < len(sw) and sw[j][0] - sw[i][0] < 100: j += 1
        if j - i >= 20 and sw[j - 1][0] - sw[i][0] >= 90: means.append(statistics.mean(x[1] for x in sw[i:j]))
        k = i
        while k < len(sw) and sw[k][0] - sw[i][0] < 20: k += 1
        i = max(k, i + 1)
    nonov = []; i = 0
    while i < len(sw):
        j = i
        while j < len(sw) and sw[j][0] - sw[i][0] < 100: j += 1
        if j - i >= 20 and sw[j - 1][0] - sw[i][0] >= 90: nonov.append(statistics.mean(x[1] for x in sw[i:j]))
        i = j
    per = len(sw) / max(1.0, (sw[-1][0] - sw[0][0]) / 100.0)
    out.update(sigma_mean100_sliding=statistics.pstdev(means) if len(means) > 5 else None, sigma_mean100_nonoverlap=statistics.pstdev(nonov) if len(nonov) > 5 else None, windows_sliding=len(means), windows_nonoverlap=len(nonov),
               max_abs_mean100=max(abs(m - statistics.mean(sel)) for m in means) if means else None, samples_per_100ms=round(per, 1), sigma_if_independent=statistics.pstdev(sel) / math.sqrt(per))
    for b, nm in ((0.075, "S0"), (0.10, "S1"), (0.13, "S2"), (0.16, "S3"), (0.20, "S4")):
        out["band_" + nm + "_3sigma_A"] = round(3 * (out["sigma_mean100_nonoverlap"] or 0), 4)
    print(out); return out

def main():
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument("cmd", choices=["sigma", "pulses", "timeout", "reboot", "analyze", "sigma_analyze"])
    p.add_argument("files", nargs="*"); p.add_argument("--secs", type=float, default=6.0)
    p.add_argument("--n", type=int, default=20); p.add_argument("--iq", type=float, default=0.35); p.add_argument("--rule-demand", type=float, default=0.0, dest="rule_demand"); p.add_argument("--ms", type=float, default=50.0)
    p.add_argument("--trigger", choices=["host", "rule", "rule0"], default="host"); p.add_argument("--sigma", type=float, default=0.010, help="sigma of the 100 ms mean of the SWD iq in A (OB-29 measures it with ob20 sigma_analyze)")
    p.add_argument("--free-rotor", action="store_true", dest="free_rotor"); p.add_argument("--max-travel-deg", type=float, default=40.0, dest="max_travel_deg"); p.add_argument("--no-stuck-guard", action="store_true", dest="no_stuck_guard", help="the Owner placed the output mid-travel: pulses that do not move it are friction (breakaway above 0.35 A), not a stop"); p.add_argument("--away", type=int, default=0); p.add_argument("--limit-a", type=float, default=0.5, dest="limit_a")
    p.add_argument("--stream-ms", type=float, default=500.0, dest="stream_ms"); p.add_argument("--watch", type=float, default=3.0)
    p.add_argument("--port", default="COM6"); p.add_argument("--relay-port", default="COM5"); p.add_argument("--out", default=".")
    a = p.parse_args()
    if a.cmd == "analyze": cmd_analyze(a.files[0], a.files[1]); return
    if a.cmd == "sigma_analyze": sigma_analysis(a.files[0], a.files[1]); return
    if a.iq > 0.35 + 1e-9 : sys.exit("free-rotor measurements: iq above 0.35 A refused")
    fn = {"sigma": cmd_sigma, "pulses": cmd_pulses, "timeout": cmd_timeout, "reboot": cmd_reboot}[a.cmd]
    rig = mkrig(a)
    try:
        fn(rig, a)
    finally:
        try: rig.idle()
        except Exception: pass
        rig.csv.close()

if __name__ == "__main__":
    main()
