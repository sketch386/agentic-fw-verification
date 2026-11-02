"""Offline check of freetravel.py (OB-25, D-FW-2026-11-01-33): a fake rig with a first-order position plant feeds the trajectory loop, no hardware, no CAN. Takes about two minutes (real time; the holds are shortened).
Run: python test_freetravel_logic.py"""
import argparse, math, os, struct, sys, threading, time
import freetravel as F
from hostguard import Stream, StatusPoll, FileTrigger, abort_action

F.HOLD_END_S, F.HOLD_CENTRE_S = 0.6, 0.3
GEAR = 15.0
CPR = F.COUNT_PER_RAD_ROTOR

def f32(x): return struct.unpack("<I", struct.pack("<f", x))[0]
F.fl = lambda b: struct.unpack("<f", struct.pack("<I", b))[0] if b is not None else float("nan")

class FakeRig:
    """Plant: measured host position follows the sent setpoint with time constant tau (s) and gain; hooks: bias(t) added to the measured position (host rad), ripple counts in a square wave, vel_override, snapshot problem."""
    def __init__(self, entry=1.0, tau=0.05, gain=1.0, bias=lambda t: 0.0, ripple=0.0, vel=None, why=None, drift_counts_per_s=0.0, mode=0x13, trip=1.0):
        self.t0 = time.time(); self.entry = entry; self.pos = entry; self.sp = entry; self.tau, self.gain, self.bias, self.ripple, self.vel, self.why = tau, gain, bias, ripple, vel, why
        self.drift = drift_counts_per_s; self.mode = mode; self.trip = trip; self.last_t = self.t0
        self.pdo2s = []; self.pdo3s = []; self.idled = False; self.vel_true = 0.0
    def t(self): return time.time() - self.t0
    def step(self):
        now = time.time(); dt = now - self.last_t; self.last_t = now
        target = self.entry + (self.sp - self.entry) * self.gain
        new = self.pos + (target - self.pos) * min(1.0, dt / self.tau)
        self.vel_true = (new - self.pos) / dt if dt > 0 else 0.0; self.pos = new
    def pdo2(self, p, v): self.sp = p; self.pdo2s.append((self.t(), p))
    def pdo3(self, p, tq): self.pdo3s.append((p, tq))
    def hb(self): pass
    def idle(self): self.idled = True
    def nmt(self, m): pass
    def sdo(self, p, timeout=0.05):
        self.step()
        if p == 0x060:
            r = self.ripple / CPR / GEAR * (1 if int(self.t() * 20) % 2 else -1) if self.ripple else 0.0
            return f32(self.pos + self.bias(self.t()) + self.drift / CPR / GEAR * self.t() + r)
        if p == 0x054: return f32((self.vel if self.vel is not None else self.vel_true))     # host rad/s
        return 0
    def snapshot(self, mode):
        return self.why(self.t()) if callable(self.why) else self.why, dict(iq=0.1, bus=22.0, mode=self.mode, error=0, trip=self.trip)
    def temp(self): return None
    def housing(self): return None

def mkctx(rig, map_half_deg=6.0, vmax=2.0, ft_path="abort_ft_test.flag", dry=False):
    a = argparse.Namespace(dry=dry, hz=100.0, vmax=vmax, amax=4.0, out=".")
    centre = rig.entry
    w = dict(lo_pos_host_rad=centre - map_half_deg * F.DEG, hi_pos_host_rad=centre + map_half_deg * F.DEG, abort_lo_pos_host_rad=centre - (map_half_deg + 5) * F.DEG, abort_hi_pos_host_rad=centre + (map_half_deg + 5) * F.DEG)
    m = dict(window=w)
    ft = FileTrigger(ft_path); ft.clear()
    st = Stream(rig); poll = StatusPoll(0x13, 1.0)
    ctx = F.Ctx(rig, a, st, poll, ft, m, rig.entry)
    ctx.stage = "t"
    return ctx, centre, map_half_deg * F.DEG

class PhStub:
    def add(self, name, **kw): pass

ok = True
def check(label, cond, want=None):
    global ok
    good = (cond is None) if want is None else bool(cond) and str(cond).startswith(want)
    ok &= good; print("%-72s %s  (%s)" % (label, "OK" if good else "WRONG", str(cond)[:100]))

