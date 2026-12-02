# Bench test plan: Custom_Motor_Controller firmware series (2026-10-30)

Role: Verification & Test Engineer. Standards: CHARTER_CORE.md (not attached, see Flags), 02_standards/test_planning.md.
Inputs: D-KB-2026-10-30-03 (stall decisions), KGR-20261030-01 (motor thermal limit), STATE.md (updated 2026-10-30), docs/test_index.md.

Index checked: docs/test_index.md @ 5ea69a9889ab68eaa46a1eab142970c07494b82d, 2026-10-30

Status: Rev 2. Approved with changes by the Chief Engineer, 2026-10-30. The review changes are applied below.

## Flags (read first)

1. **ID collision check.** No collision with the attached index. Claude Code's 10-30 IDs are letter-suffixed (P1 to P5, L1, L2, OV, S1 to S5, T1, T2, H1 to H7, R1, R2). The new IDs T-2026-10-31-01 to -12 are numeric. Two real risks remain. STATE.md next action 2 has Claude Code assigning T-IDs to the two stall drafts, so it may create duplicates of -11 and -12. Claude Code may also start its own numbering at T-2026-10-31-01. Claude Code must either adopt -01 to -12 as written or tell me which to renumber. If a test slips past 10-31, keep the ID and record the run date in the entry.
2. **The clamped-rotor trip test cannot run under the 70 % rule.** The trip fires at 90 % of the limit, so the demand must reach 0.45 A at a 0.5 A limit. That is above the 70 % cap in D-KB-2026-10-30-03 by design. A thermocouple reading is a measurement, not the "thermal limit" that decision names. So T-2026-10-31-12 needs a thermal limit (KGR-20261030-01) or an explicit Owner exception, in addition to HW-005 and the soak data.
3. **KGR-20260830-01 also gates loaded power-up** (STATE.md, Blocking). It is not in your gate list. I added it as gate G2 for the loaded tests. Owner to confirm that a 0.5 A limit is acceptable with the rating unknown.
4. **The 70 % soak does not check the 90 % boundary.** The original 85 % hold tested "no trip just under the threshold". At 70 % that margin is gone. The 85 % boundary hold stays untested and is listed as deferred until a thermal limit exists.
5. **Whether a FUNC_FLASH store is accepted while energized at rest is not in the attached files.** If it is refused, T-2026-10-31-02 has no store window and reduces to confirming the refusal. Claude Code to confirm.
6. **Rule 1 check is partial.** test_planning.md also names `hardware_validation_issues_index.md` and `decisions_index.md`. They were not attached, so HW statuses come from test_index.md and STATE.md only. I also could not verify that 5ea69a9 is the latest commit touching the index (the weekly check script compares this). Claude Code can confirm with `git log -1 --format=%H -- docs/test_index.md`.
7. **Charter confidence scores are not included.** CHARTER_CORE.md was not attached, so I did not guess the format. STATE.md was not updated (library folder not connected, CKE owns it).

## Decisions routed to the Chief Engineer

Per Owner instruction (2026-10-30), no decision below goes to the Owner, Claude Code or the CKE directly. The Chief Engineer decides or escalates, delegates the work to the proper engineer, and keeps the CKE informed. Verification & Test does not act on any of these until answered.

| # | Decision needed | Blocks |
|---|---|---|
| CE-1 | Thermal limit (KGR-20261030-01) or an explicit exception, because the stall trip needs more than 70 % of the limit (Flag 2). | -12 |
| CE-2 | Is a 0.5 A limit acceptable for loaded runs while KGR-20260830-01 is open (Flag 3, G2). | -11, -12 |
| CE-3 | Abort winding temperature for the clamped runs (G3). No value on record. | -11, -12 |
| CE-4 | Gate dead-time and DAMPING release-window limits for -10 (G1), from the gate driver and FET datasheets. | -10, then Group 2 |
| CE-5 | Approve a 90 rad/s step in -09, or stop at 72 rad/s. | -09 |
| CE-6 | Keep the 85 % boundary hold deferred (Flag 4), or schedule it after a thermal limit exists. | none now |
| CE-7 | Claude Code adopts IDs -01 to -12 as written, or names which to renumber (Flag 1). | filing |

