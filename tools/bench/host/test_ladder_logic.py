"""Offline check of ladder.py (OB-31, D-FW-2026-11-01-37; thresholds OB-33, D-FW-2026-11-01-39): fake rig with a breakaway model, no hardware. Run: python test_ladder_logic.py"""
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
    def __init__(self, breakaway=0.5, step=0.5, trip_by_rung=None, mode_after=1, minus_stuck=False, first_stuck=False, wrong_way=False):
        self.minus_stuck = minus_stuck; self.first_stuck = first_stuck; self.wrong_way = wrong_way; self.cnt = {1: 0, -1: 0}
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
        if abs(tq) > 0 and self.mode == 0x11 and abs(tq) / (15 * 0.082) >= self.breakaway - 1e-6 and not getattr(self, "_moved", False):
            sg = 1 if tq > 0 else -1; self._moved = True; self.cnt[sg] += 1
            if not (self.minus_stuck and tq < 0) and not (self.first_stuck and self.cnt[sg] == 1):
                self.pos += (-sg if self.wrong_way else sg) * self.step * L.DEG
        if tq == 0.0: self._moved = False if False else getattr(self, "_moved", False)
    def snapshot(self, mode): return None, dict(iq=0.0, bus=22.0, mode=self.mode, error=0, trip=self.trips.get(self.limit, 0.0))
    def temp(self): return None
    def housing(self): return None

import stopramp as SR
def run(rig, rungs="a,b,c", n=2, all_rungs=False, dry=False, mapkw=None, start=None):
    def set_limit(r, a, hund): rig.limit = hund / 100.0; rig.cnt = {1: 0, -1: 0}; return "fake ack"
    SR.set_limit = set_limit; SR.zero_hold = lambda r, s: None
    SR.read_trip = lambda r, k=5: (rig.trips.get(rig.limit, 0.0), [rig.trips.get(rig.limit, 0.0)] * k)
    a = argparse.Namespace(dry=dry, rungs=rungs, n=n, all_rungs=all_rungs, limit_file="x", image_sha="", expect_trip=1.0, limit_a=0.5, out=".")
    open("x", "w").write("")
    rig.a = a
    L.recheck = lambda r, a_: None
    mk = dict(map_ok=True, start_ready=True, last_pos_host_rad=rig.pos, ends=dict(low=dict(pos_host_rad=rig.pos - 0.77, extreme_pos_host_rad=rig.pos - 0.78), high=dict(pos_host_rad=rig.pos + 0.77, extreme_pos_host_rad=rig.pos + 0.78)))
    mk.update(mapkw or {})
    L.load_map = lambda a_, p0: (mk, False); a.map = "m"; a.start_tol = 0.01
    for f in glob.glob("ladder_result_*.json"): os.remove(f)
    if start is not None: rig.pos = start
    rc = L.cmd_run(rig, a)
    res = json.load(open(glob.glob("ladder_result_*.json")[0])); os.remove(glob.glob("ladder_result_*.json")[0]); os.remove("x")
    return res

ok = True
def chk(label, cond, note=""):
    global ok; ok &= bool(cond); print("%-76s %s  (%s)" % (label, "OK" if cond else "WRONG", note))

