"""Offline check of the stop conditions in stopramp.run_step (OB-17, D-FW-2026-11-01-24): a fake rig feeds scripted velocity / position / iq values, no hardware, no CAN. Run: python test_stopramp_logic.py"""
import argparse, math, time, os, sys, types
import stopramp as R

class Ph:
    def add(self, *a, **k): pass

class FakeRig:
    """speed(t) in rad/s rotor, pos(t) in host rad, iq(t) in A; elapsed time counted from construction."""
    def __init__(self, speed=lambda t: 0.0, pos=lambda t: 0.0, iq=lambda t: 0.0):
        self.t0 = time.time(); self.speed, self.pos, self.iq = speed, pos, iq
    def t(self): return time.time() - self.t0
    def pdo3(self, *a): pass
    def hb(self): pass
    def sdo(self, p, timeout=0.05):
        if p == 0x054: return R.S.R.f32bits(self.speed(self.t()) / 15.0) if hasattr(R.S.R, "f32bits") else 0
        if p == 0x060: return R.S.R.f32bits(self.pos(self.t()))
        return 0
    def snapshot(self, mode):
        return None, dict(iq=self.iq(self.t()), bus=22.0)

def mk(dwell=3.0):
    a = argparse.Namespace(ramp_dwell=dwell, defl_margin=10.0, dry=False, dry_ignore_speed=False, iabort=1.2)
    return a

def run(rig, name="S1", dirn=1, k=1.0, dwell=3.0):
    curve = dict(up=[[0.0, 0], [1.0, 100]], hyst=5)
    return R.run_step(rig, mk(dwell), Ph(), name, dirn, 0.0, curve, k)

R.S.R.fl = R.fl = lambda b: R.S.R.bitsf32(b) if b is not None else float("nan")
ok = True
def check(label, cond, want_prefix):
    global ok
    good = (cond or "").startswith(want_prefix) if want_prefix else cond is None
    ok &= good; print("%-58s %s  (%s)" % (label, "OK" if good else "WRONG", cond))

c, _ = run(FakeRig(iq=lambda t: 0.5)); check("quiet rotor, iq on demand, 3 s dwell", c, None)
c, _ = run(FakeRig(speed=lambda t: 2.2 if t > 2.5 else 0.0, iq=lambda t: 0.5)); check("3-count sample (2.2 rad/s) outside the edge window", c, "C5")
c, _ = run(FakeRig(speed=lambda t: 2.2 if 0.4 < t < 0.7 else 0.0, iq=lambda t: 0.5)); check("3-count sample for 0.3 s inside the edge window (allowed)", c, None)
c, _ = run(FakeRig(speed=lambda t: 2.2 if 0.4 < t < 1.2 else 0.0, iq=lambda t: 0.5)); check("above 2 counts for 0.8 s inside the edge window", c, "C5")
c, _ = run(FakeRig(speed=lambda t: 3.6 if 0.5 < t < 0.52 else 0.0, iq=lambda t: 0.5)); check("5-count sample inside the edge window", c, "C5")
c, _ = run(FakeRig(pos=lambda t: (200 if t > 1.5 else 10) * 2 * math.pi / 4096 / 15, iq=lambda t: 0.5)); check("deflection 200 counts above the curve limit (0.5 A: 50+5+10)", c, "C4")
c, _ = run(FakeRig(iq=lambda t: 0.2), dwell=14.0); check("measured iq 0.2 A against a 0.5 A demand (poll mean)", c, "C6")
class W(FakeRig):
    def snapshot(self, mode): return "winding 51.0 C (start 30.0, limits 50 C / +15 C)", dict(iq=0.5, bus=22.0)
c, _ = run(W()); check("winding temperature reported by the rig", c, "C2")
class B(FakeRig):
    def snapshot(self, mode): return "bus 21.20 V", dict(iq=0.5, bus=21.2)
c, _ = run(B()); check("bus below the window", c, "C3")
for L, want in ((50, 1.0), (75, 1.125), (100, 1.5), (120, 1.8), (150, 2.25)):
    got = R.expected_trip(L); ok &= abs(got - want) < 1e-9; print("expected_trip(%d) = %.4f %s" % (L, got, "OK" if abs(got - want) < 1e-9 else "WRONG"))
print("ALL OK" if ok else "FAILURES"); sys.exit(0 if ok else 1)