Delegation requests for the Chief Engineer to route (fact lookups, no decision): firmware commit hash and every "per fw repo" item to Claude Code; whether FUNC_FLASH is accepted while energized at rest (Flag 5); datasheet temperature limit for the transceiver in -03.

CKE to be informed (information only): this plan and its filing as `bench_test_plan_*.md`; the unconfirmed index hash and the two index files and CHARTER_CORE.md I did not have (Flag 6, 7); the STATE.md update after the Chief Engineer's answers; any index-versus-decision disagreement found later.

## Chief Engineer review outcome (2026-10-30)

- Released now: -01 to -08, -10, and -09 at 40 and 50 rad/s.
- Held: -09 at 72 rad/s until -10 passes (G1). 90 rad/s not approved. -11 held until the CKE delivers the KGR data (CE-2, CE-3). -12 held until a thermal limit exists. No exception granted (CE-1).
- CE-4: Motor Controls proposes the gate limits for -10 from the datasheets. CE-6: the 85 % boundary hold stays deferred. CE-7: Claude Code adopts -01 to -12 as written.
- Changes applied in Rev 2: -09 split, -11 step 0 added, -12 retry arm added, overcurrent and supply-limit checks and image hash added to the common configuration, -02 and -04 preconditions added, flash cycle count added to -07 and -08.

## Common configuration (all tests unless stated)

- Board 2, no load, 22 V supply, 1 A supply limit (STATE.md). Bus gain 0.9842 (D-FW-2026-10-10-01).
- Firmware: merged master image, commit hash per fw repo, to be confirmed by Claude Code.
- Host path: USB-CAN adapter (python-can slcan, 1 Mbps) or board 1 as SDO host, as in the cited tests.
- Relay board: relay-2 cuts board 2 power (3 s minimum off time), relay-3 shorts CANH-CANL.
- SWD probe, DMM, scope. All other registers, SDOs, limits and hook builds: per fw repo, to be confirmed by Claude Code.
- Current limit: the rotor does not start at a 0.5 A limit, even on unmodified master (D-FW-2026-10-30-17). Spinning no-load controls use 0.8 A. The 0.5 A limit is used only with a clamped rotor (-11, -12).
- Before each run, Claude Code confirms the software overcurrent trip is active and records its level (per fw repo). The bench supply current limit stays at or below 1 A, and for clamped runs it is the independent backstop. Every entry records the firmware image hash.
- Before any test that touches the config page: back up the page over SWD, restore and verify after (lesson of D-FW-2026-10-28-12, page rewritten with defaults mid-test).
- "Proposed" means the criterion is not found in a record. Carried-over criteria cite the record.

## Already tested (each cites a D-ID; do not repeat)

Stall
- Frozen-angle stall trip at 0.5 A limit: 3/3 trips at 1.09 s, no false trip, 15 min soak 496 actions 0 trips (T-2026-10-30-P3, D-FW-2026-10-30-03).
- Stale stall counter fix: trip 1.09 s x3 after the reset on mode change (T-2026-10-30-S2, D-FW-2026-10-30-09).
- VELOCITY/TORQUE alternation while blocked: 1.53 s after the !keep_pi reset, 1.1 +-0.2 s criterion missed and explained (T-2026-10-30-S3, D-FW-2026-10-30-15).
- Stall timer vs alternation every 100 ms and the grace fix: 100 ms 1.30 s, 400 ms 1.13 s, plain 1.09 s, controls pass at 0.8 A (T-2026-10-30-S4, D-FW-2026-10-30-17).
- Stall timer vs mode requests every ~5 ms: no trip in 6 s, accepted (T-2026-10-30-S5, D-FW-2026-10-30-22).
- Stall thresholds are compile-time constants (D-FW-2026-10-30-23).

