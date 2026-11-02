# Custom Motor Controller Firmware (STM32G431CBU6)

Clean-sheet FOC motor controller firmware for a custom board. NOT a port of the BHL/Recoil
reference firmware — original implementation, FOC as the control concept only. Full sourced
hardware/protocol reference: see `docs/firmware_design_kickoff.md` in this repo (copy it in from
the HumanoidSkillLibrary project folder before starting real work) — read it before writing any
driver, PWM, current-sense, or CAN code.

## Hardware quick reference
- MCU: STM32G431CBU6
- Gate driver: STDRIVE101TR, 6 independent input lines (UH/VH/WH, UL/VL/WL). PWM scheme is
  DECIDED (`docs/decisions_index.md` D-2026-09-07-13/-14): PC13 supports TIM1_CH1N, all 6 lines run on
  TIM1's hardware complementary-output feature (PA8/PA9/PA10 = CH1/CH2/CH3, PC13/PA12/PB1 =
  CH1N/CH2N/CH3N), TIM1 = CenterAligned1/Period=3999/RepetitionCounter=3/CH4 driving TRGO=OC4REF,
  matching BHL's reference values exactly — implement this, don't re-derive it. PC13/14/15 are a
  3 mA-sink/2 MHz-limited pin domain (library D-2026-09-10-04); measured clean at 20 kHz on board 2
  (hardware_validation_issues HW-006 pass). Dead time is 1 us (DTG 0x90, D-FW-2026-10-09-01): the old
  200 ns shoots through on this board. Gate-node timing is still unscoped (HW-005).
- Current sense: 3x 0.003 ohm shunts into the STM32 OPAMP1/2/3 (the STDRIVE101TR has no sense amps);
  0.029375 A/count, bias about 2554 counts (offsets are RAM-only, measured each boot), sign -1; scale
  validated against the DMM (D-FW-2026-10-09-02). The board has NO hardware overcurrent protection
  (SCREF 3.3 V, nFAULT unconnected): the software trips in `foc_controller.c` are the only protection.
- Encoder: AS5600L over I2C1.
- Host sequence after boot (verified D-FW-2026-10-09-22): offsets are measured automatically while idle; NMT IDLE first
  (DISABLED -> closed-loop is rejected), then the mode, then PDO_2/PDO_3 targets with traffic at least every second (watchdog).
