# Second-pass campaign 2026-10-30: report (autonomous, Owner unreachable)

Plan: `docs/test_campaign_2026-10-30.md` (sections 1 and 3). Records: `docs/decisions/2026-10.md` D-FW-2026-10-30-01 to -08, data under `docs/bench_data/t2026-10-30-*`, library `fw_inbox.md` lines for each entry. Engineer: Claude Code (Sonnet 5.5). Confidence figures are in the D-FW entries. Supply: 1 A limit, voltage 22 V for the main tests and about 25.4 V for the OV tests and the last stack test (set by the Owner, not readable by software).

## 1. Bugs found and fixed
| Bug | Evidence | Fix (merge) | Neighbour regression |
|---|---|---|---|
| A torn config store (reset or power cut in the ~22 ms window) lost the stored calibration (7-23 % of cuts) (D-FW-2026-10-30-04) | campaign 1 and 2 cut tests | two-page record with sequence trailer, **FAULT-POLICY** (`3377950`, merge `3a4cb2b`, tag `known-good-pre-two-page-merge`) | 300 reset-in-store trials, 40 real cuts: nothing lost; hostile matrix 397/0; 20 cold starts; 2 h soak; 1 h spin |
| No stall / locked-rotor detection: a blocked rotor held the current limit indefinitely (D-FW-2026-10-30-03) | review, hook test (frozen angle, 0.5 A limit) | ERROR_STALL 0x400000, trip after 1 s, **FAULT-POLICY** (`f124888`, tag `known-good-pre-stall`) | 3/3 trips at 1.09 s; no trip in controls; 15 min soak 0 false trips |
| `ERROR_OVER_VOLTAGE` was not raised when the energized board was already above the OV trip (entry at 25.8 V) (D-FW-2026-10-30-06) | `ov_regen_before.out` | error raised while energized above the trip, **FAULT-POLICY** (`b4eca05`, tag `known-good-pre-ov-error`) | `ov_regen_after.out`, release check at 25.4 V |

## 2. Tests run
- Pass without change: P1 ADC guard at 40/70 rad/s and at entry (-01); P2 mode requests from TORQUE/CURRENT and at 60-98 rad/s, one 3.17 A outlier at 98 rad/s (-02, blip of the neutral duty, 12 repeats < 3 A); P5/L1/L2 regression (20 cold starts, 2 h soak 6308 actions, 1 h spin at 20 rad/s) (-05); OV regen cut at 25.8 V (the cut removes the braking demand; the bus does not move at no load) and OV release hysteresis at 25.4 V idle (-06); stack high-water 1140 B of 20.5 KB (-07).
- Inconclusive or partial: torque-mode OV samples are few (5-6); OV release was not exercised while energized; the calibration-sequence stack depth was not measured (calibration refuses to start unless the bus is about 22 V, the supply was at 25.4 V).

## 3. Dropped and why
Brief interruptions under 3 s (relay minimum off time), board 1 cycled while board 2 is energized (shared supply rule), current-mode watchdog at speed, position wrap (no wrap point), magnet removal, loaded runs, HW-001, HW-005, thermal, real regen: D-FW-2026-10-30-08.

## 4. Decisions "keep" for Owner review
`MODE_CURRENT` has no CAN target path (zero current, fail-safe); error 0x400 stays latched after the 0x230 reset. FAULT-POLICY commits for review: `3377950` (two-page record), `f124888` (stall thresholds 90 % / 2 rad/s / 1 s are the engineer's choice; a joint pushed into a hard stop in position mode now trips after 1 s), `b4eca05` (OV error bit).

## 5. Residual risks
No thermal limit; no real stall or loaded test of the stall detector; absolute joint position after power cycles; board 1 bus gain uncalibrated and its encoder not usable; the 49.7-day uptime; neutral-duty short on DAMPING and mode-request blips (up to 3.17 A at 98 rad/s); the supply current limit was never verified by software.

## 6. What this rig cannot test
Loaded runs, thermal behavior, gate-node timing (HW-005), real regen, sub-3 s power interruptions, real hardware faults of the ADC or encoder, a different bus voltage than the Owner's manual setting.

## 7. State at the end
Board 2 flashed with the plain master image and verified with OpenOCD `verify_image` on a halted core (75280 bytes, rc 0); config page 0x0801F800 identical to `docs/bench_data/config_page_backup_board2_2026-10-24.txt` (12 words), page 0x0801F000 blank. Board 1 was not touched in this pass (plain image). All four relays open ("OK all off"). **The supply (about 25.4 V, 1 A limit) must be returned to 0.3 A and switched off by hand: no software can do it, so "SAFE TO POWER DOWN" is not printed.**