Host and CAN
- SDO reads from a USB-CAN adapter: 1000/1000 (T-2026-10-30-H1, D-FW-2026-10-30-12).
- Malformed frames, and frames inside a FUNC_FLASH store window at rest (T-2026-10-30-H2, -H3, D-FW-2026-10-30-13).
- Host watchdog from a USB-CAN host: DAMPING at 0.95 s; mode requests out of a limiter hold (T-2026-10-30-H4, -H5, D-FW-2026-10-30-14).
- Host soak 420 s with fixed harness; CAN mode storm 90 s (T-2026-10-30-H6b, D-FW-2026-10-30-18; T-2026-10-30-H7, D-FW-2026-10-30-19).
- CAN bus-off recovery, short pulses and 10 s, energized 0.5 s and 2 s (T-2026-10-24-11, D-FW-2026-10-24-11; T-2026-10-28-02, D-FW-2026-10-28-02).

Spinning, calibration, mode requests
- Calibration request while spinning at 10 and 30 rad/s: refused after the fix, 0.23 A (T-2026-10-29-05, D-FW-2026-10-29-04).
- Mode requests while spinning from velocity at 20 to 72 rad/s (T-2026-10-29-04, D-FW-2026-10-29-03); from TORQUE/CURRENT and 60 to 98 rad/s (T-2026-10-30-P2, D-FW-2026-10-30-02); out of a limiter hold (H5 above); random storm at 20 to 30 rad/s (T-2026-10-29-06, D-FW-2026-10-29-06).
- Phase current at speed, torque mode 37 to 83 rad/s (T-2026-10-28-05, D-FW-2026-10-28-05); tracker (T-2026-10-28-06, D-FW-2026-10-28-06).
- Braking from about 90 rad/s at 22 V, no load (T-2026-10-30-R1, D-FW-2026-10-30-20); calibration sequence at 22 V (T-2026-10-30-R2, D-FW-2026-10-30-21).
- Soaks: 2 h combined (T-2026-10-30-L1) and 1 h spin (T-2026-10-30-L2), D-FW-2026-10-30-05; energized holds 20 min and 7 min (T-2026-10-29-08, D-FW-2026-10-29-07).

Power cuts
- Cut while spinning at 10 and 30 rad/s (T-2026-10-29-07, D-FW-2026-10-29-06).
- Cuts around a FUNC_FLASH store: 40 trials (T-2026-10-28-09, D-FW-2026-10-28-12); 60 trials ECC-fixed image (T-2026-10-29-10, D-FW-2026-10-29-09); 40 real cuts on the two-page record (T-2026-10-30-P4, D-FW-2026-10-30-04); 119 of 150 cuts valid, then probe lost (T-2026-10-30-T1, D-FW-2026-10-30-10, Partly).

Hardware
- TIM1 pin scope: 1 us dead time on all three pairs, DAMPING release window 12.7 us on the pins (Test 2, D-FW-2026-10-19-01).

## Untested (each "untested per index", index checked above)

Scheduled in this plan

| Item | Test |
|---|---|
| Jetson host (USB-CAN adapter used so far) | T-2026-10-31-01 |
| PDO/heartbeat/burst frames inside a FUNC_FLASH window while energized | T-2026-10-31-02 |
| CAN bus-off with a long short, transceiver touch check | T-2026-10-31-03 |
| Calibration request above 30 rad/s | T-2026-10-31-04 |
| Mode requests from POSITION source (other source modes) | T-2026-10-31-05 |
| Phase current above 90 rad/s and in velocity mode | T-2026-10-31-06 |
| Power cut during a calibration's end-of-sequence store | T-2026-10-31-07 |
| T1 trial 120 probe loss, cause unknown | T-2026-10-31-08 |
| Power cut while spinning above 30 rad/s | T-2026-10-31-09 |
| HW-005 gate nodes and DAMPING release window | T-2026-10-31-10 |
| Loaded soak at 70 % of limit, thermal rise | T-2026-10-31-11 |
| Real stall (blocked rotor), pose hold at 90 % or more with a real load | T-2026-10-31-12 |