- Host interface is in output-shaft units (D-FW-2026-10-10-05): SDO 0x01C signed `gear_ratio` (stored; board 2 = 15, default 1.0), applied only to PDO/SDO position, velocity and torque; the control loops, limits (100 rad/s, 0.4 Nm, 7.5 A, 150 rad/s) and trips stay rotor-side. Watchdog: the counter is reset only by PDO/heartbeat frames and is not restarted at mode entry, so send PDOs without a gap after a mode request (docs/open_gaps.md). Units table (host torque output-side x15, torque limit rotor-side) in docs/units_table.md (OB-15); script variables end _out (host) or _rotor.
- CAN termination (D-FW-2026-10-10-06): PC14 is driven from a stored flag (`ext_flags` bit 0, default off; an old, unmarked or corrupt record reads as off), applied at boot and settable with SDO 0x208 (0/1, persisted with FUNC_FLASH store). Board 2 is stored off.
- CAN Rx counters (D-FW-2026-10-10-07): SDO 0x20C..0x22C (frames, callbacks, drain-cap hits, max drained, max fill, FIFO lost, test-frame sequence received/gaps/bursts), 0x230 writes 1 to clear. A burst host build (`cmake -DCAN_BURST_HOST=ON`, optional `-DCAN_BURST_LOOPBACK=ON`) sends PDO_4 test-frame bursts; flash it only to the second controller with the motor disconnected.
- CAN host rule (D-FW-2026-10-10-08): the controller receives nothing for about 20 ms during a FUNC_FLASH store/load (about 180 frames at full rate; the Rx FIFO is 3 deep): do not send control frames within about 30 ms of a flash request. Plain bursts at 1 Mbps back to back were received without loss on a real two-node bus.
- CAN SDO bench host (D-FW-2026-10-24-05/-06, merged): `cmake -DCAN_BURST_HOST=ON -DCAN_SDO_HOST=ON` (optional `-DCAN_SDO_POLL=0`, `-DCAN_BURST_TERMINATE=1`) builds a board 1 image that reads SDOs from board 2 over real CAN and can send one Extended-ID or Remote frame by SWD command (RX-fault reason 13); details in tools/bench/README.md. The plain build is byte-identical without these options. RXGFC on board 2 reads 0x00010000 (filter count 1, the four global-filter fields 0). The RX-fault error flag 0x400 stays latched after the 0x230 reset until a new closed-loop session or a power cycle.
- Encoder-fault bit (D-FW-2026-10-24-07/-08, merged): ERROR_ENCODER_FAULT (0x2000) raised by a failed encoder poll while DISABLED/IDLE (a cold power-up) clears again after 100 clean polls; a fault raised in any other mode, or by the energized encoder trip, stays until the next closed-loop session or reset (`Core/Inc/encoder_fault_policy.h`). A cold-started board used to report 0x2000 with a healthy encoder.
- Limits and protections now in the image (2026-10-09): velocity setpoint limit 100 rad/s rotor side (Owner, D-FW-2026-10-09-33;
  clean ceiling set by the AS5600 update step, D-FW-2026-10-09-32), overspeed trip 150 rad/s, SW overcurrent trip 7.5 A, bus OV/UV
  policy, independent watchdog 1 s fed from the main loop only while the 10 kHz control tick runs, fault handlers clear TIM1 MOE
  (D-FW-2026-10-09-26), CAN bus-off restart in the main loop (-29, recovery path not exercised on hardware). PDO_2 receive ID 0x301,
  PDO_3 receive ID 0x401 (device 1). Added later the same day: position mode has a braking-aware velocity demand (-34), torque mode holds the velocity limit instead of tripping overspeed (-35), outputs coast when the encoder sample is older than 3 ms and resume on the next fresh one, encoder fault flag needs 8 failed reads, trip to IDLE after 10 ms (-36). No absolute joint position across power cycles and no thermal limit yet (docs/open_gaps.md).
