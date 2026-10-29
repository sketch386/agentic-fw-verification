# Test campaign 2026-10-29: gap hunt (autonomous, Owner unreachable)

Written 2026-10-29 by Claude Code before any test ran. Owner brief: find failure modes and open gaps the first campaign
(`test_campaign_2026-10-28.md`, report `test_campaign_2026-10-28_report.md`) did not cover, write a plan, execute it alone,
fix what breaks, merge and push. Supply set by the Owner to 22 V, 1 A limit (software cannot read or change it).

## 0. Envelope (carried over, not waived)
- Bus 26.0 V max (supply is 22 V); 1.0 A supply during a spin; no loaded run; no back-to-back dyno; no supply-current reading.
- Abort order: PWM off first, then diagnose. 3 A phase-current bench abort and the 3-tick peak rule stay.
- CAN-short relay only in DISABLED, up to 10 s. Every script opens relay 3 and ends in a safe state in a `finally` path, has a hard timeout.
- Never cycle one board while the other is energized. Never `verify_image` on a running target (halt first).
- Hook images only on board 2; afterwards the plain master build is restored and the config page 0x0801F800 compared with
  `docs/bench_data/config_page_backup_board2_2026-10-24.txt`.
- A fault-handling change needs a bench test before and after, the fail-safe direction as default, and its own commit with
  FAULT-POLICY in the subject. Tag the last known-good master before each merge. Never force-push.
- Test IDs T-2026-10-29-NN, data under `docs/bench_data/`, one D-FW entry and index row per result, library `fw_inbox.md` one-liners.

## 1. How the list was made
The first campaign tested what the index said was untested. This one starts from the code and asks, for every input and every
sensor, what happens when it is hostile, missing, stale or changes at the worst moment. Code read: `can_dispatch.c`,
`mode_state_machine.c`, `config_store.c`, `main.c` (service loop, SDO write path, IWDG start), `foc_controller.c` (tick, bus policy,
calibration entry), `position_controller.c`, `current_sense.c`, `stm32g4xx_it.c`.

Already safe by inspection (no test needed, recorded so nobody repeats the audit):
- PDO_2/3 floats: non-finite rejected before use; `inf` produced by `host * gear` overflow is clamped by the velocity limit and does not make a NaN.
- Mode entry resets all targets to zero / measured position (`PositionController_reset`), so a stale target cannot move the rotor after a watchdog drop.
- SDO writes: only gear, bus gain, CAN termination and the Rx-stats reset are writable, all validated in the main loop, refused while energized (gear, gain).
- Bus voltage below 1 V gives neutral duty (`computePhaseDuty`), no division blow-up.
- All `HAL_GetTick()` comparisons in firmware code are unsigned differences or deadlines set within the last second, except
  `serviceCurrentOffsets()` (`next_try_ms`, signed compare, stale only if offsets are invalid after 24.8 days of uptime; item T-08).

## 2. Candidates, ranked (value x plausibility / cost). Pass = what must hold.