Not scheduled (reason)
- 85 % hold boundary check (no trip just under 90 %): needs a thermal limit (KGR-20261030-01).
- Mode requests while loaded, FUNC_FLASH while loaded, holds or soaks longer or hotter than before: after -11, -12 and a thermal limit.
- Motor thermal limit (KGR-20261030-01), HW-001 (KGR-20260830-01), PCB thermal (KGR-20260830-04, closes at first loaded power-up).
- Real regen onto a battery.
- Board 1: HW-002, HW-003, closed-loop entry with the magnet missing (STATUS 0x13, U4 rework and Owner magnet check pending).
- Power interruptions under 3 s (relay minimum off time); board 1 cycled while board 2 is energized (shared supply). Not possible on this rig (D-FW-2026-10-30-08).
- 49.7-day uptime and uwTick wrap crossed while energized: inconclusive, encoder poll stop cause open (T-2026-10-28-13). Needs debug before a test.
- Real ADC or encoder hardware fault, ECC NMI beyond the 9 natural hits, RX-fault reason 14 with a real HAL error: cannot be produced on this rig.
- Current mode via CAN: no target path (T-2026-10-28-04).
- Stall false-trip controls at 0.5 A: the rotor does not start at that limit. They passed at 0.8 A (D-FW-2026-10-30-17), so there is no retest as written.
- Watchdog DAMPING release window per mode: after -10.

## Bring-up order

Group 1, no-load firmware tests (board 2, no load, no gate needed). Run in this order, lowest risk first.
Group 2, tests that need HW-005 or a thermal limit first. -10 can run in parallel with Group 1.

Gates for Group 2:
- G1: HW-005 gate nodes and DAMPING release window measured and accepted by the Chief Engineer (-10, CE-4).
- G2: KGR-20260830-01 decision for a 0.5 A limit, via the Chief Engineer (CE-2). STATE.md lists it as gating loaded power-up.
- G3: abort winding temperature set via the Chief Engineer before the first clamped run (CE-3). No value on record.
- G4 (for -12 only): thermal limit set (KGR-20261030-01) or an explicit exception, via the Chief Engineer (CE-1), because the trip needs more than 70 % of the limit.

## Group 1: no-load firmware tests

### T-2026-10-31-01 Jetson host smoke
- Basis: H1 and H4 used a USB-CAN adapter. The Jetson has never been used as host.
- Procedure: from the Jetson, 1000 SDO reads with board 2 idle. Then velocity 0 and 15 rad/s with host silence, heartbeat-only, PDO-only, and recovery, as in H4.
- Equipment: Jetson with its CAN interface (interface, bitrate setup and tool per fw repo, to be confirmed by Claude Code), board 2, supply.
- Configuration: common. Velocity 15 rad/s uses the 0.8 A limit.
- Pass/fail (carried over from D-FW-2026-10-30-12 and -14): 1000/1000 replies, counters clean, DAMPING at 0.95 s on silence, keep-alive by either frame, recovery ok, peak phase current at or below 2.0 A. Reply time is recorded against H1's 0.42 to 1.15 ms. No bound on record, bound proposed after the run.
- Order: first. Idle and low speed only.

### T-2026-10-31-02 PDO/heartbeat/burst frames inside a FUNC_FLASH store window, energized at rest
- Basis: H3 sent frames inside the store window at rest. Energized case Not tested.
- Procedure: board 2 energized, velocity 0, heartbeats running. Issue a FUNC_FLASH store. Send PDO, heartbeat and bursts (N = 1 to 10, delay 0 to 40 ms, the H3 grid). Read back mode, error, session and config validity.
- Equipment: USB-CAN host, SWD probe for the config page backup.
- Configuration: common. See Flag 5 if the store is refused when energized.
- Pass/fail: H3 baseline carried over (first 3 frames kept, rest dropped silently within 15 ms, none lost from 30 ms). Proposed: mode kept, session kept (no DAMPING), no error flag, no tick gap (as D-FW-2026-10-28-10), config valid after.
- Order: second. Precondition: Claude Code confirms FUNC_FLASH is accepted while energized at rest (CE review).