- Overcurrent trip scales with the limit (D-FW-2026-11-01-10, OB-02, FAULT-POLICY): 1.5 x the lesser of the live current limit and the torque-limit current, never below 1.0 A and never above the init ceiling (1.5 x the configured limit); 7.317 A on the default 5 A / 0.4 Nm configuration; MODE_CALIBRATION keeps the ceiling; read-only float SDO 0x254 = the threshold of the last commutated tick. Stall thresholds are runtime parameters (D-FW-2026-11-01-14, OB-04, FAULT-POLICY): writable SDO 0x258 fraction (0.5 to 1.0, default 0.9), 0x25C speed (0.5 to 20 rad/s rotor side, default 2.0), 0x260 time (100 to 10000 ms, default 1000); validated together by the main loop, a bad write reverts all three and records RX-fault reason 21; RAM only (defaults at every boot).
- Calibration quality (Owner 2026-10-21, D-FW-2026-10-21-01, HW-003): a calibration whose resultant magnitude is below 0.5, or during which the AS5600 STATUS shows ML (magnet too weak), is rejected: back to IDLE, nothing stored, error 0x8 plus 0x80000 (quality) and/or 0x100000 (magnet weak). Read-only SDO 0x234 last resultant, 0x238 last excursion (rad), 0x23C AS5600 STATUS. Bench data: good 0.78 to 0.81, weak field 0.72 to 0.77, a magnet that did not follow the rotor 0.004 to 0.26. The flux offset depends on the magnet's angular position: recalibrate after any re-seating of the magnet (board 2 is now 74.2 deg, was 109 deg).
- CAN RX-fault diagnostics (D-FW-2026-10-21-04): every cause of ERROR_CAN_RX_FAULT (0x400) is recorded: read-only SDO 0x240 reason (CANDispatch_RxFaultReason, 1 to 20), 0x244 count, 0x248 last frame ((size << 16) | ID, 0 if not from a frame), cleared by the 0x230 reset. Do not run OpenOCD `verify_image` on a running board (it clobbers .data and sets the bit, D-FW-2026-10-21-03): `halt` first.
- Bench facts (D-FW-2026-10-24-14/-15/-16): the control tick period is 94.1 us (16000 cycles, 10.63 kHz), not 100 us; execution 33-37 us average, 41-46 us maximum energized; with the Rx interrupt off the main-loop watch can start a tick up to about 12 us late (3-frame drains), otherwise the tick start varies by less than 0.5 us; a real heartbeat lost to a flush counts as host silence (watchdog drops to DAMPING after 1 s, tested at 950 ms). A bench host image left 'halted' resumes when the probe disconnects.
- Rx FIFO safety (D-FW-2026-10-24-12/-13, merged): a failed Rx FIFO read (reason 14) now discards the queued frames and records reason 19 (SDO 0x248 = how many); a main-loop watch (`Core/Inc/rx_fifo_watch.h`) drains an Rx FIFO that stays non-empty for 5 ms with no Rx callback and records reason 20 (0x248 = fill level). RX-fault reasons are now 1 to 21 (21 = a rejected stall-threshold write). Before this a forced read failure left the FIFO full and CAN reception dead until a reset. Control-interrupt time unchanged (33.6 us average / 43.5 us max energized at velocity 0 under CAN load). The reason-19/20 frames count twice (reason 14 plus 19) per failed read.
- CAN: FDCAN1, Standard ID, Classic CAN, 1 Mbps (verified on a two-board loop; Jetson-side host test pending).
- Debug probe: STLINK-V3SET. Since 2026-10-28 there are two (the new one is on board 2) and a relay board (Arduino Uno R3 + A000110 shield, `tools/bench/relay/`): relay 1 = board 1 power, relay 2 = board 2 power (positive feed, NO contacts), relay 3 = CANH-CANL short, relay 4 spare; the sketch switches everything off after 3 s without a command, so use `relay.ps1 hold` or `timeout` for longer. Never cycle one board while the other is energized (shared supply). Probe serials are in `tools/bench/probes.cfg` (board 2 = `0054002B3335510733383531`, board 1 = `002100493235510837333439`); every bench script takes the board (`flash.sh [elf] [board]`, `run_tcl.ps1 -Board`), default board 2. `tools/bench/coldstart.ps1` runs relay-driven cold starts. Board 1's AS5600 reports STATUS 0x13 (magnet not detected) at every cold start, so board 1 shows ERROR_ENCODER_FAULT 0x2000 permanently (D-FW-2026-10-28-01).
- Bench relay wiring and first-power checklist: `tools/bench/relay/README.md`.
- Commutation angle (D-FW-2026-10-28-05/-06, merged by the Owner 2026-10-28, soak still to run): theta_e is projected from an alpha-beta tracked encoder angle (`as5600.c`, alpha 0.12, beta 0.008) plus the fixed 1.6 ms lead; the raw samples used to step the angle by up to +-0.24 electrical rad at 80 rad/s and the 3-tick phase peak was 1.9-2.5 A with a 0.49 A command (3.35 A at the 100 rad/s limiter), now 0.7 A and 1.4-1.9 A. Open: long soak, cold start, position mode, loaded run, and the rate of rare 3+ A peaks after 4-9 ms encoder gaps (seen on master too). MODE_CURRENT has no CAN target path (SWD only). The relay board opens relays 1 and 2 600 s after the last relay command (re-arm `relay.ps1 timeout 600000` before every run).
- Autonomous campaign 2026-10-28/29 (docs/test_campaign_2026-10-28.md, report docs/test_campaign_2026-10-28_report.md): the tracker passed the 32 min soak (0 events over 3 A against 91 on the old code, D-FW-2026-10-28-07); one failed AS5600 poll used to drop the commutation projection (5.6-11 A at 40-70 rad/s, trip at 70 rad/s) and is fixed (-08, tracked state kept, 48/48 forced failures under 1 A); read-only SDO 0x24C = 1 means the board booted on the config defaults (a power cut inside the ~22 ms store window left the page erased in 14 of 40 cuts, -12; closed loop is refused then, recalibrate and restore gear/bus gain). Host silence while spinning drops to DAMPING 0x40 at ~1 s (-09, board 1 must be OFF for that test: it sends real heartbeats); FUNC_FLASH while spinning is refused 0x4000 (-10); 40/40 cold starts (-13). Bench: a restore step that stores from RAM after an erased-page boot writes the defaults, restore the page from docs/bench_data/config_page_backup_board2_2026-10-24.txt with STM32_Programmer_CLI -w <12-word bin> 0x0801F800. Since the two-page record this alone is not enough: a valid record in page 62 with a higher sequence wins, so use host_pagerestore (it also erases page 62) and check SDO 0x250 (D-FW-2026-10-30-09).

