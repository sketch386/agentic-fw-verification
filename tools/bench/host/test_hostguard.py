"""Offline unit tests of hostguard.py (OB-22, D-FW-2026-11-01-30): Stream, TorqueClamp, abort_action, StatusPoll, FileTrigger. No hardware. Run: python test_hostguard.py"""
import os, struct, sys, time
from hostguard import Stream, TorqueClamp, TorqueLimitExceeded, StreamStopped, StatusPoll, FileTrigger, abort_action, rule_band, rule_guard, band_line, max_line, POLL_HZ, GUARD_ROWS, longest_run, guard_fires

class Rig:
    def __init__(self): self.calls = []
    def pdo3(self, p, t): self.calls.append(("pdo3", t))
    def pdo2(self, p, v): self.calls.append(("pdo2", v))
    def hb(self): self.calls.append(("hb",))
    def idle(self): self.calls.append(("idle",))

ok = True
def check(label, cond):
    global ok; ok &= bool(cond); print("%-70s %s" % (label, "OK" if cond else "WRONG"))

# PDO clamp: demand + 2 %
r = Rig(); st = Stream(r); cl = TorqueClamp(st, 0.615)
cl.send(0.615); cl.send(0.615 * 1.02); cl.send(-0.62)
check("demand, demand + 2 % and a negative value just inside the limit are sent", [c for c in r.calls if c[0] == "pdo3"] == [("pdo3", 0.615), ("pdo3", 0.615 * 1.02), ("pdo3", -0.62)])
try: cl.send(0.615 * 1.03); refused = False
except TorqueLimitExceeded: refused = True
check("demand + 3 % is refused and nothing is sent", refused and len([c for c in r.calls if c[0] == "pdo3"]) == 3 and cl.refused == 1)
try: cl.send(6.0); refused = False
except TorqueLimitExceeded: refused = True
check("a 6.0 Nm command (the torque limit) is refused", refused)
check("readback of the encoded frame equals the value sent (float32)", abs(cl.last_readback - struct.unpack("<f", struct.pack("<f", -0.62))[0]) < 1e-9)
# abort action order and the stream stop
r = Rig(); st = Stream(r); t = abort_action(st, "test")
kinds = [c[0] for c in r.calls]
check("abort action = zero torque, zero torque, IDLE (in this order)", kinds == ["pdo3", "pdo3", "idle"] and r.calls[0][1] == 0.0 and r.calls[1][1] == 0.0)
check("timestamps ordered trigger <= zero <= idle", t["t_trigger"] <= t["t_zero1"] <= t["t_zero2"] <= t["t_idle"])
for fn, args in ((st.pdo3, (0.0, 0.1)), (st.hb, ()), (st.pdo2, (0.0, 1.0))):
    try: fn(*args); raised = False
    except StreamStopped: raised = True
    check("after the abort %s raises StreamStopped (no auto-resend)" % fn.__name__, raised)
check("no frame was sent after the abort", [c[0] for c in r.calls] == ["pdo3", "pdo3", "idle"])
class PosRig(Rig):
    def pdo3(self, p, t): self.calls.append(("pdo3", t, p))