### T-2026-10-31-03 CAN bus-off with a long short, transceiver touch check
- Basis: T-2026-10-24-11 and T-2026-10-28-02 covered pulses and 10 s. Longer shorts and the touch check are Not tested.
- Procedure: relay-3 short for 30 s, then 60 s (proposed steps), first in DISABLED, then energized at velocity 0 with real heartbeats. After each, check link recovery without reset and the TX fault flag. After the 60 s short, check transceiver case temperature (touch, or IR thermometer if too hot to hold).
- Equipment: relay board, USB-CAN host, IR thermometer.
- Configuration: common.
- Pass/fail: carried over: recovery without reset, energized behavior as designed (keeps the mode at 0.5 s, DAMPING at about 1 s for longer shorts). Proposed: recovery 100 % of trials, no error beyond the TX fault flag. Transceiver temperature limit is not in the attached files (datasheet value to be supplied by Claude Code). Abort the step-up if the case is too hot to hold.
- Order: third.

### T-2026-10-31-04 Calibration request above 30 rad/s
- Basis: T-2026-10-29-05 passed at 10 and 30 rad/s after the fix (refused, 0.23 A).
- Procedure: velocity mode at 40, 50 and 72 rad/s, one step at a time. Issue the calibration request, then run the normal flow from IDLE after each. 3 repeats per speed.
- Equipment: USB-CAN host, SWD probe.
- Configuration: common, 0.8 A limit.
- Pass/fail: carried over: request refused, calibration from IDLE unchanged. Proposed: peak phase current at or below 0.5 A (0.23 A seen at 30 rad/s), no error flag, stop stepping and abort at over 3 A.
- Order: fourth. Before 40 rad/s, Claude Code reads the refusal code and confirms the threshold is not a fixed 30 rad/s constant (CE review).

### T-2026-10-31-05 Mode requests from POSITION source while the rotor moves
- Basis: T-2026-10-29-04 left "other source modes" Not tested. P2 and H5 covered TORQUE/CURRENT sources and the limiter hold.
- Procedure: POSITION mode with the rotor moving as fast as the position profile allows (profile and speed per fw repo, to be confirmed by Claude Code). Request VELOCITY, TORQUE, CURRENT, DAMPING, IDLE, DISABLED, an invalid mode and the same mode, 3 repeats each.
- Equipment: USB-CAN host, SWD probe.
- Configuration: common, 0.8 A limit.
- Pass/fail (carried over from D-FW-2026-10-29-03): closed-loop requests 0.32 to 0.65 A, DAMPING and override entries 1.0 to 2.4 A as designed. Proposed: no error flag, nothing above 3 A.
- Order: fifth.

### T-2026-10-31-06 Phase current above 90 rad/s and in velocity mode
- Basis: T-2026-10-28-05 covered torque mode at 37 to 83 rad/s. Above 90 rad/s and velocity mode Not tested. The tracker is merged since.
- Procedure: velocity holds at 90, 95 and 98 rad/s (limiter at 100, H5 saw 7 to 9 % overspeed in holds). 10 kHz capture ring, 6 captures per speed. Repeat in torque mode for comparison with -28-05.
- Equipment: SWD probe for the capture ring, USB-CAN host.
- Configuration: common. Limit setting per fw repo.
- Pass/fail: proposed: no abort and no trip, id std at or below the 0.20 to 0.85 A range of D-FW-2026-10-28-05, peak phase current at or below 3.0 A (the 2 h soak peak, D-FW-2026-10-30-05).
- Order: sixth.

