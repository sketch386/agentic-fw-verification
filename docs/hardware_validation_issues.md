# Hardware-validation issue log

Items that formal software verification passes identified as requiring real hardware to resolve
safely — static analysis alone cannot determine a correct numeric threshold or physical behavior
for these, and this project's standing rule is not to invent safety-critical thresholds without
Owner/bench input. Do not implement a software change for an item here unless a separate,
independently confirmed software defect is found (see `docs/software_issues.md`) — see that log's
SW-001 through SW-030 for everything that WAS resolvable statically across all three passes.

---

## HW-001 — Final motor current-loop rating (KGR-20260830-01)

- **Description:** `config_store.h`'s `current_limit_placeholder_mA` (default 5000 mA / 5A) is an
  explicitly-marked conservative placeholder, not a confirmed final current-loop limit for this
  board's actual motor.
- **Why static analysis cannot resolve it:** the correct limit depends on the actual motor's
  winding resistance/thermal characteristics and this board's real gain-chain noise floor — no
  bench data exists anywhere in the org for this motor (per CLAUDE.md's own tracked constraint).
- **Relevant schematic nets/components:** 3x 0.003 ohm shunts + STDRIVE101TR's integrated sense
  amps (current-sense front end); the motor itself (still unconfirmed which physical actuator this
  board drives, per `docs/decisions.md` D-2026-09-07-04).
- **Relevant firmware constants/functions:** `Core/Inc/config_store.h`'s
  `current_limit_placeholder_mA` field; `Core/Src/foc_controller.c`'s `FocController_init()`
  (`s_cc.i_limit = current_limit_placeholder_mA / 1000.f`); `Core/Src/config_store.c`'s
  `isConfigDataValid()` (this pass added only a structural 0/100A sanity bound, SW-011 — NOT a
  proposed real rating).
- **Required equipment:** current probe/oscilloscope, thermal camera or thermocouple on the motor
  windings, a way to run the motor at increasing current under load.
- **Safe test prerequisites:** current-sense calibration confirmed correct (offset + gain), a
  current-limited bench supply, an E-stop/kill switch, motor mechanically free to spin
  (unloaded first).
- **Proposed measurement procedure:** ramp commanded current in `MODE_CURRENT` in small steps,
  monitoring winding temperature and measured current-vs-commanded linearity; identify the
  thermal/mechanical limit with margin.
- **Expected result / acceptance criterion:** a confirmed continuous and peak current rating with
  documented margin, to replace the placeholder.
- **Risk if left unresolved:** current firmware behavior is safe-by-construction (conservative
  placeholder, well under all experimental estimates) — risk is capability limitation, not a
  safety hazard, as long as the placeholder is never replaced with an unvalidated higher number.
- **Status:** Not tested.
- **Status 2026-10-09: Not tested (KGR-20260830-01 open).** No rating yet. No-load evidence only (steady phase current <= 2.6 A; transients 4.9 to 5.9 A; Owner accepted the no-load risk, library D-KB-2026-10-09-03); placeholders 5 A / 0.4 Nm / 7.5 A trip stay. See D-FW-2026-10-09-12.

---

## HW-002 — Bus over/undervoltage threshold + response action (D-2026-09-10-03)

- **Description:** `bus_undervoltage_threshold_v`/`bus_overvoltage_threshold_v` fields exist in
  `ConfigStore_Data` but are never read, compared, or acted on anywhere in this codebase.
- **Why static analysis cannot resolve it:** both the threshold values themselves and the correct
  response action (hard PWM disable? force MODE_DAMPING, matching the watchdog response for
  consistency? flag-only, matching the currently-adopted passive-fault-reporting philosophy?) are
  Owner fault-response-philosophy decisions this project's CLAUDE.md explicitly says not to invent.
- **Relevant schematic nets/components:** R68 (169k)/R76 (18k) bus-voltage divider (PA0/BUSV node,
  fully characterized, `docs/decisions.md` D-2026-09-07-21); 6S1P LiPo pack (19.2V min/25.2V max
  confirmed, D-2026-09-07-08).
- **Relevant firmware constants/functions:** `Core/Inc/bus_voltage.h`'s `BATTERY_VOLTAGE_MIN_V`/
  `MAX_V` (reference constants only); the TODO block at the bottom of that file naming
  `BusVoltage_checkThresholds()` as the natural future implementation site.
- **Required equipment:** adjustable bench power supply capable of sweeping into over/under-voltage
  ranges safely, oscilloscope to confirm ADC reading vs. actual bus voltage.
- **Safe test prerequisites:** motor disconnected or mechanically locked, current limit at a safe
  placeholder, E-stop available.
- **Proposed measurement procedure:** once threshold values and response action are decided by the
  Owner, sweep bus voltage across the thresholds and confirm the ADC-derived reading and the
  firmware's response both trigger at the intended point.
- **Expected result / acceptance criterion:** Owner-approved thresholds trigger the Owner-approved
  response within an acceptable margin of the true bus voltage.
- **Risk if left unresolved:** no automatic protection against over/undervoltage bus conditions —
  a known, already-tracked open item (D-2026-09-10-03), unchanged by this pass.
- **Status:** Not tested (blocked on the Owner decision, not on equipment).
- **Status 2026-10-09: Partly tested: policy implemented, tested with an emulated bus input.** D-FW-2026-10-09-21 implements library D-KB-2026-10-02-02 (OV 25.6/25.4 V regen cut, UV warn 21.0 V, latched fault 20.0 V / 300 ms, entry refusal and release) and a per-board gain (SDO 0x200). Logic verified by adding an offset to the real ADC reading on the 22.3 V bench; regen-cut effect, hysteresis, debounce, ramp, latch and gain persistence all as specified. Still open: a swept supply (about 19 to 26 V) or a pack, and the DMM-based gain calibration of each board (Owner).
- **Status 2026-10-10: Partly tested, board 2: thresholds pass on a real supply with PWM off.** D-FW-2026-10-10-01: gain 0.9842 stored and persisted, error vs DMM +0.002 to +0.021 V. D-FW-2026-10-10-02: swept 19.8 to 25.8 V; OV trip above 25.6 V and clear below 25.4 V, UV warning on below 21.0 V (limit 5.0 to 2.5 A) and off above 21.2 V, all within the DMM's 0.01 V. Not reachable with the bridge off: UV latch (needs energized), 300 ms debounce, 500 ms ramp, regen cut, entry refusal. Open (superseded below): Part C (energized, rotor at 20 rad/s or less) and board 1's calibration. D-FW-2026-10-10-04 (Part C, rotor at 20 rad/s, supply limit 1.0 A): warning at 21.0 V (limit 5.0 to 2.5 A, rotor kept running), latch about 0.3 s after the bus stays below 20.0 V, 500 ms linear current ramp then mode IDLE (outputs off), 30 re-entry attempts refused while latched at 19.9 to 20.93 V, warning cleared above 21.2 V, latch released at the first entry above 21.0 V (accepted at 21.50 V); peak 1.47 A. Still open: OV regen cut under real regen (the supply cannot sink), and board 1's calibration.

---

## HW-003 — Calibration circular-mean resultant-vector-magnitude threshold (SW-012 residual)

- **Description:** `runCalibrationSequence()`'s flux-offset circular mean
  (`atan2f(sum_sin, sum_cos)`) now rejects the one exactly-degenerate case (`sum_cos==sum_sin==0`)
  and a fully-stuck encoder (SW-012, fixed this pass), but does not reject a NOISY-but-not-exactly-
  zero result — e.g. a resultant vector magnitude of 5% of the maximum possible (256 samples),
  indicating the per-sample readings were mostly incoherent/scattered rather than cleanly aligned
  with the commanded sweep.
- **Why static analysis cannot resolve it:** a defensible minimum resultant-vector-magnitude
  fraction depends on this board's real encoder-mounting mechanical tolerance and I2C/electrical
  noise floor — inventing a percentage here would be an arbitrary threshold with no bench data
  behind it (explicitly forbidden by this pass's brief).
- **Relevant schematic nets/components:** AS5600L (U3) + magnet air-gap/mounting tolerance; I2C1
  bus integrity (SDA/SCL routing, pull-ups).
- **Relevant firmware constants/functions:** `Core/Src/foc_controller.c`'s `runCalibrationSequence()`
  `sum_cos`/`sum_sin` accumulation and the new degeneracy checks immediately following it
  (SW-012).
- **Required equipment:** an assembled board with the real encoder/magnet mounted, oscilloscope or
  logic analyzer on I2C1 (optional, for noise characterization).
- **Safe test prerequisites:** motor able to safely run the existing open-loop calibration sweep.
- **Proposed measurement procedure:** run calibration repeatedly under known-good conditions and
  record the typical resultant-vector magnitude; separately, deliberately degrade the signal
  (loose magnet, marginal air gap) and observe how far the magnitude drops, to derive a defensible
  minimum with real margin.
- **Expected result / acceptance criterion:** a minimum resultant-vector-magnitude fraction that
  reliably separates "good calibration" from "degraded/marginal sensor" in bench testing.
- **Risk if left unresolved:** a marginal (not fully stuck) encoder reading could still produce and
  persist a noisy flux_offset — the two structural checks added this pass catch only the extreme
  (exactly-degenerate or fully-stuck) cases.
- **Status:** Not tested.
- **Status 2026-10-09: Partly tested: good vs degraded data, no threshold yet.** Good calibration: resultant 0.787 to 0.794 and excursion 357.5 deg (about 9 runs). Degraded by shoot-through (200 ns dead time): resultant 0.08 to 0.09. A threshold between the two would separate them; the loose-magnet / marginal air-gap case was not tried, so no pass/fail gate was added (D-FW-2026-10-09-01, -19).
- **Status 2026-10-21: threshold decided, implemented and bench-tested on board 2 (D-FW-2026-10-21-01).** Owner decision: reject a calibration with a resultant below 0.5 and one during which the AS5600 reports ML (magnet too weak); error flags 0x80000 / 0x100000, nothing stored, SDO 0x234/0x238/0x23C. Data: good 0.78 to 0.81, intermediate gap 0.77 to 0.78, weak field 0.72 to 0.77 (ML set), a magnet that did not follow the rotor 0.004 to 0.26 (cause not proven, one uncontrolled group). Verified: good accepted, forced rejection (threshold 0.95) 0x80008, weak-field rejection 0x100008, config unchanged. Not tested: intermediate gap with the checks, board 1, a second independent failure case. Data: docs/bench_data/hw003_calibration_quality_board2_2026-10-21.csv.

> **UPDATED (second pass, finding G, see docs/software_issues.md):** re-examined; confirmed no
> further no-threshold-invented structural improvement exists beyond what SW-012 already added.
> Two explicit, named quality metrics were added instead (not new pass/fail gates — diagnostic
> only): `FocController_getLastCalibrationResultantMagnitude()` (normalized `[0,1]`, the same
> resultant-vector-magnitude fraction this entry already asks bench testing to characterize) and
> `FocController_getLastCalibrationExcursionRad()` (observed raw-angle excursion — also flagged by
> the second pass as relevant to "one-count/noise-only movement," a marginal case where the
> encoder technically changes reading but not by enough to represent real motion). Bench
> characterization should determine acceptance bands for BOTH of these named values, not just the
> resultant magnitude alone. The excursion metric is NOT wraparound-corrected for `pole_pairs > 1`
> (diagnostic only, documented caveat in source).

---

## HW-004 — Phase order / encoder mechanical-direction sign convention

- **Description:** `foc_controller.c`'s `FOC_PHASE_ORDER` (+1, identity) and the AS5600L's DIR-pin
  mechanical convention (R4 populated/R5 DNP, counterclockwise-increasing per D-2026-08-30-02) are
  both NOT bench-validated against this board's actual motor phase wiring.
- **Why static analysis cannot resolve it:** whether the motor spins in the commanded direction,
  and whether the current loop is stable, depends on the physical phase-to-connector wiring and
  encoder mounting orientation — cannot be determined from source code alone.
- **Relevant schematic nets/components:** U-V-W motor phase outputs, AS5600L DIR pin strapping.
- **Relevant firmware constants/functions:** `Core/Src/foc_controller.c`'s `FOC_PHASE_ORDER` define
  (already a real, usable ±1 knob, not just a comment).
- **Required equipment:** assembled board + motor, ability to command a known open-loop voltage
  vector and observe rotation direction.
- **Safe test prerequisites:** current limit conservative, motor unloaded, E-stop available.
- **Proposed measurement procedure:** command a small open-loop voltage vector, observe actual
  rotation direction vs. commanded; if reversed or if the current loop is unstable in a way
  consistent with a sign mismatch, flip `FOC_PHASE_ORDER` to -1 and re-test.
- **Expected result / acceptance criterion:** commanded direction matches observed direction; current
  loop is stable.
- **Risk if left unresolved:** unknown until first bench power-up; not a firmware defect, a
  hardware-integration unknown already flagged in the source.
- **Status:** Not tested.
- **Status 2026-10-09: Pass, board 2 (2026-10-09).** FOC_PHASE_ORDER +1 and the AS5600 DIR strap are correct: positive velocity commands rotate the encoder count positively, negative commands negatively, loop stable in both directions and in position mode (D-FW-2026-10-09-02, -19).

---

## HW-005 — STDRIVE101TR dead-time / BreakState review

- **Description:** TIM1's `DeadTime` value (32, ~200ns at 160MHz) is a computed recommendation
  from datasheet timing figures, Moderate-High confidence but not bench-oscilloscope-validated;
  `BreakState = TIM_BREAK_DISABLE` is a separate, still-open fault-philosophy question.
- **Why static analysis cannot resolve it:** dead-time correctness depends on real gate-driver
  propagation delay and MOSFET switching characteristics, only confirmable with an oscilloscope on
  the actual gate-drive signals.
- **Relevant schematic nets/components:** STDRIVE101TR gate driver, STL220N6F7 MOSFETs.
- **Relevant firmware constants/functions:** `Core/Src/main.c`'s `MX_TIM1_Init()`
  `sBreakDeadTimeConfig`.
- **Required equipment:** oscilloscope on gate-driver input/output pins.
- **Safe test prerequisites:** low bus voltage, current-limited supply, no motor connected for the
  first dead-time check (just verify complementary-output shoot-through timing).
- **Proposed measurement procedure:** scope UH/UL (and VH/VL, WH/WL) simultaneously at low duty,
  confirm no overlap (shoot-through) and that dead-time isn't excessively conservative.
- **Expected result / acceptance criterion:** clean complementary switching with no overlap, dead
  time close to the computed 200ns target.
- **Risk if left unresolved:** shoot-through (if dead-time too short) or excessive
  distortion/inefficiency (if too long) — not yet observable without hardware.
- **Status:** Not tested.
- **Status 2026-10-09: Not tested (scope on the gate nodes outstanding).** Dead time decided 1 us from bus-current evidence (200 ns shoots through, D-FW-2026-10-09-01). Gate-node timing (GHS/GLS) was never scoped; BreakState fault-philosophy question still the Owner's. Needed before a loaded power-up.

---

## HW-006 — PC13/14/15 pin-domain current/speed limit at real switching frequency

- **Description:** already tracked in this repo's own CLAUDE.md as an open bench-check
  (HumanoidSkillLibrary D-2026-09-10-04): PC13/14/15 are a 3mA-sink/2MHz-limited pin domain; very
  likely fine at this board's ~20kHz PWM switching frequency, but not scope-confirmed.
- **Why static analysis cannot resolve it:** pin electrical characteristics under real load can
  only be confirmed with a scope on actual hardware.
- **Relevant schematic nets/components:** PC13 (TIM1_CH1N).
- **Relevant firmware constants/functions:** none (hardware/pin-domain characteristic, not
  software-controlled).
- **Required equipment:** oscilloscope.
- **Safe test prerequisites:** board powered, gate driver connected.
- **Proposed measurement procedure:** scope PC13's output signal integrity (rise/fall time,
  voltage levels) at the real ~20kHz switching frequency under load.
- **Expected result / acceptance criterion:** clean signal levels within STDRIVE101TR's input
  spec.
- **Risk if left unresolved:** unchanged from this project's existing tracked risk assessment
  ("very likely fine") — not newly introduced or elevated by this pass.
- **Status:** Not tested (pre-existing tracked item, restated here per this log's schema).
- **Status 2026-10-09: Pass, board 2 (Owner captures 2026-10-08; all runs at 20 kHz).** PC13 (TIM1_CH1N) switching measured clean on board 2 (library STATE); every motor run in 2026-10-09 used it at 20 kHz without fault.

---

## HW-007 — DWT cycle-counter behavior under the real debug probe (SW-005 residual)

- **Description:** this pass added a Cortex-M4 DWT cycle-counter-based microsecond timestamp
  (`as5600.c`, SW-005). DWT's `DEMCR.TRCENA` bit and cycle counting are occasionally affected by
  debugger configuration (some debug probes/IDEs reset or don't preserve DWT state across a debug
  session, or a low-power/sleep mode could gate the core clock DWT counts against) — not
  bench-verified in this project's actual STLINK-V3SET + debug configuration.
- **Why static analysis cannot resolve it:** whether DWT free-runs correctly through this board's
  actual debug/power configuration can only be confirmed by running on real hardware.
- **Relevant schematic nets/components:** STLINK-V3SET debug probe connection (SWD).
- **Relevant firmware constants/functions:** `Core/Src/as5600.c`'s `startDwtCycleCounter()`;
  `Core/Src/motor_hal.c`'s `MotorHAL_getCycleCount()` (renamed/reworked, second pass, SW-017 --
  see the update note below).
- **Required equipment:** the assembled board + STLINK-V3SET, a debugger or a simple UART/CAN
  telemetry read of the encoder timestamp field over time.
- **Safe test prerequisites:** none beyond normal bring-up.
- **Proposed measurement procedure:** log `raw_angle_tick_cycles` deltas (converted to seconds via
  `/ SystemCoreClock`) between consecutive `MotorHAL_pollEncoder()` calls over an extended run;
  confirm deltas stay in the expected ~800-900us-1ms range with no unexpected freezes, resets, or
  discontinuities (beyond the expected ~26.8s raw-cycle wraparound, which the unsigned-subtraction
  dt math already handles correctly as of the SW-017 fix).
- **Expected result / acceptance criterion:** monotonic (modulo wraparound), consistent deltas
  matching the real I2C polling cadence.
- **Risk if left unresolved:** if DWT ever stalls, the symptom would be `dt` values that stop
  advancing (same as the OLD `HAL_GetTick()`-quantization symptom this fix was meant to resolve,
  not a new failure mode) — `PositionController_update()`'s existing `dt_s > 1e-6f` guard already
  tolerates a stuck/zero dt gracefully.
- **Status:** Not tested.
- **Status 2026-10-09: Pass, board 2 (2026-10-09).** DWT cycle counter used for every timestamp under the ST-LINK/OpenOCD/CubeProgrammer SWD session; a 305 s soak covers about 11 counter wraps (26.8 s each) with no timestamp or freshness fault.

> **UPDATED (second pass, findings B/C, see docs/software_issues.md SW-017/SW-018):** the field
> this entry references was renamed `raw_angle_tick_us` -> `raw_angle_tick_cycles` and no longer
> pre-divides into microseconds (SW-017 fixed a real wraparound regression in the pre-divided
> value — see that entry). This item's underlying hardware question (does DWT free-run correctly
> under the real debug probe) is unchanged by that fix and remains open. Additionally, `dt`
> corruption is no longer the only consumer of this timestamp: `MotorHAL_isSampleFresh()`
> (SW-018) also depends on DWT advancing correctly to detect stale encoder samples — if DWT ever
> stalls, an encoder sample would incorrectly continue to read as "fresh" forever (age computed
> against a frozen "now") rather than correctly going stale. Bench verification of DWT's real
> behavior is now higher-priority than before this second pass.

