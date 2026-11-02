# Test index

Created 2026-10-23 by the library CKE at the Owner's instruction (library D-KB-2026-10-23-03, -05). Owner of this file: Claude Code. Rule: `HumanoidSkillLibrary/02_standards/test_planning.md`. Planners check this file, `hardware_validation_issues_index.md` and `decisions_index.md` before proposing a test, and cite an ID per item. Add or update one line in the same commit as the decision entry that records the result. Where this file and a decision entry disagree, the entry wins.

Status words: Pass, Pass with finding, Partly, Not tested, Omitted (Owner), Reported (no data filed). Board 2 unless stated.

## Bench series (original numbering; new tests use T-YYYY-MM-DD-NN)
| Test | What | Status | Entry |
|---|---|---|---|
| 1 A/B/C | Bus gain calibration, OV/UV sweep, UV run at 20 rad/s | Pass, gain 0.9842. Board 1 Omitted (Owner 10-21) | D-FW-2026-10-10-01, -02, -04; -10-21-02 |
| 2 | TIM1 pin scope (dead time, frequency) | Pass with finding: DAMPING entry release window 12.7 us. Gate nodes (HW-005) Not tested | D-FW-2026-10-19-01 |
| 3 | Rails, idle | Pass. Part B (3V3 energized) Omitted | D-FW-2026-10-19-02; -10-21-02 |
| 4 A | CAN differential scope, two boards | Pass | D-FW-2026-10-20-01 |
| 4 B | HW-012 flash-store race: velocity, position, torque, both orders | Pass (180 + 180 + 720 trials). Current, damping, FUNC_FLASH load Not tested | D-FW-2026-10-10-09, -11; -10-20-02 |
| 5 | HW-003 calibration quality checks | Pass on board 2. Owner closed HW-003 testing 2026-10-23 (chat) | D-FW-2026-10-21-01; closure D-FW-2026-10-24-03 |