r = PosRig(); st = Stream(r); abort_action(st, "position mode", pos=-0.6123)
check("abort action in POSITION mode carries the measured position (target = measured), never 0.0", [c[2] for c in r.calls if c[0] == "pdo3"] == [-0.6123, -0.6123])
# status poll
p = StatusPoll(0x11, 2.25)
check("poll ok", p.poll(lambda: 0x11, lambda: 0, lambda: 2.25) is None)
check("poll: mode change", "mode" in p.poll(lambda: 0x01, lambda: 0, lambda: 2.25))
check("poll: error word", "error" in p.poll(lambda: 0x11, lambda: 0x200, lambda: 2.25))
check("poll: the latched RX fault bit 0x400 alone is ignored", p.poll(lambda: 0x11, lambda: 0x400, lambda: 2.25) is None)
check("poll: 0x254 mismatch (1.5 against 2.25)", "0x254" in p.poll(lambda: 0x11, lambda: 0, lambda: 1.5))
check("poll: a reboot (0x254 reads 7.317)", "0x254" in p.poll(lambda: 0x11, lambda: 0, lambda: 7.317))
check("poll: no reply", "no reply" in p.poll(lambda: None, lambda: None, lambda: float("nan")))
clock = [100.0]; p2 = StatusPoll(0x11, 2.25, min_hz=2.0, clock=lambda: clock[0])
clock[0] += 0.4; check("poll gap of 0.4 s is fine at 2 Hz", p2.poll(lambda: 0x11, lambda: 0, lambda: 2.25) is None)
clock[0] += 0.6; check("poll gap of 0.6 s exceeds 0.5 s", "gap" in (p2.poll(lambda: 0x11, lambda: 0, lambda: 2.25) or ""))
# file trigger
ft = FileTrigger("abort_test.flag"); ft.clear()
check("no file, no trigger", ft.fired() is None)
open("abort_test.flag", "w").write("123 iqmean100=0.35"); check("file present = trigger with its text", "iqmean100" in (ft.fired() or ""))
ft.clear(); check("clear removes it", ft.fired() is None)
# OB-29 band, guard and rule lines (Chief Engineer D-KB-2026-11-02-02): bands S0 0.075 S1 0.10 S2 0.13 S3 0.16 S4 0.20 A; guards S0 0.45 S1 0.675 S2 0.90 S3 1.08 S4 1.30 A
for name, iq, L, band, guard in (("S0", 0.35, 0.5, 0.075, 0.45), ("S1", 0.50, 0.75, 0.10, 0.675), ("S2", 0.65, 1.0, 0.13, 0.90), ("S3", 0.80, 1.2, 0.16, 1.08), ("S4", 1.00, 1.5, 0.20, 1.30)):
    check("%s band %.3f A (sigma of the mean 0.01 A) and instant guard %.3f A" % (name, band, guard), abs(rule_band(iq, 0.01) - band) < 1e-9 and abs(rule_guard(iq, L) - guard) < 1e-9)
check("band follows 3 sigma of the mean when it is larger (sigma 0.04: 0.12 A at S0)", abs(rule_band(0.35, 0.04) - 0.12) < 1e-9)
check("the floor 0.075 A holds at a small demand (0.10 A)", abs(rule_band(0.10, 0.005) - 0.075) < 1e-9)
check("band_line has demand, sigma, enable, guard, floor, rows (8)", band_line(-0.5, 0.0123, 1700000000000, 0.75).split() == ["-0.5000", "0.01230", "1700000000000", "0.6750", "0.0750", "8"])
check("max_line for -00: 0.35 A over 200 ms, instant 0.45 A on 8 consecutive rows", max_line(0.35, 200, 0.45, 1700000000000).split() == ["max", "0.3500", "200", "0.4500", "1700000000000", "8"])
check("12-row variant is a parameter", band_line(0.35, 0.01, 1, 0.5, rows=12).split()[-1] == "12" and GUARD_ROWS == 8)
seq = [0.5] * 7 + [0.2] + [0.5] * 7
check("guard mirror: seven rows, a gap, seven rows does not fire at 8 rows", longest_run(seq, 0.45) == 7 and not guard_fires(seq, 0.45))
check("guard mirror: eight consecutive rows fire; a negative row counts by magnitude", guard_fires([0.1] + [-0.5] * 8, 0.45) and not guard_fires([-0.5] * 7, 0.45))
check("12 rows needs 12", guard_fires([0.5] * 12, 0.45, 12) and not guard_fires([0.5] * 11, 0.45, 12))
check("status poll rate is 10 Hz", POLL_HZ == 10.0)
clock = [100.0]; p3 = StatusPoll(0x13, 1.0, min_hz=2.0, clock=lambda: clock[0])
for _ in range(20):
    clock[0] += 0.1; r_ = p3.poll(lambda: 0x13, lambda: 0, lambda: 1.0)
check("20 polls at 10 Hz: no gap alarm, worst gap 0.1 s", r_ is None and abs(p3.worst_gap - 0.1) < 1e-6 and p3.polls == 20)
print("ALL OK" if ok else "FAILURES"); sys.exit(0 if ok else 1)