---

## HW-008 — Bus-voltage/current-sense ADC interaction after the HAL_ADC_Stop fix (SW-016 residual)

- **Description:** SW-016 (see `docs/software_issues.md`) fixed a defect where
  `BusVoltage_service()`'s use of `HAL_ADC_Stop()` could abort ADC1's injected (phase-current)
  group and potentially disable ADC1 entirely. The fix was derived entirely from reading the HAL
  source and this project's own ADC init parameters — it has not been observed running against
  real ADC1/ADC2 hardware.
- **Why static analysis cannot resolve it:** confirming that phase-current sensing (VOPAMP1 on
  ADC1's injected rank 1) continues to update correctly, indefinitely, while `BusVoltage_service()`
  runs on every main-loop iteration requires the real ADC peripheral and real PWM/TRGO activity —
  this cannot be proven from source alone, only shown to be consistent with the documented HAL
  behavior.
- **Relevant schematic nets/components:** ADC1 (shared regular group = bus-voltage/PA0, injected
  group = VOPAMP1 phase current), STDRIVE101TR current-sense amplifier output feeding VOPAMP1.
- **Relevant firmware constants/functions:** `Core/Src/bus_voltage.c`'s `BusVoltage_service()`;
  `Core/Src/current_sense.c`'s `CurrentSense_update()`.
- **Required equipment:** assembled board, oscilloscope or logic analyzer on ADC1's analog input,
  or simply long-duration CAN/UART telemetry of `PARAM_CURRENT_CONTROLLER_I_A_MEASURED`.
- **Safe test prerequisites:** motor connected, current limit at a safe placeholder, PWM running
  (even at neutral duty is sufficient to exercise the injected trigger).
- **Proposed measurement procedure:** run the firmware for an extended period (minutes, to exercise
  many thousands of `BusVoltage_service()` calls) while continuously monitoring phase-current
  telemetry; confirm it never freezes at a stale value and ADC1 never needs
  `HAL_ADCEx_InjectedStart()` called again to recover.
- **Expected result / acceptance criterion:** phase-current telemetry continues updating
  indefinitely with no freeze or dropout correlated with bus-voltage servicing.
- **Risk if left unresolved:** low — the fix is a straightforward reading of documented HAL
  behavior (removing a stop call that could touch the injected group, matching this project's own
  ADC config), but current sensing is safety-relevant enough to warrant explicit bench
  confirmation before trusting it in a closed-loop current mode.
- **Related software issue:** SW-016.
- **Status:** Not tested.
- **Status 2026-10-09: Pass, board 2 (2026-10-09).** Bus-voltage service and the injected current-sense ADCs run together: 61,100 bus samples over the 305 s soak with 0 outliers; current readings clean.

---

## HW-009 — Encoder max-sample-age budget tuning under real main-loop scheduling (SW-018 residual)

- **Description:** `ENCODER_MAX_SAMPLE_AGE_MS` (10ms) is a provisional software liveness budget,
  not a bench-measured value. It was derived from this codebase's own already-documented nominal
  poll interval (~800-900us) with a ~10-12x margin, and checked against every currently-known
  main-loop blocking operation, but real main-loop jitter (CAN traffic bursts triggering
  `CANDispatch_handleRxFrame()` work, occasional `CANDispatch_serviceFlashRequest()` latency, etc.)
  has not been measured on hardware.
- **Why static analysis cannot resolve it:** the real worst-case (not just nominal) main-loop
  iteration time depends on runtime CAN traffic patterns and cannot be fully bounded by reading
  source alone.
- **Relevant schematic nets/components:** none (pure software timing).
- **Relevant firmware constants/functions:** `Core/Inc/motor_hal.h`'s `ENCODER_MAX_SAMPLE_AGE_MS`;
  `Core/Src/motor_hal.c`'s `MotorHAL_getEncoderMaxSampleAgeCycles()`/`MotorHAL_isSampleFresh()`.
- **Required equipment:** assembled board, oscilloscope or logic analyzer (a GPIO toggle at the
  top/bottom of the main loop is sufficient), a CAN traffic generator to simulate realistic host
  traffic bursts.
- **Safe test prerequisites:** none beyond normal bring-up.
- **Proposed measurement procedure:** instrument the main loop to measure real
  iteration-to-iteration time under representative CAN traffic load; confirm the worst observed
  interval stays comfortably under 10ms, or revise the constant if not.
- **Expected result / acceptance criterion:** the 10ms budget should have a real, measured margin
  over the worst-case observed main-loop iteration time, not just the nominal one.
- **Risk if left unresolved:** if real jitter occasionally exceeds 10ms under load, a commutated
  mode could spuriously see the encoder as "stale" and drop to neutral duty during otherwise-normal
  operation — a false trip, not a safety hazard, but a functional regression worth tuning away.
- **Related software issue:** SW-018.
- **Status:** Not tested.
- **Status 2026-10-09: Pass, board 2 (2026-10-09).** The 10 ms sample-age budget with 2 kHz polling: no spurious stale-encoder trips in the 305 s soak, the 105,600-frame fuzz or any regression run (D-FW-2026-10-09-05, -11).

---

## HW-010 — Current-offset calibration noise, repeatability, and practical acceptance window (SW-021 residual)

- **Description:** SW-021 added structural checks (ADC-rail rejection, injected-sequence-liveness
  proof) to current-offset calibration, but does not validate the RESULT's plausibility against
  the gain chain's own documented nominal zero-current bias, nor check sample-to-sample
  repeatability/noise.
- **Why static analysis cannot resolve it:** a defensible noise tolerance, repeatability
  requirement, or acceptable offset window around the documented nominal bias depends on this
  board's real analog noise floor and shunt/op-amp gain-chain behavior — inventing one would be an
  arbitrary threshold with no bench data behind it (the same rule this pass followed for HW-003).
- **Relevant schematic nets/components:** 3x 0.003 ohm shunts, STDRIVE101TR integrated sense
  amps, OPAMP1/2/3 (gain=16, IO0_BIAS mode).
- **Relevant firmware constants/functions:** `Core/Src/current_sense.c`'s
  `CurrentSense_calibrateOffset()`; the coefficient-derivation comment there documenting the
  ~2.0576V (theoretical) pre-gain-chain zero-current bias.
- **Required equipment:** assembled board, current-limited bench supply, oscilloscope (optional,
  for noise characterization on the OPAMP outputs).
- **Safe test prerequisites:** motor confirmed de-energized (no current flowing) during
  calibration, matching this function's existing documented precondition.
- **Proposed measurement procedure:** run current-offset calibration repeatedly under known
  zero-current conditions; record the offset values and their run-to-run variance; compare against
  the documented theoretical bias to establish a defensible acceptance window.
- **Expected result / acceptance criterion:** a repeatable offset value within a bench-derived
  tolerance of the documented theoretical bias, with acceptable run-to-run variance.
- **Risk if left unresolved:** a structurally-valid-but-numerically-implausible offset (e.g. wildly
  off from the expected bias due to a wiring or gain-chain fault not caught by the rail/liveness
  checks) could still be accepted and used.
- **Related software issue:** SW-021.
- **Status:** Not tested.
- **Status 2026-10-09: Pass, board 2 (2026-10-05..09).** Current-offset noise 2 to 3 counts, repeatable, no drift after warm-up (test 4 in D-FW-2026-10-01-01); offsets are RAM-only and must be re-measured each boot.

---

## HW-011 — CAN Rx FIFO drain behavior and RF0N semantics under real burst traffic (SW-022 residual)

- **Description:** SW-022 added a bounded drain loop to `HAL_FDCAN_RxFifo0Callback()` to
  defensively handle multiple queued Rx FIFO 0 messages, but the exact hardware semantics of the
  `RF0N` (Rx FIFO 0 New Message) status bit under real back-to-back message arrival (does it
  re-fire per message, or only on the FIFO's empty-to-nonempty transition?) could not be
  conclusively resolved from the STM32G4 HAL driver's C source alone.
- **Why static analysis cannot resolve it:** this behavior lives in the FDCAN/Bosch M_CAN
  peripheral's own hardware architecture (documented in RM0440's FDCAN chapter / the Bosch M_CAN
  IP specification), not in the HAL driver code available for static review in this environment.
- **Relevant schematic nets/components:** FDCAN1 transceiver, CAN bus (host: NVIDIA Jetson Orin
  Nano Super over SocketCAN).
- **Relevant firmware constants/functions:** `Core/Src/main.c`'s `HAL_FDCAN_RxFifo0Callback()`
  (the bounded drain loop, `HAL_FDCAN_GetRxFifoFillLevel()`).
- **Required equipment:** the real CAN host (or a CAN traffic generator), a CAN bus analyzer
  (optional, for traffic timing correlation).
- **Safe test prerequisites:** normal CAN bus wiring/termination in place.
- **Proposed measurement procedure:** send bursts of back-to-back CAN frames (faster than one
  main-loop iteration apart) addressed to this device; confirm every frame is eventually processed
  (e.g. via distinct SDO responses or a counter) with no message silently dropped, and observe
  whether the drain loop's 8-iteration cap is ever actually exercised.
- **Expected result / acceptance criterion:** no frame loss under realistic host traffic patterns;
  the drain loop's iteration cap is never hit in practice (or, if it is, that the cap itself needs
  raising).