def chk(label, cond, note=""):
    global ok
    ok &= bool(cond); print("%-72s %s  (%s)" % (label, "OK" if cond else "WRONG", note))

def run(rig, stages=("T1",), **kw):
    ctx, centre, half = mkctx(rig, **kw)
    res = dict(stages={})
    try:
        for _ in range(10): F.tick(ctx, rig.entry)
        c, info = F.move(ctx, centre, "to_centre", ctx.a.vmax, 0.3)
        if c: raise F.Abort(c)
        F.run_stages(ctx, PhStub(), res, list(stages), centre, half, info["mean_counts"])
        cond = None
    except F.Abort as ab:
        cond = str(ab); abort_action(ctx.stream, cond, pos=ctx.last["pos"])
    ctx.close()
    return cond, ctx, res

# 1. trajectory properties
T = F.seg_time(0.0873, 1.0, 4.0)
chk("minimum-jerk segment 5 deg output at 1.0 rad/s rotor: duration 2.5 s or the accel bound", abs(T - max(1.875 * 0.0873 * 15 / 1.0, math.sqrt(5.7735 * 0.0873 * 15 / 4.0))) < 1e-9 and T >= 2.4)
chk("peak speed of the blend = 1.875 d / T = vmax", abs(1.875 * 0.0873 * 15 / T - 1.0) < 0.05 or T > 1.875 * 0.0873 * 15)
chk("blend endpoints and symmetry", F.mj(0) == 0 and abs(F.mj(1) - 1) < 1e-12 and abs(F.mj(0.5) - 0.5) < 1e-12)

# 2. normal T1 run
rig = FakeRig(tau=0.05)
cond, ctx, res = run(rig, ("T1",)); check("T1, plant lag 0.05 s: no abort", cond)
chk("two cycles recorded, returns within 10 counts", len(res["stages"]["T1"]["cycles"]) == 2 and all(abs(x) <= 10 for x in res["stages"]["T1"]["returns"]))
sp = [p for t, p in rig.pdo2s]; ts = [t for t, p in rig.pdo2s]
vmax_cmd = max(abs(sp[i + 1] - sp[i]) / max(1e-3, ts[i + 1] - ts[i]) * GEAR for i in range(len(sp) - 1) if ts[i + 1] - ts[i] > 0.004)
chk("commanded rotor speed stays below vmax x 1.1 (2.0 rad/s)", vmax_cmd < 2.2, "vmax_cmd %.2f" % vmax_cmd)
rate = (len(ts) - 1) / (ts[-1] - ts[0]); chk("setpoint stream at 50 Hz or more", rate >= 50.0, "measured %.0f Hz" % rate)
chk("amplitude +-5 deg about the centre was reached", max(sp) - rig.entry > 0.085 and rig.entry - min(sp) > 0.085)
chk("nothing was sent outside the window (6 deg)", max(sp) < rig.entry + 6 * F.DEG + 1e-6 and min(sp) > rig.entry - 6 * F.DEG - 1e-6)
# 3. tracking error
cond, ctx, res = run(FakeRig(tau=0.25), ("T1",), vmax=1.5); check("plant lag 0.25 s at 1.5 rad/s: A2 tracking error", cond, "A2")
chk("abort action: stream stopped, IDLE sent, two zero-torque frames carrying the measured position", ctx.stream.stopped and ctx.rig.idled and len(ctx.rig.pdo3s) == 2 and all(tq == 0.0 and abs(p - ctx.last["pos"]) < 1e-6 for p, tq in ctx.rig.pdo3s) and ctx.rig.pdo3s[0][0] != 0.0)
# 4. position beyond the abort line
cond, ctx, res = run(FakeRig(bias=lambda t: 0.3 if t > 3 else 0.0), ("T1",)); check("position jumps +0.3 host rad: A1 contact line", cond, "A1")
# 5. speed
cond, ctx, res = run(FakeRig(vel=5.5 / GEAR * 1.0 / 1.0 * 1.0 if False else 0.4), ("T1",)); check("single velocity sample 0.4 host rad/s = 6 rad/s rotor: A4", cond, "A4")
cond, ctx, res = run(FakeRig(bias=lambda t: (t - 3.0) * 0.25 if t > 3 else 0.0, tau=0.001), ("T1",)); check("position moving at 0.25 host rad/s (3.75 rad/s rotor): A4 100 ms mean (or A1)", cond, "A")
# 6. ripple in a hold
cond, ctx, res = run(FakeRig(ripple=15.0), ("T1",)); check("25 counts ripple in a hold: A5", cond, "A5")
# 7. file trigger
rig = FakeRig(); ctx, centre, half = mkctx(rig)
threading.Timer(1.0, lambda: open("abort_ft_test.flag", "w").write("123 iqmean200=0.40 max=0.35")).start()
res = dict(stages={})
try:
    for _ in range(10): F.tick(ctx, rig.entry)
    c, info = F.move(ctx, centre, "to_centre", 2.0, 0.3)
    if c: raise F.Abort(c)
    F.run_stages(ctx, PhStub(), res, ["T1"], centre, half, info["mean_counts"]); cond = None
