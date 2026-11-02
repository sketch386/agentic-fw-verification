"""SYNTHETIC data for checking analyze_run.py stiffness / backlash (OB-13, D-FW-2026-11-01-20). Nothing here is a measurement: a spring of 0.5 Nm/rad at the rotor with +-2 counts of hysteresis, and a
gearbox band of 60 counts, written in the formats of stoprun.py (phase log) and runlog.cfg.tmpl (SOAK RL rows). Usage: python ob13_synth.py <outdir>; then
  python analyze_run.py stiffness <outdir>/synth_stiffness_phases.json <outdir>/synth_stiffness_runlog.out
  python analyze_run.py backlash  <outdir>/synth_backlash_phases.json  <outdir>/synth_backlash_runlog.out"""
import json, os, sys, random, math

random.seed(1)
out = sys.argv[1] if len(sys.argv) > 1 else "."
IQ = [0.05, 0.10, 0.15, 0.20, 0.25, 0.30, 0.35]
KROT = 0.5; KT = 0.082
t0 = 1_800_000_000_000
ref = 1200

def row(ep, v, iqt, iq, raw):
    return "SOAK RL,%d,%d,%.3f,%.3f,%.3f,0.000,0.100,0.100,0.100,0,0,0x0,0x11,22.00,0.500,%d" % (ep, ep - t0, v, iqt, iq, raw)

# stiffness
ph = []; rows = ["SOAK RLSTART epoch=%d vbus=22.000 mode=0x11 err=0x0 limit=0.500 stall=0 raw=%d win_ms=10000" % (t0, ref)]
ep = t0
for k in range(0, 15):
    rows.append(row(ep + 100 * k, 0.0, 0.0, 0.0, ref + random.choice((-1, 0, 0, 1))))
ep += 1500
ph.append(dict(epoch_ms=ep, phase="torque_zero_reference", pos_host=0.0, counts=ref))
seq = IQ + IQ[-2::-1] + [0.0]
for i, s in enumerate(seq):
    ph.append(dict(epoch_ms=ep, phase="step", iq_cmd=s, host_torque=0.0))
    for k in range(15):
        up = i < len(IQ)
        d = s * KT / KROT / (2 * math.pi) * 4096 + (2 if up else -2) * (1 if s > 0 else 0)
        rows.append(row(ep + 100 * k, 0.0, s, s + random.uniform(-0.004, 0.004), int(round(ref + d + random.choice((-1, 0, 0, 1)))) % 4096))
    ep += 1500
    ph.append(dict(epoch_ms=ep, phase="step_end", iq_cmd=s))
json.dump(ph, open(os.path.join(out, "synth_stiffness_phases.json"), "w"), indent=1)
open(os.path.join(out, "synth_stiffness_runlog.out"), "w").write("\n".join(rows) + "\n")

# backlash: pressed at +0.30 A, retreat: iq falls to -0.15 (rotor friction) over the band of 60 counts, then -0.30 (output moves)
ph = []; rows = []; ep = t0
ph.append(dict(epoch_ms=ep, phase="hold_at_contact", counts=ref))
for k in range(10): rows.append(row(ep + 100 * k, 0.0, 0.3, 0.3, ref))
ep += 1000
ph.append(dict(epoch_ms=ep, phase="retreat", v_host=-0.0233))
pos = 0.0
for k in range(25):
    if k < 3: iq = 0.3 - 0.15 * k; v = 0.0
    else:
        v = -0.35
        iq = -0.15 if pos > -60 else -0.30
        pos -= 18
    rows.append(row(ep + 100 * k, v, iq, iq, int(round(ref + pos)) % 4096))
ep += 2500
ph.append(dict(epoch_ms=ep, phase="pause", v_host=0.0))
json.dump(ph, open(os.path.join(out, "synth_backlash_phases.json"), "w"), indent=1)
open(os.path.join(out, "synth_backlash_runlog.out"), "w").write("\n".join(rows) + "\n")
print("written to", out)