- **Risk if left unresolved:** low -- the drain loop is safe (bounded, no worse than the prior
  behavior) regardless of the true `RF0N` semantics; this is a completeness/robustness question,
  not a safety one.
- **Related software issue:** SW-022.
- **Status:** Not tested.
- **Status 2026-10-09: Not tested (needs real burst traffic).** The 105,600-frame fuzz called the dispatcher directly, not through the FDCAN RX FIFO; the only real bus traffic was the 4 frames/s two-board loop.
- **Status 2026-10-10: Partly tested (loopback, one board).** D-FW-2026-10-10-07 added Rx counters (SDO 0x20C..0x22C) and a burst host build. Board 2 in FDCAN external loopback received 8,000 back-to-back test frames (4 bursts of 2,000, 10 kHz control interrupt running): one callback per frame (RF0N fired per message), most drained in one callback 1, highest FIFO fill on entry 1, no cap hit, no FIFO-lost event, no sequence gap. Still open: a real second node on the bus (burst host image on the second controller), and loss while the target is stalled by a flash erase (HW-012).
- **Status 2026-10-10 (later): Pass on a real two-node bus.** D-FW-2026-10-10-08: board 1 (burst host) to board 2 over the CAN bus, plain back-to-back bursts of 2,000 frames: 208,000 observed frames complete, no gaps, no FIFO-lost, one callback per frame, most drained 1, highest fill 1. The Rx FIFO is 3 elements deep, so the drain cap of 8 cannot be reached. Loss appears only during a flash store (see HW-012).