### T-2026-10-31-07 Power cut around a calibration's end-of-sequence store
- Basis: listed Not tested on 10-28 and not closed by later lists. R2 ran one calibration, no cut.
- Procedure: relay-2 cut at offsets around the final store of a calibration sequence, on the -30 to +30 ms grid of T-2026-10-28-09. Store instant reference per fw repo. 40 trials. Boot state read back each trial (SDO 0x24C reports defaults).
- Equipment: relay board, SWD probe, USB-CAN host.
- Configuration: common. Back up and restore the config page.
- Pass/fail: carried over from D-FW-2026-10-30-04: 0 hangs, 0 torn records accepted. Proposed: every trial boots with either the complete new data or the previous valid data, and any silent fall to defaults is reported through SDO 0x24C.
- Order: seventh. Log the cumulative config-page erase count (CE review).

### T-2026-10-31-08 Repeat of T1 to separate probe loss from firmware
- Basis: T-2026-10-30-T1 had 119/119 valid, then trial 120 had no boot report and the board 2 probe was lost (DEV_USB_COMM_ERR), cause unknown.
- Procedure: repeat the 150 relay cuts around the config erase/program window. Log per trial whether board 2 boots, judged from CAN (heartbeat or boot report) independent of the SWD probe. If the probe drops again, check on CAN before power cycling.
- Equipment: relay board, SWD probe, USB-CAN host.
- Configuration: common. Back up and restore the config page.
- Pass/fail: proposed: 150/150 valid record and boot report, 0 hangs, 0 defaulted (P4 baseline). Any probe loss recorded with a CAN-side verdict (board dead or probe only).
- Order: eighth. Long run. Log the cumulative config-page erase count (CE review).

### T-2026-10-31-09 Power cut while spinning above 30 rad/s
- Basis: T-2026-10-29-07 passed 6/6 at 10 and 30 rad/s. Above 30 rad/s Not tested.
- Procedure: relay-2 cut at 40 and 50 rad/s, one step at a time, 3 trials per speed. Stop stepping at the first anomaly. 72 rad/s only after -10 passes (G1). 90 rad/s is not approved (CE review). Re-power after the 3 s minimum off time and run the boot check. Watch the bus on the scope during the cut.
- Equipment: relay board, scope on the bus, USB-CAN host, SWD probe.
- Configuration: common, 0.8 A limit. Back up and restore the config page.
- Pass/fail: carried over from D-FW-2026-10-29-06: clean boot, error 0, offsets 2549 to 2560, entry accepted, config untouched. Proposed: abort the step-up if the bus approaches the 25.8 V OV cut (D-FW-2026-10-30-06).
- Order: ninth. Highest risk of Group 1. The 72 rad/s step is held until G1.

## Group 2: needs HW-005 or a thermal limit first

### T-2026-10-31-10 HW-005 gate nodes and DAMPING release window
- Basis: Test 2 measured the pins (1 us dead time, 12.7 us release window). Gate nodes Not tested. Required before any loaded run (STATE.md). Owner action.
- Procedure: scope the gate nodes of all three half-bridges. Capture the gate dead time and the DAMPING entry release window (entered by host silence or a mode request). At rest and at 20 rad/s.
- Equipment: scope with probes suitable for high-side gate nodes (probe type per Owner), board 2.
- Configuration: common, no load, 0.8 A limit for the 20 rad/s capture.
- Pass/fail: no criterion on record. Proposed: Chief Engineer sets the gate dead-time and release-window limits from the gate driver and FET datasheets before the run. Record the values against the pin-side figures from D-FW-2026-10-19-01.
- Order: gate G1. Can run alongside Group 1.

### T-2026-10-31-11 Clamped-rotor soak at 70 % of the limit, 10 min, winding thermocouple
- Replaces the 85 % hold draft (D-KB-2026-10-30-03), re-scoped by the Owner.
- Procedure: step 0, rotor clamped, energized, zero demand: capture tracked velocity for 60 s. Proposed pass: peak absolute velocity below 2 rad/s with a margin set by Motor Controls. If not, stop, because the stall timer would reset and never trip. Then bench fixture, rotor clamped, 0.5 A limit. Hold a demand of 0.35 A (70 % of the limit) for 10 min. Log winding temperature every 10 s and phase current. Record PCB temperature for KGR-20260830-04 (method per Owner).
- Equipment: bench fixture and clamp, winding thermocouple and logger, IR thermometer, supply at 22 V.
- Configuration: common. Mode giving a 0.35 A hold per fw repo, to be confirmed by Claude Code (current mode is SWD-only, D-FW-2026-10-28-04).
- Pass/fail: proposed: no stall trip, no error, phase current within 10 % of 0.35 A for the 10 min. Winding temperature has an abort value set by the Owner before the run (G3). No value on record. The temperature rise and settling are recorded for KGR-20261030-01, not judged.
- Order: after G1, G2, G3. First loaded run.

