# Bench test plan, remaining series (board 2 unless stated). Rewritten 2026-10-19, status updated 2026-10-21

Numbering is the original one (library STATE.md, bench_session_2026-10-10.md, decisions/2026-10.md:117). The procedures for Tests 2 to 5 in the original Claude Doc (plan rev 2) were not readable by Claude Code; the steps were derived from the HW items and CLAUDE.md and are recorded, with their results, in the decision entries below. "Part B" of Test 4 is the HW-012 race, named in decisions/2026-10.md:117 as a separate item.

## Status (2026-10-21)
| Test | What | Status |
|---|---|---|
| 1 A, B, C | Bus calibration, threshold sweep, UV run | Done on board 2 (gain 0.9842). **Board 1 not done** |
| 2 | TIM1 pin scope | Done, D-FW-2026-10-19-01: U, V, W pairs pass (20.0 kHz, 1 us dead time, no overlap). Watchdog trip finding (DAMPING release window, 12.7 us), Owner: finding, not fail; gate nodes (HW-005) still unscoped |
| 3 | Rails | Done, D-FW-2026-10-19-02 (idle: 3V3 3.283 V at 20.5/22/25 V, bus reading within 0.1% of the DMM, 3V3 noise marked good by the Owner). Part B (3V3 with the power stage energized) **omitted by the Owner, 2026-10-21** (D-FW-2026-10-21-02) |
| 4 A | CANH/CANL scope | Done, D-FW-2026-10-20-01: boards 1 and 2 on a real bus, 14000/14000 frames and later 362192 with 0 gaps, differential 2.14 V dominant, 1 us bit time, 61 ohm with both boards terminated; single-ended probes show 1.6 V common-mode noise (differential only 3 mV) |
| 4 B | HW-012 race, other modes | Done, D-FW-2026-10-20-02: position and torque, both orders, 720/720 |
| 5 | HW-003 calibration threshold | Done, D-FW-2026-10-21-01: resultant below 0.5 and the AS5600 ML flag reject a calibration (flags 0x80000 / 0x100000), SDO 0x234/0x238/0x23C; bench-tested on board 2 |

## Global rules
- Board 2, MAD 5010 110KV inside the 15:1 gearbox, no load, rotor 20 rad/s or less. Bus 26.0 V maximum. Supply limit 0.3 A with PWM off, 1.0 A for spin and calibration runs.
- Claude Code reads over SWD/OpenOCD (no halt) or CAN SDO; it tells the Owner before any flash, firmware change or motion command.
- Abort on any trip, unexpected motion or supply at limit: PWM off first (NMT IDLE/DISABLED), then drop the supply.
- One D-FW decision per test, an index row, the HW index status, one fw_inbox line per item.
- Motion on a board needs a command source: the plain image has none. Use the hook image (`tools/bench/mkhook.sh`, `flash.sh`); restore the plain build afterwards (`flash.sh build/Debug/custom-motor-controller-fw.elf`), check `verify_image` and compare the config page 0x0801F800 before and after.

## Remaining
1. **Test 1 on board 1** (board 1 carries the CAN race sweep image, config page erased, uncalibrated bus gain):
   - Flash the plain image (the build with the calibration checks) and verify it.
   - Part A: bus-voltage calibration at 22 V (gain = DMM / SDO 0x100, must be 0.9 to 1.1, tell the Owner before writing, store, power-cycle, verify at 20.5 V and 25 V).
   - Part B: threshold sweep with PWM off (see bench_session_2026-10-10.md).
   - U4 rework on board 1 was still pending when last noted: confirm with the Owner that board 1 is ready.
2. **Closeout:** plain image on both boards (board 2 done 2026-10-21: verified 71632 B, config unchanged), records, library handoff.

## Not in this series (gates for loaded runs)
Gate-node scope including the DAMPING release window (HW-005), hardware overcurrent path (VDS monitor + nFAULT), KGR-20260830-01 and -04, regen cut under real regen (the supply cannot sink), absolute position, pack protection.

## Owner-pending
UV latch with PWM off and watchdog kick at mode entry (D-FW-2026-10-10-02, -05); whether the DAMPING entry should avoid the output release window; whether the common-mode noise on the CAN probes is the probe ground or a real ground step between the boards (D-FW-2026-10-20-01).