---

## HW-012 — Flash-op/mode-change race timing under real FDCAN ISR load (SW-024 residual)

- **Description:** SW-024 closed the check-then-act race between a CAN-triggered flash store/load
  request and a mode-change request landing from the FDCAN ISR by making the check-and-reserve
  atomic — but the fix's correctness under REAL interrupt timing (exact FDCAN ISR latency, exact
  duration of the window between `ModeStateMachine_beginFlashOp()` and the flash operation actually
  starting) has not been observed on real hardware.
- **Why static analysis cannot resolve it:** real interrupt latency, NVIC arbitration timing, and
  whether the CPU can even service the FDCAN ISR during an in-progress `HAL_FLASHEx_Erase()`/
  `HAL_FLASH_Program()` call (this MCU's single-bank flash stalls ALL code execution, including
  interrupts, for the operation's duration, per D-2026-09-07-20) are hardware/silicon behaviors, not
  something derivable from the C source alone.
- **Relevant schematic nets/components:** none (internal MCU peripherals — FDCAN1, internal flash
  controller).
- **Relevant firmware constants/functions:** `Core/Src/mode_state_machine.c`'s
  `ModeStateMachine_beginFlashOp()`/`endFlashOp()`; `Core/Src/config_store.c`'s CAN flash hooks.
- **Required equipment:** the real CAN host, a way to send a mode-change request at a controlled,
  worst-case-timed instant relative to a flash store/load request (e.g. scripted back-to-back CAN
  frames from the Jetson host).
- **Safe test prerequisites:** de-energized bench setup (no motor current expected during this
  test — it's a flash/mode-arbitration test, not a control-loop test).
- **Proposed measurement procedure:** send a flash store/load request immediately followed (same or
  next CAN frame) by a mode-change request into an energized mode; confirm via `PARAM_ERROR`
  (`ERROR_FLASH_FAULT` or `ERROR_NOT_READY`) and `PARAM_MODE` that exactly one of the two operations
  is refused, never both silently proceeding.
- **Expected result / acceptance criterion:** the controller never becomes energized during, or
  immediately before, an in-progress flash operation.
- **Risk if left unresolved:** low after this fix (the mechanism is structurally correct per source
  review) — this is a confirmation step, not a known-open defect.
- **Related software issue:** SW-024.
- **Status:** Not tested.
- **Status 2026-10-09: Partly tested.** CAN FLASH store/load round trip and the refusal while energized pass (D-FW-2026-10-09-19) with synthetic frames; not under real FDCAN ISR load.
- **Status 2026-10-10: stall measured on a real bus, race not run.** D-FW-2026-10-10-08: with a FUNC_FLASH store request ahead of each 500-frame burst, board 2 received 1,587 of 2,500 test frames; the 913 lost are the head of each burst (182, 182, 0, 366, 183 frames, about 20 ms at full rate, consistent with the 22 to 24.5 ms page erase), FIFO-lost 9. Board 2's record stayed valid. Not run: a mode-change request landing in the same instant with the controller energized.
- **Status 2026-10-10 (later): race run, Partly tested.** D-FW-2026-10-10-09, board 1 race host to board 2 (fw 48c3706 + bench hooks, motor 5010 free, 22 V, 0.3 A): 180 trials (12 gaps 0 us to 30 ms, 15 each, store first then NMT MODE_VELOCITY). The controller was never energized during a store (hook counters 0); exactly one request was refused in all 165 overlapping trials (store FLASH_FAULT + mode entered 84, store ok + mode NOT_READY 81; per-gap table in the decision), both accepted only at the 30 ms control. One trial (176, control gap) peaked at 2.0 A against the 1.5 A criterion. CSV: docs/bench_data/hw012_race_board2_2026-10-10.csv.
- **Status 2026-10-11: entry peak investigated (D-FW-2026-10-10-10).** The 2.0 A of trial 176 is a raw single-sample outlier in the current-sense noise tail (PWM off already reads 0.44 to 0.47 A peak over 5 s; 402 injected entries peaked at most 1.15 A, none above 1.2 A). Not related to the store or the entry. The 1.5 A raw-sample criterion needs an Owner decision (3-tick rule suggested); HW-012 stays Partly tested. Data: docs/bench_data/hw012_entry_*.csv, hw012_peak_idle_vs_energized_board2_2026-10-10.csv.
- **Status 2026-10-11 (later): mode-first order run.** D-FW-2026-10-10-11: NMT MODE_VELOCITY first, then the FUNC_FLASH store after 0 us to 30 ms (12 gaps x 15 = 180 trials, board 1 race host, board 2 hook image, 22 V, motor free): the store was refused (FLASH_FAULT) and the mode entered in all 180, never energized during a flash op, no reset or hang; highest 3-tick phase current 0.41 A (raw single-sample max 1.645 A). Both orders are now covered for MODE_VELOCITY. Still not run: other energized modes, FUNC_FLASH load, the Owner decision on the peak-current rule. Data: docs/bench_data/hw012_race_modefirst_board2_2026-10-10.csv.
- **Status 2026-10-20: position and torque, both orders.** D-FW-2026-10-20-02: board 1 `CAN_RACE_SWEEP` host, board 2 hook image, 22 V, motor free; 4 blocks x 180 trials (position and torque, store first and mode first): 720 of 720 passed, never energized during a flash op, exactly one request refused in every overlapping trial (both accepted only at the 30 ms control), 3-tick peak max 0.44 A. HW-012 stays Partly tested: current and damping modes and the FUNC_FLASH load request are untested. Data: docs/bench_data/hw012_race_position_torque_board2_2026-10-20.csv.

---

## HW-013 — Bus-voltage sample-freshness budget tuning under real TIM1 ISR scheduling (SW-033 residual)

- **Description:** `MOTOR_HAL_BUS_VOLTAGE_MAX_STALE_TICKS` (500 calls, SW-033 — supersedes SW-026's
  original `BUS_VOLTAGE_MAX_SAMPLE_AGE_MS` after that value's underlying age-check mechanism was
  found periodic and replaced with a call-counted tracker) is a provisional software liveness budget
  assuming `FocController_tick()` is actually driven at its documented nominal 10kHz by TIM1 — not
  derived from measured real ISR timing.
- **Why static analysis cannot resolve it:** confirming `FocController_tick()`'s real, sustained
  call rate (vs. its documented nominal rate) requires running on real hardware.
- **Relevant schematic nets/components:** none (a software scheduling budget, not a physical
  circuit characteristic — see `MOTOR_HAL_BUS_VOLTAGE_MAX_STALE_TICKS`'s own doc comment,
  motor_hal.h).
- **Relevant firmware constants/functions:** `Core/Inc/motor_hal.h`'s
  `MOTOR_HAL_BUS_VOLTAGE_MAX_STALE_TICKS`; `Core/Src/foc_controller.c`'s `FocController_tick()`
  (the `bus_voltage_fresh` tracker computation).
- **Required equipment:** assembled board, an oscilloscope or logic analyzer on a GPIO toggled once
  per `FocController_tick()` call (to confirm the real, sustained TIM1 ISR rate under load).
- **Safe test prerequisites:** none beyond normal bench safety practice — this is a timing
  measurement, not a power-stage test.
- **Proposed measurement procedure:** confirm `FocController_tick()`'s real call rate matches its
  documented 10kHz nominal under worst-case representative load; confirm 500 stale ticks provides
  adequate margin at the real rate, tighten or loosen as measured data warrants.
- **Expected result / acceptance criterion:** a bench-confirmed tick budget with a clear, stated
  margin over the worst-case measured `FocController_tick()` call rate.
- **Risk if left unresolved:** low — 500 ticks at the documented 10kHz nominal is a generous,
  order-of-magnitude-conservative default (~50ms); an unmeasured budget risks being either too tight
  (spurious neutral-duty faults) or looser than necessary (slower detection of a genuinely stuck
  v_bus reading), not an unsafe direction either way.
- **Related software issue:** SW-033 (supersedes SW-026 for this specific item).
- **Status:** Not tested.
- **Status 2026-10-09: Pass with a finding, board 2 (2026-10-09).** No spurious stale-bus trips in the soak or fuzz. Finding: the freshness flag is not yet true for the first ticks after a mode entry, so the stale-bus trip is debounced 10 ms (D-FW-2026-10-09-11).

---

## HW-014 — Control-loop gain retuning after the voltage/duty scale-factor correction (SW-028 residual)

- **Description:** SW-028 corrected `applyPhaseVoltages()`'s duty formula, which was silently
  delivering only HALF the intended phase-voltage difference for any given commanded voltage. This
  roughly doubles the real, physical loop gain relationship between a commanded voltage/current and
  the resulting terminal voltage, relative to what the existing (already-flagged-as-conservative,
  not-bench-validated) `CurrentController`/`PositionController` gains were implicitly tuned against.
- **Why static analysis cannot resolve it:** whether the existing conservative gains remain
  stable (vs. now-underdamped/oscillatory) with twice the effective voltage authority depends on
  this board's real motor electrical parameters (R/L) and mechanical load — exactly the kind of
  bench-only tuning question this project's gains were already flagged as needing before real use.
- **Relevant schematic nets/components:** gate driver / power stage (STDRIVE101TR), motor phase
  windings.
- **Relevant firmware constants/functions:** `Core/Src/current_controller.c`'s gain constants,
  `Core/Src/position_controller.c`'s gain constants, `Core/Src/foc_controller.c`'s
  `applyPhaseVoltages()` (the corrected formula itself).
- **Required equipment:** assembled board, motor, oscilloscope/current probe, bench power supply
  with current limiting.
- **Safe test prerequisites:** start with MODE_CURRENT at a small commanded current, current-limited
  bench supply, motor free to spin (no load coupled) for the first pass.
- **Proposed measurement procedure:** re-run standard step-response current/velocity/position tuning
  checks with the corrected formula in place; confirm no oscillation/instability at the existing gain
  values before assuming they still apply as-is; retune if needed.
- **Expected result / acceptance criterion:** stable, non-oscillatory step response at the existing
  gain values, or a documented retuned gain set if the existing ones prove too aggressive post-fix.
- **Risk if left unresolved:** Medium — the OLD (buggy) behavior was itself never bench-validated
  either, so this isn't a regression from a known-good bench-tuned state, but energizing real
  hardware with unverified gains at 2x the previously-assumed voltage authority warrants a cautious
  first bench pass rather than assuming the existing gains are still appropriate.
- **Related software issue:** SW-028.
- **Status:** Not tested.
- **Status 2026-10-09: Done, board 2 (2026-10-09).** Loops retuned from the identified rotor inertia (6.1e-5 kg m^2): velocity PI 0.006 / 0.03, position kp 10; step responses measured (D-FW-2026-10-09-04, -08).

---

## HW-015 — Position/velocity recovery behavior across a real encoder dropout (SW-029 residual)

- **Description:** SW-029 gates `PositionController_update()` on encoder readiness, holding all
  position/velocity/multi-turn state at its last-known-good value during a dropout. The residual,
  inherent limitation this doesn't (and can't, without an absolute multi-turn reference) solve — a
  dropout spanning more than roughly half a mechanical revolution can mis-resolve the multi-turn
  unwrap direction at recovery — has not been characterized against this board's real dropout
  causes (I2C bus glitches, magnet airgap/alignment marginality) or typical dropout duration/rotor
  speed combinations.
- **Why static analysis cannot resolve it:** whether real-world dropouts on this board are ever long
  enough, at realistic rotor speeds, to actually exceed the half-revolution ambiguity threshold is
  an empirical question about this specific I2C bus/AS5600L/magnet assembly, not derivable from
  source alone.
- **Relevant schematic nets/components:** AS5600L encoder, I2C1 bus, encoder magnet/airgap
  mechanical assembly.
- **Relevant firmware constants/functions:** `Core/Src/foc_controller.c`'s `FocController_tick()`
  (the `encoder_ready`-gated block), `Core/Src/position_controller.c`'s
  `PositionController_update()` (multi-turn unwrap).
- **Required equipment:** assembled board, motor with encoder, a way to induce a controlled I2C
  dropout (e.g. briefly disconnecting SDA/SCL or power-cycling the encoder) while the rotor is
  spinning at a known speed.
- **Safe test prerequisites:** low-speed, low-current bench test — this characterizes a telemetry/
  estimator behavior, not a power-stage safety property (output is already correctly suppressed
  during the dropout by the existing `encoder_ready` output gate, independent of this question).
- **Proposed measurement procedure:** induce dropouts of varying duration at varying rotor speeds;
  compare the position controller's reported multi-turn count after recovery against ground truth
  (e.g. an independent turn counter or known commanded rotation).
- **Expected result / acceptance criterion:** characterize the actual dropout-duration/speed
  combinations under which this board's real hardware exceeds the half-revolution ambiguity — informs
  whether a future absolute-multi-turn-source addition is warranted, or whether real dropouts never
  get close to this limit in practice.
- **Risk if left unresolved:** low — output is already suppressed during any detected dropout; this
  only affects position/velocity TELEMETRY accuracy after an unusually long dropout, not safety.
- **Related software issue:** SW-029.
- **Status:** Not tested.
- **Status 2026-10-09: Pass, board 2 (2026-10-09), behaviour changed.** SCL held low 30 ms, 100 ms and 300 ms during runs at 25 to 50 rad/s: the firmware now coasts and trips to IDLE with ERROR_ENCODER_FAULT, the encoder recovers by itself, and the host re-enters the mode (a rotor still spinning is caught without a current spike). A long dropout therefore cannot resume silently (D-FW-2026-10-09-06, -11, -19).

---

## HW-016 — Bus-voltage ADC regular-group recovery-failure escalation path (SW-030 residual)

- **Description:** SW-030 distinguishes an ADC regular-group recovery failure
  (`BUSVOLTAGE_RESULT_RECOVERY_FAILED`) from an ordinary poll timeout, but does not add any
  escalated recovery (e.g. full ADC peripheral re-init) if `ADC_ConversionStop()` itself ever fails
  — an indefinite `BUSVOLTAGE_RESULT_START_FAILED` state remains possible in that case, bounded only
  by SW-026's freshness gate suppressing commutated output, not by restoring bus-voltage
  measurement.
- **Why static analysis cannot resolve it:** whether `ADC_ConversionStop()` (the HAL's own vetted
  regular-group recovery primitive, itself already bounded by a `HAL_GetTick()` timeout) can ever
  actually fail on real silicon under this board's real operating conditions is an empirical
  question — no plausible trigger was identified from source review alone, so inventing an
  escalated-recovery mechanism without a demonstrated real trigger risks adding complexity (a
  peripheral re-init shared with `current_sense.c`'s injected-group phase-current sampling) with no
  confirmed benefit.
- **Relevant schematic nets/components:** ADC1 (regular channel 1, PA0/BUSV), shared with ADC1's
  injected group (current_sense.c's phase-current sampling).
- **Relevant firmware constants/functions:** `Core/Src/bus_voltage.c`'s `BusVoltage_service()`.
- **Required equipment:** assembled board; a way to induce an ADC fault condition realistic enough
  to actually exercise this path (not currently known how to provoke one deliberately).
- **Safe test prerequisites:** n/a until a realistic fault-injection method is identified.
- **Proposed measurement procedure:** if any real-world trigger for `ADC_ConversionStop()` failure
  is ever observed (e.g. during other bench testing), capture the conditions and revisit whether an
  escalated recovery path is warranted.
- **Expected result / acceptance criterion:** either confirmation this failure mode does not occur
  in practice on this hardware, or a concrete trigger that justifies designing an escalated recovery.
- **Risk if left unresolved:** low — bounded by SW-026's freshness gate; the failure mode degrades
  gracefully (loses bus-voltage-dependent commutated output, does not misbehave).
- **Related software issue:** SW-030.
- **Status:** Not tested.
- **Status 2026-10-09: Pass for the escalation path, board 2 (2026-10-09).** A bus-voltage reading that stops refreshing coasts and trips with ERROR_POWERSTAGE_ERROR after 10 ms (tested by not servicing it). A genuine ADC fault was not injected and a full ADC re-init was not attempted (D-FW-2026-10-09-11).

## HW-017 — nBOOT_SEL first-flash option-byte programming (STM32G431CBU6)

- **Description:** the STM32G431CBU6 `nBOOT_SEL` default is handled procedurally, not by research:
  option bytes are programmed at first flash (Owner 2026-08-30; library
  `04_projects/Custom_Motor_Controller/open_gaps.md`, "Lower-priority open items"). Added
  2026-09-28 per Owner ruling (D-FW-2026-09-28-02).
- **Owner statement on the first board (2026-09-28, recorded as given):**
  - nSWBOOT0: unchecked / 0
  - nBOOT0: checked / 1
  - nBOOT1: checked / 1
  - "With these settings, the MCU boots from main Flash after a complete power cycle and the
    STATUS LED firmware runs normally."
- **Coverage:** the statement is for the first assembled board (library D-KB-2026-09-28-03). No
  statement on file for any other board.
- **Related:** library D-KB-2026-09-28-07.
- **2026-09-28 status change (D-FW-2026-09-28-03):** previous status "Owner-reported for the first
  board (2026-09-28)" replaced by the Owner-ruled status below. Evidence: the Owner statement above
  (nSWBOOT0=0, nBOOT0=1, nBOOT1=1; boots from main Flash after a full power cycle). Naming (Owner
  2026-09-28): on STM32G4 the relevant option bit is `nSWBOOT0`; `nBOOT_SEL` is the name used on
  other STM32 families. Heading kept as-is so existing references still resolve.
- **Per-board scope (2026-09-29, D-FW-2026-09-29-01):** option bytes are programmed into each
  physical chip's own flash, not carried by the firmware image or any other shared artifact —
  board 1's Pass result above does NOT carry forward to boards 2-10; this option-byte programming
  step must be repeated and independently verified on every board.
- **STATUS LED confirmed (2026-09-29, D-FW-2026-09-29-01):** with the option bytes above set,
  board 1 boots from main Flash and D4 (STATUS, PB6, active-high) blinks under firmware control,
  confirming the boot path end-to-end. See library `D-KB-2026-09-29-02` for the full bring-up
  measurement record (J1 pinout, rail/NRST voltages, D5 power-indicator LED).
- **Board 2 observation (2026-10-01, D-FW-2026-10-01-01):** a read-only option-byte read of
  board 2 over SWD showed the same values (nSWBOOT0=0, nBOOT0=1, nBOOT1=1), RDP Level 0, and board 2
  booted standalone after a power cycle. Observed by this session, no Owner statement for board 2;
  Status below is unchanged until the Owner rules on it.
- **Status:** Pass, board 1 (Owner 2026-09-28); required per board, option bytes are per chip.
- **Status 2026-10-09: Pass, boards 1 and 2 (board 2 option bytes re-read 2026-10-09).** Board 2: nSWBOOT0=0, nBOOT0=1, nBOOT1=1, RDP level 0, read with STM32_Programmer_CLI -ob displ (read-only). PB8 root cause remains open in the library.
