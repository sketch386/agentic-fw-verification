"""Offline check of ladder.py (OB-31, D-FW-2026-11-01-37): fake rig with a breakaway model, no hardware. Run: python test_ladder_logic.py"""
import argparse, json, os, struct, sys, time, glob
import ladder as L

class _T:
    time = staticmethod(time.time)
    sleep = staticmethod(lambda s: time.sleep(min(s, 0.02)))
L.time = _T
L.input = lambda prompt: "OUTPUT MID-TRAVEL" if "MID" in prompt else "HAND ON SUPPLY"
open("release_ladder.txt", "w").write("test release")

def f32(x): return struct.unpack("<I", struct.pack("<f", x))[0]
L.fl = lambda b: struct.unpack("<f", struct.pack("<I", b))[0] if b is not None else float("nan")

class FakeRig:
    """breakaway: iq demand (A) at or above which a 30 ms pulse moves the output by `step` deg; the pulse size is read from the last PDO_3 torque."""
    def __init__(self, breakaway=0.5, step=2.0, trip_by_rung=None, mode_after=1, minus_stuck=False):
        self.minus_stuck = minus_stuck
        self.pos = 0.3; self.breakaway = breakaway; self.step = step; self.last_tq = 0.0; self.max_tq = 0.0; self.mode = 0; self.pdos = []; self.limit = 0.5; self.mode_after = mode_after
        self.expect_trip = 1.0; self.trips = trip_by_rung or {0.5: 1.0, 0.75: 1.125, 1.0: 1.5}
        class C: write = staticmethod(lambda s: None)
        self.csv = C()
    def sdo(self, p, timeout=0.05):
        if p == 0x060: return f32(self.pos)
        if p == 0x010: return self.mode_after if self.mode == 0x01 else self.mode
        if p == 0x014: return 0
        if p == 0x254: return f32(self.trips.get(self.limit, 0.0))
        if p == 0x01C: return f32(15.0)
        return 0
    def hb(self): pass
    def nmt(self, m):
        self.mode = m
        if m == 0x11: self._moved = False
    def idle(self): self.mode = 0x01
    def pdo3(self, p, tq):
        self.pdos.append(tq); self.max_tq = max(self.max_tq, abs(tq))
        if abs(tq) > 0 and self.mode == 0x11 and abs(tq) / (15 * 0.082) >= self.breakaway - 1e-6 and not getattr(self, "_moved", False) and not (self.minus_stuck and tq < 0):
            self.pos += (1 if tq > 0 else -1) * self.step * L.DEG; self._moved = True
        if tq == 0.0: self._moved = False if False else getattr(self, "_moved", False)
    def snapshot(self, mode): return None, dict(iq=0.0, bus=22.0, mode=self.mode, error=0, trip=self.trips.get(self.limit, 0.0))
    def temp(self): return None
    def housing(self): return None

import stopramp as SR
def run(rig, rungs="a,b,c", n=1, all_rungs=False, dry=False):
    def set_limit(r, a, hund): rig.limit = hund / 100.0; return "fake ack"
    SR.set_limit = set_limit; SR.zero_hold = lambda r, s: None
    SR.read_trip = lambda r, k=5: (rig.trips.get(rig.limit, 0.0), [rig.trips.get(rig.limit, 0.0)] * k)
    a = argparse.Namespace(dry=dry, rungs=rungs, n=n, all_rungs=all_rungs, limit_file="x", image_sha="", expect_trip=1.0, limit_a=0.5, out=".")
    open("x", "w").write("")
    rig.a = a
    L.recheck = lambda r, a_: None
    for f in glob.glob("ladder_result_*.json"): os.remove(f)
    rc = L.cmd_run(rig, a)
    res = json.load(open(glob.glob("ladder_result_*.json")[0])); os.remove(glob.glob("ladder_result_*.json")[0]); os.remove("x")
    return res

ok = True
def chk(label, cond, note=""):
    global ok; ok &= bool(cond); print("%-76s %s  (%s)" % (label, "OK" if cond else "WRONG", note))

# breakaway at 0.5 A: rung a no motion, rung b moves in both directions -> stops, rung c not run
res = run(FakeRig(breakaway=0.5), n=1)
chk("rung a (0.35 A) shows no motion, rung b moves both ways, ladder stops at b", [r["rung"] for r in res["rungs"]] == ["a", "b"] and not res["rungs"][0]["all_moved"] and res["rungs"][1]["all_moved"] and "breakaway found" in (res["stop_reason"] or ""), str(res["stop_reason"]))
chk("each rung pulses in both directions, alternating +, -", [p["sign"] for p in res["rungs"][0]["pulses"]] == [1.0, -1.0])
chk("pulse displacement in the pulse direction is positive when it moved (2.0 deg)", all(abs(p["disp_deg_out"] - 2.0) < 0.01 for p in res["rungs"][1]["pulses"]))
chk("0x254 recorded per rung: 1.000 then 1.125", [r["read_0x254"] for r in res["rungs"]] == [1.0, 1.125])
# no motion anywhere
res = run(FakeRig(breakaway=9.0), n=1)
chk("no motion at any rung: all three rungs run and the result says NO MOTION (Chief Engineer decides)", [r["rung"] for r in res["rungs"]] == ["a", "b", "c"] and "NO MOTION" in (res["stop_reason"] or ""), str(res["stop_reason"]))
# a reboot (0x254 off) at rung b
res = run(FakeRig(breakaway=9.0, trip_by_rung={0.5: 1.0, 0.75: 7.317, 1.0: 1.5}), n=1)
chk("0x254 = 7.317 A at rung b: NO-GO, no pulse at that rung", res["rungs"][-1]["rung"] == "b" and res["rungs"][-1]["pulses"] == [] and "NO-GO" in (res["stop_reason"] or ""), str(res["stop_reason"]))
# large single motion
res = run(FakeRig(breakaway=0.3, step=7.0), n=1)
chk("a pulse that moves the output 7 deg stops the ladder (single pulse limit 5 deg)", "single pulse" in (res["stop_reason"] or ""), str(res["stop_reason"]))
# net travel: the - pulses stay stuck, the + pulses move 4 deg each -> net grows 4 deg per pair
res = run(FakeRig(breakaway=0.3, step=4.0, minus_stuck=True), n=4, rungs="a")
chk("net travel beyond 10 deg stops the ladder", "net travel" in (res["stop_reason"] or ""), str(res["stop_reason"]))
# mode after the abort action is not IDLE
res = run(FakeRig(breakaway=0.3, mode_after=0x11), n=1)
chk("mode not IDLE after the abort action stops the ladder", "after the abort action" in (res["stop_reason"] or ""), str(res["stop_reason"]))
# dry run
res = run(FakeRig(breakaway=0.3), n=1, dry=True)
chk("dry run: every pulse is zero torque, nothing moved, three rungs run", [r["rung"] for r in res["rungs"]] == ["a", "b", "c"] and all(not p["moved"] for r in res["rungs"] for p in r["pulses"]) and res["rungs"][0]["pulses"][0]["clamp_max_sent_out"] == 0.0, str(res["stop_reason"]))
# the clamp limits the torque: demand + 2 %
rig = FakeRig(breakaway=9.0); res = run(rig, rungs="c", n=1)
chk("rung c pulse torque is 0.65 x 15 x 0.082 = 0.80 Nm (clamp +2 %)", abs(rig.max_tq - 0.65 * 15 * 0.082) < 1e-3, "%.4f Nm" % rig.max_tq)
os.remove("release_ladder.txt")
print("ALL OK" if ok else "FAILURES"); sys.exit(0 if ok else 1)