## Firmware and host-path tests
| Area | Status | Entry |
|---|---|---|
| Soak 305 s, regression, CAN fuzz 105,600 frames, ISR timing, flash round trip | Pass | D-FW-2026-10-09-19 |
| Host-path soak 480 s, 146k frames, 10 reset-while-spinning | Pass | D-FW-2026-10-09-23 |
| Control ISR max 46 us under ~1,750 frames/s | Pass | D-FW-2026-10-09-24 |
| Position mode 120 s; watchdog trip 999 ms in position mode | Pass | D-FW-2026-10-09-25 |
| Fault handlers clear MOE; independent watchdog reset | Pass | D-FW-2026-10-09-26 |
| 6,900 random mode requests + 118 flash stores | Pass | D-FW-2026-10-09-27 |
| 28 min host soak, 511k frames | Pass | D-FW-2026-10-09-28 |
| Torn, blank, zeroed, CRC-bad config boot to defaults | Pass | D-FW-2026-10-09-30 |
| Max speed and current; live +-100 rad/s | Pass | D-FW-2026-10-09-32, -33 |
| Encoder sample gaps 2 to 9 ms; 25 min soak at 95 rad/s with pauses | Pass | D-FW-2026-10-09-36, -37 |
| Gear ratio units; CAN_TERM flag | Pass | D-FW-2026-10-10-05, -06 |
| CAN burst, two-node bus, Rx drain (HW-011) | Pass | D-FW-2026-10-10-07, -08 |
| RX-fault reason SDOs, 17 injected cases | Pass. Reason 13 tested on hardware 2026-10-24 (D-FW-2026-10-24-06); reason 14 code-read only | D-FW-2026-10-21-04 |
| Watchdog phase at closed-loop entry, 16 + 16 trials | Pass on branch `wdt-phase-at-entry` | D-FW-2026-10-21-05 |
| T-2026-10-24-01 baseline smoke, plain master 72168 B (20/22/25 V vs DMM, error, RX-fault, encoder) | Pass (Owner accepted one 25 V read at +0.16%); SDO smoke from a host Not tested (board 1 off) | D-FW-2026-10-24-01 |
| T-2026-10-24-02 energized watchdog phase on merged master, 16 trials | Partly: 15 of 16 in 998 to 1004 ms, trial 0 at 1008 ms (finding); see the repeat below | D-FW-2026-10-24-02 |
| T-2026-10-24-04 repeat of the energized watchdog phase, 33 after a flash reset + 17 without | Pass: 50 of 50 in 998 to 1001 ms, the 1008 ms outlier did not recur (cause of it not determined) | D-FW-2026-10-24-04 |
| T-2026-10-24-05 SDO smoke from a real host (board 1 to board 2, 6 parameters x 10) | Pass: 60/60 replies; 0x100 vs DMM +0.105% (Owner accepted 2026-10-24) | D-FW-2026-10-24-05 |
| T-2026-10-24-06 RX-fault reason 13 with an Extended-ID and a Remote frame from board 1 | Pass: reason 13, count 2, mode unchanged; RXGFC filter fields 0 (register 0x00010000); error flag 0x400 stays latched after the 0x230 reset (observation); after a power cycle the mode-state-machine error reads 0x2000 with a healthy encoder (observation, one sample) | D-FW-2026-10-24-06 |
| T-2026-10-24-07 cold-start error word, 5 power cycles of board 2 | Pass with finding: 0x2000 (encoder fault) latched at every cold start with a healthy encoder, cause not determined, no change made | D-FW-2026-10-24-07 |
| T-2026-10-24-08 fix: healthy encoder clears 0x2000 (5 cold power cycles, SWD-set bit, energized trip evidence x3) | Pass, merged into master 446cfc8; fault raised while energized or in IDLE only unit-tested | D-FW-2026-10-24-08 |
| T-2026-10-24-09 encoder-fault policy in DISABLED, IDLE and energized (forced policy input, 3 repeats) | Pass: set+cleared 6/6 (DISABLED, IDLE), latched and kept 3/3 (energized); a real dropout not produced | D-FW-2026-10-24-09 |
| T-2026-10-24-10 RX-fault reason 14 forced (HAL state override) with board 1 polling | Pass with finding: reason 14 recorded; the Rx FIFO then stays full and reception is dead until a reset | D-FW-2026-10-24-10 |
| T-2026-10-24-11 CAN bus-off recovery with a direct CANH-CANL short (board 2, board 1 polling after) | Pass: bus-off reached, firmware cleared INIT and flagged TX fault, link back without reset (60/60 replies); energized case and long short Not tested | D-FW-2026-10-24-11 |
| T-2026-10-24-12 Rx FIFO fix: forced read failure, Rx interrupt off, 10000-frame burst regression | Pass, merged into master a6a7ebf: no wedge, link continues, 60/60 replies, 0 gaps; energized case and ISR timing Not tested | D-FW-2026-10-24-12 |
| T-2026-10-24-13 Rx FIFO fix energized (velocity 0) with bursts, forced read failure and interrupt off; control-interrupt timing | Pass, merged into master a6a7ebf: mode kept, interrupt 33.6/43.5 us unchanged; tick start jitter and real CAN heartbeats during a flush Not tested | D-FW-2026-10-24-13 |
| T-2026-10-24-14 control tick start jitter with the Rx FIFO fix (quiet, traffic, read fail, interrupt off) | Pass: tick period 94.1 us, within 0.4 us in every window of the 1-frame-drain run | D-FW-2026-10-24-14 |
| T-2026-10-24-15 real CAN heartbeats across a flush (0.5 s, interrupt off 3 s, 1.6 s) | Pass: session kept below 1 s and with the interrupt off, DAMPING at 950 ms above 1 s (designed) | D-FW-2026-10-24-15 |
| T-2026-10-24-16 Rx FIFO fix in position, velocity 20 rad/s, torque, current under bursts with read fail and interrupt off | Pass with finding: modes and tracking kept; tick start +-12 us only in the interrupt-off case; torque and current did not spin | D-FW-2026-10-24-16 |
| T-2026-10-28-01 relay-driven cold starts (board 2 x5, board 1 x3) and relay board commissioning | Pass on board 2 (5/5 clean); board 1 reads encoder fault at every start (magnet not detected, STATUS 0x13); CAN short relay not exercised | D-FW-2026-10-28-01 |
| T-2026-10-28-02 CAN bus-off with the relay-3 short (DISABLED pulses x9 and 10 s; energized velocity 0 with real heartbeats, 0.5 s and 2 s) | Pass: bus-off serviced and link back without reset 12/12; energized 0.5 s keeps the mode, 2 s drops to DAMPING at 1003 ms (designed); transceiver touch check and shorts over 10 s Not tested | D-FW-2026-10-28-02 |
| T-2026-10-28-03 heavier frames in the main-loop Rx drain (SDO writes, NMT, FUNC_FLASH, PDO_2), Rx interrupt on / off, energized velocity 0 | Pass with findings: modes kept, no mis-decode, interrupt-on tick unaffected; interrupt off: tick up to 23.6 us late (cheap frames +-12 us) and 13% of back-to-back SDO writes lost; mode transitions disturb the tick interval; control-quality effect Not measured | D-FW-2026-10-28-03 |
| T-2026-10-28-04 torque and current modes with the rotor spinning (host torque 0.6/0.9/-0.6, current 0.30/0.40/-0.40 A via SWD), no load | Partly: torque mode spins and tracks up to 85 rad/s; a first run aborted at the 100 rad/s limiter on 3.35 A phase current (finding, limit not raised); current mode only via SWD (no CAN path); limiter beyond engagement, loaded run Not tested | D-FW-2026-10-28-04 |
| T-2026-10-28-05 phase current at speed, 10 kHz capture ring in torque mode at 37 to 83 rad/s (6 captures) | Pass (finding explained): id std 0.20 to 0.85 A from angle steps at encoder updates, +-0.24 rad; cause inside the sensor/timing not separated; above 90 rad/s and velocity mode Not tested | D-FW-2026-10-28-05 |
| T-2026-10-28-06 alpha-beta tracked encoder angle (branch, not merged): gain sweep, velocity holds 5..70 rad/s, reversals, torque spin into the limiter, encoder gaps 4/6/9 ms at 70 rad/s | Pass with open points: peak phase current at 70 rad/s down 55-65%, limiter spin without abort; gap tail rate and long soak Not tested/inconclusive | D-FW-2026-10-28-06 |
| T-2026-10-28-07 soak 32 min x2, merged master (tracker) vs pre-merge master, scripted profile with real heartbeats and SDO polls | Pass: 0 vs 91 events over 3 A, 0 resets/trips; S6 (<=50 us) failed on both images (hook build 56 us), criterion mis-specified; failed-poll restart, loaded runs, longer than 32 min Not tested | D-FW-2026-10-28-07 |
| T-2026-10-28-08 forced I2C poll failures (1/2/3) at 40 and 70 rad/s, ring capture, fix on branch, gap/hold/10-min-soak regression | Fail before fix (A and B: 5.6-11.3 A, trip at 70 rad/s), Pass after (48/48 under 1 A); failures over 3 ms, stuck-slave matrix on the fix not re-run | D-FW-2026-10-28-08 |
| T-2026-10-28-10 host silence while spinning, torque and current mode, 6 trials | Pass: DAMPING 0x40 at 996-998 ms, rotor stops; current mode only reached 12-20 rad/s | D-FW-2026-10-28-09 |
| T-2026-10-28-11 FUNC_FLASH store/load while spinning (20, 70 rad/s) and in IDLE | Pass: 6/6 refused 0x4000, page unchanged, no tick gap; current and damping modes Not tested | D-FW-2026-10-28-10 |
| T-2026-10-28-13 uwTick wrap with a tick-offset hook image | Inconclusive: Pass after the wrap; crossing while energized Not shown (poll stops after the forward jump, cause open) | D-FW-2026-10-28-11 |
| T-2026-10-28-09 relay-2 power cut at -30..+30 ms around a FUNC_FLASH store, 40 trials, boot state read back | Pass with finding: 0 torn records accepted, 14/40 erased page -> defaults silently (reporting added: SDO 0x24C); exact cut instant inside the store Not measured; test restore flaw (page rewritten with defaults after trial 5, restored from backup) | D-FW-2026-10-28-12 |
| T-2026-10-28-15 40 relay-driven cold starts of board 2, plain merged master, off 3.2/7/12/20 s | Pass: 40/40 mode 0, error 0, STATUS 0x67, config valid; interruptions under 3 s Not testable (relay sketch minimum) | D-FW-2026-10-28-13 |
| T-2026-10-29-01 system reset 0..30 ms after a FUNC_FLASH store (config page erase + program), page restored before each trial, 54 trials before / 160 after the fix | Fail before (3 permanent boot hangs, ECCD at the config page); Pass after (0 hangs, 5 ECC events handled, recovery by a store); real power cut in the window Not tested | D-FW-2026-10-29-01 |
| T-2026-10-29-02 hostile/odd host frames at rest: SDO gear/gain/term values and shapes, read-only/unknown IDs, read sweep 0..0x2FF, NMT 0..255, FUNC_FLASH and silence in all 7 energized modes, non-finite PDOs | Pass: 397 checks, 0 failures; HW-012 current/damping/override remainder done; with the rotor spinning Not covered | D-FW-2026-10-29-02 |
| T-2026-10-29-04 mode requests while spinning (velocity at 20/30/50/72 rad/s to POSITION, TORQUE, CURRENT, DAMPING, IDLE, DISABLED, DEBUG, invalid, same, override modes) | Fail before (POSITION 6.49 A at 72 rad/s, 2.6-2.9 A at 30), Pass after the PI-continuity fix (0.32-0.65 A); DAMPING and override entries (neutral duty) 1.0-2.4 A left as designed; other source modes, loaded Not tested | D-FW-2026-10-29-03 |
| T-2026-10-29-05 calibration request while the rotor spins (10 and 30 rad/s), then the normal flow from IDLE | Fail before (3.99 A at 30 rad/s; no offset bias at 10 rad/s), Pass after (refused, 0.23 A; calibration from IDLE unchanged); faster than 30 rad/s Not tested | D-FW-2026-10-29-04 |
| T-2026-10-29-03 injected current-sense ADC conversions stopped (JADSTP) for 2-23 ms while energized, at rest and at 20 rad/s | Fail before (23 ms: 6.11 A, no trip, no error), Pass after the freshness guard (trip 0x200000, 0.21-0.32 A; 12 min soak 0 false trips); a real ADC fault, fast rotor Not tested | D-FW-2026-10-29-05 |
| T-2026-10-29-06 random mode storm with the rotor turning at 20-30 rad/s, 90 s, 1318 actions | Pass: closed-loop request peaks 0.62-0.88 A, DAMPING 1.97 A (by design), no errors | D-FW-2026-10-29-06 |
| T-2026-10-29-07 relay-2 power cut while spinning (3 x 10 rad/s, 3 x 30 rad/s), boot check | Pass: 6/6 clean boots, error 0, offsets 2549-2560, entry accepted, config untouched; above 30 rad/s, loaded Not tested | D-FW-2026-10-29-06 |
| T-2026-10-29-08 energized holds: velocity 0 for 20 min, position hold 7 min, 106 windows | Pass: iq drift < 0.004 A, phase-current mean drift 0.02 A, no error; loaded, hot, longer Not tested | D-FW-2026-10-29-07 |
| T-2026-10-29-09 offset retry after a 2^31 ms tick jump (hook HOOK_TICK_OFF=2147488648, offsets invalidated over SWD) | Fail before (still invalid after 4 s), Pass after (unsigned elapsed time) | D-FW-2026-10-29-08 |
| T-2026-10-29-10 relay-2 power cut around a FUNC_FLASH store on the ECC-fixed image, 60 trials | Pass: 60/60 boots, 0 hangs, 0 ECC flags (53 complete, 6 erased, 1 torn -> defaults) | D-FW-2026-10-29-09 |
| T-2026-10-29-11/-12 merged image: forced I2C poll failures at 40/70 rad/s; 30 min combined soak with real heartbeats | Pass: <= 0.70 A; 1020 actions, 0 trips, 0 over 3 A, max 2.44 A, 0 resets | D-FW-2026-10-29-09 |
| T-2026-10-30-P1 ADC stop at 40/70 rad/s and entry with the ADC stopped | Pass: trips 0x200000, <= 0.44 A | D-FW-2026-10-30-01 |
| T-2026-10-30-P2 mode requests from TORQUE/CURRENT sources and 60-98 rad/s | Pass with finding: <= 1.67 A, one 3.17 A outlier VELOCITY to CURRENT at 98 rad/s (blip), 12 repeats < 3 A | D-FW-2026-10-30-02 |
| T-2026-10-30-P3 stall detection (frozen-encoder hook, 0.5 A limit) + controls + 15 min soak | Pass: 3/3 trips at 1.09 s, no false trip, 496 actions 0 trips; real stall, loaded Not tested | D-FW-2026-10-30-03 |
| T-2026-10-30-P4 two-page config record: 300 resets in the store window (3 start states), 40 real power cuts, hostile matrix | Pass: 0 defaulted, 0 hangs (old code 14/40 defaulted); 397 checks 0 failures | D-FW-2026-10-30-04 |
| T-2026-10-30-P5 20 cold starts on the merged image | Pass: 20/20 | D-FW-2026-10-30-05 |
| T-2026-10-30-L1 2 h combined soak with real heartbeats | Pass: 6308 actions, 0 trips, 0 resets, peak 3.00 A | D-FW-2026-10-30-05 |
| T-2026-10-30-L2 1 h spin at 20 rad/s with reversals every 120 s | Pass: 0 errors, peak 0.73 A, iq drift 0.001 A | D-FW-2026-10-30-05 |
| T-2026-10-30-OV energized OV regen cut at 25.8 V, board 2, 10 rad/s braking demands vs control | Pass with finding: cut removes braking demand; ERROR_OVER_VOLTAGE missing at entry above the trip, fixed (FAULT-POLICY); regen bus rise not measurable at no load | D-FW-2026-10-30-06 |
| T-2026-10-30-S1 stack high-water mark (paint over SWD, hostile matrix + 90 s mode storm, bus 25.4 V) | Pass: 1140 B used of 20.5 KB; calibration sequence not measured | D-FW-2026-10-30-07 |
| T-2026-10-30-S2 stale stall counter carried into a new session (counter preset 10000, frozen angle) | Fail before (trip at 340 ms), Pass after the reset on mode change (1.09 s x3); controls and 60 s storm clean | D-FW-2026-10-30-09 |
| T-2026-10-30-T1 150 relay cuts around the config erase/program window (reviewer T1) | Partly: 119/119 valid record; trial 120 no boot report and board 2 probe lost (DEV_USB_COMM_ERR), cause unknown | D-FW-2026-10-30-10 |
| T-2026-10-30-T2 damaged record in the unused config page (3 cases x 25 resets) | Pass 75/75 for validity rejection; ECC injection not achieved, ECC NMI Not tested beyond the 9 natural hits | D-FW-2026-10-30-11 |
| T-2026-10-30-H1 SDO reads from a USB-CAN adapter (python-can slcan, 1 Mbps), board 2 idle | Pass: 1000/1000 replies, 0.42-1.15 ms, counters clean; PDO/heartbeat/burst from this host Not tested | D-FW-2026-10-30-12 |
| T-2026-10-30-H2 malformed and rejected frames from a USB-CAN host, board 2 idle | Pass 15/15 | D-FW-2026-10-30-13 |
| T-2026-10-30-H3 frames sent inside a FUNC_FLASH store window from a USB-CAN host (N=1..10, delay 0..40 ms) | Pass: first 3 kept, rest dropped silently within 15 ms, none lost from 30 ms; PDO/heartbeat in the window, energized Not tested | D-FW-2026-10-30-13 |
| T-2026-10-30-H4 host watchdog from a USB-CAN host: velocity 0/15 rad/s, torque spin, position, heartbeat-only, PDO-only, recovery | Pass: DAMPING 0.95 s in all, keep-alive by either frame, recovery ok, peak <= 2.0 A | D-FW-2026-10-30-14 |
| T-2026-10-30-H5 mode requests out of a limiter hold and a 90 rad/s run (5 targets x 2) from a USB-CAN host | Pass 10/10: peak <= 2.44 A, no error; speed 7-9 % over the 100 rad/s limit in holds | D-FW-2026-10-30-14 |
| T-2026-10-30-S3 alternating VELOCITY/TORQUE requests while blocked (frozen angle, 0.5 A limit) | Fail before (no trip in 4.5 s, 3/3), Pass after the !keep_pi reset (1.53 s, quantitative 1.1 +-0.2 s criterion missed, explained); stale-counter, stall controls, storm clean | D-FW-2026-10-30-15 |
| T-2026-10-30-H6 host-driven soak 420 s (random velocity, bursts, mode toggles, SDO polls) | Pass board side (peak 1.17 A, no trip); SDO poll/counters invalid (harness), measured in H6b | D-FW-2026-10-30-16 |
| T-2026-10-30-H6b host-driven soak 420 s repeated with the fixed harness (seed 62) | Pass: 7583 SDO polls 0 missed, 51333 frames = 51333 callbacks, 0 FIFO lost, max fill 1, error 0, peak 1.06 A, no DAMPING | D-FW-2026-10-30-18 |
| T-2026-10-30-S4 stall timer vs VELOCITY/TORQUE alternation every 100 ms (frozen angle, 0.5 A limit) and the drain-free grace fix (branch fix-stall-grace, merged afd6526) | Fail before (no trip in 6 s, 3/3), Pass after (100 ms: 1.30 s, 400 ms: 1.13 s, plain stall 1.09 s, stale counter 1.10 s, 60 s storm clean; false-trip controls Pass at a 0.8 A limit); the 0.5 A vel20/start70 controls no longer start the rotor (also on master), Not retested at 0.5 A | D-FW-2026-10-30-17 |
| T-2026-10-30-S5 stall timer vs mode requests every ~5 ms (frozen angle, 0.5 A limit) | No trip in 6 s (3/3), accepted: each request resets the controller so the demand never reaches the limit | D-FW-2026-10-30-22 |
| T-2026-10-30-H7 CAN-borne mode storm 90 s (5139 random NMT requests with fresh targets, USB-CAN host, seed 71) | Pass: error 0, 0 FIFO lost, 816 polls 0 missed, peak 2.58 A, speed <= 8.4 rad/s | D-FW-2026-10-30-19 |
| T-2026-10-30-R1 braking from about 90 rad/s at 22 V (coast, velocity stop, torque brake, full reversal), no load | Pass: peak 1.50 A, bus +0.16 V at most, no error; real regen onto a battery Not tested | D-FW-2026-10-30-20 |
| T-2026-10-30-R2 calibration sequence at 22 V with stack paint (one calibration) | Pass: resultant 0.8277, flux offset unchanged 74.20 deg, stack 1132 B of 20.5 KB; config page restored | D-FW-2026-10-30-21 |
| AS5600 I2C stuck-bus matrix | Pass 7/7 on merged build (non-motion); 16/16 (k 0..7, resume and reset) on the 2026-10-29 final image | D-FW-2026-10-21-06; D-FW-2026-10-29-09 |

