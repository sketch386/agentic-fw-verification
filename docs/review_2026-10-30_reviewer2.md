# Independent review 2, 2026-10-30 (reviewer 2, static, read-only)

Scope: commit 1036022 (stall counter reset), D-FW-2026-10-30-09/-13/-14, bench data t2026-10-30-s2_*, h4*, h5*, tools/bench/host/*.py. No hardware touched, no production file edited.

## Verdicts
| # | Item | Verdict |
|---|------|---------|
| 1 | Stall counter reset on every mode change | REVISION REQUIRED (minor) |
| 2 | Not resetting s_overcurrent_ticks / s_overspeed_ticks | ACCEPTED (with a cheap optional tidy) |
| 3 | H4 / H5 criteria and evidence | ACCEPTED (analysis caveats below) |
| 4 | 106-109 rad/s against the 100 rad/s limit | ACCEPTED (document it) |
| 5 | Further tests | 4 proposed |

## 1. Stall counter
Code: `Core/Src/foc_controller.c:1377` zeroes `s_stall_ticks` inside `if (mode != s_prev_mode)` (1366-1387). The stale-counter case it targets is real: before 342/337 ms, after 1093/1091/1097 ms (`t2026-10-30-s2_stallstale_before/after.out`).

Paths checked:
- Trip to IDLE inside the same tick (`tripToIdle`, 1099-1102, called at 1586/1604/1623/1637/1656/1665): sets the mode, the next tick sees `mode != s_prev_mode`, so the counter is zeroed. Covered. The stall trip itself also zeroes it (1622).
- Watchdog forcing DAMPING, host IDLE then closed loop: same block, covered, as long as at least one tick runs between the two mode values.
- Gap (low probability): two mode requests inside ONE tick period (about 94 us) leave `s_prev_mode == mode`. The Rx drain handles up to 3 frames per callback (CLAUDE.md, D-FW-2026-10-24-16), so NMT IDLE followed by NMT VELOCITY can both be applied between two ticks. Then neither the counter nor the PI/target reset happens. Needs a host that sends two 8-byte NMT frames back to back (about 110 us each on the wire, so only just possible). Impact is limited to the F3 carry-over, not a new hazard. Untested.
- Mode set while the tick is not running: no control output then, and the IWDG is fed only while the tick runs (CLAUDE.md), so the counter cannot advance. Not an issue.

Real weakness (new with the fix): the zeroing also runs on the closed-loop to closed-loop `keep_pi` path (1371-1385), where the counter is live and legitimate. A host (buggy or hostile) that alternates VELOCITY/POSITION/TORQUE requests at intervals under 1 s while the rotor is blocked restarts the 1.0 s timer each time, so ERROR_STALL (0x400000) never fires and the joint sits at the current limit indefinitely. There is no thermal limit or I2t (docs/open_gaps.md, test_index "Not tested" 2026-10-29), so stall is the only protection for a blocked rotor. Before the fix the leaky counter (1627, minus 8 per non-qualifying tick) only lost a few ticks per request while the demand rebuilt after the target zeroing (1382-1383). Credibility: low as an attack (needs bus access, and the same host can simply command the current), moderate as a host-software bug (a planner that re-issues the mode each cycle at 10-100 Hz is plausible). On a humanoid joint a blocked-rotor hold at the limit with no trip is the exact case the trip exists for.
Requested change: zero `s_stall_ticks` only when `!keep_pi` (move it into the `else` branch next to `CurrentController_reset`), which still fixes F3 (the stale value comes from IDLE/DAMPING, never from a live closed-loop session). Add a test (section 5, A). If the Owner prefers the simple form, record the alternation hole as an open gap.

## 2. s_overcurrent_ticks (3) and s_overspeed_ticks (20)
Agree. Both reset on the first non-qualifying tick (1608, 1641) and only count inside the commutated block (1592), so a stale value of at most 2 (resp. 19) can only shorten the first trip by that many ticks (<= 190 us resp. <= 1.8 ms). Direction is fail-safe; the cost is a possible nuisance trip when a single 94 us spike above 7.5 A or 150 rad/s lands at session start. Note the overcurrent counter is also used in MODE_CALIBRATION (1592). Optional: zero both in the same block for symmetry (consistent with the "more diagnostics" preference); not required.

## 3. H4 / H5
Criteria were stated before the run (D-FW-2026-10-30-14) and are measurable (1.0 +- 0.15 s; peak < 3 A; error bits). I re-ran `h4_analyze.py` on the committed data: 7 drop rows, each 0x40, no premature 0x02 rows during the 3 s heartbeat-only/PDO-only holds (W5/W6), so keep-alive is supported by the raw rows even though the script does not test it (it reports only the first 0x02 row at or after `lf - 0.05`, `h4_analyze.py` line `drop = next(...)`). Weaknesses:
- "+0.95 s" is printed to 2 decimals but the monitor rows are 100 ms apart (`host_mon.cfg.tmpl:42`) and the offset comes from ONE global alignment on the first mode request (a row printed on mode change, not the request time). Resolution is about +-0.1 s; the identical 0.95 in all 7 cases is a quantisation/offset artefact, not a measured watchdog constant. The `last_frame` mark (`h4_watchdog.py silence()`) is taken after the 50 ms sleep that follows the last frame, so the true silence is about 1.00 s. Pass stands, report it as 1.0 s +-0.1.
- No per-case re-alignment, so clock drift between Python and OpenOCD over the 65 s run is unchecked (small here).
- The script never asserts anything (prints only); "error cleared after re-entry" (W7) and "no drop" are read by eye. Add asserts and a per-case exit code.
- ipk3 is the firmware latched peak, cleared after 1.5 s in IDLE (`host_mon.cfg.tmpl:55`), so 10 Hz sampling does not miss peaks. Good. But the window ends at drop+1.5 s and the peak is cleared only in IDLE; confirm no carry between cases (rest 4-5 s covers it).
- H5: n = 1 per case, one direction only, no POSITION or negative-speed requests; the 3.17 A outlier of -02 did not recur in one run, which is not evidence it is gone (rare blip). The 2.44 A worst case is 81 % of the 3 A abort, so the margin is thin. H5 data should state the bus peak during DAMPING/IDLE braking from 100+ rad/s (see test C).

## 4. 106-109 rad/s vs the 100 rad/s limiter
Observed in free rotor, no load, 22 V (D-FW-2026-10-30-14). Margin to the 150 rad/s overspeed trip is 38 %, so no trip risk at the measured level. Real risks: (a) the overshoot was measured at one bus voltage and unloaded; a gravity- or externally-driven joint can exceed the setpoint further and reach the overspeed trip, which goes to IDLE (joint free, open policy question F5 of D-FW-2026-10-30-09); (b) braking from 109 rad/s adds regen (section 5 C); (c) any statement "limit 100 rad/s" in CLAUDE.md is a setpoint limit, not a speed bound. Agree with no change now; add one line to CLAUDE.md/open_gaps that the true ceiling in torque and position hold is about 109 rad/s rotor (7.3 rad/s at the joint at 15:1) until a joint speed limit is specified.

## 5. Proposed tests (rig: board 2, free rotor, USB-CAN, 22 V/1 A, 3 A abort)
A. Stall-timer alternation (new, from item 1). Frozen-angle hook as in `host_stall`/`host_stallstale`, limit 0.5 A. Host alternates VELOCITY/POSITION requests every 0.5 s for 6 s with PDOs, then a control with no alternation. Accept: with the fix as merged expect NO trip (documents the hole); after the `!keep_pi` change, ERROR_STALL within 1.2 s in all 5 repeats and 0 trips in the 60 s mode-storm control.
B. Double mode request inside one tick. Counter preset 10000 by SWD in IDLE, then NMT IDLE and NMT VELOCITY back to back (USB-CAN, minimal gap), 20 repeats. Accept: either trip time >= 1.0 s (counter zeroed) or, if shorter, a recorded finding with the gap measured; PI start current peak < 3 A.
C. Regen from the overshoot speed. From the torque-mode limiter hold (about 105 rad/s) request DAMPING, VELOCITY 0, IDLE (3 each, the H5 targets), log bus voltage at the finest monitor rate. Accept: bus <= 26.0 V (OV trip is 25.6/25.4), ERROR_OVER_VOLTAGE or regen cut behaves as in T-2026-10-30-OV, 3-tick peak < 3 A, supply and board survive. Not covered: T-OV was 10 rad/s only.
D. CAN-borne load during spin. USB-CAN host sends PDO_2 at 1 kHz plus heartbeats and random mode requests (VELOCITY/POSITION/TORQUE/DAMPING/IDLE) for 5 min with the rotor at 30 rad/s. Accept: peak < 3 A, FIFO lost (0x220) = 0 or explained, RX-fault 0x400 only for deliberate bad frames, no watchdog false drop, no reset. Existing T-2026-10-29-06 storm was SWD-driven, H4/H5 are low rate; this covers the real-host path.

Dropped as duplicates: power cuts (T1, P4), cold starts (P5), SDO hostile frames (H2), flash window (H3), watchdog drop (H4, T-2026-10-28-10).