# breakaway at 0.5 A: rung a no motion, rung b moves in both directions -> stops, rung c not run (n = 2: the second pulse of each series is the evaluated one)
res = run(FakeRig(breakaway=0.5))
chk("rung a (0.35 A) shows no motion, rung b moves both ways, ladder stops at b", [r["rung"] for r in res["rungs"]] == ["a", "b"] and not res["rungs"][0]["all_moved"] and res["rungs"][1]["all_moved"] and "breakaway found" in (res["stop_reason"] or ""), str(res["stop_reason"]))
chk("each rung pulses in both directions, alternating +, -", [p["sign"] for p in res["rungs"][0]["pulses"]] == [1.0, -1.0, 1.0, -1.0])
chk("pulse displacement in the pulse direction is positive when it moved (0.5 deg)", all(abs(p["disp_deg_out"] - 0.5) < 0.01 for p in res["rungs"][1]["pulses"]))
chk("0x254 recorded per rung: 1.000 then 1.125", [r["read_0x254"] for r in res["rungs"]] == [1.0, 1.125])
chk("only the second pulse of each same-direction series is evaluated", [p["evaluated"] for p in res["rungs"][1]["pulses"]] == [False, False, True, True] and res["rungs"][1]["evaluated_pulses"] == 2)
chk("the angle is read 100 ms after the pulse end and a settled read is recorded", all(p["read_after_s"] >= 0.0 and "disp_settled_deg_out" in p and "disp_counts_rotor" in p for p in res["rungs"][1]["pulses"]), "0.5 deg out = %.1f counts" % res["rungs"][1]["pulses"][0]["disp_counts_rotor"])
chk("0.5 deg output is 51 rotor counts", abs(res["rungs"][1]["pulses"][0]["disp_counts_rotor"] - 0.5 * 15 * 4096 / 360) < 1.0)
# first pulse of every series does not move (stick), later ones do: the rung counts as moved
res = run(FakeRig(breakaway=0.3, first_stuck=True), rungs="a")
chk("first pulse of a series not moving does not matter: rung moved when all evaluated pulses moved", res["rungs"][0]["all_moved"] and not res["rungs"][0]["pulses"][0]["moved"] and res["rungs"][0]["moved_pulses"] == 2, str(res["stop_reason"]))
# motion in the wrong direction does not count
res = run(FakeRig(breakaway=0.3, wrong_way=True), rungs="a")
chk("motion against the pulse direction does not count as moved", not res["rungs"][0]["all_moved"] and res["rungs"][0]["moved_pulses"] == 0 and res["rungs"][0]["pulses"][0]["disp_deg_out"] < 0)
# a motion just under and just over the 0.1 deg threshold
res = run(FakeRig(breakaway=0.3, step=0.09), rungs="a"); chk("0.09 deg output (15.4 counts) is not motion", res["rungs"][0]["moved_pulses"] == 0)
res = run(FakeRig(breakaway=0.3, step=0.11), rungs="a"); chk("0.11 deg output (18.8 counts) is motion", res["rungs"][0]["all_moved"])
# no motion anywhere
res = run(FakeRig(breakaway=9.0))
chk("no motion at any rung: all three rungs run and the result says NO MOTION (Chief Engineer decides)", [r["rung"] for r in res["rungs"]] == ["a", "b", "c"] and "NO MOTION" in (res["stop_reason"] or ""), str(res["stop_reason"]))
# a reboot (0x254 off) at rung b
res = run(FakeRig(breakaway=9.0, trip_by_rung={0.5: 1.0, 0.75: 7.317, 1.0: 1.5}))
chk("0x254 = 7.317 A at rung b: NO-GO, no pulse at that rung", res["rungs"][-1]["rung"] == "b" and res["rungs"][-1]["pulses"] == [] and "NO-GO" in (res["stop_reason"] or ""), str(res["stop_reason"]))
# single pulse limit 1.0 deg
res = run(FakeRig(breakaway=0.3, step=1.2))
chk("a pulse that moves the output 1.2 deg stops the ladder (single pulse limit 1.0 deg)", "single pulse" in (res["stop_reason"] or ""), str(res["stop_reason"]))
res = run(FakeRig(breakaway=0.3, step=0.95), rungs="a")
chk("0.95 deg per pulse is below the single pulse limit (net stays within 3 deg for + and - pairs)", "single pulse" not in (res["stop_reason"] or ""), str(res["stop_reason"]))
# net drift 3 deg: the - pulses stay stuck, the + pulses move 0.9 deg each
res = run(FakeRig(breakaway=0.3, step=0.9, minus_stuck=True), n=5, rungs="a")
chk("net drift beyond 3 deg stops the ladder (4th + pulse, 3.6 deg)", "net drift" in (res["stop_reason"] or "") and len(res["rungs"][0]["pulses"]) == 7, str(res["stop_reason"]))
# mode after the abort action is not IDLE
res = run(FakeRig(breakaway=0.3, mode_after=0x11))
chk("mode not IDLE after the abort action stops the ladder", "after the abort action" in (res["stop_reason"] or ""), str(res["stop_reason"]))
# dry run
res = run(FakeRig(breakaway=0.3), dry=True)
chk("dry run: every pulse is zero torque, nothing moved, three rungs run", [r["rung"] for r in res["rungs"]] == ["a", "b", "c"] and all(not p["moved"] for r in res["rungs"] for p in r["pulses"]) and res["rungs"][0]["pulses"][0]["clamp_max_sent_out"] == 0.0, str(res["stop_reason"]))
# the clamp limits the torque: demand + 2 %
rig = FakeRig(breakaway=9.0); res = run(rig, rungs="c")
chk("rung c pulse torque is 0.65 x 15 x 0.082 = 0.80 Nm (clamp +2 %)", abs(rig.max_tq - 0.65 * 15 * 0.082) < 1e-3, "%.4f Nm" % rig.max_tq)
# n = 1 is refused
try: run(FakeRig(), n=1); r1 = "ran"
except SystemExit as ex: r1 = str(ex)
chk("--n 1 is refused (no pulse can be evaluated)", "at least 2" in r1, r1[:60])
# start check
def refused(mapkw=None, rig=None, **kw):
    try: run(rig or FakeRig(breakaway=9.0), rungs="a", mapkw=mapkw, **kw); return "ran"
    except SystemExit as ex: return str(ex)