## Other HW items
HW-004, 006 to 011, 013 to 017: see `hardware_validation_issues_index.md`. HW-002 Partly; HW-012 Partly (above).

## Not tested (as of 2026-10-28, campaign docs/test_campaign_2026-10-28.md)
- Watchdog trip: DAMPING release window per mode; current mode at speed (D-FW-2026-10-28-09 covered torque at 62-93 rad/s and current mode at 12-20 rad/s only).
- HW-012 in current and damping modes (the spinning FUNC_FLASH refusal is done, D-FW-2026-10-28-10).
- RX-fault reason 14 with a real HAL error (forced by a state override: D-FW-2026-10-24-10); reason 13 done (D-FW-2026-10-24-06).
- uwTick wrap crossed while energized (D-FW-2026-10-28-11 inconclusive); stack high-water mark (no stack fill pattern in the image); closed-loop entry with the magnet missing on board 1 (board 1 may have a motor attached, unknown to the engineer).
- Brief power interruptions shorter than 3 s (the relay sketch enforces a 3 s minimum off time); power cut during a calibration's end-of-sequence store; board 1 power cycled while board 2 is energized.
- HW-001 (KGR-20260830-01), HW-005 gate nodes, OV regen cut under real regen, board 1 HW-002 and HW-003, any loaded run, thermal.

