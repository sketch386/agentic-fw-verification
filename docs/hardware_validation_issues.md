# Hardware-validation issue log

Items that a formal software verification pass identified as requiring real hardware to resolve
safely — static analysis alone cannot determine a correct numeric threshold or physical behavior
for these, and this project's standing rule is not to invent safety-critical thresholds without
Owner/bench input. Do not implement a software change for an item here unless a separate,
independently confirmed software defect is found (see `docs/software_issues.md`) — see that log's
SW-001 through SW-014 for everything that WAS resolvable statically this pass.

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
- **Relevant firmware constants/functions:** `Core/Src/as5600.c`'s `startDwtCycleCounter()`/
  `getMicros()`.
- **Required equipment:** the assembled board + STLINK-V3SET, a debugger or a simple UART/CAN
  telemetry read of the encoder timestamp field over time.
- **Safe test prerequisites:** none beyond normal bring-up.
- **Proposed measurement procedure:** log `raw_angle_tick_us` deltas between consecutive
  `MotorHAL_pollEncoder()` calls over an extended run; confirm deltas stay in the expected
  ~800-900us-1ms range with no unexpected freezes, resets, or discontinuities (beyond the expected
  ~26.8s wraparound, which the unsigned-subtraction dt math already handles).
- **Expected result / acceptance criterion:** monotonic (modulo wraparound), consistent deltas
  matching the real I2C polling cadence.
- **Risk if left unresolved:** if DWT ever stalls, the symptom would be `dt` values that stop
  advancing (same as the OLD `HAL_GetTick()`-quantization symptom this fix was meant to resolve,
  not a new failure mode) — `PositionController_update()`'s existing `dt_s > 1e-6f` guard already
  tolerates a stuck/zero dt gracefully.
- **Status:** Not tested.