| ID | Failure mode (why it could bite) | Method | Pass criteria / abort |
|---|---|---|---|
| T-01 | **Reset or power loss inside the flash erase of the config page may leave cells that read with an uncorrectable ECC error. `NMI_Handler` is `while(1)` and the IWDG is only started after `ConfigStore_init()`, so one such page would hang every boot until reflashed.** The 40 relay cuts of the first campaign never produced it, but they cannot place the cut. | Hook image injects FUNC_FLASH store (board 2 idle); OpenOCD system reset at 0..30 ms after the request (about 60 trials, erase window 22 ms); after each reset read: tick counter advancing within 2 s, mode, error, `s_defaulted`, FLASH ECCR/SR, page words. Restore page from backup at the end. | Board always boots and the tick runs; any hang, NMI or hard fault = bug (fix: ECC-safe load, FAULT-POLICY commit). No PWM involved. |
| T-02 | Hostile/odd host frames at rest and energized: SDO writes with NaN, +-inf, 0, denormal, exact bounds for gear (0.1/1000) and bus gain (0.9/1.1), term 2/0xFFFFFFFF, wrong sizes, ccs 0..7, unknown IDs (sweep 0..0x2FF read), write to read-only; NMT with every mode value 0..255 from IDLE; FUNC_FLASH in every energized mode (CURRENT, DAMPING; HW-012 remainder); watchdog drop from each mode at rest. | Hook injection (`t_tx_*`) over SWD, read state back each step. | No state change except the defined one; every rejection sets the RX-fault reason; no mode reaches an energized state outside the readiness gate; flash ops refused when energized; peak phase current < 1 A at rest. |
| T-03 | **Current samples are never checked for freshness at run time** (only in `CurrentSense_calibrateOffset`). If the injected ADC sequence stops (trigger lost, ADC fault), the tick keeps using the last samples: the PI integrates against a frozen measurement and the software overcurrent trip sees the same frozen value. The board has no hardware overcurrent protection. | Stop ADC1/ADC2 injected conversions for a bounded window with `JADSTP` over SWD (re-arm with `JADSTART`) while energized at velocity 0 / torque small; look at the integrator and mode. Decide the guard (`JEOS` per tick, trip after N misses) and add it if the test shows no detection. | Before: expected "not detected". After the guard: coast + trip to IDLE with a new reported error within a few ticks, and no false trip over a 5 min soak at 20 and 70 rad/s. FAULT-POLICY commit. Abort: PWM off at once, phase peak > 3 A. |
| T-04 | Mode transitions **while spinning** (the 6900 random requests and the soak ran at rest or with fixed modes): VELOCITY 20/70 rad/s to POSITION, TORQUE, CURRENT, DAMPING, IDLE, DISABLED, DEBUG, an invalid value, and the same mode repeated; each enters via disablePWM, neutral duty, enablePWM with the rotor turning (a 50 % duty short for at least one tick). | New template on `host_wdgspin`/`host_reverse` base, 3-tick peak from the ring, mode/error after, rotor stop time. | 3-tick peak < 3 A (bench abort), final state as designed, no stuck energized state. |
| T-05 | **Calibration request while the rotor spins.** `MODE_CALIBRATION` has no source-mode check; it measures the current offsets with neutral duty while the rotor turns (braking current in the shunts), so the RAM offsets for the rest of the boot can be biased by amps, with `offsets_valid` true. | At 10 rad/s velocity: write NMT calibration; read the offsets (`adc_reading_offset`) before/after, then iq at rest and in a hold. Fix candidate: refuse CALIBRATION unless coming from DISABLED/IDLE (FAULT-POLICY). | Offsets unchanged or the request refused. Abort at 1 A supply fold-back or 3 A phase peak. |
| T-06 | **Power cut while the rotor spins** (battery connector bounce). Gate-driver / MCU brown-out with a moving rotor; boot with the rotor still turning (offset measurement at 300 ms with coasting back-EMF). | Relay 2 opens at 10 rad/s, 3 trials (relay minimum off 3 s, board 1 left off), board read back after each re-power. Lowest risk speed; not repeated if any trial shows a current or hardware anomaly. | Clean boot, error 0, offsets plausible (about 2554), idle phase current 0, config page unchanged. |
| T-07 | Long holds: velocity 0 energized for 20 min and position hold for 10 min with SDO polls: drift of the current-sense offset (thermal), integrator creep, bus policy chatter, slow leaks in the host path. | `soak_run.ps1` style background run, rows every 30 s. | iq/id means stay within 0.15 A of the start, no errors, no trips. |
| T-08 | Tick-compare audit follow-up: `serviceCurrentOffsets()` signed `next_try_ms` and the unexplained poll stop of the first campaign's wrap emulation. Hypothesis: the emulation's forward jump of 2^32 - 12 s makes any 6 s old deadline look 24 days in the future, so the stop is an emulation artifact, not a wrap bug. | Code analysis plus one targeted re-run: a hook image that offsets `HAL_GetTick` by 2^32 - 8 s from boot AFTER the offsets are measured and re-bases every pending deadline (none exist), then holds energized across the wrap. | Hold and watchdog behave across the wrap. If `serviceCurrentOffsets` is the only exposure, fix it (unsigned elapsed) as a plain bug fix with a unit test. |

## 3. Not planned (reasons)
- Loaded runs, thermal, HW-005 gate-node timing, OV regen under real regen, supply current limit readout: outside the rig/envelope.
- Frozen encoder angle with a valid status while spinning (stall without detection): would draw the 5 A current limit for seconds; against the 1 A envelope. Recorded in open_gaps (no stall/thermal limit exists).
- Hostile config records with a valid CRC (CRC32 + range checks already reject corruption; a hostile writer has SWD).
- Calibration end-of-sequence store under power cut: same failure class as T-2026-10-28-09, covered by T-01 for the erase part.
- Stack high-water: no fill pattern in the image (campaign 1).
- Anything needing the supply changed (OV, UV thresholds): the Owner set 22 V.

## 4. Order
T-01, T-02 (no PWM or at rest), T-03 (guard, needs design), T-04, T-05 (spinning), T-08, T-06, T-07 last (long and last-resort risk).
Fixes go on branches `fix-<name>`, merged after a reproduction, a before/after bench test and a neighbour regression on the
merged image; tag `known-good-pre-<name>` before each merge; closeout as in campaign 1.

## 5. Outcome (written at the end)
T-01, T-03, T-04, T-05 and T-08/T-09 (offset retry) each found a defect and were fixed and merged; T-02, T-06, T-07 and the long holds passed. Details, commits and open items: `docs/test_campaign_2026-10-29_report.md`. Not executed as planned: the frozen-encoder / stall item stayed out (envelope); T-06 ran at 10 and 30 rad/s only.
