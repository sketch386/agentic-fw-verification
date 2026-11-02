"""Offline check of the stop conditions in stopramp.hold (OB-17 / OB-23, D-FW-2026-11-01-26 and -31): a fake rig feeds scripted speed / position / iq values, no hardware, no CAN. Takes about a minute (the creep and
stiffness rules need 7 s and 16 s of dwell). Run: python test_stopramp_logic.py"""
import argparse, math, os, struct, sys, time
import stopramp as R
from hostguard import Stream, TorqueClamp, StatusPoll, FileTrigger

def f32(x): return struct.unpack("<I", struct.pack("<f", x))[0]
R.fl = R.S.fl = lambda b: struct.unpack("<f", struct.pack("<I", b))[0] if b is not None else float("nan")

class FakeRig:
    """speed(t) rad/s rotor, counts(t) rotor counts of travel toward the stop (host position = counts x 2 pi / 4096 / 15), iq(t) A."""
    def __init__(self, speed=lambda t: 0.0, counts=lambda t: 0.0, iq=lambda t: 0.0, snap_delay=0.0, why=None, mode=0x11, error=0, trip=2.25):
        self.t0 = time.time(); self.speed, self.counts, self.iq = speed, counts, iq; self.snap_delay, self.why, self.mode, self.error, self.trip = snap_delay, why, mode, error, trip
        self.sent = []; self.idled = False
    def t(self): return time.time() - self.t0
    def pdo3(self, p, torque): self.sent.append(torque)
    def hb(self): pass
    def idle(self): self.idled = True
    def sdo(self, p, timeout=0.05):
        if p == 0x054: return f32(self.speed(self.t()) / 15.0)
        if p == 0x060: return f32(self.counts(self.t()) * 2 * math.pi / 4096 / 15.0)
        return 0
    def snapshot(self, mode):
        if self.snap_delay: time.sleep(self.snap_delay)
        return self.why, dict(iq=self.iq(self.t()), bus=22.0, mode=self.mode, error=self.error, trip=self.trip)

def ctx_for(rig, iq_demand=0.5, trip=2.25):
    a = argparse.Namespace(dry=False, dry_ignore_speed=False)
    st = Stream(rig); cl = TorqueClamp(st, max(iq_demand, 0.1) * R.GEAR * R.KT)
    ft = FileTrigger("abort_test_logic.flag"); ft.clear()
    c = R.Ctx(rig, a, st, cl, ft, StatusPoll(0x11, trip), 0.0, 1, 1.0); c.ft = ft
    return c

ok = True
def check(label, cond, want):
    global ok
    good = (cond is None) if want is None else (cond or "").startswith(want)
    ok &= good; print("%-66s %s  (%s)" % (label, "OK" if good else "WRONG", (cond or "")[:110]))

def run(rig, iq_to=0.5, slew=1.0, secs=3.0, stiff=None, s0=None, ctx=None):
    c = ctx or ctx_for(rig, iq_to)
    cond, rec = R.hold(c, "t", 0.1, iq_to, slew, secs, stiff=stiff, curve_s0=s0)
    return cond, rec, c