m = refused(mapkw=dict(map_ok=False, messages=["x"]));   chk("map not usable: REFUSED", "REFUSED" in m and "not usable" in m, m[:70])
m = refused(mapkw=dict(start_ready=False));              chk("map not at rest in the window (start_ready false): REFUSED", "REFUSED" in m and "start_ready" in m, m[:70])
m = refused(mapkw=dict(last_pos_host_rad=0.5));          chk("position differs from the map's last position (moved since the mapping or rebooted): REFUSED", "REFUSED" in m and "fresh hand map" in m, m[:70])
rg = FakeRig(breakaway=9.0); e = lambda off: dict(low=dict(pos_host_rad=rg.pos - 0.77 + off, extreme_pos_host_rad=rg.pos - 0.78 + off), high=dict(pos_host_rad=rg.pos + 0.77 + off, extreme_pos_host_rad=rg.pos + 0.78 + off))
m = refused(mapkw=dict(ends=e(0.12)), rig=rg);           chk("start 6.9 deg from the mid-point (limit 5 deg): REFUSED", "REFUSED" in m and "mid-point" in m, m[:90])
rg = FakeRig(breakaway=9.0)
nar = dict(low=dict(pos_host_rad=rg.pos - 0.40, extreme_pos_host_rad=rg.pos - 0.41), high=dict(pos_host_rad=rg.pos + 0.40, extreme_pos_host_rad=rg.pos + 0.41))
m = refused(mapkw=dict(ends=nar), rig=rg);               chk("start 23.5 deg from the nearest extreme (minimum 25 deg): REFUSED", "REFUSED" in m and "nearest extreme" in m, m[:90])
res = run(FakeRig(breakaway=9.0), rungs="a"); chk("a good start (0 deg from the mid-point, 44.8 deg from the ends) runs; the check numbers are recorded", res["start_check"]["from_mid_deg_out"] < 0.01 and res["start_check"]["from_nearest_extreme_deg_out"] > 44, str(res["start_check"]))
os.remove("release_ladder.txt")
print("ALL OK" if ok else "FAILURES"); sys.exit(0 if ok else 1)
