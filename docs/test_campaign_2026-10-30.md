# Test campaign 2026-10-30: open items, second pass (autonomous, Owner unreachable)

Follow-up of `test_campaign_2026-10-29.md` and its report. Same rules and envelope (22 V, 1 A supply limit set by the Owner, bus 26.0 V max, no loaded run, 3 A phase-current bench abort and 3-tick rule, PWM off first, FAULT-POLICY commits with a before/after bench test, tag `known-good-pre-*` before each merge, plain images and saved config page at the end). Written before any test ran.

## 0. Supply
No test below needs a different current limit: calibration peaks (2.6 A phase) and torque-limit saturation at no load stay well under 1 A at the supply (the winding loss is a few W). **Needs the Owner, not executed here:** the energized over-voltage regen cut (OV 25.6 / 25.4 V) needs the supply at about 25.8 V (envelope maximum 26.0 V) and a way to make the rotor regenerate; the board-1 bus-gain calibration needs a DMM. Both stay in open_gaps.

## 1. Plan (value / cost; everything under 1 hour first, 1 hour or longer last)

| ID | Item (open since) | Method | Pass / action |
|---|---|---|---|
| P1 | ADC freshness guard: (a) readiness gate does not look at the stale count, (b) guard only tested at 20 rad/s (campaign 1, -05) | stop the injected ADC at 40 and 70 rad/s (JADSTP), and try a closed-loop entry while stopped | trip with ERROR_CURRENT_SENSE_FAULT, peak < 3 A; gate refuses entry (ERROR_NOT_READY) if the fix is needed |
| P2 | Mode requests: other source modes (TORQUE, POSITION, CURRENT), above 72 rad/s (90 and 100 rad/s), from torque-limit saturation (-03 not covered) | `host_transitions` extended; torque saturation via a torque command above the limiter | closed-loop peaks < 3 A; any > 3 A is a finding and a fix |
| P3 | No stall / locked-rotor detection (open_gaps, D-FW-2026-10-29 report): velocity or position mode against a blocked rotor holds the current limit forever | design a conservative detector (q-axis current at the limit and speed below a threshold for a time -> trip), test it WITHOUT a real stall: hook freezes the encoder angle and the current limit is lowered by hook to 0.5 A so the supply stays under 1 A; false-trip check in soaks | stalled case trips within the time, normal runs (including reversals and torque-limiter holds) never trip; FAULT-POLICY commit, thresholds are the engineer's choice |
| P4 | Config page loss on a torn store (Owner decision open since D-FW-2026-10-28-12, delegated now): single page loses the calibration in 7-23 % of cuts | two-page record with a sequence number (page 62 and 63, newest valid wins, store alternates), linker CONFIG region 4 KB, old single-page records still load | resets and cuts in the store window: calibration is never lost (old or new record always valid), 0 hangs, defaults only on a blank pair; FAULT-POLICY commit |
| P5 | Regression on the final image: hostile-frame matrix, forced I2C failures, stuck-bus matrix, cold starts, 30 min soak with board 1 | existing templates | no change from the 2026-10-29 results |
| L1 | 2 h combined soak with real heartbeats (all of the above merged) | `soak_run.ps1 -Mins 120` | 0 trips, 0 events over 3 A, 0 resets |
| L2 | 1 h continuous spin at 20 rad/s with periodic reversals and SDO polls (thermal / drift of the sensors at no load) | `longrun.ps1` | no error, phase-offset and iq drift small |

## 2. Not planned
Frozen encoder with a valid status and a real stall (outside the envelope: needs a blocked rotor); loaded runs, thermal under load, HW-005; a real ADC fault; the real 49.7-day uptime.

## 3. Third pass (same day, after the OV tests; written before the tests ran)
Already tested (D-IDs): power cuts (D-FW-2026-10-28-01, -10-29-06, -10-30-04), bus-off (-10-24-11, -10-28-02), Rx FIFO (-10-24-12/-13/-14), heavy frames (-10-28-03), hostile matrix (-10-29-02), mode requests (-10-29-03/-04, -10-30-02), ADC guard (-10-29-05, -10-30-01), stall (-10-30-03), config store (-10-29-01, -10-30-04), OV (-10-30-06), soaks (-10-28-07, -10-30-05). Untested per index (test_index.md and open_gaps.md at master aad42d9): stack high-water, items dropped in D-FW-2026-10-30-08.
Ranked candidates: S1 stack high-water (humanoid reason: a stack overflow into .bss during a rare interrupt nesting is silent corruption of the control state; weakness: no margin measured; method: paint free RAM over SWD, run the hostile matrix and a mode storm, scan; proposed pass: at least 4 KB free; yield: closes a "Not tested" item). Everything else was dropped or decided in D-FW-2026-10-30-08.
Rig note: the supply was left at about 25.4 V by the OV check and nobody can change it, so only tests that do not need 22 V ran (calibration refuses to start unless the bus is about 22 V).