## Not tested (as of 2026-10-29, campaign docs/test_campaign_2026-10-29.md; items above that are not listed here were closed on 2026-10-29)
- Stall / locked rotor and a frozen encoder angle with a valid status (no stall detection or I2t exists; needs a blocked rotor, outside the 1 A / no-load envelope).
- A real power cut that leaves a half-programmed config double word (reached only by resets in 160 trials; 100 relay cuts never produced it); a two-page config record (Owner decision).
- Mode requests above 72 rad/s, from torque-limited saturation, or loaded; the DAMPING / override-mode entry short (by design) at the 100 rad/s limit.
- The ADC freshness guard against a real ADC fault (the test stops the injected sequences with JADSTP), and with the rotor above 20 rad/s.
- Real 49.7-day uptime (the tick jump of 2^31 ms was emulated for the offset retry; the encoder poll stop under the 2^32 - 12 s jump is still unexplained).
- Everything listed under 2026-10-28 that this campaign did not touch: HW-001, HW-005 gate nodes, OV regen under real regen, thermal, loaded runs, board 1 HW-002/HW-003.

## Not tested (as of 2026-10-30, third pass)
- Closed since earlier lists: stack high-water (D-FW-2026-10-30-07, calibration sequence excluded), two-page config record, OV regen cut and release.
- Still not possible on this rig: brief power interruptions under 3 s (relay minimum off time), board 1 cycled while board 2 is energized (shared supply), real stall, loaded runs, HW-001, HW-005, thermal, real regen, 49.7-day uptime, a real ADC or encoder hardware fault. Reasons: D-FW-2026-10-30-08.