- Gap-hunt campaign 2026-10-29 (docs/test_campaign_2026-10-29.md, report docs/test_campaign_2026-10-29_report.md): five firmware changes merged. (1) A reset or power cut inside the config-page programming window left a half-programmed double word whose read raised a flash ECC NMI; `NMI_Handler` halted before the IWDG started, so the board hung at every boot (3 of 54 resets): the NMI is now tolerated for config-page addresses, the defaults are used and SDO 0x24C reads 2 (D-FW-2026-10-29-01, FAULT-POLICY). (2) A mode request between CURRENT / TORQUE / VELOCITY / POSITION while the rotor turns restarted the current PI from 0 V (6.49 A at 72 rad/s): the PI state is kept now, 0.65 A (-03). (3) `MODE_CALIBRATION` is accepted only from DISABLED, IDLE and DEBUG, else IDLE + ERROR_INVALID_MODE (-04, FAULT-POLICY). (4) The phase-current ADC samples are checked for freshness every tick (JEOS): 2 stale ticks coast, 4 trip to IDLE with ERROR_CURRENT_SENSE_FAULT 0x200000; an ADC stopped for 23 ms used to give 6.11 A with no trip (-05, FAULT-POLICY). The tick owns the ADC JEOS flags: `CurrentSense_calibrateOffset` uses the `conv_seen` counter. (5) `serviceCurrentOffsets()` retry deadline is an unsigned difference (-08). Hostile-input matrix (397 checks), 90 s mode storm, power cut while spinning (6/6) and long holds passed (-02, -06, -07). Bench: Python edits on Windows turn templates into CRLF (Tcl `\` continuations then break): write with `newline=''`.

- Second pass 2026-10-30 (D-FW-2026-10-30-01..05, docs/status_2026-10-30.md): stall trip ERROR_STALL 0x400000 (closed-loop mode at its current limit with the rotor under 2 rad/s for 1 s, thresholds are the engineer's choice); two-page config record (pages 63 and 62, sequence trailer, newest valid wins, read-only SDO 0x250 slot info, linker FLASH 124 KB / CONFIG 4 KB): 300 resets and 40 real power cuts in the store window never lost the calibration; 2 h soak and 1 h spin clean. Restore a config after bench tests with host_pagerestore (it also erases page 62). Bench: `mkhook.sh` now refreshes the linker script copy; `coldstart.ps1` needs `-Elf` of the flashed hook build, else it reads garbage.
- Free-travel tooling (OB-24/-25/-27/-29, D-FW-2026-11-01-32..35, `docs/run_sheet_owner_session_2026-11-01.md` section -00): `endmap.cfg.tmpl` + `endmap.py` (hand end map, same power session only, 303 Hz), `freetravel.py` (POSITION mode, host minimum-jerk trajectory, aborts A1..A9, `--rung a|b|c` iq ladder; the firmware has no profile speed limit, kp 10 gives a lag of v/kp, so default 1.0 rad/s, cap 1.5), `ladder.py` (coupled breakaway pulses; needs a fresh hand map and starts within 5 deg of its mid-point, motion 0.1 deg output at 100 ms on the second and later pulses, stops at 1.0 deg per pulse / 3 deg drift, OB-33), `replay_rules.py`; the instant iq guard needs 8 consecutive logger rows (about 26 ms; 0 false trips in 225,000 logged rows), `analyze_freetravel.py`, logger iq rules in band and `max` form with an instant guard, 10 Hz status poll. After any 0x40 or reboot: power cycle, new map. Findings: sigma of the 100 ms mean of the SWD iq 0.0096 A at zero demand; a single-row guard at 0.45 A false-trips at a steady 0.35 A; the coupled actuator does not move at 0.35 A / 30 ms. `hostguard.abort_action` carries a position (`pos=`) because every PDO sets the position target in every mode.

## CAN protocol (fully specified, implement as-is)
`CAN_ID = (FrameFunction << 7) | DeviceID`. Standard 11-bit ID. FrameFunction and Parameter
table definitions: see `docs/firmware_design_kickoff.md` section 3. Host is an NVIDIA Jetson
Orin Nano Super over SocketCAN (`can0`).

## Build & flash
- Build: `cmake --preset Debug && cmake --build --preset Debug` (CMake + Ninja + arm-none-eabi-gcc,
  per `CMakePresets.json`/`cmake/gcc-arm-none-eabi.cmake` in this repo). `Release` preset also
  defined.
- Flash (STM32CubeProgrammer via STLINK-V3SET, used for every bench flash so far; `mode=UR` = connect under
  reset, which also works when the previous image left the MCU in a bad state):
  `STM32_Programmer_CLI.exe -c port=SWD mode=UR -w build/<preset>/custom-motor-controller-fw.elf -v -rst`
  (CubeIDE bundles it under `STM32CubeIDE/plugins/com.st.stm32cube.ide.mcu.externaltools.cubeprogrammer.*/tools/bin`).
  Option bytes are per chip and have never been changed by this flow.
- Debug: OpenOCD (the CubeIDE-bundled one, `-f interface/stlink-dap.cfg -f target/stm32g4x.cfg`) over SWD with Tcl
  scripts for register/RAM reads; its Tcl has no pow/sqrt, use loops. Used for all bring-up evidence in
  `docs/decisions/2026-10.md` (D-FW-2026-10-01-01).
- After a flash or reset the AS5600 can hold I2C SDA low; the firmware now recovers the bus itself
  (`AS5600_recoverBus()`), no power cycle needed. It used to fail (it stopped clocking mid-byte and every closed-loop request was refused NOT_READY until the bus was clocked free by hand); fixed 2026-10-21 and merged (D-FW-2026-10-21-06, emulated stuck-slave matrix in tools/bench/i2c_stuck_matrix.ps1).

## Constraints
- Do not assume any Recoil/reference-firmware constant (gain, timing, thresholds) is correct for
  this board without checking `docs/firmware_design_kickoff.md` — several are explicitly flagged
  as unconfirmed for this hardware.
- Safety/fault philosophy is a fresh design decision for this board, not inherited from the
  reference — flag any fault-handling change for review rather than assuming a default. As of
  2026-09-10 this is PARTIALLY decided: watchdog timeout and active-fault-reporting policy are
  settled (`docs/decisions_index.md` D-2026-09-10-01/02). Bus over/undervoltage thresholds and
  response were DECIDED by the Owner in library D-KB-2026-10-02-02 and are now IMPLEMENTED
  (D-FW-2026-10-09-21: OV 25.6/25.4 V regen cut, UV 21.0 V warn / 20.0 V latched fault, per-board bus gain
  at SDO 0x200); board 2 is calibrated (gain 0.9842) and its OV/UV-warning thresholds matched the DMM on a real
  supply with PWM off (D-FW-2026-10-10-01/-02), and its UV latch, ramp, entry refusal and release passed with the
  rotor at 20 rad/s (D-FW-2026-10-10-04); board 1 is not calibrated and the OV regen cut was not exercised. Overcurrent philosophy is decided (library D-KB-2026-10-10-07/-08): test
  first, then add limits; software trip only for now, a hardware protection path before loaded or M6C12 runs.
- One hardware spec is still open: motor current rating (KGR-20260830-01, no bench data exists
  anywhere in the org) — the current-loop limits (5 A / 0.4 Nm / 7.5 A trip) stay placeholders until that is
  confirmed; the Owner's order is performance first, then add limits (library D-KB-2026-10-10-07/-08), so keep a clear TODO. Battery
  voltage/chemistry IS confirmed (6S1P LiPo, 19.2V min / 25.2V max, `docs/decisions_index.md`
  D-2026-09-07-08) and the bus-voltage divider is fully characterized (D-2026-09-07-21) — safe to
  use those numbers now.
- `reference/BHL_Recoil/` (added 2026-09-10) is background reading only, not part of the build —
  see its own `README.md` for what's actually decided-to-keep (the CAN wire protocol) vs. just
  informative.
- `drafts/2026-09-07_can_dispatch/` (added 2026-09-10) is a CKE-authored, syntax-checked-only
  (not compiled against this repo's real HAL types, not reviewed) draft of the CAN dispatch and
  current-sense modules, matching the Section 5 Item 5 design walkthrough exactly. Treat it as a
  strong starting point to adapt into `Core/Src`/`Core/Inc`, not as finished code to drop in
  verbatim — see its own `README.md` for exactly what it does and doesn't cover.

## Knowledge sync (added 2026-09-11 — read this before touching docs/decisions_index.md or open_gaps.md)
This repo's `docs/decisions_index.md`/`open_gaps.md` forked from the HumanoidSkillLibrary project's
copy after 2026-09-03 and had already collided on ID `D-2026-09-11-01` (two unrelated entries,
same ID, two different files) before anyone noticed. Full rule, ownership map, and the new
`D-FW-`/`D-KB-` ID-namespacing convention: see the HumanoidSkillLibrary project's
`02_standards/knowledge_sync.md`. Short version: this repo's `docs/decisions_index.md`/`open_gaps.md`
are authoritative for firmware-implementation decisions (this file included) — don't let
`docs/firmware_design_kickoff.md` here be treated as current; it's a static snapshot, possibly
stale versus the library's own copy. New decision IDs in this repo use `D-FW-YYYY-MM-DD-NN` from
2026-09-11 forward.
- `drafts/2026-09-07_can_dispatch/` is now SUPERSEDED (integrated into `Core/Src`/`Core/Inc` on
  2026-09-10) — see its own README.md status line, updated 2026-09-11.

- Records layout (2026-09-26, HumanoidSkillLibrary `02_standards/context_budget.md`): decisions live in `docs/decisions/YYYY-MM.md`, looked up by ID via `docs/decisions_index.md`; add new entries to the current month file plus an index row. `docs/open_gaps.md` and `docs/software_issues.md` hold open items only; closed ones are in the `*_archive.md` files, with `docs/software_issues_index.md` and `docs/hardware_validation_issues_index.md` as indexes. Read by ID, never whole files. Records-only work (cross-ref logs, triage/condense/archive moves, catch-ups, corrections to those) goes in one D-FW entry per session, not one per step (library `context_budget.md` S6 item 6, `HumanoidSkillLibrary/04_projects/Custom_Motor_Controller/decisions/2026-09.md` D-KB-2026-09-29-01).

## Library sync (Owner, 2026-10-09, library D-KB-2026-10-09-02)
Library root: `<LIBRARY_ROOT>`.
- Session start: read `04_projects/Custom_Motor_Controller/STATE.md` there (under 2 KB). Library decisions it lists (e.g. D-KB-2026-10-02-02 OV/UV) are binding inputs; look them up by ID in that project's `decisions_index.md`.
- One decision = one `D-FW-` ID + one row in `docs/decisions_index.md`. Do not grow a bring-up log inside one entry.
- Session end: for each item the library needs (hardware/assembly/netlist facts, KGR evidence, non-firmware Owner decisions, status changes), append one line to `04_projects/Custom_Motor_Controller/fw_inbox.md` in the library, format in that file. Never edit other library files.