except F.Abort as ab: cond = str(ab)
check("logger iq rule file: A3", cond, "A3"); ctx.close()
if os.path.exists("abort_ft_test.flag"): os.remove("abort_ft_test.flag")
# 8. poll problems
cond, ctx, res = run(FakeRig(why=lambda t: "error word 0x200" if t > 2 else None), ("T1",)); check("snapshot reports an error word: A6", cond, "A6")
cond, ctx, res = run(FakeRig(trip=7.317), ("T1",)); check("SDO 0x254 reads 7.317 A (a reboot): A6", cond, "A6")
cond, ctx, res = run(FakeRig(mode=0x01), ("T1",)); check("mode changed to IDLE behind the host: A6", cond, "A6")
cond, ctx, res = run(FakeRig(why=lambda t: "stop.flag" if t > 2 else None), ("T1",)); check("stop.flag (Owner): A8", cond, "A8")
cond, ctx, res = run(FakeRig(why=lambda t: "winding 51.0 C (start 30.0, limits 50 C / +15 C)" if t > 2 else None), ("T1",)); check("winding limit: A7", cond, "A7")
# 9. return to start
cond, ctx, res = run(FakeRig(drift_counts_per_s=6.0), ("T1",)); check("slow drift of 6 counts/s: return-to-start criterion", cond, "pass criterion")
# 9b. abort without motion (the actuator does not break away): gain 0 plant
cond, ctx, res = run(FakeRig(gain=0.0), ("T1",), vmax=1.5); chk("plant that never moves: A2 and the largest excursion stays under 17 counts (abort without motion)", cond and cond.startswith("A2") and ctx.worst["motion_counts"] < F.MOTION_COUNTS, "motion %.1f counts" % ctx.worst["motion_counts"])
cond, ctx, res = run(FakeRig(tau=0.05), ("T1",), vmax=1.5); chk("a normal run shows motion well above 17 counts", ctx.worst["motion_counts"] > 500, "motion %.0f counts" % ctx.worst["motion_counts"])
chk("rung table: instant levels 0.45 / 0.675 / 0.90 A and trips 1.000 / 1.125 / 1.500 A", [round(F.rule_guard(F.RUNGS[k][1], F.RUNGS[k][0]), 3) for k in "abc"] == [0.45, 0.675, 0.9] and [F.RUNGS[k][2] for k in "abc"] == [1.0, 1.125, 1.5] and F.GUARD_ROWS == 8)
# 10. window refusal helpers and a dry run keeps the setpoint
rig = FakeRig(); cond, ctx, res = run(rig, ("T1",), dry=True)
ctx2 = ctx
chk("dry run: every frame carries the entry position (setpoint x 0)", all(abs(p - rig.entry) < 1e-9 for t, p in rig.pdo2s), "sent range %.6f" % (max(p for t, p in rig.pdo2s) - min(p for t, p in rig.pdo2s)))
check("dry run completes (no abort)", cond)
import glob
for f_ in glob.glob("freetravel_ticks_*.csv"): os.remove(f_)
print("ALL OK" if ok else "FAILURES"); sys.exit(0 if ok else 1)