## Not tested (as of 2026-10-30, after the host and stall passes)
- Closed since the third-pass list: SDO polling and Rx counters under energized traffic (H6b), CAN-borne mode storm (H7), braking from 90 rad/s (R1), calibration-sequence stack depth (R2), stall timer vs fast mode alternation (S4; 5 ms accepted, S5).
- Stall: no real blocked rotor (frozen-angle hook only); draft tests without T-IDs: clamped rotor at a 0.5 A limit expecting a trip at 1.0 to 1.3 s, 85 % hold for 10 min expecting no trip (D-KB-2026-10-30-03); the 0.5 A false-trip controls need a rerun once the rotor starts at that limit; stall thresholds are compile-time constants, not parameters (D-FW-2026-10-30-23).
- Loaded runs (bench fixture, <= 70 % of the limit, D-FW-2026-10-30-23), thermal (KGR-20261030-01), HW-001 (KGR-20260830-01), HW-005 gate nodes and the DAMPING release window, real regen onto a battery, board 1 HW-002/HW-003, the Jetson host (a USB-CAN adapter was used), PDO/heartbeat frames inside a FUNC_FLASH window while energized, 49.7-day uptime, a real ADC or encoder hardware fault.

## Plan T-2026-10-31 (library bench_test_plan_2026-10-30.md Rev 2); state at 2026-11-01
| Test | What | Status | Entry |
|---|---|---|---|
| T-2026-10-31-01 | Jetson host smoke | Not run: bench disconnected from this PC, and the Jetson is Owner-only | D-FW-2026-11-01-01 |
| T-2026-10-31-02 | PDO/heartbeat/burst in a FUNC_FLASH window, energized at rest | Pass: store refused 27/27 (0x4000), mode kept, config word unchanged, no frame lost; tick-gap check not measured | D-FW-2026-11-01-02 |
| T-2026-10-31-03 | CAN bus-off, long short, transceiver touch check | Partly: 30 s shorts DISABLED and energized pass (link back in ~1 ms, TX fault 0x800, energized DAMPING 0x840 as designed); 60 s impossible with the relay sketch (30 s limit), touch check and datasheet limit Not done | D-FW-2026-11-01-03 |
| T-2026-10-31-04 | Calibration request above 30 rad/s | Pass: 9/9 refused at 40/50/72 rad/s (0x20, IDLE, peak <= 0.41 A), 3 normal flows ok | D-FW-2026-11-01-04 |
| T-2026-10-31-05 | Mode requests from POSITION while moving | Pass with finding: 24/24 at 93-104 rad/s, peak <= 2.53 A, only the invalid mode sets 0x20; carried-over 0.32-0.65 A range is valid at 72 rad/s only and does not apply at 93-104 rad/s (peak-versus-speed table: D-FW-2026-11-01-13); the 2.53 A peak was a CURRENT request at 96 rad/s | D-FW-2026-11-01-05 |
| T-2026-10-31-06 | Phase current above 90 rad/s, velocity mode | Pass: 24 captures, 3-tick peak <= 1.38 A, id std 0.06-0.42 A | D-FW-2026-11-01-06 |
| T-2026-10-31-07 | Power cut around the calibration's end-of-sequence store | Pass: 40/40 clean (22 new, 18 previous, 0 defaulted/hang); run 1 had 47 false HANG rows from the USB-CAN adapter not reopening | D-FW-2026-11-01-07 |
| T-2026-10-31-08 | Repeat of T1 (150 cuts, CAN-side verdict) | Pass: 150/150 clean (129 previous, 21 new), no probe session; first 150 never reached the window | D-FW-2026-11-01-08 |
| T-2026-10-31-09 | Power cut while spinning at 40 and 50 rad/s (72 held until -10) | Pass: 6/6 clean boots, config untouched; bus excursion not measured (no scope) | D-FW-2026-11-01-09 |
| T-2026-10-31-10 | HW-005 gate nodes and DAMPING release window | Owner at the bench, not started | D-FW-2026-11-01-01 |
| T-2026-10-31-11 | Clamped-rotor soak at 70 % of the limit | Held by the Chief Engineer, not to be run | D-FW-2026-11-01-01 |
| T-2026-10-31-12 | Clamped-rotor stall trip at a 0.5 A limit | Held by the Chief Engineer, not to be run | D-FW-2026-11-01-01 |
| OB-02 | Overcurrent trip follows the limit: forced events in MODE_VQD_OVERRIDE at limits 5 / 1.2 / 0.5 / 0.2 A (3 repeats x 6 cases) | Pass: 18/18 (floor 1.00 A, 1.80 A at 1.2 A, none at 5 A); 120 regulated steps at 0.5 and 0.8 A, no trip | D-FW-2026-11-01-10 |
| OB-02 rerun -05 | Mode requests out of POSITION at 93-107 rad/s on the OB-02 image | Pass: 24/24, worst 2.50 A, 0x20 only for the invalid mode | D-FW-2026-11-01-10 |
| OB-02 rerun -06 | Phase current at 90 / 95 / 98 rad/s and the limiter on the OB-02 image | Pass: 24/24, worst 1.35 A | D-FW-2026-11-01-10 |
| OB-06 (c) | 60 s energized at zero demand, free rotor, standstill velocity noise | VELOCITY peak 1.395 rad/s (3 two-count samples), CURRENT 0.698; step-0 limit 1.0 sits between 1 and 2 counts | D-FW-2026-11-01-11 |
| OB-04 | Stall thresholds as runtime parameters: range and readback over CAN (18 writes), frozen-encoder trips at the defaults, thresholds changed by SDO | Pass for time and fraction (329 / 1056 / 2127 ms for 300 / 1000 / 2000 ms; 80 % demand trips only at fraction 0.7), ranges 18/18, defaults after a power cycle, frozen-encoder trips 1.08 to 1.15 s unchanged; the speed threshold not exercised | D-FW-2026-11-01-14 |
| OB-07 | Stall timer vs a single speed sample: injected 1.395 / 2.09 rad/s patterns, 7 cases x 3 | Pass: 21/21 match the model (cost 8 ticks per bad tick; trips 1062 to 2316 ms as predicted; no trip at 12 in 100) | D-FW-2026-11-01-15 |
| OB-10 | Torque-limit term of the overcurrent threshold, 4 cases x 3, SDO 0x254 source value | Pass: read-back equals the formula 12/12, trips and no-trips as expected | D-FW-2026-11-01-16 |
| OB-08 hold | 0.35 A hold mode: TORQUE host 0.4305 Nm, encoder frozen, 0.5 A limit | Pass: iq target 0.3500, measured 0.344 to 0.347, no stall count; 0.5658 trips at 1.05 to 1.06 s | D-FW-2026-11-01-17 |
| OB-08 dry | -11 / -12 scripts and step-0 analysis at zero demand, free rotor | Scripts run; step 0 dry PASS (VELOCITY peak 1.183, CURRENT 0.700 rad/s); nothing clamped | D-FW-2026-11-01-17 |
| OB-09 | Owner session kit (-10 DAMPING entry, -09 cuts at 30 rad/s) checked without a scope | Scripts run end to end; no scope capture (Owner) | D-FW-2026-11-01-18 |
| OB-11 dry | -11 / -12 scripts: 0x254 go/no-go, reboot abort, step-0 gate (clamped, both modes, rest angle), -12 trial rates; dry run, nothing clamped | Pass: NO-GO at 5 A, GO at 0.5 A, gates refuse an unclamped or moved step 0 before any demand, a reboot aborts the run and the pre-request check | D-FW-2026-11-01-19 |
| OB-12 | Position mode over 3.75 rotor turns, torque unit scales, position offset at a stop: repo reading and float32 model, no hardware | Pass: unwrap error at most 1 count in 8 cases, units as read, 90 % demand within 28 ms from a 0.28 rotor rad error | D-FW-2026-11-01-20 |
| OB-13 dry | stoprun.py approach / stiffness / backlash and analysis, zero demand, free rotor; synthetic check of the analysis | Pass: scripts run end to end, logger rows join the phase log, refusals before CAN, synthetic spring recovered within 1 % | D-FW-2026-11-01-21 |
| OB-14 dry | stoprun.py approach / armb with t_ref timing, step-0 histogram, stall12 t_ref fields, zero demand | Pass: two Arm B trials at zero demand run, new fields in the JSON and the analysis, release refusal | D-FW-2026-11-01-22 |
| OB-15 | stop0 (unpressed step 0 on the stop), stiffness hold and speed record, units rename, integrator reset on mode entry, boot no-drive check; dry run, nothing touched a stop | Pass: boot after a cut while energized gives mode 0, MOE 0, CCER 0, limit 5 A with no host traffic; scripts and capture analysis run end to end at zero demand | D-FW-2026-11-01-23 |
| OB-16 | Stop current-ramp plan checked against this index: IDs, untested list | IDs T-2026-11-01-01..03 free; OB-02 had run live limits 0.8 / 1.2 A on a free rotor | D-FW-2026-11-01-24 |
| OB-18 | SDO 0x254 at L = 0.5 / 0.75 / 1.0 / 1.2 / 1.5 A, zero-torque entry, free rotor, 5 reads each | Pass 5/5: 1.000 / 1.125 / 1.500 / 1.800 / 2.250 A exact | D-FW-2026-11-01-25 |
| OB-17 dry | stoprun.py ramp S1..S4 at zero demand, two ends, stop.flag abort, limit return; offline logic test of C2..C6 | Pass: all steps, table checks and limit changes ran, C1 and C8 recorded, logic test ALL OK; nothing at a stop | D-FW-2026-11-01-26 |
| OB-19 dry | housing / supply columns and run metadata in the host record | Pass: columns and meta file written; no supply readback on record | D-FW-2026-11-01-27 |
| OB-20 | Abort action latency, 20 pulses of 0.35 A / 50 ms, free rotor, 0.5 A limit | Pass: worst trigger to iq below 10 % 7 ms (bound about 23 ms with the logger clock tick), limit 250 ms; 20/20 IDLE, send after stop refused | D-FW-2026-11-01-28 |
| OB-21 | Torque demand after the host stops streaming (MODE_TORQUE) and reboot with the host streaming PDOs, free rotor | Held 983 ms then DAMPING 0x40; after the reboot mode 0, MOE 0, CCER 0, iq 0, limit 5 A in 37/37 rows | D-FW-2026-11-01-29 |
| OB-22 | SWD iq sigma; fast iq rule live in the logger (20 pulses aborted by abort.flag); host guard unit tests (22 checks) | sigma 0.097 A (zero) / 0.050 A (pulse); rule end to end worst 209 ms, 20/20; unit tests ALL OK | D-FW-2026-11-01-30 |
| OB-23 | stopramp.py Rev 2 conditions: offline logic test (27 checks) and dry ramps on the board (S1..S4 with pauses, S1/S2 with 24 s dwells) | ALL OK; dry runs complete, nothing at a stop | D-FW-2026-11-01-31 |
| OB-24 | End-mapping logger and analyzer; hand turn of the output on board 2, DISABLED, 90 s | Pass: 303 Hz, max gap 16 ms, unwrap vs firmware 1.01 counts at rest, travel 1345 deg rotor; map not usable for -00 (ends at the low stop) | D-FW-2026-11-01-32 |
| OB-25 | freetravel.py: 24 offline checks; zero-demand dry run (3 stages, 7 cycles) and a stop.flag abort in POSITION mode | Pass (offline and zero demand); no real motion yet | D-FW-2026-11-01-33 |
| OB-27 | analyze_freetravel.py self-test (8 checks) and run-sheet section | Pass; dry-run verdict INCOMPLETE as expected | D-FW-2026-11-01-34 |
| OB-29 | Fast iq band, guard, max rule (live 5 cases), 10 Hz poll, sigma of the 100 ms mean, latency over 20 + 20 pulses, breakaway | Pass with finding: sigma 0.0096 A; latency 27 ms / 171 ms; S0 single-row guard false-trips; coupled output does not move at 0.35 A / 30 ms | D-FW-2026-11-01-35 |
| OB-30 | Instant guard on 8 consecutive rows: replay of 10 logger records (about 225,000 rows) and 7 live rule cases; ramp cap 1.5 rad/s | Pass: 0 trips at 8 rows (longest S0 run 2); live 7/7; S1..S4 levels have no data | D-FW-2026-11-01-36 |
| OB-31 | ladder.py (11 offline checks), freetravel rungs a to c (27 offline checks), dry runs of the ladder and of the three rungs on the board | Pass (offline and zero demand); no real pulse yet | D-FW-2026-11-01-37 |
| OB-32 | Session A checklist and Session B additions in the run sheet | Pass (document) | D-FW-2026-11-01-38 |
| OB-33 | ladder.py / freetravel.py to the decided thresholds: 26 offline ladder checks (motion definition, series evaluation, stops, start check), freetravel and hostguard offline checks | Pass (offline only); no board run after the change | D-FW-2026-11-01-39 |
| OB-35 | Session checklist draft and shutdown order into the library 00_incoming and the run sheet | Pass (document) | D-FW-2026-11-01-40 |