### T-2026-10-31-12 Clamped-rotor stall trip at a 0.5 A limit
- Procedure: bench fixture, rotor clamped, winding thermocouple. Arm A: velocity or torque demand rising to 0.45 A or more (90 % of the limit) with the rotor below 2 rad/s. Arm B: position-mode hold against the clamp at 90 % or more. 3 trials per arm. Arm C, retry: after the IDLE trip the host re-requests the mode at once, 3 cycles, with a cool-down set by the Chief Engineer from the KGR-20261030-01 data. Cool the winding to its starting temperature between trials. Measure the time from the threshold crossing to the trip, with the timing method per fw repo.
- Equipment: as -11.
- Configuration: common, 0.5 A limit. Trip logic as decided: 90 % of the limit, 1 s, rotor under 2 rad/s (D-KB-2026-10-30-03). Error code names and capture points per fw repo.
- Pass/fail: trip at **1.0 to 1.3 s (proposed)**. Basis: the 1 s timer plus the 94 ms grace (D-FW-2026-10-30-17), and the frozen-encoder hook tripped 3 of 3 at 1.09 s (D-FW-2026-10-30-03). The upper end matches the 1.30 s of the 100 ms alternation case. Reaction is IDLE (D-KB-2026-10-30-03). Proposed fail: no trip within 2.0 s, trip before 1.0 s, any reaction other than IDLE, current still flowing after the trip, or winding temperature above the Owner abort value.
- Order: last. Needs G1, G2, G3, G4, and the -11 temperature data.

## CKE filing note (2026-10-30, D-KB-2026-10-30-04)

- Filed from `00_incoming/` byte for byte (md5 61b3d483a64f424fca7f696fe74c298a). Plan text above is not edited.
- Index hash (Flag 6, hash part): in the fw repo, `git log -1 --format=%H -- docs/test_index.md` returns 5ea69a9889ab68eaa46a1eab142970c07494b82d. It equals the hash cited above and fw HEAD. No mismatch. `check_test_plans.py`: OK for this plan.
- Flag 6 (other part) and Flag 7: fw `docs/hardware_validation_issues_index.md`, fw `docs/decisions_index.md` and the Confidence section of CHARTER_CORE.md are prepared for Verification & Test. The CKE did not check the "Already tested" list against them; that check is Verification & Test's (`test_planning.md` rule 1).
- Data requests: KGR-20260830-01 (CE-2) and KGR-20261030-01 (CE-1, CE-3) updated. STATE.md overwritten, with -11 and -12 held on those requests.
- Flag 1 (CE-7) and Flag 5 stay with Claude Code (packet 2). The library does not write fw-owned records.

## CKE update note (2026-11-02, D-KB-2026-11-02-13)
Owner decision 2026-11-02: no thermal testing of any hardware. T-2026-10-31-11 (clamped soak with winding thermocouple) is dropped: its only purpose was temperature data. T-2026-10-31-12 stays held; it is kept only as an exception under the time budget in `bench_test_plan_2026-11-01_stop_current_ramp.md` (section "Time budget and touch check"), provisional until the Failure Analysis advisory is recorded. T-2026-10-31-03: the 30 s pass stands; the 60 s step and the IR/touch check are not run (beyond 30 s is untested). Gates G3 (abort winding temperature) and G4 (thermal limit) and CE-1, CE-3 are void for the dropped tests. Plan text above is not edited.
