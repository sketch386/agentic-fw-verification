"""OB-29 (D-FW-2026-11-01-35): live test of the SWD logger's iq rule forms on the board (zero torque streamed in TORQUE mode, nothing moves; the rule files are written so that the zero-torque iq (mean 0, sigma 0.069 A per
sample) violates them). Run with the logger already going in this directory (runlog.cfg.tmpl, `-Arg 60`, runlog_iqfast.txt present):
    python ob29_rules.py
OB-30 (D-FW-2026-11-01-36): the instant guard needs N consecutive rows (last field, 8 by default); cases below mix N=1 and N=8, a level the zero-torque noise reaches for 8 rows in a row (0.05 A, about half of the rows) and one it does not (0.12 A).
Cases (each: write iqrule.txt with an enable time 0.4 s ahead, measure the time from the enable to abort.flag, clear):
  band     demand 0.35, band 0.075                      -> fires on the mean of the last 100 ms (expected 90 to 160 ms after the enable)
  guard    demand 0.0, sigma 0.010, instant guard 0.12  -> a single row with |iq| >= 0.12 A fires (about 1 row in 25 at sigma 0.069), expected within a fraction of a second
  max      "max 0.0 200 9.0 <enable>"                   -> the mean of |iq| over 200 ms is above 0.0 A: fires at 180 to 250 ms
  maxinst  "max 9.0 200 0.12 <enable>"                  -> instant level 0.12 A on a single row
  quiet    "max 0.35 200 0.45 <enable>"                 -> the real -00 rule on zero torque must NOT fire in 5 s
Prints one line per case and writes ob29_rules_result.json."""
import json, os, sys, time
import run1112 as R
from run1112 import Rig, fl, limit_gate
from hostguard import Stream, FileTrigger, band_line, max_line, abort_action
import argparse

def main():
    a = argparse.Namespace(port="COM6", relay_port="COM5", out=".", dry=False, cmd="ob29_rules", temp_file=None, iabort=1.2)
    rig = Rig(a); st = Stream(rig); ft = FileTrigger()
    m = rig.sdo(0x010, 0.5); e = rig.sdo(0x014)
    if m is None or m > 1 or (e & ~0x400): sys.exit("mode/error not clean: %s %s" % (m, e))
    rig.nmt(0x01); time.sleep(0.2); limit_gate(rig, a, True)
    rig.nmt(0x11); t = time.time()
    while time.time() - t < 0.4: st.pdo3(0.0, 0.0); st.hb(); time.sleep(0.02)
    # (name, rule fields as a list, index of the enable field, must fire)
    cases = [("band", ["0.35", "0.010", "0", "0.45", "0.075", "8"], 2, True),
             ("guard1_level0.12", ["0.0", "0.010", "0", "0.12", "0.075", "1"], 2, True),
             ("guard8_level0.05", ["0.0", "0.010", "0", "0.05", "0.075", "8"], 2, True),
             ("guard8_level0.12", ["0.0", "0.010", "0", "0.12", "0.075", "8"], 2, False),
             ("max_mean", ["max", "0.0", "200", "9.0", "0", "8"], 4, True),
             ("max_instant8_level0.05", ["max", "9.0", "200", "0.05", "0", "8"], 4, True),
             ("quiet_-00", ["max", "0.35", "200", "0.45", "0", "8"], 4, False)]
    out = []
    for name, parts, ie, must in cases:
        ft.clear()
        if os.path.exists("iqrule.txt"): os.remove("iqrule.txt")
        time.sleep(0.3)
        en = int(time.time() * 1000) + 600
        parts = list(parts); parts[ie] = str(en)
        open("iqrule.txt", "w").write(" ".join(parts))
        t0 = time.time(); fired = None; limit = 5.0 if not must else 3.0
        while time.time() - t0 < limit:
            st.pdo3(0.0, 0.0); st.hb(); f = ft.fired()
            if f: fired = f; break
            time.sleep(0.01)
        t_seen = int(time.time() * 1000)
        res = dict(case=name, rule=" ".join(parts), fired=fired, must_fire=must, enable_ms=en)
        if fired:
            try: flag_epoch = int(fired.split()[0]); res["flag_after_enable_ms"] = flag_epoch - en; res["host_saw_after_flag_ms"] = t_seen - flag_epoch
            except ValueError: pass
        out.append(res); print(res)
        if os.path.exists("iqrule.txt"): os.remove("iqrule.txt")
        time.sleep(0.2)
    abort_action(st, "end of rule test")
    json.dump(out, open("ob29_rules_result.json", "w"), indent=1)
    okk = all(bool(r["fired"]) == r["must_fire"] for r in out)
    print("RESULT:", "PASS" if okk else "FAIL"); rig.close(); sys.exit(0 if okk else 1)

if __name__ == "__main__":
    main()
