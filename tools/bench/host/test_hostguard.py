"""Offline unit tests of hostguard.py (OB-22, D-FW-2026-11-01-30): Stream, TorqueClamp, abort_action, StatusPoll, FileTrigger. No hardware. Run: python test_hostguard.py"""
import os, struct, sys, time
from hostguard import Stream, TorqueClamp, TorqueLimitExceeded, StreamStopped, StatusPoll, FileTrigger, abort_action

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
print("ALL OK" if ok else "FAILURES"); sys.exit(0 if ok else 1)
