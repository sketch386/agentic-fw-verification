# Bench test plan, remaining series (board 2 unless stated). Rewritten 2026-10-19 evening

Numbering is the original one (library STATE.md, bench_session_2026-10-10.md, decisions/2026-10.md:117). The procedures for Tests 2 to 5 in the original Claude Doc (plan rev 2) were not readable by Claude Code; the steps below are derived from the HW items and CLAUDE.md. The Owner corrects anything that differs from rev 2. "Part B" of Test 4 is the HW-012 race, named in decisions/2026-10.md:117 as a separate item.

## Status (end of 2026-10-19)
| Test | What | Status |
|---|---|---|
| 1 A, B, C | Bus calibration, threshold sweep, UV run | Done on board 2 (gain 0.9842). Board 1 not done |
| 2 | TIM1 pin scope | Done, D-FW-2026-10-19-01: U, V, W pairs pass (20.0 kHz, 1 us dead time, no overlap). Watchdog trip finding (DAMPING release window, 12.7 us), Owner: finding, not fail; gate nodes (HW-005) still unscoped |
| 3 | Rails | Done, D-FW-2026-10-19-02: idle only, 3V3 3.283 V at 20.5/22/25 V, bus reading within 0.1% of the DMM. Owner marked the 3V3 noise good (probe/setup). Energized 3V3 not measured |
| 4 A | CANH/CANL scope | Started, not complete (see below) |
| 4 B | HW-012 race, modes other than velocity | Not started (velocity both orders 180/180 earlier) |
| 5 | HW-003 calibration threshold | Not started |

## Global rules
- Board 2, MAD 5010 110KV, no load, rotor 20 rad/s or less. Bus 26.0 V maximum. Supply limit 0.3 A with PWM off, 1.0 A for spin runs, never below 150 mA with the full image.
- Claude Code reads over SWD/OpenOCD (no halt) or CAN SDO; it tells the Owner before any flash, firmware change or motion command.
- Abort on any trip, unexpected motion, supply at limit, or 3V3 below 3.1 V: PWM off first (NMT IDLE/DISABLED), then drop the supply.
- Evidence per test in the session scratch; one D-FW decision per test, an index row, the HW index status, one fw_inbox line per item.
- Motion on board 2 needs a command source: the plain image has none. Use the hook image (`tools/bench/mkhook.sh`, `flash.sh`; restore the plain build afterwards with `flash.sh build/Debug/...elf`, check `verify_image`, compare the config page 0x0801F800 before and after).

## Test 4 Part A: CANH/CANL scope (open)
Goal: the bus signal quality at 1 Mbps (the burst and race tests already cover frame loss).
Where it stands: board 1 (race host image) and board 2 (plain image) both powered, ST-LINK on board 2. Board 2 reads FDCAN activity "synchronizing" (PSR 0), error counters 0, Rx frames 0 after several seconds, with its termination off and also with termination on in RAM (PC14 high, applied flag 1, not stored). So board 2 has not seen a bus it can synchronize to.
Next steps, in order:
1. (Done 2026-10-20: 61 ohm with both boards powered and terminated, D-FW-2026-10-20-01.) Termination check, one board at a time: board powered with its termination on (board 2: RAM flag or SDO 0x208; board 1: set by its image), the other board off. Expect about 120 ohm CANH to CANL per board (library: board 2 with PC14 high measured 120 ohm). With a board unpowered the termination is off and the DMM reads high, not 60 ohm; the 60 ohm of two terminated boards is inferred, not measured.
2. Both powered: DC level of CANH and CANL (idle about 2.5 V each). Near 3.5 V / 1.5 V constantly means a node holds the bus dominant; near 0 V means a transceiver in standby or unpowered.
3. Check board 1 is actually transmitting (it waits about 60 s after power-up; the race host writes board 2's flash and sends mode requests, so decide first whether that traffic is wanted).
4. With traffic: dominant differential level, edge shape, ringing, bit time 1 us, sample point. Rx counters (SDO 0x20C..0x22C) before and after; `host_twonode` template prints them per burst (it switches termination on in RAM, clears the counters, nothing stored).
5. Restore the stored termination flag if it was changed with a store (board 2 is stored off).
Pass: dominant differential within ISO 11898 limits, no ringing across thresholds with the bus terminated, zero FIFO lost and zero sequence gaps. No control frames within 30 ms of a FUNC_FLASH request.

## Test 4 Part B: HW-012 race in the other modes
Repeat the 180-trial race (12 gaps x 15, board 1 `CAN_RACE_HOST`, template `host_race`) for position and torque modes, both orders (`CAN_RACE_MODE_FIRST` for mode first). Needs the hook image on board 2. Verdict on the 3-tick peak rule (Owner 2026-10-16). Pass: 180/180 per mode and order, no store energized during a flash op, no unexpected state. Not covered: damping, current, a FUNC_FLASH load, a Jetson host.

## Test 5: HW-003 calibration magnitude threshold
Goal: a minimum resultant-vector magnitude that separates good from degraded calibration (good 0.787 to 0.794, shoot-through degraded 0.08 to 0.09; loose magnet and marginal air gap not tried).
1. Baseline: 20 or more calibrations in good conditions, record magnitude and flux_offset.
2. Degrade physically (Owner): air gap in steps with a shim, or a loosened magnet; 10 runs per step.
3. Compare the groups, find the cleanest separation and the offset error each case gives.
4. Propose a threshold with margin to the Owner. Not implemented without the Owner's decision (fault handling).
Needs the hook image or a way to read the magnitude (RAM via OpenOCD). Pass: groups separated with a stated margin, Owner approves the number, D-FW entry written.

## Test 3 Part B (optional): energized 3V3
3V3 DC and spike amplitude with PWM energized and a 20 rad/s spin at 22 V; bundle it with the hook session for Test 4 Part B or Test 5.

## Test 1 on board 1 (after the above)
Part A calibration at 22 V (gain = DMM / SDO 0x100, 0.9 to 1.1, tell the Owner before writing, store, power-cycle, verify at 20.5 V and 25 V), Part B sweep with PWM off. U4 rework still pending; board 1 keeps its race image until every test is done, then gets the plain image.

## Not in this series (gates for loaded runs)
Gate-node scope including the DAMPING release window (HW-005), hardware overcurrent path (VDS monitor + nFAULT), KGR-20260830-01 and -04, regen cut under real regen (the supply cannot sink), absolute position, pack protection.

## Owner-pending
UV latch with PWM off and watchdog kick at mode entry (D-FW-2026-10-10-02, -05); whether the DAMPING entry should avoid the output release window; the Test 5 threshold.