c, rec, ctx = run(FakeRig(iq=lambda t: 0.5)); check("quiet rotor, 4 s hold", c, None)
c, rec, ctx = run(FakeRig(speed=lambda t: 2.2 if t > 2.5 else 0.0)); check("3-count sample outside the edge window (C5)", c, "C5")
check("  abort action ran: IDLE sent, stream stopped, zero torque last", ctx.stream.stopped and ctx.rig.idled and ctx.rig.sent[-1] == 0.0 and rec.get("abort") is not None, True) if False else None
ok &= bool(ctx.stream.stopped and ctx.rig.idled and ctx.rig.sent[-2:] == [0.0, 0.0]); print("%-66s %s" % ("  abort action: zero torque twice, IDLE, stream stopped", "OK" if (ctx.stream.stopped and ctx.rig.idled and ctx.rig.sent[-2:] == [0.0, 0.0]) else "WRONG"))
c, *_ = run(FakeRig(speed=lambda t: 2.2 if 0.4 < t < 0.7 else 0.0)); check("3-count sample for 0.3 s inside the edge window (allowed)", c, None)
c, *_ = run(FakeRig(speed=lambda t: 2.2 if 0.4 < t < 1.2 else 0.0)); check("0.8 s above 2 counts inside the edge window (C5)", c, "C5")
c, *_ = run(FakeRig(speed=lambda t: 3.6 if 0.5 < t < 0.52 else 0.0)); check("5-count sample inside the edge window (C5)", c, "C5")
rig = FakeRig(); c = ctx_for(rig, 0.2); cond, rec = R.hold(c, "t", 0.1, 0.5, 1.0, 2.0); check("PDO clamp: demand 0.5 A against a table demand of 0.2 A (C9)", cond, "C9 PDO clamp")
rig = FakeRig(); c = ctx_for(rig, 0.5); open("abort_test_logic.flag", "w").write("123 iqmean100=0.35")
cond, rec = R.hold(c, "t", 0.1, 0.5, 1.0, 2.0); check("logger fast iq rule: abort.flag present (C9)", cond, "C9 fast iq rule"); c.ft.clear()
check("snapshot reports the winding limit (C2)", run(FakeRig(why="winding 51.0 C (start 30.0, limits 50 C / +15 C)"))[0], "C2")
check("snapshot reports the housing limit (C2)", run(FakeRig(why="housing 46.0 C (start 30.0)"))[0], "C2")
check("snapshot reports a low bus (C3)", run(FakeRig(why="bus 21.20 V"))[0], "C3")
check("snapshot reports stop.flag (C8)", run(FakeRig(why="stop.flag"))[0], "C8")
check("snapshot reports an error word (C6)", run(FakeRig(why="error word 0x200"))[0], "C6")
check("mode changed to IDLE behind the snapshot (C11)", run(FakeRig(mode=0x01))[0], "C11")
check("0x254 reads 7.317 A, a reboot (C11)", run(FakeRig(trip=7.317))[0], "C11")
check("status poll gap above 0.5 s (C11)", run(FakeRig(snap_delay=0.7), secs=3.0)[0], "C11")
# stiffness: previous point 0.35 A at 14 counts, k_prev 0.025 A/count; the step to 0.5 A normally lands at 20 counts
stiff = dict(iq_prev=0.35, m_prev=14.0, k_prev=0.025)
check("stiffness as before (6 counts for 0.15 A), 9 s hold", run(FakeRig(counts=lambda t: 20.0), secs=9.0, stiff=stiff)[0], None)
check("stiffness fell 50 % (12 counts for 0.15 A) (C4)", run(FakeRig(counts=lambda t: 26.0), secs=9.0, stiff=stiff)[0], "C4 stiffness")
check("step change under 4 counts is not evaluated", run(FakeRig(counts=lambda t: 16.0), secs=9.0, stiff=stiff)[0], None)
check("creep 10 counts in 15 s (C4)", run(FakeRig(counts=lambda t: 20.0 + 0.8 * max(0.0, t - 1.0)), secs=18.0, stiff=dict(iq_prev=0.35, m_prev=14.0, k_prev=None))[0], "C4 creep")
check("creep 4 counts in 15 s is allowed", run(FakeRig(counts=lambda t: 20.0 + 0.27 * max(0.0, t - 1.0)), secs=18.0, stiff=dict(iq_prev=0.35, m_prev=14.0, k_prev=None))[0], None)
curve = dict(up=[[0.0, 0, 0], [0.35, 14, 1]], hyst=4)
check("S0 curve rule: 40 counts against ~14 + 4 + 10 (C4)", run(FakeRig(counts=lambda t: 40.0), iq_to=0.35, secs=4.0, s0=(curve, 10.0))[0], "C4 (S0")
check("S0 curve rule: 20 counts is inside the limit", run(FakeRig(counts=lambda t: 20.0), iq_to=0.35, secs=4.0, s0=(curve, 10.0))[0], None)
for L, want in ((50, 1.0), (75, 1.125), (100, 1.5), (120, 1.8), (150, 2.25)):
    got = R.expected_trip(L); good = abs(got - want) < 1e-9; ok &= good; print("expected_trip(%d) = %.4f %s" % (L, got, "OK" if good else "WRONG"))
if os.path.exists("abort_test_logic.flag"): os.remove("abort_test_logic.flag")
print("ALL OK" if ok else "FAILURES"); sys.exit(0 if ok else 1)
