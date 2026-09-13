# Software issue log

Independent verification + fix pass, 2026-09-12 (SW-001 through SW-014). See
`docs/decisions.md` D-FW-2026-09-12-03 for the summary decision entry and build results. This log
is append-only per project convention; update an existing issue by its ID and preserve its
history rather than duplicating entries in future passes.

---

## SW-001 — Per-boot current-offset readiness

- **Severity:** High
- **Confidence:** 95%
- **Source:** `Core/Src/mode_state_machine.c`, `ModeStateMachine_setMode()` readiness gate
  (closed-loop/override case, was lines ~276-288 before this fix); `Core/Src/current_sense.c`,
  `CurrentSense_init()`; `Core/Src/foc_controller.c`, `FocController_init()`; `Core/Src/main.c`
  startup order.
- **Evidence:** `ConfigStore_isCalibrationValid()` reflects a *persisted* rotor/flux calibration
  from any prior boot (`config_store.h`'s `calibration_valid` field, set only by
  `runCalibrationSequence()`'s success path). `CurrentSense_calibrateOffset()`'s result
  (`adc_reading_offset[3]`) lives only in the RAM-only `CurrentSense` struct
  (`current_sense.h:42-43`), reset to all-zero by `CurrentSense_init()` every boot
  (`current_sense.c:50-60`), and is called ONLY from inside `runCalibrationSequence()`
  (`foc_controller.c`, via `MotorHAL_calibrateCurrentOffsets()`) — never unconditionally at boot
  (confirmed by `main.c`'s own comment at the `MotorHAL_init()` call site). The readiness gate
  before this fix checked only `ConfigStore_isCalibrationValid()` and `MotorHAL_isEncoderHealthy()`.
- **Execution path:** unit calibrates once, `ConfigStore_save()` persists `calibration_valid=1`.
  Power cycle. `ConfigStore_init()` loads `calibration_valid=1` from flash. A CAN host requests
  `MODE_CURRENT` immediately — the gate passes (both its old checks are true) even though
  `CurrentSense_calibrateOffset()` has never run this session, so `adc_reading_offset[]` is still
  all-zero.
- **Consequence:** `CurrentController_update()` (via `FocController_tick()`) computes measured
  phase currents against the raw, uncalibrated ADC zero-current bias (documented as ~2050 counts
  in `current_sense.c`'s coefficient-derivation comment) instead of the true zero-offset-corrected
  value, from the very first tick of a closed-loop mode — a persistent current-measurement bias
  feeding directly into the current control loop.
- **Independent recommendation vs. supplied one:** the supplied recommendation ("separate
  persistent rotor/flux calibration validity from RAM-only, per-boot current-offset validity;
  require current offsets to be established during the current boot") is exactly what was
  implemented — a session-only flag (`MotorHAL_areCurrentOffsetsValid()`), reusing the existing
  `ERROR_NOT_READY` bit, no new threshold. No alternative design considered better: this is the
  minimal signal that distinguishes "session-valid" from "persisted."
- **Disposition:** Confirmed and unresolved — software-fixable. **Fixed.**
- **Files changed:** `Core/Inc/motor_hal.h`, `Core/Src/motor_hal.c` (new
  `s_current_offsets_valid` flag + `MotorHAL_areCurrentOffsetsValid()`, reset in `MotorHAL_init()`,
  set in `MotorHAL_calibrateCurrentOffsets()`); `Core/Src/mode_state_machine.c` (gate condition
  extended); `Core/Inc/mode_state_machine.h` (comment update).
- **Verification:** Build clean. Manual trace confirms: fresh boot with a previously-persisted
  `calibration_valid=1` now fails the gate (`MotorHAL_areCurrentOffsetsValid()` is 0 until
  `MODE_CALIBRATION` runs this session) and sets `ERROR_NOT_READY`, exactly the intended behavior.
  See `tests/test_pure_logic.c` `test_readiness_gate` for the boolean-combination check.
- **Status:** Fixed.

---

## SW-002 — Continuous encoder fault response

- **Severity:** High
- **Confidence:** 90%
- **Source:** `Core/Src/foc_controller.c`, `FocController_tick()` (full function read, no encoder
  health check anywhere in its `switch(mode)` body before this fix); `Core/Src/mode_state_machine.c`
  (health only checked at mode-entry); `Core/Src/motor_hal.c`, `MotorHAL_pollEncoder()` (reports,
  does not gate).
- **Evidence:** Direct read confirmed `MotorHAL_isEncoderHealthy()` was called in exactly two
  places: the mode-entry readiness gate (`mode_state_machine.c`) and
  `runCalibrationSequence()`'s own per-sample checks (`foc_controller.c`) — never inside
  `FocController_tick()`, which runs every 100us regardless of mode.
- **Execution path:** a closed-loop mode is entered validly (gate passes). Later, the magnet
  detaches, an I2C transaction NAKs, or the sensor otherwise faults. `MotorHAL_pollEncoder()`
  (main loop) sets `ERROR_ENCODER_FAULT` (passive report only) but the tick keeps calling
  `CurrentController_update()`/`applyPhaseVoltages()` against a stale/garbage `fb.theta_e` every
  100us, indefinitely, until an explicit mode change.
- **Consequence:** real, non-zero phase voltage driven through a wrong or frozen commutation
  angle for an unbounded duration after a fault — the exact failure mode continuous supervision is
  meant to prevent.
- **Independent recommendation vs. supplied one:** the supplied recommendation ("continuously
  enforce encoder validity... a blocking fault should suppress output and enter a defined
  fault/non-energized state") was evaluated against two options: (a) trigger a mode transition to
  MODE_DAMPING from inside the ISR, or (b) suppress this tick's commutated output only, without
  touching `mode` itself. Chose (b): `ModeStateMachine_setMode()` is guarded by a
  PRIMASK/whole-function critical section and is not designed to be re-entered from inside the
  10kHz ISR it can itself be preempted by (`mode_state_machine.c`'s own doc comment on that
  function describes exactly this preemption hazard for a *different* pair of contexts); calling
  it from `FocController_tick()` would introduce a new, more complex reentrancy question this pass
  did not need to open, and forcing a "mode" change from inside the ISR is itself closer to
  SW-008's deferred fault-response-philosophy question than a correctness fix. Option (b) fixes
  the actual defect (never drive commutated output through feedback known to be bad) without
  touching the mode/fault-philosophy layer at all.
- **Disposition:** Confirmed and unresolved — software-fixable. **Fixed**, narrower than the
  supplied recommendation's "enter a defined fault state" (deliberately, per the reasoning above).
- **Files changed:** `Core/Src/foc_controller.c` (`FocController_tick()`: added a coherent
  encoder-health check via the new snapshot, short-circuits to neutral duty for the 7 commutated
  modes when unhealthy).
- **Verification:** Build clean. Traced: with `encoder_healthy=0` and `mode=MODE_CURRENT`, the new
  `is_commutated_mode && !encoder_healthy` branch is taken, `MotorHAL_setPhaseDuty(0.5,0.5,0.5)` is
  called, and the function returns before `CurrentController_update()` runs — confirmed by reading
  the modified control flow; not bench-tested (no hardware in this environment).
- **Status:** Fixed.

---

## SW-003 — Bus-voltage polling in the TIM1 ISR

- **Severity:** High
- **Confidence:** 95%
- **Source:** `Core/Src/bus_voltage.c`, `BusVoltage_read()` (full body read); call chain
  `stm32g4xx_it.c:TIM1_UP_TIM16_IRQHandler` → `mode_state_machine.c:HAL_TIM_PeriodElapsedCallback`
  → `foc_controller.c:FocController_tick()` → `motor_hal.c:MotorHAL_getFeedback()` →
  `bus_voltage.c:BusVoltage_read()`.
- **Evidence:** `BusVoltage_read()` wrapped its `HAL_ADC_Start`/`HAL_ADC_PollForConversion(...,
  10)`/`HAL_ADC_GetValue`/`HAL_ADC_Stop` sequence in a `__get_PRIMASK()`/`__disable_irq()`/
  `__set_PRIMASK()` critical section, called directly from `FocController_tick()` (TIM1 ISR,
  NVIC priority 2 — confirmed in `stm32g4xx_hal_msp.c`). `HAL_ADC_PollForConversion`'s timeout
  argument (10ms) is internally measured against `HAL_GetTick()`, incremented by `SysTick_Handler`
  (NVIC priority 15, per `stm32g4xx_hal_conf.h`'s `TICK_INT_PRIORITY`). PRIMASK masks all maskable
  exceptions regardless of NVIC priority, so `HAL_GetTick()` cannot advance while inside this
  critical section.
- **Execution path:** if the ADC hardware ever fails to complete a conversion (fault condition,
  not the expected path) while this code is executing inside the TIM1 ISR, the 10ms timeout it
  is waiting on can never elapse (SysTick is masked) — the function spins forever with interrupts
  globally disabled at 10kHz, hanging the entire system (CAN included, since FDCAN1's priority 5
  is lower urgency than TIM1's priority 2).
- **Consequence:** a fault-only but total system hang, not just a missed control-loop tick.
- **Independent recommendation vs. supplied one:** matches the supplied recommendation exactly
  ("acquire bus voltage asynchronously... in a slower foreground path and publish a coherent
  latched sample for the ISR"). Considered moving V_BUS onto ADC1's injected group (matching
  current-sense's own reentrant-safe pattern) as a more architecturally uniform fix, but that
  requires a CubeMX ADC-channel-grouping change (`MX_ADC1_Init()`'s injected-conversion
  configuration) — explicitly out of scope ("preserve CubeMX generated-code structure," "make only
  software changes"). The chosen fix (split service/read, main-loop-only transaction) achieves the
  same ISR-safety property without touching any CubeMX-generated init function.
- **Disposition:** Confirmed and unresolved — software-fixable. **Fixed.**
- **Files changed:** `Core/Inc/bus_voltage.h`, `Core/Src/bus_voltage.c` (split into
  `BusVoltage_service()` — the transaction, main-loop-only — and `BusVoltage_read()` — a cached
  read); `Core/Inc/motor_hal.h`, `Core/Src/motor_hal.c` (`MotorHAL_serviceBusVoltage()` wrapper);
  `Core/Src/main.c` (calls the new service function once per main-loop iteration, and in
  `runCalibrationSequence()`'s blocking polling loops); `Core/Src/foc_controller.c` (calibration's
  own polling loops call the service function before reading feedback, since that routine's
  blocking loops don't return to main.c's outer `while(1)` until the whole sequence finishes).
- **Verification:** Build clean. `BusVoltage_read()` is now a single `return s_last_v_bus;` with
  no HAL calls — confirmed by reading the modified function; the TIM1 ISR call path
  (`MotorHAL_getFeedback` → `BusVoltage_read`) now performs zero ADC I/O and zero
  `HAL_GetTick()`-timeout-dependent code, closing the hang described above by construction.
- **Status:** Fixed.

---

## SW-004 — Encoder sample coherence

- **Severity:** Medium
- **Confidence:** 85%
- **Source:** `Core/Src/as5600.c`, `AS5600_update()` (full body read); `Core/Inc/as5600.h`,
  `AS5600_HandleTypeDef` struct.
- **Evidence:** `raw_angle`(+timestamp) and `status`/`fault` were written by two separate I2C
  transactions inside `AS5600_update()`, ~400-500us apart, as two separate plain (non-atomic,
  non-critical-section) writes to the same shared `volatile AS5600_HandleTypeDef` instance
  (`motor_hal.c`'s `s_encoder`). Readers (`AS5600_getAngleRad()`, `MotorHAL_isEncoderHealthy()`,
  the old `MotorHAL_getEncoderSampleTimestampMs()`) each read a single field with no snapshot
  mechanism.
- **Execution path:** `MotorHAL_pollEncoder()` (main loop, ~800-900us duration) can be preempted
  by the TIM1 ISR (priority 2) at any point, including mid-way between the two I2C transactions —
  during that window, `raw_angle`/timestamp already reflect the new sample while `fault`/`status`
  still reflect the previous one.
- **Consequence:** a reader taking multiple field reads across that window (or across two
  separate accessor calls) could combine angle/timestamp from one poll with health/status from a
  different one — a narrow-but-real coherence gap, most relevant once SW-002's continuous
  health-check reads health alongside angle every tick.
- **Independent recommendation vs. supplied one:** matches the supplied recommendation
  ("bounded critical section... consume angle, timestamp, health, and freshness from one completed
  acquisition") — implemented as option 1 from the architecture comparison (bounded critical
  sections), not a sequence counter or double buffer, since a single short PRIMASK section around
  4 plain field writes/reads is smaller and equally correct for this single-writer/single-struct
  case.
- **Disposition:** Confirmed and unresolved — software-fixable. **Fixed.**
- **Files changed:** `Core/Src/as5600.c` (`AS5600_update()`: computes into locals, commits all 4
  fields under one critical section); `Core/Inc/as5600.h` (doc comments); `Core/Inc/motor_hal.h`,
  `Core/Src/motor_hal.c` (new `MotorHAL_getEncoderSnapshot()`, reads all 3 exposed fields together
  under one critical section); `Core/Src/foc_controller.c` (`FocController_tick()` uses the
  snapshot instead of 2 separate accessor calls).
- **Verification:** Build clean. Both critical sections are bounded (a handful of register/RAM
  writes or reads, no I2C/loop inside), satisfying the "keep interrupt-disabled sections short"
  requirement.
- **Status:** Fixed.

---

## SW-005 — Encoder timestamp resolution

- **Severity:** Medium
- **Confidence:** 80%
- **Source:** `Core/Src/as5600.c` (old: `dev->raw_angle_tick_ms = HAL_GetTick();`);
  `Core/Src/foc_controller.c`'s decimated position/velocity dt computation; `Core/Inc/motor_hal.h`'s
  own documented real achievable poll rate (~800-900us-1ms, I2C-bound).
- **Evidence:** timestamp resolution (1ms, `HAL_GetTick()`) was close to the real inter-sample
  interval (~800-900us-1ms). Two consecutive samples landing in the same millisecond tick produce
  `dt=0`.
- **Execution path:** decimated position-loop tick reads an unchanged `sample_tick_ms` from the
  previous decimated tick because the real encoder poll landed in the same millisecond; dt=0 is
  fed to `PositionController_update()`.
- **Consequence:** existing `dt_s > 1e-6f` guard in `PositionController_update()` already tolerates
  this (holds last velocity estimate rather than computing a spurious value) — so this was not a
  crash/incorrect-output defect, but a root-cause quantization artifact that made velocity updates
  less frequent than the real sample rate should allow.
- **Independent recommendation vs. supplied one:** matches the supplied recommendation ("use a
  suitable microsecond-resolution monotonic timebase"). Implemented via the Cortex-M4 DWT cycle
  counter (`CoreDebug`/`DWT` registers) — a standard, always-present debug block, enabled purely in
  software with no CubeMX/pin/peripheral change, consistent with "implement software fixes only."
  Kept local to `as5600.c` (its only consumer) rather than added as a general `MotorHAL` API, to
  avoid a `motor_hal.c` ↔ `as5600.c` circular dependency (a smaller-footprint choice than what the
  approved plan originally sketched, same net effect).
- **Disposition:** Confirmed and unresolved — software-fixable. **Fixed.**
- **Files changed:** `Core/Src/as5600.c` (DWT init/read, `raw_angle_tick_us`);
  `Core/Inc/as5600.h` (field rename + doc); `Core/Inc/motor_hal.h`, `Core/Src/motor_hal.c`
  (`MotorHAL_getEncoderSampleTimestampUs()`, snapshot uses `_us`); `Core/Src/foc_controller.c`
  (dt divides by 1e6 instead of 1e3, state variable renamed `_us`).
- **Verification:** Build clean. DWT wraps every ~26.8s at 160MHz vs. the old ~49.7-day
  `HAL_GetTick()` wrap — irrelevant here since dt is always a short (<2ms) delta and unsigned
  subtraction is correct modulo 2^32 regardless of wrap period (same reasoning already applied to
  the millisecond version). Not bench-verified that DWT->CYCCNT free-runs correctly in this
  project's actual debug-connection configuration (SWD/JTAG can affect DEMCR in some debuggers) —
  logged as a residual check in `docs/hardware_validation_issues.md`.
- **Status:** Fixed (software); DWT behavior under the real debug probe not bench-verified.

---

## SW-006 — Flash operation during calibration

- **Severity:** High
- **Confidence:** 90%
- **Source:** `Core/Src/foc_controller.c`, `runCalibrationSequence()` end sequence (full function
  read); `Core/Src/mode_state_machine.c`, `ModeStateMachine_setMode()` (MODE_CALIBRATION entry,
  MODE_IDLE transition).
- **Evidence:** end sequence was: `MotorHAL_setPhaseDuty(0.5,0.5,0.5)` (neutral duty only) →
  `MotorHAL_setPolePairs`/`setFluxOffsetRad` → `ConfigStore_setCalibrationValid(1)` →
  `ConfigStore_save()` (~22-24.5ms blocking flash erase/program) → `ModeStateMachine_setMode(
  MODE_IDLE)`, whose *own* first action is `MotorHAL_disablePWM()`. PWM/BDTR.MOE was not physically
  disabled until AFTER `ConfigStore_save()` returned.
- **Execution path:** during the flash stall, TIM1's hardware PWM output continues switching at
  whatever duty was last commanded (neutral, 0.5/0.5/0.5 — zero differential voltage in the
  fault-free case) with MOE still enabled, rather than the gate driver outputs being physically
  forced off.
- **Consequence:** in the fault-free case this is electrically equivalent to zero drive (no
  torque), but it is a weaker guarantee than physically disabling the outputs before a ~22-24ms
  CPU stall, and does not match this project's own stated invariant ("flash operations occur only
  while physically non-energized").
- **Independent recommendation vs. supplied one:** matches the supplied recommendation exactly
  ("physically disable PWM... only then erase/program flash"). Considered whether to defer the
  disable until confirmed by reading back a status register — rejected as unnecessary complexity;
  `MotorHAL_disablePWM()`'s existing implementation already forces every channel + BDTR.MOE off
  synchronously before returning.
- **Disposition:** Confirmed and unresolved — software-fixable. **Fixed.**
- **Files changed:** `Core/Src/foc_controller.c` (`runCalibrationSequence()`: added
  `MotorHAL_disablePWM();` immediately after the neutral-duty line, before
  `ConfigStore_setCalibrationValid`/`ConfigStore_save()`); `Core/Inc/mode_state_machine.h`
  (stale comment on `ModeStateMachine_isEnergized()` corrected).
- **Verification:** Build clean. `ModeStateMachine_setMode(MODE_IDLE)`'s own subsequent
  `MotorHAL_disablePWM()` call is now idempotent (already off) — no behavior change to the final
  state, only to when PWM goes off relative to the flash write.
- **Status:** Fixed.

---

## SW-007 — Calibration-valid state after save failure

- **Severity:** Low
- **Confidence:** 75%
- **Source:** `Core/Src/foc_controller.c`, `runCalibrationSequence()` success path;
  `Core/Src/config_store.c`, `ConfigStore_save()`, `ConfigStore_setCalibrationValid()`.
- **Evidence:** `ConfigStore_setCalibrationValid(1U)` is called unconditionally before
  `ConfigStore_save()`; if the save fails, only `ERROR_CALIBRATION_ERROR` is set — the in-RAM
  `calibration_valid` flag is not rolled back.
- **Independent analysis vs. supplied recommendation:** the supplied recommendation asks for three
  distinct states (incomplete / valid-for-session / persisted). Investigated whether the current
  behavior is actually unsafe: the `pole_pairs`/`flux_offset_rad` values that
  `ConfigStore_setCalibrationValid(1)` is vouching for were just computed correctly by a
  calibration that DID complete successfully this session (this is the success path — `cal_aborted`
  and `cal_failed` both false) and are already live via `MotorHAL_setFluxOffsetRad()`/
  `setPolePairs()`, independent of whether the flash write itself succeeds. So the in-RAM flag
  keeping the readiness gate open for the REST OF THIS SESSION is correct, not a defect — the
  values it's authorizing use of really are valid for this session. On the NEXT boot, if the flash
  write was incomplete/corrupted, `isConfigDataValid()`'s CRC32 check (already fixed in a prior
  pass, D-FW-2026-09-11) independently re-verifies the persisted record and falls back to safe
  defaults (`calibration_valid=0`) regardless of what the in-RAM copy claimed during the failed
  session — so persistence-failure does NOT propagate a false "calibrated" state across a reboot.
  The one real (minor) gap: `ERROR_CALIBRATION_ERROR` is reused for both "calibration failed
  outright" and "calibration succeeded but didn't persist" — a host can't distinguish the two from
  the bit alone (though it CAN infer "succeeded but unpersisted" from mode=IDLE + a subsequent
  closed-loop mode request being accepted). Inventing a new CAN-exposed error bit for this
  distinction was already explicitly declined in the existing code (see `foc_controller.c`'s own
  comment on this line) as out of scope for a minor diagnostic improvement.
- **Disposition:** Partially valid — the underlying behavior is correct and already-documented;
  the "distinct persisted-vs-session state" recommendation would add a bit whose only benefit is a
  clearer diagnostic than the existing bit-plus-mode-plus-readiness-gate combination already
  provides. **No code change made.**
- **Files changed:** none.
- **Verification:** n/a (no change).
- **Status:** Rejected (as a required code change) — behavior is correct as-is; documented above
  for the record rather than silently dropped.

> **REOPENED 2026-09-12 (second pass) as SW-020, disposition REVERSED.** A later independent
> reviewer re-raised this exact question (finding E) and pushed back on the "no change" call above
> by pointing at `calibration_valid`'s own documented contract — "completed successfully AND
> **persisted**" (config_store.h). That contract argument was not weighted heavily enough in the
> analysis above, which focused on "is it safe to keep using the values this session" (yes) rather
> than "does the flag still mean what its own name/doc claims" (no, once persistence has
> demonstrably failed). See **SW-020** below for the corrected disposition and the fix actually
> implemented. This entry is left intact for history per this log's append-only convention — do not
> re-read SW-007's disposition as current; SW-020 supersedes it.

---

## SW-008 — Blocking-fault precedence

- **Severity:** High (if it occurs) / **Confidence:** 90% that the gap exists as described
- **Source:** `Core/Src/mode_state_machine.c`, `ModeStateMachine_setMode()` (full function read),
  `HAL_TIM_PeriodElapsedCallback()`'s TIM2 branch; `reference/BHL_Recoil/motor_controller.c`,
  `MotorController_setMode()` (read directly for comparison).
- **Evidence:** a watchdog timeout forces `MODE_DAMPING` + sets `ERROR_WATCHDOG_TIMEOUT`, but
  `ModeStateMachine_setMode()` never reads `s_error`/`ModeStateMachine_getError()` anywhere in its
  body — `MODE_DAMPING` is itself a valid source state for re-entering the closed-loop/override
  group, so an ordinary subsequent CAN mode-change request (e.g. `MODE_CURRENT`) is accepted with
  the watchdog-timeout bit still set. `ModeStateMachine_clearError()` exists but is called from
  nowhere reachable over CAN. Directly read BHL's own `MotorController_setMode()`
  (`reference/BHL_Recoil/motor_controller.c:116-184`): it has the **identical** behavior — no
  check of `controller->error` anywhere in its mode-transition logic — confirming this is not a
  regression this codebase introduced, but BHL's own adopted design.
- **Consequence:** the stated invariant ("a blocking fault takes precedence over every ordinary
  mode request") does not hold today for any error bit, including the watchdog timeout.
- **Independent recommendation vs. supplied one:** the supplied recommendation ("maintain
  blocking-fault state independently from operating mode; require an explicit recovery operation
  followed by readiness revalidation") is a reasonable design and was drafted in full (see the
  comment added to `ModeStateMachine_clearError()`'s declaration in `mode_state_machine.h`) — but
  implementing it requires deciding WHICH bits block (watchdog timeout only? initialization
  errors? encoder faults, which this project's existing `D-2026-09-10-02` decision treats as
  passive-report-only?) and what the "explicit recovery operation" is (a new CAN command?). This
  project's CLAUDE.md explicitly states: "Safety/fault philosophy is a fresh design decision for
  this board... flag any fault-handling change for review rather than assuming a default," and the
  bus over/undervoltage response (a sibling fault-philosophy question) is already tracked as
  explicitly OPEN pending Owner input (D-2026-09-10-03). This finding was raised with the user
  directly during this pass (three options offered: implement the minimal version now, defer again,
  or specify a narrower rule) — **the user chose to defer**, keeping today's BHL-matching behavior.
- **Disposition:** Confirmed, real — **Blocked by an unresolved engineering decision.** Not
  implemented, per the user's explicit choice.
- **Files changed:** `Core/Inc/mode_state_machine.h` (documentation only — the deferred minimal
  design, ready to implement once authorized).
- **Verification:** n/a (no behavior change).
- **Status:** Deferred.

---

## SW-009 — PWM HAL return values

- **Severity:** Medium
- **Confidence:** 90%
- **Source:** `Core/Src/motor_hal.c`, `MotorHAL_enablePWM()`/`MotorHAL_disablePWM()` (full bodies
  read) — both `void`, none of their combined 12 `HAL_TIM_PWM_Start/Stop`/
  `HAL_TIMEx_PWMN_Start/Stop` calls had their return values checked.
- **Evidence:** direct read confirmed every one of the 12 calls across both functions was a bare
  statement.
- **Execution path:** if one channel's `HAL_TIM_PWM_Start()` fails (e.g. a bad timer state) while
  the other five succeed, `MotorHAL_enablePWM()` returns normally (it was `void`) and
  `ModeStateMachine_setMode()` commits `s_mode` to the requested energized mode regardless —
  the logical mode reports success while the physical PWM state is partially enabled.
- **Consequence:** a partially-energized power stage (some phases switching, others not) reported
  to the rest of the system as a normal, fully-operational energized mode.
- **Independent recommendation vs. supplied one:** matches the supplied recommendation ("return
  status from the PWM lifecycle functions; on partial startup failure, disable all outputs, record
  a fault, and do not commit the energized state"), implemented as specified.
- **Disposition:** Confirmed and unresolved — software-fixable. **Fixed.**
- **Files changed:** `Core/Inc/motor_hal.h`, `Core/Src/motor_hal.c`
  (`MotorHAL_enablePWM()`/`MotorHAL_disablePWM()` now return `HAL_StatusTypeDef`; `enablePWM()`
  calls `disablePWM()` internally on any partial failure before returning the error);
  `Core/Src/mode_state_machine.c` (all 3 call sites check the return: MODE_CALIBRATION and the
  closed-loop group fall back to MODE_IDLE + `ERROR_POWERSTAGE_ERROR` on failure; MODE_DAMPING —
  the safe fallback target — reports the same error bit but stays at MODE_DAMPING since a failed
  enable there still results in "no drive," matching that mode's intent).
- **Verification:** Build clean. `ERROR_POWERSTAGE_ERROR` was an existing, previously-unused bit
  in `MSM_ErrorCode` — no new bit invented.
- **Status:** Fixed.

---

## SW-010 — CAN initialization handling

- **Severity:** Medium
- **Confidence:** 95%
- **Source:** `Core/Src/can_dispatch.c`, `CANDispatch_init()` (full body read); `Core/Src/main.c`
  call site.
- **Evidence:** `status |= HAL_FDCAN_ConfigFilter(...); status |= HAL_FDCAN_Start(...); status |=
  HAL_FDCAN_ActivateNotification(...);` — all three ran unconditionally regardless of an earlier
  failure, and the OR-accumulation could numerically alias one `HAL_StatusTypeDef` value as
  another (e.g. `HAL_ERROR(1) | HAL_BUSY(2) == 3 == HAL_TIMEOUT`). `main.c`'s call site
  (`CANDispatch_init(&hfdcan1, ...)`) discarded the return value entirely — the only init call in
  that block not wrapped in an `Error_Handler()` check, unlike every other call there.
- **Execution path:** if `HAL_FDCAN_ActivateNotification()` fails, no RX-new-message interrupt is
  ever armed; `HAL_FDCAN_RxFifo0Callback()` never fires; no NMT/SDO/PDO frame is ever dispatched.
  The only downstream symptom is an eventual generic watchdog timeout, indistinguishable from
  "host stopped talking."
- **Independent recommendation vs. supplied one:** matches the supplied recommendation exactly
  ("execute sequentially, stop at the first failure, propagate the error into startup readiness").
- **Disposition:** Confirmed and unresolved — software-fixable. **Fixed.**
- **Files changed:** `Core/Src/can_dispatch.c` (`CANDispatch_init()`: sequential with early
  return); `Core/Src/main.c` (return value checked, `Error_Handler()` on failure, matching this
  file's own established convention for every other init call in that block).
- **Verification:** Build clean.
- **Status:** Fixed.

---

## SW-011 — Configuration validation

- **Severity:** Medium
- **Confidence:** 85%
- **Source:** `Core/Src/config_store.c`, `isConfigDataValid()`/`applyDefaults()` (full bodies
  read); `Core/Src/foc_controller.c`, `FocController_init()` (confirmed `current_limit_
  placeholder_mA` is live: `s_cc.i_limit = (float)cfg->current_limit_placeholder_mA / 1000.f;`).
- **Evidence:** before this fix, `device_id` [1,63], `pole_pairs` [1,100], `flux_offset_rad`
  (finite), `watchdog_timeout_ms` [10,60000], and `calibration_valid` (0/1) were all already
  validated (prior passes). `current_limit_placeholder_mA` had NO validation at all, despite being
  read into the live current controller's limit at `FocController_init()`. `bus_undervoltage_
  threshold_v`/`bus_overvoltage_threshold_v` are correctly unvalidated (confirmed: neither is
  read/enforced anywhere in this codebase — D-2026-09-10-03 still open).
- **Consequence:** a corrupted/torn `current_limit_placeholder_mA` (that still happened to pass
  the CRC32 check, e.g. via a bit-flip after the CRC was computed but somehow within the same
  double-word — an edge case, but the field had zero independent defense) could silently become
  the real current-loop limit — either 0 (no torque, safe-direction but still a corruption
  symptom) or an absurdly large value.
- **Independent recommendation vs. supplied one:** the brief explicitly says not to invent a final
  motor-current rating and to apply only defensible structural validation. Implemented: reject 0
  (never a legitimate "you have this much current headroom" value) and reject > 100000 mA (100A —
  an order of magnitude past this board's own ~10-15A EXPERIMENTAL estimate, chosen purely as an
  obviously-corrupt sanity ceiling, not a proposed rating). The real rating decision remains
  logged under KGR-20260830-01 in `docs/hardware_validation_issues.md`.
- **Disposition:** Partially valid (most fields already validated from prior passes) — the
  current-limit gap was unresolved. **Fixed** (structural bound only).
- **Files changed:** `Core/Src/config_store.c` (`isConfigDataValid()`: added the two-sided bound;
  updated the stale comment claiming this field was unvalidated "since nothing reads it").
- **Verification:** Build clean. `applyDefaults()`'s default (5000 mA) is well within the new
  bound, confirmed by inspection.
- **Status:** Fixed.

---

## SW-012 — Calibration-result quality

- **Severity:** Medium
- **Confidence:** 75%
- **Source:** `Core/Src/foc_controller.c`, `runCalibrationSequence()` (full body read).
- **Evidence:** existing validation before this fix: bus-voltage-present gate, encoder-health
  checks (pre-sweep and per-sample, from a prior pass), a voltage-ceiling bailout during the
  current-ramp phase. Missing: any check on the circular-mean result's mathematical validity, any
  liveness check that the encoder actually tracked the commanded sweep, and any NaN/Inf guard on
  the final computed `flux_offset` before persisting it.
- **Consequence:** a stuck/frozen (but still nominally "healthy" per `MotorHAL_isEncoderHealthy()`,
  which only reflects I2C success + magnet-detected, not that the reading changes) encoder could
  produce and PERSIST a meaningless `flux_offset` as if calibration had succeeded.
- **Independent recommendation vs. supplied one:** the brief explicitly forbids inventing physical
  acceptance thresholds (e.g. a numeric coherence/SNR minimum on the resultant vector magnitude) —
  that specific check is logged in `docs/hardware_validation_issues.md` instead, needing real bench
  noise data. What WAS implemented, all exact/structural (no invented numeric band): (1) reject if
  `sum_cos == 0.f && sum_sin == 0.f` (the one truly mathematically-undefined `atan2f` input); (2)
  reject if the encoder's mechanical angle was bit-identical across every sample of the entire
  sweep (a stuck/frozen sensor liveness check, exact equality, not a threshold); (3) an
  `isfinite()` guard on the final computed `flux_offset` before use/persistence, matching this
  codebase's existing NaN/Inf-check convention (`config_store.c`'s `isConfigDataValid()`).
- **Disposition:** Confirmed and unresolved — partially software-fixable; the numeric-coherence
  threshold sub-item requires hardware. **Fixed (partial).**
- **Files changed:** `Core/Src/foc_controller.c` (`runCalibrationSequence()`: sweep min/max
  tracking, degeneracy/liveness/NaN checks before accepting `flux_offset`, routed through the
  existing `cal_failed` handling path).
- **Verification:** Build clean. All three new checks are exact-equality or `isfinite()` — no
  numeric threshold was invented, satisfying the brief's constraint.
- **Status:** Fixed (partial) — see `docs/hardware_validation_issues.md` for the deferred
  numeric-coherence sub-item.

---

## SW-013 — CAN receive validation

- **Severity:** Medium
- **Confidence:** 90%
- **Source:** `Core/Src/main.c`, `HAL_FDCAN_RxFifo0Callback()` (full body read);
  `Core/Src/can_dispatch.c`, `CANDispatch_handleRxFrame()`/`handleNMT()`/`handleSDO()` (full
  bodies read).
- **Evidence:** already checked before this fix (confirmed by direct read, not assumed): DLC/size
  before every payload byte access in every `FrameFunction` case that reads a payload byte
  (`handleNMT`, `handleSDO`'s two size checks, `FUNC_RECEIVE_PDO_1`, `FUNC_FLASH`);
  `HAL_FDCAN_GetRxMessage()`'s return value. NOT checked anywhere: Standard-vs-Extended ID,
  Data-vs-Remote frame type, Classic-CAN-vs-FDCAN-format/bit-rate-switch. `HAL_FDCAN_
  ActivateNotification()`'s return at the re-arm call (end of the callback) was also unchecked —
  noted but not changed (see Residual notes below; this project's own comment already flags this
  re-arm as "not bench-verified... flagged for verification once real CAN traffic can be tested,"
  and the pre-existing early-return on `HAL_FDCAN_GetRxMessage()` failure has the identical gap,
  so this is a pre-existing characteristic of this callback, not newly introduced).
- **Consequence:** an Extended-ID frame, a Remote frame (data buffer holds stale bytes, not a real
  payload), or a CAN-FD/BRS frame (only the first 8 of up to 64 bytes would have been copied into
  the 8-byte `CANDispatch_Frame.data`) could all reach `CANDispatch_handleRxFrame()` and be decoded
  as if they were ordinary Standard/Classic frames — this project's fixed protocol (Standard ID,
  Classic CAN, per CLAUDE.md) has no defined meaning for any of these, so decoding them at all is
  undefined behavior from a protocol standpoint, not merely "unlikely to be sent."
  `s_param_table`'s only registered SDO entries are all `writable=0` (confirmed via `main.c`), so
  the SDO-write value-range-validation sub-item has no reachable code path to protect (matches a
  prior pass's finding — not newly re-flagged as unfixed).
- **Independent recommendation vs. supplied one:** matches the supplied recommendation ("report
  malformed frames and HAL failures without performing partial state changes"). Implemented at the
  `main.c` callback layer (before `CANDispatch_handleRxFrame()` is ever called) rather than by
  extending `CANDispatch_Frame`'s struct shape, since the three header fields needed
  (`IdType`/`RxFrameType`/`FDFormat`) live in HAL's `FDCAN_RxHeaderTypeDef`, not
  `CANDispatch_Frame` — the smaller change.
- **Disposition:** Confirmed and unresolved — software-fixable. **Fixed** (the 3 header-format
  checks); the DLC/GetRxMessage checks were already present (no defect there).
- **Files changed:** `Core/Src/main.c` (`HAL_FDCAN_RxFifo0Callback()`: reject and report
  non-conforming frames before dispatch); `Core/Src/can_dispatch.c`/`Core/Inc/can_dispatch.h` (new
  `CANDispatch_reportRxFormatFault()`).
- **Verification:** Build clean.
- **Status:** Fixed.

> **EXTENDED 2026-09-12 (second pass) as SW-022.** A later independent reviewer (finding H) pointed
> out that while `HAL_FDCAN_GetRxMessage()`'s return value IS checked here (as noted above), the
> failure branch does not report any error bit — a real gap this entry didn't flag. Also
> determined via direct HAL source trace that the re-arm call's "not bench-verified" status (noted
> above) is now resolved: `FDCAN_IT_RX_FIFO0_NEW_MESSAGE` is confirmed NOT one-shot, so the re-arm
> call was dead weight, not a latent requirement. See **SW-022** below for both fixes. This entry's
> own disposition (the 3 header-format checks) is unaffected and still stands.

---

## SW-014 — Error-state concurrency

- **Severity:** Low (residual)
- **Confidence:** 90%
- **Source:** `Core/Inc/can_dispatch.h`/`Core/Inc/mode_state_machine.h` (both full enum/define
  lists read); `Core/Src/mode_state_machine.c`, `ModeStateMachine_setErrorBits()`;
  `Core/Src/can_dispatch.c`'s `s_error_flags` writers.
- **Evidence:** the CAN_ERROR_RX_FAULT/TX_FAULT vs. ERROR_GENERAL/ERROR_ESTOP bit-numbering
  collision (this task's own audit checklist item) was **already found and fixed in this same
  session, prior to this formal pass** — commit `940d3ab` (`docs/decisions.md`
  D-FW-2026-09-12-02) repointed `CAN_ERROR_RX_FAULT`/`CAN_ERROR_TX_FAULT` at the bit positions
  `mode_state_machine.h` had already reserved for them (`ERROR_CAN_RX_FAULT`/`ERROR_CAN_TX_FAULT`,
  0x0400/0x0800). Re-verified in this pass: no other bit position collides. `ModeStateMachine_
  setErrorBits()` is PRIMASK-protected (atomic RMW), confirmed correct for its 3 calling contexts
  (main loop, TIM2 ISR, FDCAN ISR). `can_dispatch.c`'s `s_error_flags |= CAN_ERROR_*` writes are
  NOT under a critical section, but every writer is exclusively inside the FDCAN ISR itself
  (confirmed: no other file writes `s_error_flags`) — a single-writer invariant that makes the
  plain RMW safe today without a critical section (there is no concurrent writer to race against);
  `CANDispatch_getErrorFlags()`'s cross-context read is a single aligned 32-bit load, atomic on
  this target. The two enums remain independently defined in two separate headers with no single
  authoritative source — the brief's suggestion to unify them into one header was considered and
  rejected for this pass as an unrelated structural refactor with no live defect behind it (the
  numeric-pairing comments added in commit `940d3ab` already prevent silent re-divergence going
  forward).
- **Disposition:** Confirmed but already fixed (the collision, this session, prior commit); the
  residual single-writer characteristic of `can_dispatch.c`'s error flags is Confirmed but
  low-severity and already effectively safe — **no further code change**.
- **Files changed:** none in this section of the pass (see commit `940d3ab` for the earlier fix).
- **Verification:** re-confirmed by direct grep of both enum/define lists during this pass — no
  overlapping bit values found.
- **Status:** Fixed (collision, prior commit); residual noted, no action needed.

---

## Build and static-verification results (first pass, SW-001..SW-014)

`cmake --preset Debug` (fresh reconfigure) then `cmake --build --preset Debug` — clean, zero
warnings, zero errors, link succeeds. See `docs/decisions.md` D-FW-2026-09-12-03 for the exact
memory-usage figures.

## Remaining software limitations (first pass, not hardware-dependent, but out of this pass's scope)

- SW-008's blocking-fault precedence remains unimplemented, per the user's explicit deferral.
- SW-013's `HAL_FDCAN_ActivateNotification()` re-arm return value (end of
  `HAL_FDCAN_RxFifo0Callback()`) is still unchecked — a pre-existing characteristic shared with
  the callback's other early-return path, not newly introduced, and out of this pass's named
  findings. **Resolved in the second pass — see SW-022.**
- `tests/test_pure_logic.c` (see repository root) covers the pure-logic rules touched by this
  pass as host-executable characterization tests, not full integration tests of the linked
  firmware object code (infeasible in this environment — no host gcc, and arm-none-eabi-gcc output
  cannot run natively on this Windows host without an emulator).

---

# Second independent verification pass (2026-09-12, findings A-I + HAL_ADC_Stop defect)

Fourth overall review pass on this firmware, performed by an independent senior-reviewer persona
re-examining the codebase after commit `dff2706`. Every finding independently re-verified against
current source and, where relevant, the exact STM32G4 HAL implementation
(`Drivers/STM32G4xx_HAL_Driver/Src/stm32g4xx_hal_adc.c`, `stm32g4xx_hal_fdcan.c`,
`stm32g4xx_hal_tim.h`) before accepting anything — not assumed correct. See
`docs/decisions.md` for the corresponding decision entry and full build/test results.

## SW-015 — Bus-voltage servicing held PRIMASK across a HAL_GetTick()-based timeout

- **Status:** FIXED
- **Severity:** High / **Confidence:** 95%
- **Files/lines:** `Core/Src/bus_voltage.c` (`BusVoltage_service()`), `Core/Inc/bus_voltage.h`.
- **Trigger/execution path:** `BusVoltage_service()` wrapped its entire `HAL_ADC_Start()` /
  `HAL_ADC_PollForConversion(..., 10)` / `HAL_ADC_GetValue()` transaction in a
  `__get_PRIMASK()`/`__disable_irq()`/`__set_PRIMASK()` critical section. PRIMASK masks ALL
  maskable exceptions, including SysTick — so `HAL_ADC_PollForConversion`'s internal
  `HAL_GetTick()`-based 10ms timeout could not advance while this section was active.
- **Impact:** if a regular-group ADC conversion ever failed to complete (fault-only, e.g. a
  hardware/clock issue), the wait for it would never time out — the whole system (main loop and
  every ISR, since PRIMASK is global) would hang indefinitely rather than recovering after 10ms.
- **Independent solution considered:** narrow the critical section to only the register-level
  race it was meant to prevent, vs. removing it entirely. Verified (by reading
  `HAL_ADC_Start()`'s exact body and this project's own ADC1 config —
  `AutoInjectedConv = DISABLE` on both ADC1/ADC2) that no other code touches ADC1's regular group
  at all once this fix and SW-003 (prior pass) both land — the register race the section was
  protecting against no longer exists. Chose full removal over narrowing, since there is nothing
  left to protect.
- **Comparison with supplied recommendation:** matches exactly ("remove the long global critical
  section... do not add synchronization for hypothetical future consumers... add explicit
  serialization at that time" if one is ever introduced).
- **Selected implementation:** critical section removed entirely from `BusVoltage_service()`.
- **Verification performed:** clean build. Reasoning verified against HAL source, not bench-tested
  (no hardware in this environment) — logged as HW-007 residual risk (DWT/timing behavior under
  real debug probe) is a separate item; this specific fix has no outstanding hardware-validation
  need since it's a pure control-flow change with no timing sensitivity.
- **Remaining limitations:** none identified.

---

## SW-016 — HAL_ADC_Stop() could abort the injected (phase-current) ADC group and disable ADC1 (new defect, found verifying SW-015's precondition)

- **Status:** FIXED
- **Severity:** Critical / **Confidence:** 99%
- **Files/lines:** `Core/Src/bus_voltage.c` (`BusVoltage_service()`), `Core/Inc/bus_voltage.h`.
- **Trigger/execution path:** `BusVoltage_service()`'s prior implementation called plain
  `HAL_ADC_Stop(s_hadc1)` after every conversion (success and timeout paths alike).
  `HAL_ADC_Stop()`'s actual body (`stm32g4xx_hal_adc.c`) calls
  `ADC_ConversionStop(hadc, ADC_REGULAR_INJECTED_GROUP)` — despite pairing with the regular-only
  `HAL_ADC_Start()`, this stops BOTH groups: it issues `LL_ADC_INJ_StopConversion()` (aborting the
  injected group's conversion, i.e. `current_sense.c`'s VOPAMP1 phase-current channel on this same
  ADC1 instance) if one happens to be in flight, then calls `ADC_Disable()`, which fully clears
  `ADEN` if both groups read idle at that moment.
- **Impact:** since ADC1's injected group is continuously TRGO-retriggered every PWM period
  independent of `BusVoltage_service()` (called roughly once per ~800us-1ms main-loop iteration),
  every past call carried a real risk of aborting an in-flight phase-current conversion, and a
  nonzero chance of disabling ADC1 outright. Nothing anywhere in this codebase ever calls
  `HAL_ADCEx_InjectedStart()` again after boot — a successful disable would have permanently
  killed that phase's current sensing until the next power cycle. This predates the last two
  review passes; the original `BusVoltage_read()` made the identical call before either pass
  touched this file.
- **Independent solution considered:** (1) do nothing on the success path, since ADC1's regular
  group is configured single-conversion/software-triggered (`ContinuousConvMode = DISABLE`,
  confirmed in `main.c`) — `ADSTART` self-clears in hardware once the conversion completes, the
  same property `HAL_ADC_Start()`'s own start-guard already depends on; (2) on the failure path
  (Start fails, or PollForConversion times out), use `ADC_ConversionStop(hadc, ADC_REGULAR_GROUP)`
  — verified by reading its full body that this is public (declared with external linkage,
  `stm32g4xx_hal_adc.h:2294`, despite the `ADC_`- not `HAL_ADC_`-prefixed naming convention
  suggesting otherwise), touches only `ADSTART` (never `JADSTART`/`ADEN`), waits with its own
  bounded `HAL_GetTick()` timeout, and safely no-ops if the regular group isn't actually active.
- **Comparison with supplied recommendation:** the reviewer's own first message assumed
  `ADC_ConversionStop()` was a private HAL function and sketched a hand-rolled LL-level recovery
  sequence instead; independently verified this assumption was wrong (confirmed via the header
  declaration) and used the HAL's own vetted function instead — smaller and more reliable than
  reimplementing its bounds-checking/timeout logic locally. The reviewer concurred with this
  correction once shown the evidence.
- **Selected implementation:** success path calls no stop function at all; failure path calls
  `ADC_ConversionStop(s_hadc1, ADC_REGULAR_GROUP)` unconditionally (safe — it internally no-ops if
  nothing is active). `BusVoltage_service()` now returns an explicit `BusVoltage_Result` (OK /
  not-initialized / start-failed / timeout) instead of `void`; `BusVoltage_read()` is unchanged (a
  trivial cached read, still ISR-safe). `MotorHAL_serviceBusVoltage()` reports failures via the
  existing `ERROR_GENERAL` bit (see the open question below).
- **Verification performed:** clean build. Confirmed by direct source read (not bench-tested) that
  the new code path touches no injected-group or `ADEN` register bit. Cannot be verified as
  actually preserving current sensing without real hardware — logged as HW-008 below.
- **Remaining limitations / owner decision:** whether bus-voltage acquisition failures should use
  a new dedicated `ERROR_ADC_FAULT` bit instead of reusing `ERROR_GENERAL` was raised with the
  reviewer and got no response before implementation — defaulted to reusing `ERROR_GENERAL`
  (smaller, reversible choice; a dedicated bit can be added later without breaking anything).
  Revisit if desired. Similarly, whether bus-voltage acquisition should be rate-limited below
  every main-loop iteration got no response — defaulted to no change (no correctness reason found
  to throttle it).

---

## SW-017 — DWT microsecond timestamp wraparound regression (finding B)

- **Status:** FIXED
- **Severity:** Critical / **Confidence:** 99%
- **Files/lines:** `Core/Src/as5600.c` (`AS5600_update()`, DWT init), `Core/Inc/as5600.h`
  (`raw_angle_tick_cycles` field), `Core/Inc/motor_hal.h`/`Core/Src/motor_hal.c`
  (`MotorHAL_getCycleCount()`, removed `MotorHAL_getEncoderSampleTimestampUs()`),
  `Core/Src/foc_controller.c` (dt computation).
- **Trigger/execution path:** the prior pass's DWT-based encoder timestamp computed
  `DWT->CYCCNT / (SystemCoreClock / 1000000U)` and stored the RESULT (a "microsecond" value)
  before any subtraction. `DWT->CYCCNT` itself is a native 32-bit hardware counter that wraps
  cleanly at exactly 2^32. The pre-divided value does NOT: at 160MHz,
  `floor(2^32 / 160) = 26,843,545` — not `2^32` — so the stored value wrapped back to 0 every
  ~26.8 seconds of runtime, at a point far short of `UINT32_MAX`. Two such pre-divided timestamps
  subtracted with ordinary unsigned arithmetic (`sample_us - prev_us`) assume wraparound at
  exactly `2^32`; when the TRUE (undivided) wrap fell between two samples, the computed delta was
  wrong by an enormous margin (many minutes) instead of the true few-hundred-microsecond gap.
- **Impact:** the position/velocity loop's `dt` corrupted once every ~26.8 seconds of runtime,
  independent of any fault condition — this would happen continuously during ordinary operation,
  not just in a rare edge case.
- **Independent solution considered:** matches the supplied recommendation's first option exactly
  (store raw cycle counts, subtract first, convert the delta after) rather than a 64-bit extended
  counter (the second option) — smaller change, and this codebase's real deltas are always tiny
  (~1ms) relative to even the raw 32-bit counter's ~26.8s wrap, so no extended-width counter is
  needed.
- **Comparison with supplied recommendation:** implemented as specified. Also removed
  `MotorHAL_getEncoderSampleTimestampUs()` entirely (confirmed by grep: no consumer needed an
  absolute time value; not exposed via the CAN parameter table) rather than just renaming it,
  since `MotorHAL_getEncoderSnapshot()` already supersedes it as the sole way this value is read.
- **Selected implementation:** `raw_angle_tick_cycles` stores `DWT->CYCCNT` directly, no division.
  `MotorHAL_getCycleCount()` (new) returns "now" for delta computation. Callers subtract two raw
  cycle counts, then divide by `(float)SystemCoreClock` once.
- **Verification performed:** clean build. `tests/test_pure_logic.c`'s `test_dt_wraparound()`
  rewritten to model the CORRECT domain (wraps at exactly `2^32`) and extended with a case that
  reproduces the OLD bug directly (divide-then-subtract on two pre-divided values), demonstrating
  a multi-minute false delta — confirming the regression was real, not asserted. This is a
  characterization test of the extracted arithmetic rule, not an execution of the actual firmware
  object code.
- **Remaining limitations:** DWT's behavior under this project's actual debug-probe configuration
  (STLINK-V3SET) is not bench-verified — logged as HW-007.

---

## SW-018 — Encoder sample staleness not enforced (finding C)

- **Status:** FIXED
- **Severity:** High / **Confidence:** 90%
- **Files/lines:** `Core/Inc/motor_hal.h`/`Core/Src/motor_hal.c` (`MotorHAL_isSampleFresh()`,
  `MotorHAL_getCycleCount()`, `MotorHAL_getEncoderMaxSampleAgeCycles()`,
  `ENCODER_MAX_SAMPLE_AGE_MS`), `Core/Src/foc_controller.c` (`FocController_tick()`,
  `pollEncoderAndCheckFresh()`), `Core/Src/mode_state_machine.c` (readiness gate).
- **Trigger/execution path:** `MotorHAL_isEncoderHealthy()` reflects only the last I2C
  transaction/magnet-detect result — it says nothing about how OLD that result is. If
  `MotorHAL_pollEncoder()` stopped being called (main loop stalled somewhere else) while a
  commutated mode was active, the TIM1 ISR would keep reading a "healthy" but arbitrarily stale
  angle indefinitely.
- **Impact:** a stale-but-technically-healthy sample could keep authorizing real commutated
  output, or keep passing the mode-entry readiness gate, with no bound on how old the underlying
  data actually is.
- **Independent solution considered vs. supplied recommendation:** the reviewer's guidance
  explicitly said to keep health and freshness as separate, independently testable concepts rather
  than silently folding age into `MotorHAL_isEncoderHealthy()` — agreed and implemented that way:
  `MotorHAL_isEncoderHealthy()` is unchanged; a new pure function `MotorHAL_isSampleFresh(sample,
  now, max_age)` (no globals, directly host-testable) handles the age half. Applied at all three
  sites the reviewer named: (1) `FocController_tick()`'s continuous commutated-mode check
  (combines health AND freshness into a local `encoder_ready`), (2) the mode-entry readiness gate
  in `mode_state_machine.c` (same combination), (3) `runCalibrationSequence()`'s per-sample checks
  — here, rather than a fixed age budget (less meaningful at the sweep's own fast, ~5ms cadence),
  a new `pollEncoderAndCheckFresh()` helper directly proves the poll just performed advanced the
  timestamp (captured before/after `MotorHAL_pollEncoder()`, requires them to differ), per the
  reviewer's explicit guidance to verify "an explicit encoder poll produced a new timestamp, not
  merely that the retained sample is less than 10ms old."
- **The 10ms default (`ENCODER_MAX_SAMPLE_AGE_MS`):** a provisional SOFTWARE liveness/scheduling
  budget, not a physical sensor threshold — ~10-12x this codebase's own already-documented
  ~800-900us real main-loop-bound poll interval. Verified against every current main-loop blocking
  operation per the reviewer's explicit request: ordinary closed-loop per-iteration duration
  (encoder poll + bus-voltage read) is far under 10ms; the one operation that can exceed it
  (`ConfigStore_save()`'s ~22-24ms flash erase/program) is already refused by
  `ModeStateMachine_isEnergized()`'s existing gate for any CAN-triggered request while energized,
  and the internal calibration-sequence save runs only in `MODE_CALIBRATION`, which this readiness
  check does not gate — so no legitimate fault-free path exceeds the budget. Deliberately NOT tied
  to the watchdog timeout (different failure mode, different timescale, per reviewer guidance).
- **Verification performed:** clean build. `tests/test_pure_logic.c`'s new
  `test_sample_freshness()` mirrors `MotorHAL_isSampleFresh()`'s wrap-safe boolean logic
  (characterization test, not execution of production code).
- **Remaining limitations:** the 10ms figure is provisional pending real main-loop jitter
  measurement (CAN traffic bursts, flash-service latency) — logged as HW-009.

---

## SW-019 — PWM-disable failure not confirmed before flash write (finding D)

- **Status:** FIXED
- **Severity:** High / **Confidence:** 95%
- **Files/lines:** `Core/Src/foc_controller.c` (`runCalibrationSequence()`),
  `Core/Inc/motor_hal.h`/`Core/Src/motor_hal.c` (`MotorHAL_emergencyDisableOutputs()`).
- **Trigger/execution path:** `runCalibrationSequence()` called `MotorHAL_disablePWM()` before
  `ConfigStore_save()`'s ~22-24ms blocking flash erase/program, but discarded its return value —
  proceeding into the flash write regardless of whether PWM was actually confirmed off.
- **Impact:** if `MotorHAL_disablePWM()`'s underlying HAL Stop calls ever failed, the function
  would proceed into a ~22-24ms CPU stall (during which nothing can respond to a fault) with the
  power stage in an unconfirmed, possibly-partially-enabled state.
- **Independent solution considered vs. supplied recommendation:** the reviewer specifically
  flagged that a second `ModeStateMachine_setMode(MODE_IDLE)`-triggered `MotorHAL_disablePWM()`
  retry is "not sufficient evidence that outputs are actually disabled," and that `MODE_DAMPING`
  is the wrong fallback target since it re-enables PWM. Agreed with both points. Verified
  `__HAL_TIM_MOE_DISABLE_UNCONDITIONALLY()` exists (`stm32g4xx_hal_tim.h:1335`) — a single,
  unconditional `BDTR &= ~MOE` register write independent of the channel-enable-state bookkeeping
  a failed `HAL_TIM_PWM_Stop()` might have left inconsistent — and used it as the guaranteed
  last-resort fallback, exactly matching "explicitly clear... BDTR.MOE through a narrowly scoped
  emergency-output-disable operation."
- **Selected implementation:** on `MotorHAL_disablePWM()` failure: call
  `MotorHAL_emergencyDisableOutputs()` (the unconditional MOE clear), skip
  `ConfigStore_setCalibrationValid()`/`ConfigStore_save()` entirely, set `ERROR_POWERSTAGE_ERROR`
  (existing, previously-underused bit), and go to `MODE_IDLE` (not `MODE_DAMPING`).
- **Verification performed:** clean build. The emergency-disable function's correctness (a direct
  register write, no HAL call chain to fail) is verified by reading the macro definition; its
  actual electrical effect is not bench-verifiable in this environment.
- **Owner decision still required (not decided or invented here):** should
  `ERROR_POWERSTAGE_ERROR` latch out all energized modes until an explicit reset/acknowledgement?
  Same category as SW-008 (deferred fault-response-philosophy question) — flagged, not implemented.
- **Remaining limitations:** none beyond the owner decision above.

---

## SW-020 — calibration_valid left true in RAM after a failed persistence (finding E, supersedes SW-007's "no change" disposition)

- **Status:** FIXED (reverses SW-007's earlier disposition — see the note added to SW-007 above)
- **Severity:** Medium / **Confidence:** 90%
- **Files/lines:** `Core/Src/foc_controller.c` (`runCalibrationSequence()`).
- **Trigger/execution path:** identical to SW-007's original finding:
  `ConfigStore_setCalibrationValid(1U)` is called before `ConfigStore_save()`; if the save fails,
  the flag was left true.
- **Re-examination:** SW-007 concluded this was safe because the calibration values genuinely are
  valid for continued use this session. Re-reading the field's own documented contract
  (`config_store.h`: "true only once a full calibration sequence has completed successfully AND
  PERSISTED") shows the flag's own stated meaning includes "persisted" — which was not true once
  the save demonstrably failed, independent of whether the underlying values happen to still be
  safe to use. This is the distinction the reviewer's finding E pushed on, and it holds: the prior
  disposition weighted "is it safe" correctly but under-weighted "does the flag mean what it says."
- **Independent solution considered vs. supplied recommendation:** the reviewer offered two
  options — rollback (revert to the prior value on failure) or a two-flag design (separate
  session-valid/persisted-valid state), defaulting to rollback unless continued operation after a
  flash failure is an explicit product requirement. Considered whether rollback defeats session
  usability (yes, in the narrow case of a flash hiccup right after an otherwise-good calibration —
  the operator must recalibrate or wait for the next boot's CRC-validated load). Judged this an
  acceptable, conservative tradeoff — treating "persistence failed" as "calibration is not yet
  fully successful" is the safer default, and matches the reviewer's own stated default
  recommendation.
- **Selected implementation:** capture `ConfigStore_isCalibrationValid()`'s prior value before
  calling `ConfigStore_setCalibrationValid(1U)` (needed regardless, so the byte actually written
  to flash is correct if the save succeeds); if `ConfigStore_save()` fails, restore the prior
  value. No two-flag design — not requested as a product requirement.
- **Verification performed:** clean build. `tests/test_pure_logic.c`'s new
  `test_calibration_valid_rollback()` mirrors the rollback logic for all four
  prior-value/save-outcome combinations (characterization test).
- **Owner decision:** is closed-loop operation after a flash persistence failure ever required
  (would justify the two-flag design), or is persistence correctly part of "success" (the default
  implemented here)? Not decided — flagged for the Owner if the rollback's usability cost proves
  unacceptable in practice.
- **Remaining limitations:** none beyond the owner decision above.

> **SUPERSEDED 2026-09-12 (fifth pass) as SW-027, mechanism REVISED.** A later independent reviewer
> (finding #5) identified a real gap in this entry's own "restore prior value" mechanism: it is
> correct for a FIRST calibration (prior value was already false, restoring is a no-op) but wrong
> for a RE-calibration of an already-valid unit, since `MotorHAL_setFluxOffsetRad()`/
> `ConfigStore_setPolePairs()`/`setFluxOffsetRad()` apply the NEW values live and unconditionally
> BEFORE the save is even attempted — restoring `calibration_valid` to its prior `true` on a
> subsequent save failure would vouch for a persisted record that no longer matches what's actually
> live (and the OLD record may itself no longer exist in flash if the erase already ran). See
> **SW-027** below for the corrected disposition (unconditional invalidation, no restore). This
> entry is left intact for history per this log's append-only convention — do not read the "restore
> prior value" mechanism above as current.

---

## SW-021 — Current-offset calibration accepted any result unconditionally (finding F)

- **Status:** FIXED
- **Severity:** High / **Confidence:** 92%
- **Files/lines:** `Core/Inc/current_sense.h`/`Core/Src/current_sense.c`
  (`CurrentSense_calibrateOffset()`), `Core/Inc/motor_hal.h`/`Core/Src/motor_hal.c`
  (`MotorHAL_calibrateCurrentOffsets()`), `Core/Src/foc_controller.c` (call-site check).
- **Trigger/execution path:** `CurrentSense_calibrateOffset()` averaged 10 raw ADC injected
  samples per channel with no validity checking at all, and had no return value.
  `MotorHAL_calibrateCurrentOffsets()` set `s_current_offsets_valid = 1U` unconditionally,
  regardless of whether the underlying samples meant anything.
- **Impact:** a stuck/frozen ADC, an open/shorted input, or a saturated front end could all
  silently produce and persist (for the session) a bogus zero-current offset, which the current
  control loop would then treat as valid from its very first tick.
- **Independent solution considered vs. supplied recommendation:** the reviewer's own follow-up
  message explicitly cautioned against my first draft's "reject if all 10 samples are identical"
  check — a legitimately stable, low-noise ADC reading could produce identical values, making that
  a false-positive risk. Agreed and replaced it: rather than inferring liveness from the sample
  VALUE, the fix proves the injected pipeline actually ran by clearing each ADC's
  injected-sequence-complete flag (`ADC_FLAG_JEOS`) immediately before each existing 10ms delay
  and confirming it became set again afterward — a direct, structural liveness proof with zero
  invented tolerance. Rail detection (0 or 4095, the ADC's own 12-bit numeric bounds) was kept
  as-is, per the reviewer's explicit agreement that it's a reasonable structural check. No
  cross-channel similarity check and no noise/variance/repeatability tolerance were added, per the
  reviewer's explicit instruction not to invent them.
- **Selected implementation:** `CurrentSense_calibrateOffset()` now returns `uint8_t` (1=success);
  rejects any sample pinned at the ADC rails; rejects if either ADC's `JEOS` flag didn't set during
  the sample's delay window. `MotorHAL_calibrateCurrentOffsets()` clears
  `MotorHAL_areCurrentOffsetsValid()`'s backing flag BEFORE attempting (so a failed recalibration
  cannot retain an earlier successful attempt's readiness) and only sets it true on confirmed
  success; returns the result. `runCalibrationSequence()` checks this result and treats a failure
  as `cal_failed` (existing handling path — restores prior flux offset, sets
  `ERROR_CALIBRATION_ERROR`, returns to `MODE_IDLE`).
- **Verification performed:** clean build. `tests/test_pure_logic.c`'s new
  `test_current_offset_rail_check()` mirrors the rail-rejection boundary logic (characterization
  test; the `JEOS`-flag liveness proof is HAL-register-level and not mirrored in the host test
  since it has no meaningful pure-logic equivalent).
- **Remaining limitations:** a real noise/repeatability/practical-offset-window tolerance needs
  bench data — logged as HW-010. Cross-channel similarity was explicitly NOT implemented, per the
  reviewer's instruction that legitimate analog channels can differ.

---

## SW-022 — CAN RX failures unreported; redundant notification re-arm; no FIFO drain (finding H)

- **Status:** FIXED
- **Severity:** Medium / **Confidence:** 96%
- **Files/lines:** `Core/Src/main.c` (`HAL_FDCAN_RxFifo0Callback()`).
- **Trigger/execution path (3 sub-findings):**
  1. `HAL_FDCAN_GetRxMessage()` failure returned silently with no error reported (the return value
     WAS checked to decide whether to proceed — see SW-013's own entry — but the failure branch
     didn't report anything).
  2. The callback re-armed `FDCAN_IT_RX_FIFO0_NEW_MESSAGE` via `HAL_FDCAN_ActivateNotification()`
     at the end of every invocation, with this project's own comment noting it was "NOT
     bench-verified... flagged for verification."
  3. No handling existed for multiple messages queuing in Rx FIFO 0 before one interrupt got
     serviced.
- **Independent verification (resolves sub-finding 2 conclusively):** traced
  `Drivers/STM32G4xx_HAL_Driver/Src/stm32g4xx_hal_fdcan.c` directly.
  `HAL_FDCAN_ActivateNotification()` sets the IE enable bit via `__HAL_FDCAN_ENABLE_IT()` (a
  persistent enable, confirmed by reading its full body). `HAL_FDCAN_IRQHandler()` only clears the
  IR status flag (`__HAL_FDCAN_CLEAR_FLAG`) before dispatching to this callback — it never touches
  the IE enable bit. This conclusively confirms the notification is NOT one-shot; the re-arm call
  was dead weight (re-setting an already-set bit), not a latent requirement.
- **Independent solution considered vs. supplied recommendation:** the reviewer asked whether one
  callback invocation can encounter multiple queued FIFO entries and whether the HAL reliably
  retriggers until drained — this specific question (the FDCAN/M_CAN peripheral's exact `RF0N`
  status-bit edge-vs-level semantics) could NOT be conclusively resolved from the HAL driver's C
  source alone (that behavior lives in the peripheral's own hardware architecture, not the driver
  code). Rather than guess, added a bounded drain loop using `HAL_FDCAN_GetRxFifoFillLevel()`
  (confirmed present, `stm32g4xx_hal_fdcan.h:1224`) — correct and safe regardless of which
  interpretation is true, bounded both by the FIFO's own physical depth (fill level strictly
  decreases each iteration) and an explicit iteration cap as defense-in-depth.
- **Selected implementation:** the whole per-message body now runs inside a bounded
  `for (... drained < 8 && HAL_FDCAN_GetRxFifoFillLevel(...) > 0 ...)` loop.
  `HAL_FDCAN_GetRxMessage()` failure now calls `CANDispatch_reportRxFormatFault()` (the existing
  SW-013 setter) and `break`s (stops draining — a GetRxMessage failure may mean the FIFO's own
  state is inconsistent, so continuing is not assumed safe). A format-fault frame (SW-013's
  existing check) now `continue`s instead of `return`s, since that's a fault in one frame, not the
  FIFO. The re-arm call is removed; the comment is corrected to record the verified fact.
- **Verification performed:** clean build. The `RF0N` edge-vs-level question remains explicitly
  unresolved from source — the drain loop is deliberately safe either way, not dependent on the
  answer. Not bench-tested (no CAN traffic in this environment) — logged as HW-011.
- **Remaining limitations:** the drain loop's behavior under real burst CAN traffic (does it ever
  hit the 8-iteration cap in practice?) is not bench-verified.

---

## Build and static-verification results (second pass, findings A-I)

`cmake --preset Debug` (fresh reconfigure) then `cmake --build --preset Debug --clean-first` —
46/46 objects, zero warnings, zero errors, link succeeds. `tests/test_pure_logic.c` (MSVC `cl.exe`,
`/W4`) — 39/39 characterization tests pass, zero warnings. See `docs/decisions.md` for the
corresponding decision entry.

## Remaining software limitations (second pass)

- SW-016's new `BusVoltage_Result`/error-reporting choice (reuse `ERROR_GENERAL` vs. a new
  dedicated bit) and whether to rate-limit bus-voltage acquisition are both open questions posed
  to the reviewer with no response received before implementation — defaulted conservatively (see
  SW-016's own entry).
- SW-019's `ERROR_POWERSTAGE_ERROR` latching policy is an explicit, undecided Owner question.
- SW-020's rollback-vs-two-flag tradeoff is an explicit, undecided Owner question.
- SW-022's FDCAN `RF0N` status-bit edge-vs-level semantics could not be conclusively resolved from
  the HAL driver source alone (the peripheral's own hardware architecture would need to be
  consulted) — the drain loop is deliberately safe either way, so this does not block the fix, but
  the underlying question remains open.
- Do not claim hardware validation from a clean build or passing host tests — none of the fixes in
  this pass have been exercised on real hardware.

---

# Third independent verification pass (2026-09-12, findings 1-8, post commit 2040f10)

## SW-023 — Voltage applied to the motor after current-offset calibration fails (finding 1)

- **Status:** FIXED
- **Severity:** Critical / **Confidence:** 99%
- **Files/lines:** `Core/Src/foc_controller.c` (`runCalibrationSequence()`, the initial-voltage-apply
  guard and the voltage-ramp `while` loop).
- **Trigger/execution path:** `cal_failed` is set when `MotorHAL_calibrateCurrentOffsets()` fails.
  The initial `openLoopSetAngleVoltage()` call was guarded only by `if (!cal_aborted)`, and the
  voltage-ramp `while` loop only by `!cal_aborted && phase_current < FOC_CAL_TARGET_CURRENT_A` —
  neither checked `cal_failed`. `cal_failed` was only actually consulted ~100 lines later, at the
  function's final cleanup branches, by which point the entire open-loop voltage ramp had already
  run using a current-offset calibration already known to be bad.
- **Independent solution considered vs. supplied recommendation:** the reviewer's recommendation
  ("every subsequent energizing stage must require both `!cal_failed` and `!cal_aborted`") was
  independently verified against the actual guard sites and adopted directly — the smallest correct
  fix, no alternative considered (this is a straightforward missing-condition bug, not a design
  question).
- **Selected implementation:** both guards now include `&& !cal_failed`.
- **Verification performed:** clean build.
  `tests/test_pure_logic.c`'s new `test_calibration_failed_blocks_energizing()` mirrors the
  corrected guard logic, including a case demonstrating the old guard would have allowed energizing.
- **Remaining limitations:** none.

---

## SW-024 — Flash operation / CAN mode-change check-then-act race (finding 2)

- **Status:** FIXED
- **Severity:** Critical / **Confidence:** 98%
- **Files/lines:** `Core/Inc/mode_state_machine.h`/`Core/Src/mode_state_machine.c`
  (`ModeStateMachine_beginFlashOp()`/`endFlashOp()`, new; `ModeStateMachine_setMode()`'s two
  energizing branches), `Core/Src/config_store.c` (`CANDispatch_onFlashStoreRequested()`/
  `onFlashLoadRequested()`).
- **Trigger/execution path:** the flash hooks checked `ModeStateMachine_isEnergized()` (a plain,
  unprotected read) and then proceeded straight into the flash operation. Nothing prevented a host
  NMT frame requesting an energized mode from being processed directly in the FDCAN ISR (per
  `can_dispatch.h`'s documented "dispatch runs directly in the FDCAN ISR" contract) in the window
  between that check and the flash operation actually starting.
- **Independent solution considered vs. supplied recommendation:** the reviewer's recommendation
  ("atomically acquire a flash/configuration-operation inhibit while checking readiness... keep
  interrupts enabled during the lengthy operation; protect only the short state transitions") was
  independently verified as implementable with this codebase's existing PRIMASK-critical-section
  idiom (`ModeStateMachine_setErrorBits()`/`setMode()` already use exactly this pattern) and adopted
  directly.
- **Selected implementation:** `ModeStateMachine_beginFlashOp()` atomically checks
  (`!s_flash_op_in_progress && !ModeStateMachine_isEnergized()`) and reserves under a brief PRIMASK
  section; `ModeStateMachine_endFlashOp()` clears it, also PRIMASK-protected. The flash hooks call
  `beginFlashOp()` instead of the bare `isEnergized()` check, report `ERROR_FLASH_FAULT` on refusal
  (existing bit, doc comment extended), and call `endFlashOp()` on every return path.
  `ModeStateMachine_setMode()`'s `MODE_CALIBRATION` and closed-loop/override-group branches now also
  refuse entry (`ERROR_NOT_READY`) while `s_flash_op_in_progress` is set, closing the race from the
  other direction. The actual flash erase/program is NOT wrapped in a critical section — only the
  brief flag set/clear is atomic.
- **Verification performed:** clean build. Not bench-tested (no way to reproduce true FDCAN-ISR/
  main-loop interleaving timing on this host) — logged as a hardware-validation item.
- **Remaining limitations:** the actual worst-case timing of the race window (how many CPU cycles
  between the old check and the flash operation actually starting) was not measured — the fix
  removes the race structurally rather than narrowing a timing window, so this doesn't block the
  fix, but bench confirmation that a mode-change CAN frame sent at the worst possible instant is
  correctly refused is still open.

---

## SW-025 — Frozen encoder sample re-reads as "fresh" after a full DWT wrap (finding 3)

- **Status:** FIXED (scoped to `FocController_tick()`'s per-tick output gate — see below)
- **Severity:** High / **Confidence:** 99%
- **Files/lines:** `Core/Inc/motor_hal.h`/`Core/Src/motor_hal.c`
  (`MotorHAL_FreshnessTracker`/`MotorHAL_checkFreshnessTracked()`, new), `Core/Src/foc_controller.c`
  (`FocController_tick()`'s `encoder_ready` computation).
- **Trigger/execution path:** `MotorHAL_isSampleFresh()`'s plain `now - sample` wrap-safe
  subtraction is periodic by construction: if a sample stops advancing entirely for longer than one
  full DWT wrap (~26.8s at this MCU's 160MHz core clock), the computed age wraps back into the
  "fresh" range even though the sample never changed. Confirmed the specific precondition is
  reachable: `as5600.c`'s `AS5600_update()` sets `dev->fault=1` and returns early WITHOUT touching
  `raw_angle`/`raw_angle_tick_cycles` when the RAW_ANGLE I2C read itself fails — so a sustained I2C
  failure freezes the timestamp while `MotorHAL_isEncoderHealthy()` would... (note: in that specific
  sub-case `fault` is also correctly `1` every call, so `encoder_healthy` already blocks it; the
  narrower, real trigger is `MotorHAL_pollEncoder()` not being called at all for 26.8+ continuous
  seconds while the last transaction before the stall had succeeded, leaving `fault=0` latched from
  that last success).
- **Independent solution considered vs. supplied recommendation:** the reviewer offered two
  designs — a sample-generation counter plus retained stale state, or an appropriately-maintained
  extended (>32-bit) timebase. Investigated the extended-timebase option first: it would require
  either threading a wrap-tracking epoch from `motor_hal.c` back into `as5600.c`'s own sample
  capture (reintroducing the exact `motor_hal.c`<->`as5600.c` circular dependency this codebase's
  existing `MotorHAL_getCycleCount()` doc comment says was deliberately avoided), or maintaining two
  independent, unsynchronized 32-bit DWT readers whose epochs can't be safely correlated. Rejected
  as disproportionate engineering for the narrowness of the trigger condition. Implemented the
  change-detection/generation-counter design instead, using bit-exact equality on the existing
  `tick_cycles` sample timestamp (the same technique `runCalibrationSequence()`'s own
  `pollEncoderAndCheckFresh()` already uses) combined with a SATURATING (never-wrapping) call
  counter — safe to re-evaluate indefinitely, including across an arbitrarily long stall.
- **Selected implementation:** `MotorHAL_checkFreshnessTracked()` (motor_hal.c) — pure, host-testable
  function operating on a small per-caller `MotorHAL_FreshnessTracker` struct. Applied ONLY at
  `FocController_tick()`'s `encoder_ready` computation, since that call runs at a reliable, known
  10kHz TIM1-ISR cadence (`MOTOR_HAL_ENCODER_MAX_STALE_TICKS` = 100 calls ≈ the existing 10ms
  budget) — a natural fit for a call-counted saturating tracker.
  `mode_state_machine.c`'s one-shot mode-ENTRY readiness gate deliberately keeps the plain
  `MotorHAL_isSampleFresh()` age check — it is a single evaluation at a transition decision, not a
  sustained re-evaluated loop, and even if that one evaluation were ever fooled by the exact 26.8s
  boundary, `FocController_tick()`'s now-latched tracker still refuses to drive real output every
  subsequent tick regardless of what mode was entered.
- **Verification performed:** clean build. `tests/test_pure_logic.c`'s new
  `test_encoder_freshness_tracker()` exercises the tracker directly, including a bug-reproduction
  case simulating an arbitrarily long run of unchanged samples (far more calls than a wrap would
  take) and confirming the tracker never reports fresh again, unlike a plain age check.
- **Remaining limitations:** `mode_state_machine.c`'s one-shot entry gate retains the theoretical
  (extremely narrow) periodicity limitation described above — deliberately not fitted with the same
  tracker, per the reasoning above. Not bench-tested (requires an artificially sustained ~27s I2C
  stall to reproduce) — logged as a hardware-validation item.

---

## SW-026 — Bus-voltage acquisition failure ignored by every caller (finding 4)

- **Status:** FIXED
- **Severity:** High / **Confidence:** 99%
- **Files/lines:** `Core/Inc/bus_voltage.h`/`Core/Src/bus_voltage.c`
  (`BusVoltage_getLastSampleTickCycles()`, new), `Core/Inc/motor_hal.h`/`Core/Src/motor_hal.c`
  (`BUS_VOLTAGE_MAX_SAMPLE_AGE_MS`, `MotorHAL_getBusVoltageMaxSampleAgeCycles()`,
  `MotorHAL_isBusVoltageFresh()`, new), `Core/Src/foc_controller.c` (`FocController_tick()`'s output
  gate; `runCalibrationSequence()`'s voltage-ramp loop).
- **Trigger/execution path:** every `MotorHAL_serviceBusVoltage()` call site (three in
  `foc_controller.c`, one in `main.c`) discarded its `uint8_t` return. `BusVoltage_read()` silently
  holds the last successfully-latched value forever on a persistent acquisition failure, with no
  consumer able to tell "fresh" apart from "stale-but-real."
- **Independent solution considered vs. supplied recommendation:** the reviewer asked for the cached
  voltage to have "explicit validity and age," calibration to require successful acquisition, ramp
  failures to be handled, and runtime control's response to invalid v_bus to be defined —
  explicitly noting this is implementable independently of the still-OPEN physical
  over/undervoltage threshold decision (D-2026-09-10-03, untouched by this fix). Reused the exact
  freshness pattern already accepted for the encoder (`MotorHAL_isSampleFresh()` + a named,
  documented, revisable software liveness budget) rather than inventing a new policy — this is a
  "don't act on data you know is stale" correctness property, the same category as the existing
  encoder/current-offset checks, not a new fault-philosophy decision.
- **Selected implementation:** `bus_voltage.c` stamps a DWT cycle timestamp on every
  `BUSVOLTAGE_RESULT_OK` measurement; `MotorHAL_isBusVoltageFresh()` composes it with
  `MotorHAL_isSampleFresh()` against a new `BUS_VOLTAGE_MAX_SAMPLE_AGE_MS` (50ms — wider than the
  encoder's 10ms, since bus voltage moves far more slowly). `FocController_tick()`'s commutated-mode
  output gate now also commands neutral duty when `!MotorHAL_isBusVoltageFresh()` (previously
  gated only on encoder readiness). `runCalibrationSequence()`'s voltage-ramp loop now treats a
  failed `MotorHAL_serviceBusVoltage()` as `cal_failed` (matches the existing pattern for a
  detected-bad current-offset/encoder sample mid-sequence).
- **Verification performed:** clean build. `tests/test_pure_logic.c`'s new
  `test_bus_voltage_freshness_gate()` mirrors the composition logic (characterization test).
- **Remaining limitations:** `BUS_VOLTAGE_MAX_SAMPLE_AGE_MS`'s 50ms value is a provisional software
  liveness budget, not bench-tuned — logged as a hardware-validation item. This freshness gate
  inherits, in principle, the same narrow SW-025 periodicity limitation (not fitted with SW-025's
  saturating tracker at this call site — see `MotorHAL_isBusVoltageFresh()`'s own doc comment for
  why that wasn't judged necessary here).

---

## SW-027 — Calibration rollback restores the flag but not the underlying persisted state (finding 5, supersedes SW-020's "restore prior value" mechanism)

- **Status:** FIXED (revises SW-020 — see the note added to SW-020 above)
- **Severity:** High / **Confidence:** 99%
- **Files/lines:** `Core/Src/foc_controller.c` (`runCalibrationSequence()`'s save-failure handling).
- **Trigger/execution path:** on a RE-calibration of an already-valid unit,
  `MotorHAL_setFluxOffsetRad()`/`ConfigStore_setPolePairs()`/`setFluxOffsetRad()` apply the NEW,
  just-computed values live and unconditionally, BEFORE `ConfigStore_save()` is even attempted. If
  the save then fails, SW-020's mechanism restored `calibration_valid` to its prior value (`true`,
  since this was a re-calibration of an already-good unit) — vouching for a "persisted, trustworthy"
  calibration when the actually-live data is the NEW, unpersisted value, which may not match either
  the old OR the new flash record (if the page erase already ran before the program loop failed,
  the OLD record may not even still exist).
- **Independent solution considered vs. supplied recommendation:** the reviewer's own note
  ("restoring only the Boolean is insufficient... establish whether the record still exists in
  flash") was investigated directly: proving the old flash record is still intact after a partial
  program failure would require re-reading and re-validating the page's actual current contents at
  runtime (there is no cheap way to know, from software state alone, exactly how far the erase/
  program sequence got before failing). Considered restoring the complete configuration (both the
  flag AND the live `MotorHAL`/`s_config` values) to the prior calibration — rejected as unable to
  honestly guarantee the "prior" flash record is actually still there to fall back to, for the same
  reason. Selected the safe simplification instead: unconditional invalidation, which can never
  falsely claim a persisted calibration, regardless of what actually happened to the flash page.
- **Selected implementation:** removed the `prior_calibration_valid` capture/restore entirely. On
  `ConfigStore_save() != HAL_OK`, `ConfigStore_setCalibrationValid(0U)` is called unconditionally
  (not a restore), and `ERROR_CALIBRATION_ERROR` is set as before. The live `MotorHAL`/`s_config`
  values remain applied for the rest of this session (still this sequence's best estimate) — they
  just no longer authorize closed-loop entry until a save actually succeeds.
- **Verification performed:** clean build. `tests/test_pure_logic.c`'s
  `test_calibration_valid_no_restore_on_save_failure()` (renamed/updated from the prior
  `test_calibration_valid_rollback()`) asserts `calibration_valid` is `0` after any save failure
  regardless of the prior value, including the exact finding-5 case (already-valid unit, re-cal save
  fails) that SW-020's old test asserted the opposite of.
- **Remaining limitations:** none — this strictly tightens (never loosens) SW-020's prior
  disposition. The Owner decision SW-020 flagged (should closed-loop operation ever be allowed after
  a flash persistence failure, i.e. a two-flag session-valid/persisted-valid design) remains equally
  open here, unaffected by this fix.

---

## SW-028 — Voltage-to-duty conversion halved the requested phase-voltage difference (finding 6)

- **Status:** FIXED
- **Severity:** Medium / **Confidence:** 98%
- **Files/lines:** `Core/Src/foc_controller.c` (`applyPhaseVoltages()`).
- **Trigger/execution path:** `duty = 0.5f * ((v / v_bus) + 1.f)` gives
  `v_bus*(duty_a-duty_b) = 0.5*(v_a-v_b)`, not `(v_a-v_b)` — verified algebraically and by direct
  numeric example (the reviewer's own +4V/-2V on a 24V bus: implemented duties 0.5833/0.4583,
  actual 3V difference against a requested 6V).
- **Independent verification vs. supplied recommendation:** the reviewer's suggested corrected
  formula (`0.5f + phase_voltage/v_bus`) was checked against `reference/BHL_Recoil/powerstage.c`
  before accepting: `PowerStage_setOutputVoltage()` (lines 79-81) uses the exact SAME `0.5*(v/vbus+1)`
  formula this codebase ported — so the "bug" is a byte-for-byte match to BHL's own reference
  implementation, not a porting error introduced by this codebase. Investigated whether BHL's
  overall chain might use a different, internally-consistent convention (e.g. a scaled inverse-Clarke
  that would make the two halves cancel) — BHL's own `FOC_invClarkSVPWM()` implementation body is
  not present in this repo's `reference/BHL_Recoil/` copy (only the header), so this could not be
  conclusively resolved either way for BHL's own code. What COULD be conclusively verified: THIS
  codebase's own `foc_math.c` `FOC_invClarkSVPWM()` is a unity-gain inverse Clarke (no extra scale
  factor), and `CurrentController`'s `v_limit = v_bus/sqrt(3)` linear-SVPWM ceiling assumes unity
  gain end-to-end — so regardless of what BHL's own (unavailable) implementation does, THIS
  codebase's own chain is only internally consistent with the corrected formula. Adopted the
  reviewer's suggested formula.
- **Selected implementation:** `duty_a = 0.5f + (v_a / v_bus);` (and b/c), matching the
  `v_bus*(duty_a-duty_b) == v_a-v_b` invariant.
- **Verification performed:** clean build. `tests/test_pure_logic.c`'s new
  `test_duty_conversion_invariant()` asserts the invariant holds for the corrected formula and
  includes a bug-reproduction case showing the old formula delivers exactly half the requested
  difference for the reviewer's own cited example.
- **Remaining limitations:** this is a scale-factor correction only — no gain retuning was performed
  on `CurrentController`'s or `PositionController`'s existing (already-flagged-as-conservative,
  not-bench-tuned) gains, which were tuned/chosen against the OLD (half-scale) output relationship.
  Effective loop gain roughly doubles with this fix; bench retuning is required before real use —
  logged as a hardware-validation item.

---

## SW-029 — Unhealthy/stale encoder sample reached PositionController's internal state before output suppression (finding 7)

- **Status:** FIXED
- **Severity:** High / **Confidence:** 97%
- **Files/lines:** `Core/Src/foc_controller.c` (`FocController_tick()`'s decimated
  position/velocity/torque block).
- **Trigger/execution path:** `encoder_ready` was computed at the top of `FocController_tick()`, but
  `PositionController_update()` (multi-turn unwrap `n_rotations`, velocity finite-difference,
  velocity integrator) ran unconditionally inside the decimation block, well before the
  `is_commutated_mode && !encoder_ready` output gate further down. Confirmed via `as5600.c` that a
  fresh-but-unhealthy sample is a real, reachable case: `AS5600_update()` commits a genuinely new
  `raw_angle`/`raw_angle_tick_cycles` even when the separate STATUS read fails (`fault=1`), since
  both reads happen independently and the atomic commit block writes all four fields together
  regardless of which one is fresh vs. stale this call.
- **Independent solution considered vs. supplied recommendation:** the reviewer asked to "gate
  estimator/control-state updates on valid feedback, not just final PWM output" and to "define
  recovery behavior." Considered feeding a substitute/held angle into `PositionController_update()`
  on an unhealthy tick vs. skipping the call entirely — skipping is simpler and exactly matches this
  codebase's own existing zero-order-hold convention (already used for `v_bus`/`theta_e` elsewhere)
  without adding a new "synthetic input" concept. Considered an explicit multi-turn "reseed" step on
  recovery — not implemented: skipping the update (rather than still calling it with a frozen angle)
  already leaves `prev_mech_angle_rad` at the last-known-good value, so the delta computed at the
  next good sample correctly reflects the full elapsed gap; an explicit reseed would only be needed
  to solve the (inherent, pre-existing, not introduced by this fix) "dropout longer than half a
  revolution" ambiguity, which no software fix can resolve without an absolute multi-turn sensor
  this board doesn't have.
- **Selected implementation:** the whole decimated block (position/velocity update, the
  `s_position_loop_prev_sample_tick_cycles` bookkeeping, and the torque-filter update) is now gated
  on `encoder_ready` (the same flag the final output gate already uses, now also incorporating the
  SW-025 freshness tracker) — skip-and-hold on an unhealthy/stale tick.
- **Verification performed:** clean build. Not separately unit-tested (the gating logic itself is a
  simple `if` around already-tested production functions, not new pure logic worth extracting) —
  covered by the existing full-firmware build/link check.
- **Remaining limitations:** a dropout spanning more than roughly half a mechanical revolution can
  still mis-resolve the multi-turn-unwrap direction at recovery — an inherent limitation of any
  delta-based multi-turn tracker without an absolute reference, not introduced or worsened by this
  fix (the pre-existing code had the identical exposure for any ordinary polling gap, health-related
  or not). Logged as a hardware-validation item.

---

## SW-030 — ADC regular-group recovery failure indistinguishable from an ordinary timeout (finding 8)

- **Status:** FIXED (diagnostic distinction only — see Remaining limitations)
- **Severity:** Medium / **Confidence:** 99%
- **Files/lines:** `Core/Inc/bus_voltage.h` (`BusVoltage_Result`), `Core/Src/bus_voltage.c`
  (`BusVoltage_service()`'s timeout branch).
- **Trigger/execution path:** `(void)ADC_ConversionStop(s_hadc1, ADC_REGULAR_GROUP)` discarded its
  return. If that recovery itself fails (`ADSTART` likely still set), every subsequent
  `BusVoltage_service()` call's `HAL_ADC_Start()` returns `HAL_BUSY` → `BUSVOLTAGE_RESULT_START_FAILED`
  indefinitely, with no escalation and no way for a log/caller to distinguish "ordinary timeout,
  cleanly recovered" from "recovery itself failed."
- **Independent solution considered vs. supplied recommendation:** the reviewer asked to "check
  recovery status, distinguish recovery failure from polling timeout, invalidate voltage feedback,
  and establish a bounded retry or fault path." The "invalidate voltage feedback" half is already
  delivered by SW-026's new `MotorHAL_isBusVoltageFresh()` gate (a stuck regular group means no
  future `BUSVOLTAGE_RESULT_OK`, so the freshness timestamp stops advancing and the gate correctly
  suppresses commutated output). Considered an escalated recovery path (e.g. full ADC peripheral
  re-init via `HAL_ADC_DeInit()`/`HAL_ADC_Init()`) — rejected as disproportionate without a
  demonstrated real-world trigger for `ADC_ConversionStop()` itself failing (its own HAL
  implementation already has a bounded timeout and is the HAL's own vetted regular-group recovery
  primitive), and re-initializing a peripheral shared with `current_sense.c`'s injected-group phase-
  current sampling is exactly the kind of cross-cutting change this pass's fixes have been careful
  to avoid without a concrete need.
- **Selected implementation:** added `BUSVOLTAGE_RESULT_RECOVERY_FAILED` to `BusVoltage_Result`.
  `BusVoltage_service()`'s timeout branch now checks `ADC_ConversionStop()`'s return and reports the
  new value on failure instead of folding it into `BUSVOLTAGE_RESULT_TIMEOUT`. Both values are still
  failures from `MotorHAL_serviceBusVoltage()`'s point of view (`result != BUSVOLTAGE_RESULT_OK`) —
  no caller-visible control-flow change beyond the more precise diagnostic value.
- **Verification performed:** clean build.
- **Remaining limitations:** the underlying indefinite-`START_FAILED` state, if
  `ADC_ConversionStop()`'s own recovery genuinely fails, is not resolved by this fix (no escalated
  recovery was added) — bounded in practice only by SW-026's freshness gate suppressing output, not
  by restoring ADC1's regular-group function. Logged as a hardware-validation item (HW-012 below).

---

## SW-031 — `MODE_DAMPING` bypassed the flash-operation inhibit added by SW-024

- **Status:** FIXED
- **Severity:** High / **Confidence:** 99%
- **Files/lines:** `Core/Src/mode_state_machine.c` (`ModeStateMachine_setMode()`'s `MODE_DAMPING`
  case).
- **Trigger/execution path:** SW-024 added an `s_flash_op_in_progress` check to the `MODE_CALIBRATION`
  case and to the closed-loop/override group's readiness gate, but missed the third and only other
  site in this function that calls `MotorHAL_enablePWM()`: `MODE_DAMPING`. A CAN-requested
  `MODE_DAMPING` transition arriving while a flash operation was reserved (reachable, since
  `ModeStateMachine_beginFlashOp()` only requires `!ModeStateMachine_isEnergized()`, i.e. starting
  from `MODE_IDLE`/`MODE_DISABLED`/`MODE_DEBUG`) would still enable PWM, violating the "outputs stay
  disabled throughout a flash op" guarantee SW-024 was meant to establish.
- **Independent verification:** confirmed directly against source — the `MODE_DAMPING` case's
  `MotorHAL_enablePWM()` call had no such check, unlike the other two sites. Also confirmed the
  reviewer's implicit safety question: a genuine watchdog-triggered `MODE_DAMPING` (the
  `HAL_TIM_PeriodElapsedCallback` TIM2 branch) can never race this, since it only fires while
  already energized — a state `beginFlashOp()` itself already refuses to reserve against. So the
  fix cannot make the true safety-fallback path (watchdog timeout while actually spinning) any less
  reachable.
- **Selected implementation:** added the identical `if (s_flash_op_in_progress) { s_mode =
  MODE_IDLE; ModeStateMachine_setErrorBits(ERROR_NOT_READY); goto critical_section_exit; }` check
  used by the other two sites, placed AFTER the existing allowed-source-mode gate (not before), so a
  request from a genuinely illegal source mode still reports `ERROR_INVALID_MODE`, not
  `ERROR_NOT_READY` — the flash-op refusal only applies to an otherwise-legal transition. No shared
  helper function was introduced (the reviewer's "prefer a shared authorization check" suggestion):
  each of the 3 enable sites `goto`s a label in the enclosing function on refusal, which a called
  helper function cannot do, and each site's exact response already differs slightly (e.g. this
  site's check must run inside the allowed-transition branch, not before it) — instead, each site
  now carries an explicit comment cross-referencing the other two, so a future 4th enable site is
  harder to add without noticing the pattern.
- **Verification performed:** clean incremental build (2/2 objects rebuilt, zero warnings). No new
  host-testable pure logic was extracted — this is a single added `if` guarding an existing,
  already-tested production code path, not new algorithmic logic.
- **Remaining limitations:** same as SW-024 — not bench-verified against real FDCAN-ISR timing.

---

## SW-032 — Calibration's own flash save did not acquire the SW-024 flash-op reservation

- **Status:** FIXED
- **Severity:** Critical / **Confidence:** 98%
- **Files/lines:** `Core/Inc/mode_state_machine.h`/`Core/Src/mode_state_machine.c`
  (`ModeStateMachine_completeCalibrationAndReserveFlash()`, new), `Core/Src/foc_controller.c`
  (`runCalibrationSequence()`'s success-path tail).
- **Trigger/execution path:** SW-024 gave CAN-triggered flash requests an atomic reservation
  (`ModeStateMachine_beginFlashOp()`), but `runCalibrationSequence()`'s own end-of-sequence
  `ConfigStore_save()` call — the original motivating case for disabling PWM before a flash write in
  the first place (SW-006/SW-019) — never used it, and couldn't: `beginFlashOp()` requires
  `!ModeStateMachine_isEnergized()`, which `MODE_CALIBRATION` itself always fails. Nothing between
  the sweep's last `calibrationAborted()` check and the disable-PWM-then-save tail re-verifies the
  mode hasn't changed, and nothing blocked a racing CAN mode-change request from re-enabling PWM in
  that window. Since `MODE_CALIBRATION` is not an allowed source mode for `MODE_DAMPING` or the
  closed-loop group, a SINGLE racing request there only forces `s_mode` to `MODE_IDLE` (the
  illegal-transition branch, no PWM enable) — but a SECOND request immediately following, now
  legally entering from the resulting `MODE_IDLE`, would successfully enable PWM with nothing to
  stop it, before or during the flash erase/program that follows.
- **Independent solution considered vs. supplied recommendation:** the reviewer's recommendation
  ("make calibration completion atomically transition into a state that owns the flash reservation
  and prohibits all PWM enablement... use that reservation for every persistence path, with release
  on every exit") was verified against the actual constraint that blocked a direct
  `ModeStateMachine_beginFlashOp()` call here (the `!isEnergized()` precondition) and implemented as
  a new, purpose-built atomic function rather than relaxing `beginFlashOp()`'s own precondition
  (which exists specifically to make the CAN-triggered case simple and would weaken that guarantee
  for no benefit here). Considered re-checking staleness earlier in the tail (e.g. right after the
  live `MotorHAL_setFluxOffsetRad()` calls) — unnecessary: those earlier calls have no PWM/mode side
  effects, so a race there is harmless regardless (see the new function's own doc comment,
  mode_state_machine.h, for the full reachability analysis of exactly where a race can and can't
  cause real harm).
- **Selected implementation:** `ModeStateMachine_completeCalibrationAndReserveFlash()` — one PRIMASK
  critical section that verifies `s_mode == MODE_CALIBRATION`, transitions to `MODE_IDLE`, and sets
  `s_flash_op_in_progress`, all as a single uninterruptible step (closing the gap a separate
  mode-set-then-reserve call pair would leave open). `runCalibrationSequence()` calls this
  immediately after confirming `MotorHAL_disablePWM()` succeeded; on failure (mode already changed),
  discards the computed flux offset and returns without touching mode/PWM further — identical
  handling to the existing `cal_aborted` path. `ModeStateMachine_endFlashOp()` now runs
  unconditionally after `ConfigStore_save()`, on both its success and failure branches. The tail's
  old trailing `ModeStateMachine_setMode(MODE_IDLE)` call is removed — mode is already `MODE_IDLE`,
  set atomically by the new function.
- **Verification performed:** clean incremental build (6 objects rebuilt via the header change,
  zero warnings). No new host-testable pure logic was extracted — this is cross-module ISR/main-loop
  concurrency behavior, not algorithmic logic expressible as a pure function.
- **Remaining limitations:** a residual, unavoidably narrow window remains between
  `MotorHAL_disablePWM()` returning and `ModeStateMachine_completeCalibrationAndReserveFlash()`
  acquiring the critical section (a few instructions, not held under PRIMASK together since
  `MotorHAL_disablePWM()` itself must not run inside a critical section — same reasoning as SW-015's
  removal of the bus-voltage PRIMASK section). Any race landing in that specific window is still
  safe: it's caught by the new function's own mode re-check immediately afterward, which correctly
  refuses to persist rather than fighting whatever transition already happened. Not bench-verified
  against real FDCAN-ISR timing — same category as SW-024.

---

## SW-033 — Bus-voltage freshness reaccepted a frozen reading after DWT counter wrap

- **Status:** FIXED
- **Severity:** High / **Confidence:** 99%
- **Files/lines:** `Core/Inc/motor_hal.h`/`Core/Src/motor_hal.c`
  (`MOTOR_HAL_BUS_VOLTAGE_MAX_STALE_TICKS`, `MotorHAL_getBusVoltageSampleTickCycles()`,
  `MotorHAL_hasBusVoltageEverBeenMeasured()`, new/changed), `Core/Inc/bus_voltage.h`/
  `Core/Src/bus_voltage.c` (`BusVoltage_hasEverSucceeded()`, new), `Core/Src/foc_controller.c`
  (`FocController_tick()`'s `bus_voltage_fresh` computation).
- **Trigger/execution path:** SW-026 gave bus voltage a freshness check, but built it on the same
  plain `now - sample` age arithmetic SW-025 had already proven periodic for the encoder (wraps back
  into the "fresh" range every ~26.8s at this MCU's 160MHz DWT clock). SW-026's own doc comment
  rationalized not fixing this by analogy to a full main-loop stall ("already accompanied by more
  visible symptoms") — WRONG: an ADC regular-group-specific failure (e.g. a stuck `ADSTART`, see
  SW-030) can persist indefinitely while the encoder poll, CAN dispatch, and everything else keep
  running completely normally. `ERROR_GENERAL` is set on every failed
  `MotorHAL_serviceBusVoltage()` call, but nothing treats that bit as output-inhibiting, so the
  periodicity bug was fully reachable in practice, not merely theoretical.
- **Independent solution considered vs. supplied recommendation:** the reviewer's recommendation
  ("give bus-voltage validity the same persistent-expiry protection as encoder feedback... track
  whether any successful sample exists, too") was verified against the actual SW-025 tracker design
  and adopted directly, plus the explicitly-called-out "any successful sample" gap. A subtlety
  required going beyond a literal copy of the encoder's mechanism: the encoder's tracker call is
  itself gated by `encoder_healthy &&` (short-circuiting during genuinely unhealthy ticks, which is
  safe since `encoder_ready` is already false either way), but the bus-voltage check had been called
  from INSIDE the output gate's own `is_commutated_mode && (...)` short-circuit — meaning the
  tracker was only ever invoked during commutated-mode ticks. Verified this would defeat the fix: a
  tracker that hasn't been called at all during an extended non-commutated stale period reports a
  false "first call is fresh" the instant a commutated mode is entered. Fixed by computing
  `bus_voltage_fresh` unconditionally, every tick, exactly where `encoder_ready` is computed,
  regardless of mode.
- **Selected implementation:** removed `MotorHAL_isBusVoltageFresh()`/
  `MotorHAL_getBusVoltageMaxSampleAgeCycles()`/`BUS_VOLTAGE_MAX_SAMPLE_AGE_MS` entirely (the SW-026
  plain-age-check trio). Added `MOTOR_HAL_BUS_VOLTAGE_MAX_STALE_TICKS` (500 calls at
  `FocController_tick()`'s nominal 10kHz cadence ≈ the old 50ms budget) and a plain
  `MotorHAL_getBusVoltageSampleTickCycles()` accessor; `FocController_tick()` now owns a static
  `MotorHAL_FreshnessTracker` for bus voltage, called unconditionally every tick via the same
  `MotorHAL_checkFreshnessTracked()` primitive SW-025 introduced for the encoder. Also added
  `BusVoltage_hasEverSucceeded()` (bus_voltage.c, a new latch separate from the tick-cycles field's
  own 0-at-boot sentinel) and `MotorHAL_hasBusVoltageEverBeenMeasured()`, ANDed in before the
  tracker call — safe to short-circuit on this specific condition (unlike `is_commutated_mode`)
  because it starts false and, once true, never becomes false again, so skipping the tracker call
  while it's false can never hide a real staleness transition.
- **Verification performed:** clean full rebuild (`--clean-first`, 46/46 objects, zero warnings).
  `tests/test_pure_logic.c`'s `test_bus_voltage_freshness_gate()` rewritten to mirror the new
  tracker + "ever measured" composition, including the boot-time case and a bug-reproduction case
  (an arbitrarily long run of unchanged samples, far exceeding what a DWT wrap would take, confirmed
  to stay stale rather than periodically flipping back to fresh).
- **Remaining limitations:** `MOTOR_HAL_BUS_VOLTAGE_MAX_STALE_TICKS`'s 500-call budget assumes
  `FocController_tick()`'s actual TIM1-driven cadence stays at its documented nominal 10kHz — not
  bench-verified. `mode_state_machine.c` has no comparable one-shot bus-voltage check to worry about
  (unlike the encoder, bus voltage was never checked at mode-entry time), so there is no analogous
  residual gap there.

---

## SW-034 — Calibration used unchecked/unrefreshed bus voltage at startup and throughout its sweep

- **Status:** FIXED
- **Severity:** High / **Confidence:** 99%
- **Files/lines:** `Core/Src/foc_controller.c` (`runCalibrationSequence()`: the initial
  bus-voltage wait loop, the initial-voltage-apply guard, and both sweep loops).
- **Trigger/execution path:** SW-026 added a checked `MotorHAL_serviceBusVoltage()` call to the
  voltage-RAMP loop only. Every OTHER acquisition in this function — the initial wait loop (both
  the pre-loop call and every retry inside it), the initial voltage application right after it, and
  every sample of BOTH 128-step sweeps — discarded the return entirely. Two distinct consequences:
  (1) `BusVoltage_read()`'s zero-order-hold behavior means a stale-but-cached reading from long
  before this attempt started could already read above `FOC_CAL_MIN_BUS_V`, letting the initial
  wait loop's `while` condition be false on its very first check — calibration could proceed,
  apply real open-loop voltage, and wait 500ms, all without this attempt ever having confirmed a
  single fresh, successful acquisition; (2) once the ramp loop exits, NEITHER sweep (nor the
  settling delays around them, ~2.3s total) ever calls `MotorHAL_serviceBusVoltage()` again —
  `fb.v_bus` stays frozen at whatever the ramp last fetched for the sweeps' entire duration, and
  `FocController_tick()`'s runtime bus-voltage-freshness gate (SW-026/SW-033) never applies to
  `MODE_CALIBRATION` in the first place (calibration's own voltage output runs through
  `openLoopSetAngleVoltage()`/`applyPhaseVoltages()` directly from main-loop context, not through
  the tick's output gate).
- **Independent solution considered vs. supplied recommendation:** the reviewer's recommendation
  ("require a successful voltage acquisition before initial voltage application. Refresh and
  validate voltage during both sweeps and energized settling periods, with bounded failure
  response") was verified against every acquisition site in this function and adopted directly,
  reusing the exact "check the boolean return, treat failure as `cal_failed`" pattern SW-023/SW-026
  already established for this same function's ramp loop — no new mechanism invented. For the
  initial wait loop specifically, considered failing immediately on the first acquisition failure
  vs. folding "acquisition failed" into the loop's existing bounded retry — chose the latter: a
  transient single-poll ADC hiccup shouldn't abort calibration outright when the loop is already
  built to retry for up to `FOC_CAL_BUS_WAIT_TIMEOUT_MS`, and a PERSISTENT failure for that whole
  window now correctly times out into the same existing `ERROR_CALIBRATION_ERROR`/`MODE_IDLE`
  response as a genuinely-too-low pack, rather than needing a new distinct failure path.
- **Selected implementation:** the initial wait loop now tracks `bus_voltage_ok` (this specific
  acquisition's own outcome) alongside `fb.v_bus`'s magnitude, gating both the loop and its
  post-loop failure check — a stale cached value can no longer bypass the loop without a fresh
  successful reading. The initial voltage-apply guard now itself calls
  `MotorHAL_serviceBusVoltage()` immediately before use (closing the ~100ms gap between the wait
  loop's last reading and this point, spent in the encoder-freshness check and current-offset
  calibration) and treats failure as `cal_failed`. Both sweep loops now refresh
  `MotorHAL_serviceBusVoltage()`/`MotorHAL_getFeedback()` at the top of every iteration, BEFORE that
  iteration's own `openLoopSetAngleVoltage()` call (so the just-refreshed value is used immediately,
  not merely benefiting the next iteration) — treated as `cal_failed` on failure, identical handling
  to the existing per-sample encoder-freshness re-check right below it. Every
  `MotorHAL_serviceBusVoltage()` call site in this function is now checked (verified by direct
  grep — 6 call sites, all checked).
- **Verification performed:** clean incremental build (1 object rebuilt, zero warnings). No new
  host-testable pure logic was extracted — this is sequencing/control-flow around an
  already-checked, already-tested boolean primitive (`MotorHAL_serviceBusVoltage()`'s return),
  not new algorithmic logic.
- **Remaining limitations:** none beyond MOTOR_HAL_BUS_VOLTAGE_MAX_STALE_TICKS's own SW-033/HW-013
  bench-tuning question, which is orthogonal to this fix (that budget governs the RUNTIME tick-based
  gate; this fix is about calibration's own main-loop-context acquisitions, which are checked
  directly rather than through that tracker). Not bench-verified against a real induced ADC
  acquisition failure mid-sweep.

---

## SW-035 — Encoder recovery still computed elapsed time across an arbitrarily long dropout

- **Status:** FIXED (velocity/integrator corruption) — one related question explicitly NOT decided,
  see Owner decision below
- **Severity:** High / **Confidence:** 98%
- **Files/lines:** `Core/Src/foc_controller.c` (`s_encoder_gap_since_last_position_update`, new
  static; `encoder_ready` computation; the decimated position-loop's `dt` computation).
- **Trigger/execution path:** SW-029 correctly gated `PositionController_update()` on
  `encoder_ready`, holding all of `PositionController`'s state at its last-known-good value during
  a dropout — but SW-029's own doc comment then made an unverified claim: "dt at the next good
  sample is still the real elapsed time across the whole gap (correct, not synthetically
  shortened)." This was WRONG. `s_position_loop_prev_sample_tick_cycles` being frozen during the
  gap does not make the subsequent `sample_tick_cycles - s_position_loop_prev_sample_tick_cycles`
  subtraction correct across an ARBITRARY gap — that subtraction is only valid modulo 2^32
  (~26.8s at this MCU's 160MHz core clock), the exact same class of bug SW-025/SW-033 already fixed
  for the encoder-freshness and bus-voltage-freshness checks. A dropout longer than one DWT wrap
  wraps into a plausible-looking but WRONG (falsely SMALL) `dt` on recovery.
  `PositionController_update()` then divides the real (possibly large, if the rotor moved during
  the dropout) accumulated position change by that false small `dt`, producing a large, spurious
  `velocity_measured` — exactly the input a velocity-error-driven torque loop must not act on.
- **Independent solution considered vs. supplied recommendation:** the reviewer's recommendation
  ("detect loss and recovery explicitly... reseed the velocity baseline instead of differentiating
  across an unbounded gap... reset or otherwise deliberately handle integrators") was verified
  against `PositionController_update()`'s actual structure: its `dt_s > 1e-6f` guard already means
  passing `dt=0` on the recovery tick both (a) holds `velocity_measured` at its last value (exactly
  "reseed the baseline," no new mechanism needed there) and (b) contributes exactly zero to
  `velocity_integrator` (`velocity_ki * velocity_error * dt_s` with `dt_s=0`), so the integrator
  cannot be corrupted by a bogus contribution at the recovery instant either — both concerns are
  addressed by the SAME fix, not two separate ones. Considered detecting the gap by comparing
  `elapsed_cycles` against a large sanity threshold instead of an explicit flag — rejected: any
  fixed threshold picked from a wrapping counter is itself subject to the same ambiguity this bug
  is about (a genuinely-long gap and a short one can alias to the same wrapped value), so
  correctness requires tracking "did a gap happen" directly via `encoder_ready`, not inferring it
  from the (potentially-already-corrupted) cycle arithmetic after the fact.
- **Selected implementation:** `s_encoder_gap_since_last_position_update` is set on EVERY tick
  (unconditionally, right where `encoder_ready` itself is computed) whenever `encoder_ready` is
  false, and consumed (cleared) only when the decimated position-loop block actually runs with
  `encoder_ready` true — correctly catching a gap regardless of its exact alignment with
  `FOC_POSITION_LOOP_DECIM`'s 5-tick boundary. When set, the decimated block's `dt` computation now
  reseeds to `0.f` (via the same branch already used for `s_position_loop_time_initialized`'s
  very-first-sample case) instead of subtracting raw cycle counts across the gap.
- **Verification performed:** clean incremental build (1 object rebuilt, zero warnings).
  `tests/test_pure_logic.c`'s new `test_encoder_recovery_dt_reseed()` mirrors the reseed decision
  logic, including a bug-reproduction case: a cycle pair chosen so the old (no-reseed) formula
  computes a plausible ~1ms dt from what was actually a >26.8s dropout that wrapped back near a
  short-looking delta, and confirms the fix correctly reseeds to 0 instead.
- **Owner decision (NOT decided or invented here, per this project's standing fault-philosophy
  rule):** the reviewer's closing point — "if accumulated position is no longer trustworthy, mark it
  invalid and require an appropriate recovery action before position control resumes" — is a
  distinct, larger question from the velocity/integrator bug fixed above. `PositionController`'s
  multi-turn unwrap (`n_rotations`) already has a documented, inherent, NOT-fixed-here limitation
  (SW-029, `docs/hardware_validation_issues.md`): a dropout spanning more than roughly half a
  mechanical revolution can mis-resolve the unwrap direction at recovery, and no software fix can
  reconstruct missed turns without an absolute multi-turn sensor this board doesn't have (the
  reviewer's own framing: "a sensor limitation"). What IS a software decision, per the reviewer's
  own framing ("preventing automatic use of uncertain state is a software responsibility") — and
  what this fix deliberately does NOT invent — is: should a dropout exceeding some threshold
  duration cause the controller to mark accumulated position invalid and refuse to silently resume
  `MODE_POSITION` control, requiring some explicit recovery action (recalibration? a host
  acknowledgment? something else) instead? This needs a real threshold and a real recovery-action
  design, both of which are fault-response-philosophy decisions this project's CLAUDE.md says not to
  invent unilaterally — same category as SW-008, SW-019's `ERROR_POWERSTAGE_ERROR` latching, and
  SW-020/SW-027's rollback-vs-two-flag question. Raised here for the Owner; not implemented.
- **Remaining limitations:** the Owner decision above. Not bench-verified against a real induced
  multi-second-plus encoder dropout.
- **PARTIALLY SUPERSEDED (2026-09-12, see SW-040 below):** this entry's "Independent solution
  considered" section claimed the dt-reseed fix "also naturally prevents the velocity integrator
  from ingesting a bogus contribution at the recovery instant... both concerns are addressed by the
  SAME fix, not two separate ones." That claim was INCOMPLETE — correct that the reseed prevents a
  false SPIKE (dividing a real position change by a false near-zero dt), but wrong that it
  established a fresh, trustworthy `velocity_measured`: `dt_s > 1e-6f`'s own guard means a dt=0
  reseed leaves `velocity_measured` at whatever it was BEFORE the gap — simply frozen/stale, not
  spiked, but still immediately usable by the velocity-error/torque cascade on that exact recovery
  tick as if it were current. SW-040 closes this with an explicit `velocity_valid` flag requiring a
  SECOND real sample (a genuine `dt_s > 1e-6f` update) before that cascade may run at all.

---

## SW-036 — ADC recovery failure distinguished internally but never retained/exposed

- **Status:** PARTIALLY FIXED — the retained/exposed diagnostic state is implemented; the recovery
  POLICY question is explicitly left open, see Owner decision below
- **Severity:** Medium / **Confidence:** 99%
- **Files/lines:** `Core/Inc/bus_voltage.h`/`Core/Src/bus_voltage.c`
  (`BusVoltage_getLastResult()`, new; `s_last_result`, new).
- **Trigger/execution path:** SW-030 added `BUSVOLTAGE_RESULT_RECOVERY_FAILED` so
  `BusVoltage_service()` could distinguish an ordinary poll timeout from a timeout where its own
  regular-group recovery (`ADC_ConversionStop()`) ALSO failed — but that distinction died the
  moment it reached `MotorHAL_serviceBusVoltage()` (motor_hal.c), which collapses every non-OK
  result into the same plain `0` (failure) and reports the same `ERROR_GENERAL` bit regardless.
  Nothing retained the detailed `BusVoltage_Result` anywhere, so if `ADSTART` genuinely stayed set
  (recovery failure), every subsequent call's `BUSVOLTAGE_RESULT_START_FAILED` was indistinguishable
  from an ordinary, unrelated start failure (e.g. `hadc1` never initialized) — there was no way,
  even for a debugger or future diagnostic, to tell these apart after the fact.
- **Independent solution considered vs. supplied recommendation:** the reviewer's recommendation
  had two parts. Part 1 ("retain an acquisition fault/recovery state and expose the last detailed
  error") is a pure observability improvement with a single objectively-correct implementation —
  adopted directly. Part 2 ("choose either bounded regular-only recovery or a persistent inhibit
  requiring explicit recovery... full ADC reinitialization must be coordinated with current sensing
  and output shutdown") is a genuine fault-response-POLICY choice: bounded retry (what already
  happens today — every call attempts a fresh `HAL_ADC_Start()` regardless of prior failures, an
  implicit "regular-only recovery" loop) versus a NEW persistent-inhibit mechanism (requiring a
  chosen failure-count/duration threshold and a chosen explicit-recovery action, neither of which
  exists in this codebase yet) are both defensible, and the reviewer explicitly flags full ADC
  reinitialization as needing cross-module coordination with `current_sense.c`'s injected-group
  current sensing and output shutdown — a materially bigger, riskier change than this finding's
  own severity (Medium) or this pass's scope justifies inventing unilaterally. Not implemented; see
  Owner decision below.
- **Selected implementation:** `bus_voltage.c` now retains `s_last_result` (the most recent
  `BusVoltage_Result`, updated on every return path of `BusVoltage_service()`), exposed via a new
  `BusVoltage_getLastResult()`. Deliberately NOT re-exposed through `motor_hal.h`'s public API —
  matches SW-015/SW-016's existing layering decision to keep `BusVoltage_Result`'s detail out of
  that layer, since `MotorHAL_serviceBusVoltage()`'s own callers only ever needed success/failure.
  `bus_voltage.h`'s own richer diagnostic surface is now available to whatever future
  logging/debug path or recovery-policy implementation needs it.
- **Verification performed:** clean incremental build (2 objects rebuilt, zero warnings). No new
  host-testable pure logic — a plain retained-state accessor, not algorithmic logic.
- **Owner decision (NOT decided or invented here, per this project's standing fault-philosophy
  rule):** should a persistent ADC acquisition failure (specifically, `ADC_ConversionStop()`'s own
  recovery failing) escalate beyond the current implicit bounded-retry behavior to a latched,
  explicit-recovery-required state? If so, what failure count/duration threshold, and what
  constitutes "explicit recovery" (a host CAN command? only a reboot?)? Should a full ADC
  peripheral reinitialization ever be attempted, and if so, how is it sequenced against
  `current_sense.c`'s injected-group sampling and confirmed output shutdown? Same category as
  SW-008/SW-019/SW-020/SW-035's Owner decision. Logged, not implemented.
- **Remaining limitations:** the Owner decision above. The retained `s_last_result` is not yet
  wired into any CAN-exposed diagnostic (no such parameter exists in this project's dispatch table)
  — available for a future pass to wire up once/if that's wanted.
- **PARTIALLY SUPERSEDED (2026-09-12, see SW-041 below):** `s_last_result` retains only the single
  most recent call's outcome — a further reviewer finding caught that a genuine
  `BUSVOLTAGE_RESULT_RECOVERY_FAILED` is silently overwritten by the very next call's predictable
  `BUSVOLTAGE_RESULT_START_FAILED` (ADSTART stayed stuck, so the next `HAL_ADC_Start()` fails too),
  losing the more serious condition entirely unless observed in the single call's window before it
  was overwritten. SW-041 adds a separate, non-overwritable latch for this specific fact.

---

## SW-037 — Calibration could reserve flash after a different calibration session re-enabled PWM

- **Status:** FIXED
- **Severity:** Critical / **Confidence:** 98%
- **Files/lines:** `Core/Inc/mode_state_machine.h`/`Core/Src/mode_state_machine.c`
  (`s_calibration_generation`, `ModeStateMachine_getCalibrationGeneration()`,
  `ModeStateMachine_completeCalibrationAndReserveFlash()`), `Core/Src/foc_controller.c`
  (`calibrationAborted()`, `runCalibrationSequence()`, `FocController_service()`).
- **Trigger/execution path:** SW-032 closed calibration's flash-save reservation gap with
  `ModeStateMachine_completeCalibrationAndReserveFlash()`, but that function (and
  `calibrationAborted()`, checked throughout the sweep) only ever compared `s_mode ==
  MODE_CALIBRATION` — a check that cannot distinguish the CALLER's own calibration attempt from a
  DIFFERENT, later attempt that also happens to be sitting in MODE_CALIBRATION. Concrete sequence:
  attempt A's tail calls `MotorHAL_disablePWM()` then is about to call
  `ModeStateMachine_completeCalibrationAndReserveFlash()`; `HAL_FDCAN_RxFifo0Callback`'s bounded
  drain loop (up to 8 frames per ISR invocation, `main.c`) processes two queued host requests
  back-to-back: one forces the mode to `MODE_IDLE`, the next legally re-enters `MODE_CALIBRATION`
  (attempt B), which itself calls `MotorHAL_enablePWM()` for its own sweep. Attempt A then resumes,
  observes `s_mode == MODE_CALIBRATION` (true, but it's B's session, not A's), and — previously —
  reserved the flash inhibit and persisted A's own (now-physically-invalidated-by-B's-re-energizing)
  result as if it were a complete, valid calibration, silently clobbering B's in-flight attempt.
  Compounding this, `MotorHAL_setFluxOffsetRad(flux_offset)`/`ConfigStore_setPolePairs()`/
  `ConfigStore_setFluxOffsetRad()` previously ran BEFORE this ownership check, so even on the
  failure path (`!ModeStateMachine_completeCalibrationAndReserveFlash()`), an aborted/superseded
  attempt's own possibly-invalid result had already been written into live `MotorHAL`/staged
  `ConfigStore` state — exactly the "modifies live configuration before the reservation succeeds"
  point the reviewer raised.
- **Independent solution considered vs. supplied recommendation:** the recommendation's two parts
  were both objectively correct and adopted directly, no fault-philosophy content in either: (1) "a
  generation/session identifier... completion must verify that identifier, acquire the inhibit, and
  establish output disablement as one coordinated transition" — implemented exactly as a monotonic
  `s_calibration_generation` counter, incremented once per genuine `MODE_CALIBRATION` dispatch
  (`ModeStateMachine_setMode()`), captured by `FocController_service()` at the instant it launches a
  given `runCalibrationSequence()` call, threaded through every `calibrationAborted()` check, and
  re-checked (alongside a second, atomic `MotorHAL_disablePWM()` call) inside
  `ModeStateMachine_completeCalibrationAndReserveFlash()`'s own critical section. Considered an
  alternative of a simple boolean "calibration in progress" latch instead of a counter — rejected:
  a boolean can't distinguish "my attempt, still running" from "a new attempt started after mine
  ended," which is exactly the ambiguity this finding is about; a monotonic counter can. (2) "stage
  calibration results locally until ownership is confirmed" — implemented by moving the three
  live-state-mutating calls to strictly after
  `ModeStateMachine_completeCalibrationAndReserveFlash()` returns success; `flux_offset` (the only
  actual calibration RESULT — `pole_pairs` is merely restored to its pre-sweep value, never
  recomputed) stays a plain local variable until then.
- **Selected implementation:** see Files/lines above. The internal `MotorHAL_disablePWM()`
  re-confirmation inside `ModeStateMachine_completeCalibrationAndReserveFlash()` follows this
  file's existing precedent (`ModeStateMachine_setMode()` already calls
  `MotorHAL_disablePWM()`/`MotorHAL_enablePWM()` from inside its own PRIMASK critical section — both
  are fast register writes, not blocking HAL calls, so this is not a new class of critical-section
  risk). On that internal disable failing, the function applies the SAME response as every other
  `MotorHAL_disablePWM()`-failure site in this codebase (SW-019): `MotorHAL_emergencyDisableOutputs()`,
  forced `MODE_IDLE`, `ERROR_POWERSTAGE_ERROR`, and the flash reservation is refused. The earlier,
  separate `MotorHAL_disablePWM()` call at the top of the tail (SW-006/SW-019) is kept unchanged —
  it still minimizes energized time as soon as the sweep itself ends — but is no longer trusted by
  itself to prove outputs are off by the time persistence actually commits.
- **Verification performed:** clean full rebuild (`--clean-first`, 46/46 objects, zero warnings,
  link succeeds, RAM/FLASH usage unchanged in any material way).
  `tests/test_pure_logic.c`'s new `test_calibration_generation_guards_against_session_confusion()`
  mirrors the old (mode-only) vs. new (mode+generation) identity check with a bug-reproduction case:
  reconstructs the exact A/B interleaving above and confirms the OLD check wrongly reports "still my
  session," while the fixed check correctly detects the supersession — 57/57 tests pass.
- **Remaining limitations:** not bench-verified against a real induced multi-CAN-request interleave
  (this fix's own reasoning is entirely a static trace of `HAL_FDCAN_RxFifo0Callback`'s drain loop,
  `ModeStateMachine_setMode()`'s critical section, and `runCalibrationSequence()`'s call structure,
  not an observed hardware race). No fault-philosophy question raised by this finding — purely a
  mechanical identity/staging bug, unlike SW-035/SW-036's open Owner decisions.
- **PARTIALLY SUPERSEDED (2026-09-12, see SW-045 below):** this fix closed the ownership race for
  FLASH PERSISTENCE specifically (`ModeStateMachine_completeCalibrationAndReserveFlash()`) but a
  further reviewer finding caught that the completion tail's OTHER output-affecting writes —
  the unconditional "release the motor" neutral duty/pole_pairs restore, the cal_aborted/
  cal_failed paths' flux_offset restore, and a separate, unprotected early
  `MotorHAL_disablePWM()` call that ran BEFORE this fix's own ownership check — remained
  completely ungated by session ownership, letting a superseded attempt A still corrupt a
  genuinely active attempt B's PWM/duty/parameters even though persistence itself was correctly
  refused. SW-045 closes this for every remaining output/cleanup write.

---

## SW-038 — Controller resets ran after the flash inhibit was released, racing the 10kHz control ISR

- **Status:** FIXED
- **Severity:** High / **Confidence:** 99%
- **Files/lines:** `Core/Src/foc_controller.c` (end of `runCalibrationSequence()`,
  `FocController_tick()`'s existing `mode != s_prev_mode` block), `Core/Src/current_controller.c`
  (`CurrentController_reset()`), `Core/Src/position_controller.c` (`PositionController_reset()`).
- **Trigger/execution path:** `runCalibrationSequence()`'s success tail called
  `ModeStateMachine_endFlashOp()` (releasing the ONLY thing that was blocking a CAN-requested
  energized-mode transition) and then, from the main loop, directly called
  `CurrentController_reset(&s_cc)`/`PositionController_reset(&s_pc)` — each of which performs
  several sequential, non-atomic field writes (confirmed by reading both functions' full bodies: 11
  and 7 writes respectively, `PositionController_reset()` also READS `position_measured`/
  `velocity_measured` first). Once the inhibit is released, a host command processed directly in
  the FDCAN ISR can immediately enter an energized mode; `FocController_tick()` (the 10kHz TIM1 ISR)
  can then be actively computing `CurrentController_update()`/`PositionController_update()` output
  for that new mode against `s_cc`/`s_pc` at the exact same time the main loop is still zeroing
  those same structures field-by-field — a torn read/write hazard, and a real chance the main loop's
  late reset clobbers state the ISR's own handling of the new mode had only just established.
- **Independent solution considered vs. supplied recommendation:** the recommendation offered two
  options — "make the control ISR own controller resets through an explicit reset request" or "a
  short, bounded critical section." Before choosing between them, re-read `FocController_tick()` in
  full and found this codebase ALREADY implements the first option, generically, for every mode
  transition: `if (mode != s_prev_mode) { CurrentController_reset(&s_cc);
  PositionController_reset(&s_pc); s_prev_mode = mode; }`, evaluated every tick, entirely within the
  ISR's own single execution context (no cross-context race possible for that call). Since
  `ModeStateMachine_completeCalibrationAndReserveFlash()` already atomically transitions `s_mode` to
  MODE_IDLE well before the flash write even begins, this existing ISR-side mechanism ALREADY
  performs the correct reset — on the very next 10kHz tick after the transition, tens of
  milliseconds before `runCalibrationSequence()`'s tail even reaches the now-deleted call. The
  tail's own direct call was therefore not a case needing a NEW synchronization mechanism at all —
  it was simply redundant, and the redundancy itself was the entire defect. Neither of the
  recommendation's two options was implemented as such; a third, simpler, strictly-better option
  (delete the redundant call) was chosen instead, since it removes the race outright rather than
  narrowing its window (an explicit reset-request flag) or paying a recurring critical-section cost
  on the 10kHz path (the bounded-critical-section option) for a call that turned out to be
  unnecessary in the first place. Verified this deletion changes no observable behavior: every
  return path out of `runCalibrationSequence()` either already goes through
  `ModeStateMachine_setMode()` (the `cal_failed` path, and every path indirectly via whoever changed
  the mode externally) or, on the success path, through
  `ModeStateMachine_completeCalibrationAndReserveFlash()`'s own `s_mode = MODE_IDLE` — every one of
  these is a real mode transition the ISR's existing logic already catches on its own.
- **Selected implementation:** deleted `CurrentController_reset(&s_cc)`/
  `PositionController_reset(&s_pc)` from the end of `runCalibrationSequence()`; added a comment at
  the deletion site explaining why it is safe and pointing to `FocController_tick()`'s existing
  mechanism.
- **Verification performed:** clean full rebuild (`--clean-first`, 46/46 objects, zero warnings,
  link succeeds, FLASH usage decreased slightly as expected from removing two calls). No new host
  test — this fix deletes a call and relies entirely on an already-existing, already-correct
  mechanism elsewhere in the same file; there is no new decision logic to characterize. 57/57
  existing tests still pass (host tests don't exercise ISR-vs-main-loop concurrency, which is not
  reproducible as pure logic — matches this project's existing convention for control-flow-only
  fixes, e.g. SW-031/SW-032/SW-034).
- **Remaining limitations:** not bench-verified against real ISR/main-loop timing (a real induced
  "request an energized mode at each completion boundary" scenario, per the reviewer's own
  suggested verification, requires hardware or a cycle-accurate simulator neither of which this pass
  has). The general pattern this finding surfaces — any main-loop code touching `s_cc`/`s_pc`
  outside of `FocController_tick()`'s own mode-change hook is a latent race — is now a precedent to
  check against for any FUTURE main-loop code that might be tempted to touch these structures
  directly; no other such call site exists in the current codebase (confirmed by grep: the only two
  `CurrentController_reset()`/`PositionController_reset()` call sites in `foc_controller.c` were the
  ISR's own hook and the one just removed).

---

## SW-039 — Calibration held energized, unmonitored 100-500 ms settling intervals

- **Status:** FIXED
- **Severity:** High / **Confidence:** 99%
- **Files/lines:** `Core/Src/foc_controller.c` (new `calibrationServiceWait()`, replacing four
  `HAL_Delay(FOC_CAL_SETTLE_DELAY_MS)`/`HAL_Delay(FOC_CAL_STEP_DELAY_MS)` call sites in
  `runCalibrationSequence()`).
- **Trigger/execution path:** SW-034 added checked bus-voltage acquisition immediately BEFORE each
  energized stage of the calibration sequence, but four blocking waits inside those stages
  (`HAL_Delay(FOC_CAL_SETTLE_DELAY_MS)` — 500ms, at the post-ramp-start settle, before the forward
  sweep, and between the two sweeps; `HAL_Delay(FOC_CAL_STEP_DELAY_MS)` — 100ms, once per
  voltage-ramp iteration) held an already-applied open-loop voltage on the motor for the entire
  delay with nothing re-checking bus-voltage acquisition, encoder health, or a mid-hold
  abort/supersession request until the delay had fully elapsed.
  `FocController_tick()`'s ordinary per-tick freshness/health gate does not help here — it only
  suppresses COMMUTATED output, and `MODE_CALIBRATION` doesn't go through that gate at all
  (`runCalibrationSequence()` drives phase voltages directly via `applyPhaseVoltages()`, bypassing
  `FocController_tick()`'s output path entirely). A bus-voltage or encoder fault occurring right
  after one of these delays' own pre-delay check would go completely undetected, and the motor would
  stay energized on stale/unverified data, for up to the full delay duration (worst case 500ms).
- **Independent solution considered vs. supplied recommendation:** the recommendation ("replace
  energized delays with a bounded service loop... preserve the required settling duration while
  servicing those checks") is a single, objectively-correct mechanical fix with no fault-philosophy
  content — implemented directly via a new `calibrationServiceWait()` helper that chunks each
  delay into `FOC_CAL_WAIT_CHUNK_MS` (10ms) pieces and re-checks after every chunk. Two design
  choices made while implementing it: (1) whether to also check encoder health during every hold —
  traced which stage each hold precedes and found the ramp-stage holds (initial post-apply settle,
  per-step ramp delay) don't consume an encoder sample anywhere in this function (only phase current
  is read during the ramp), so `check_encoder` is parameterized and left off for those two, on
  for the two sweep-boundary settles that DO immediately precede encoder sampling — avoids an
  encoder check that couldn't affect anything failing calibration for a reason unrelated to the
  actual defect. (2) the ramp-step site (`FOC_CAL_STEP_DELAY_MS`) already had a separate
  post-delay `MotorHAL_serviceBusVoltage()` check (SW-026) — folded into the new helper (which ends
  every chunk, including the last, with the same check) rather than left as a redundant second call.
- **Selected implementation:** see Files/lines above. `calibrationServiceWait()` returns
  immediately (via `*cal_aborted`/`*cal_failed` output params, matching every other check in this
  function) on the first failing chunk rather than running to completion — the reviewer's own
  verification framing ("the applied voltage is removed within the chosen software response budget,
  rather than after the full delay"). It does not itself touch PWM/duty; like every other
  cal_aborted/cal_failed detection point already in this function, that happens once control flow
  reaches the shared "release the motor" tail.
- **Verification performed:** clean full rebuild (`--clean-first`, 46/46 objects, zero warnings,
  link succeeds). `tests/test_pure_logic.c`'s new
  `test_calibration_service_wait_detects_mid_hold_failures()` mirrors the chunked early-exit
  decision with a bug-reproduction case: a bus-voltage failure injected at chunk 3 of a 50-chunk
  (500ms) hold is detected at chunk 3, versus the old single-`HAL_Delay` behavior which is
  equivalent to never checking before the full 50 chunks elapse — plus separate cases for the
  `check_encoder` parameterization and abort-takes-priority-over-a-same-chunk-failure ordering —
  65/65 tests pass.
- **Remaining limitations:** `FOC_CAL_WAIT_CHUNK_MS` (10ms) is a first-cut response-budget choice,
  not bench-tuned — smaller values would reduce worst-case unmonitored-energized time further at the
  cost of more `MotorHAL_serviceBusVoltage()` ADC transactions during calibration. The 5ms
  per-sweep-sample delays (`FOC_CAL_SWEEP_STEP_DELAY_MS`) were NOT changed — they are already
  bracketed by a fresh bus-voltage/encoder check on every iteration (their own delay is the entire
  gap between checks, an order of magnitude shorter than even one wait chunk here), matching the
  reviewer's own text ("the 100ms ramp delays have the same structural limitation, although their
  duration is shorter" — implicitly not flagging the 5ms sites as needing the same treatment).

---

## SW-040 — Encoder recovery avoided the false delta but resumed control using stale velocity and integrators

- **Status:** FIXED
- **Severity:** High / **Confidence:** 98%
- **Files/lines:** `Core/Inc/position_controller.h` (new `PositionController.velocity_valid`
  field), `Core/Src/position_controller.c` (`PositionController_update()`'s velocity-estimate and
  velocity-error/torque-cascade blocks), `Core/Src/foc_controller.c` (`FocController_tick()`'s
  commutated-output gate).
- **Trigger/execution path:** SW-035 correctly stopped `dt_s` from wrapping into a false, plausible
  small value across a long encoder gap (reseeding to `dt_s=0` instead), but `dt_s=0` only ever
  meant "don't compute a NEW `velocity_measured` this tick" — `PositionController_update()`'s
  `dt_s > 1e-6f` guard left the OLD `velocity_measured` in place with nothing marking it stale. The
  very next line unconditionally ran the velocity-error/torque cascade
  (`mode == PC_MODE_POSITION || mode == PC_MODE_VELOCITY`) using that same retained value, and
  `velocity_integrator` was likewise simply left holding whatever it had accumulated before the
  gap. Confirmed by direct read: a genuine pre-dropout velocity (the reviewer's own example, 20
  rad/s) with the motor actually at standstill by the time the encoder recovers still produces a
  real, nonzero `velocity_error`/`torque_setpoint` on the very first recovered tick. Separately
  confirmed the reviewer's second point: `FocController_tick()`'s commutated-output gate only ever
  checked `encoder_ready` (a fresh ANGLE sample exists) — the decimated position loop that actually
  recomputes `velocity_measured`/`torque_setpoint` runs at most once every `FOC_POSITION_LOOP_DECIM`
  (5) ticks, so `is_commutated_mode`'s gate could let MODE_POSITION/MODE_VELOCITY output resume up
  to 4 ticks before that decimated update (with its own now-stale-marked velocity) even ran once.
- **Independent solution considered vs. supplied recommendation:** the recommendation's mechanical
  core — "distinguish encoder communication recovered from control feedback ready... reseed on the
  first valid sample, obtain a second valid sample for velocity... do not replace unknown velocity
  with an assumed measured zero" — is a control-correctness fix with one clearly correct shape (a
  velocity ESTIMATE genuinely requires two samples spanning a real elapsed time; a single sample
  cannot produce one, regardless of any policy question), and is implemented directly via a new
  `PositionController.velocity_valid` field: true only immediately after a real
  (`dt_s > 1e-6f`) finite-difference computation, false on every `dt_s<=1e-6f` call (both the
  very-first-sample case and every post-gap reseed). The recommendation's other clause — "deliberately
  reset or reconcile controller integrators" — offers two different DESIGN choices (a hard reset to
  zero vs. some other reconciliation), each with real tuning/bump implications a control-loop
  redesign decision, not a pure correctness fix. Chose the option consistent with this codebase's
  existing, already-established convention for every other kind of stale feedback (v_bus, theta_e,
  encoder-derived position/n_rotations): freeze `velocity_integrator` at its last value rather than
  force it to zero, which falls out naturally from gating the WHOLE velocity-error/torque block
  (including the integrator's own update line) on `velocity_valid` — no new increment is ever added
  from bad data (matching SW-035's original intent for the integrator), but a hard reset to zero
  was NOT chosen, since that would itself be a new discontinuity (a real, possibly large, sudden
  drop in commanded torque exactly when recovering) requiring the same kind of tuning judgment as
  SW-035's own still-open Owner question below — not decided here either. "Do not replace unknown
  velocity with an assumed measured zero" is honored exactly: `velocity_measured` itself is never
  set to 0 or any other synthetic value anywhere in this fix.
- **Selected implementation:** see Files/lines above.
  `PositionController_update()`'s cascade guard changed from `mode == PC_MODE_POSITION || mode ==
  PC_MODE_VELOCITY` to `(mode == PC_MODE_POSITION || mode == PC_MODE_VELOCITY) &&
  pc->velocity_valid` — skips the entire block (velocity-error, integrator update, torque
  computation) rather than substituting any value, holding `torque_setpoint` at its last value
  until a real second sample lands. `FocController_tick()`'s output gate gained a third suppression
  condition, `velocity_feedback_ready` (`(mode != MODE_POSITION && mode != MODE_VELOCITY) ||
  s_pc.velocity_valid`), scoped to exactly the two modes that actually consume
  `velocity_measured` for control (MODE_TORQUE passes `torque_target` straight through without
  touching it; MODE_CURRENT and the override modes don't go through `PositionController`'s cascade
  at all) — closing the "current controller can resume before the recovered position update occurs"
  gap directly, rather than only fixing it inside the decimated block. `PositionController_reset()`
  deliberately does NOT touch `velocity_valid` (documented in-place): it resyncs setpoints to
  current measurements, it does not itself vouch for whether `velocity_measured` is trustworthy.
- **Verification performed:** clean full rebuild (`--clean-first`, 46/46 objects, zero warnings,
  link succeeds). `tests/test_pure_logic.c`'s new
  `test_position_controller_velocity_validity_gates_recovery()` mirrors the validity/cascade-gating
  decision with a bug-reproduction case built from the reviewer's own example (a stale 20 rad/s
  pre-dropout value): confirms the OLD (mode-only) gating would run the torque cascade on the exact
  recovery tick using that stale value, while the fixed gating correctly holds
  torque_setpoint/velocity_integrator instead — 71/71 tests pass.
- **Remaining limitations:** SW-035's own still-open Owner decision (should a sufficiently long
  dropout mark accumulated position/velocity state invalid and require an explicit recovery action,
  rather than silently resuming once feedback looks healthy again?) is unchanged by this fix and
  remains open — this fix makes the SHORT-TERM (one decimation period) recovery window correct
  regardless of how that broader question is eventually decided, it does not answer it. Not
  bench-verified against a real induced dropout-then-recovery with genuine pre/post motion, per the
  reviewer's own suggested verification method.
- **PARTIALLY SUPERSEDED (2026-09-12, see SW-042 below):** this entry's `velocity_valid =
  (dt_s > 1e-6f)` rule assumed dt_s==0 only ever meant "first sample ever" or "post-gap reseed." A
  further reviewer finding caught a THIRD, entirely ordinary case this rule didn't distinguish: this
  board's AS5600L I2C poll cadence (~800-900us) is slower than the decimated position loop's own
  nominal period (~500us), so two consecutive decimated ticks legitimately seeing the identical
  `sample_tick_cycles` (no gap, `encoder_ready` stayed true throughout) also computes
  `elapsed_cycles=0` -> `dt_s=0.0f` in the SAME numeric way a genuine reseed does, incorrectly
  invalidating `velocity_valid` on what is normal sample-and-hold operation. SW-042 fixes this one
  level up (in `foc_controller.c`, before `PositionController_update()` is ever called), not by
  changing this entry's `dt_s > 1e-6f` rule itself.
- **PARTIALLY SUPERSEDED (2026-09-12, see SW-043 below):** this entry made `velocity_valid` a field
  of `PositionController`, written only from inside `PositionController_update()` -- which only
  runs on a decimated tick, and (per the outer `if (encoder_ready)` gate already in place before
  this entry) only when `encoder_ready` is true that tick. A further reviewer finding caught that
  this left a real gap: a loss briefer than one decimation period (encoder_ready flipping false
  then true again entirely between two decimated updates) never touched `velocity_valid` at all --
  output was correctly suppressed by `!encoder_ready` DURING the loss, but the instant
  `encoder_ready` recovered, `velocity_valid` was still whatever it was BEFORE the loss (often
  `true`), letting output resume immediately rather than waiting for the position loop's own
  recovery reseed. SW-043 fixes this by invalidating `velocity_valid` immediately, every tick, at
  the moment `foc_controller.c` itself detects the loss -- not only from inside
  `PositionController_update()`.

---

## SW-041 — ADC recovery-failure history was overwritten by the next start failure

- **Status:** FIXED (observability only — see Owner decision below, carried forward from SW-036)
- **Severity:** Medium / **Confidence:** 99%
- **Files/lines:** `Core/Inc/bus_voltage.h`/`Core/Src/bus_voltage.c` (new
  `s_recovery_ever_failed`/`s_recovery_failure_tick_cycles`,
  `BusVoltage_hasRecoveryEverFailed()`/`BusVoltage_getRecoveryFailureTickCycles()`).
- **Trigger/execution path:** SW-036 added `s_last_result` to retain `BusVoltage_service()`'s
  detailed outcome past the single call that produced it, specifically so
  `BUSVOLTAGE_RESULT_RECOVERY_FAILED` (the regular-group recovery itself failing, ADSTART likely
  still stuck) could be told apart from an ordinary failure. But `s_last_result` only ever holds the
  MOST RECENT call's result: once recovery has genuinely failed, the very next
  `BusVoltage_service()` call's `HAL_ADC_Start()` predictably ALSO fails (`HAL_BUSY`, since the
  peripheral never actually recovered), overwriting `s_last_result` with
  `BUSVOLTAGE_RESULT_START_FAILED` — a value indistinguishable from an ordinary, unrelated start
  failure (e.g. `hadc1` never initialized). The original, more serious condition is lost entirely
  unless something happened to read `BusVoltage_getLastResult()` in the single-call window before
  it was overwritten.
- **Independent solution considered vs. supplied recommendation:** the recommendation had two
  parts. "Keep separate latest-operation and latched-fault information, or an explicit recovery
  state" is a pure observability fix with one clearly correct shape — adopted directly, as a second,
  independently-latched fact that a later call's own result cannot overwrite. "Clear the recovery
  fault only through a documented successful recovery or acknowledgement... the choice between
  automatic recovery and a persistent inhibit remains an owner decision" is, in the reviewer's own
  words, an explicit Owner decision — this is the SAME open question SW-036 already logged (bounded
  retry vs. a new persistent-inhibit policy), not a new one, so it is not re-decided here: this
  fix's new latch is never auto-cleared and no acknowledge/clear function is provided in this pass,
  matching "logged, not implemented."
- **Selected implementation:** `s_recovery_ever_failed` (latched `1U` the instant a regular-group
  recovery fails, never cleared by this module) and `s_recovery_failure_tick_cycles` (DWT timestamp
  of that event), exposed via `BusVoltage_hasRecoveryEverFailed()`/
  `BusVoltage_getRecoveryFailureTickCycles()`. `s_last_result`/`BusVoltage_getLastResult()` are
  unchanged — still report the latest call's outcome exactly as SW-036 left them; the new latch
  answers a different question ("has this specific, more serious condition ever occurred") that
  survives past whatever the latest call happened to be. Deliberately NOT re-exposed through
  `motor_hal.h`'s public API, matching SW-015/SW-016/SW-036's existing layering choice.
- **Verification performed:** clean full rebuild (`--clean-first`, 46/46 objects, zero warnings,
  link succeeds). No new host test — a plain retained-state latch (matches SW-036's own
  disposition: "not algorithmic logic"); 71/71 existing tests still pass.
- **Owner decision (carried forward from SW-036, NOT re-decided here):** should
  `s_recovery_ever_failed` ever auto-clear on a later successful acquisition, or does it require an
  explicit host acknowledgment? Should its persistence escalate to an actual inhibit (e.g. refusing
  to treat any subsequent `BusVoltage_service()` success as trustworthy) rather than remaining a
  passive diagnostic latch? Same category as SW-008/SW-019/SW-020/SW-035/SW-036.
- **Remaining limitations:** the Owner decision above. Like SW-036's own `s_last_result`, this new
  latch is not yet wired into any CAN-exposed diagnostic.

---

## SW-042 — Normal repeated encoder samples interrupted position/velocity output

- **Status:** FIXED
- **Severity:** High / **Confidence:** 99%
- **Files/lines:** `Core/Src/foc_controller.c` (`FocController_tick()`'s decimated position-loop
  block, new `new_sample_since_last_update` gate).
- **Trigger/execution path:** a regression introduced by SW-040. This board's AS5600L I2C poll
  cadence is documented (`position_controller.h`) at roughly 800-900us, while the decimated
  position loop itself runs at a nominal ~500us (10kHz tick / `FOC_POSITION_LOOP_DECIM`=5) — so it
  is entirely ORDINARY, not a fault, for `sample_tick_cycles` to be identical across two consecutive
  decimated ticks: no gap ever occurred (`encoder_ready` stayed continuously true), simply no new
  encoder sample had arrived yet. Before this fix, that case still reached the `else` branch that
  computes `elapsed_cycles = sample_tick_cycles - s_position_loop_prev_sample_tick_cycles`, which
  evaluates to exactly 0 (identical value subtracted from itself) — giving `dt_s=0.0f`, numerically
  INDISTINGUISHABLE from a genuine post-gap reseed's explicit `dt=0.f` once it reached
  `PositionController_update()`. SW-040's `velocity_valid = (dt_s > 1e-6f)` rule then incorrectly
  invalidated velocity on every such occurrence — given the timing relationship above, that meant
  roughly every OTHER decimated tick, turning ordinary slower-encoder-than-control-loop operation
  into near-continuous MODE_POSITION/MODE_VELOCITY output suppression via SW-040's own output gate.
  Confirmed by direct read of `FocController_tick()`'s decimated block: no existing check
  distinguished "no new sample" from "first sample" or "gap reseed" before this fix — this exact
  ambiguity was already flagged, but framed as harmless, in this pass's own earlier SW-017/SW-029
  comment ("If MotorHAL_pollEncoder() has not produced a new sample... dt comes out to 0, and
  PositionController_update()'s own dt_s > 1e-6f guard holds the last velocity estimate" — true
  before SW-040 added `velocity_valid`, false after).
- **Independent solution considered vs. supplied recommendation:** the recommendation ("distinguish
  three conditions: no new sample, actual feedback loss, and post-loss reseeding... for a repeated
  but still-fresh sample, retain the last valid velocity and held command without recomputing the
  derivative or accumulating the velocity integrator") is a mechanical correctness fix with one
  clearly correct shape — implemented directly. Considered adding a fourth PositionController
  parameter (an explicit "is this a repeat" flag) so `PositionController_update()` itself could
  handle all three cases — rejected in favor of the simpler, more surgical fix: detect the "no new
  sample" case in `foc_controller.c` (where `sample_tick_cycles` and
  `s_position_loop_prev_sample_tick_cycles` are both already in scope) and simply SKIP calling
  `PositionController_update()` at all that tick, rather than calling it with yet another mode/flag
  combination it would need to interpret. This automatically holds EVERYTHING at its last value
  (position_measured, velocity_measured, velocity_valid, torque_setpoint, i_q_target) with no new
  state or parameters added to `position_controller.c`, and needs no change to
  `PositionController_update()`'s own dt_s>1e-6f logic (which remains correct for the two cases that
  DO still reach it: a genuine reseed, or a genuine new sample with real elapsed time).
- **Selected implementation:** `new_sample_since_last_update = (sample_tick_cycles !=
  s_position_loop_prev_sample_tick_cycles)`, computed inside the existing `if (encoder_ready)`
  block. The whole decimated body (dt computation, `PositionController_update()` call, torque
  filter, `i_q_target` propagation) now additionally requires `new_sample_since_last_update ||
  s_encoder_gap_since_last_position_update || !s_position_loop_time_initialized` — i.e. runs only on
  a genuine new sample, a flagged gap/reseed, or the very first call ever; otherwise this decimated
  tick does nothing at all.
- **Verification performed:** clean full rebuild (`--clean-first`, 46/46 objects, zero warnings,
  link succeeds). `tests/test_pure_logic.c`'s new
  `test_position_loop_distinguishes_repeated_sample_from_reseed()` reproduces the reviewer's own
  verification scenario exactly (timestamps A→B→B→C): confirms B establishes valid velocity, the
  repeated B is skipped (not treated as a reseed), and C resumes real updates — plus a
  bug-reproduction case showing the OLD logic's `elapsed_cycles==0` check would have invalidated
  velocity on that same repeated-B tick — 77/77 tests pass.
- **Remaining limitations:** not bench-verified against this board's real AS5600L I2C timing (the
  ~800-900us figure is `position_controller.h`'s own documented estimate, not a fresh bench
  measurement taken for this fix). SW-035's still-open Owner decision (explicit recovery action
  after a sufficiently long dropout) is unaffected and remains open.

---

## SW-043 — Encoder loss did not immediately invalidate the velocity-ready flag

- **Status:** FIXED
- **Severity:** High / **Confidence:** 99%
- **Files/lines:** `Core/Src/foc_controller.c` (`FocController_tick()`'s per-tick
  `!encoder_ready` branch, immediately above the decimated position-loop block).
- **Trigger/execution path:** a residual gap in SW-040/SW-042's design. `s_pc.velocity_valid` is
  only ever WRITTEN from inside `PositionController_update()`, which only runs (a) on a decimated
  tick and (b) only when `encoder_ready` is true that tick (the existing outer
  `if (encoder_ready)` gate, SW-029). `s_encoder_gap_since_last_position_update`, by contrast, is
  already set unconditionally on EVERY tick where `encoder_ready` is false (SW-035) — but nothing
  analogous existed for `velocity_valid`. Consequence: a loss shorter than one decimation period
  (up to `FOC_POSITION_LOOP_DECIM`-1 = 4 ticks, ~400us at nominal 10kHz) — `encoder_ready` flipping
  false then true again entirely BETWEEN two decimated updates — never touched `velocity_valid` at
  all. Output was correctly suppressed by the existing `!encoder_ready` output-gate term for the
  duration of the loss itself, but the instant `encoder_ready` recovered, SW-040's
  `velocity_feedback_ready` check found `velocity_valid` still holding whatever value it had BEFORE
  the loss (`true`, if velocity was previously established) and let MODE_POSITION/MODE_VELOCITY
  output resume immediately on the previous torque/current target — up to 4 ticks before the
  position loop's own decimated recovery reseed would have genuinely invalidated it. Confirmed by
  direct read of `FocController_tick()`: no code path clears `velocity_valid` outside
  `PositionController_update()`.
- **Independent solution considered vs. supplied recommendation:** the recommendation
  ("invalidate velocity readiness immediately when loss is detected, within the ISR... coordinate
  this with finding 1 [SW-042] so ordinary duplicate samples do not trigger recovery [false
  invalidation]") is a mechanical correctness fix with one clear shape — implemented directly,
  mirroring `s_encoder_gap_since_last_position_update`'s own existing unconditional per-tick latch
  exactly. Verified the SW-042 coordination point explicitly: SW-042's "no new sample yet" case
  never sets `encoder_ready` false in the first place (the freshness tracker tolerates a
  repeated-but-still-fresh sample within its own stale-tick budget) — only a genuine, tracked loss
  reaches `encoder_ready == false` — so this fix's new invalidation and SW-042's skip-on-repeat fix
  operate on disjoint conditions and cannot interfere with each other. Considered instead widening
  `PositionController_update()` to run (in a "loss" mode) even when `encoder_ready` is false, purely
  to clear its own flag — rejected: that would reintroduce exactly the SW-029 concern (calling
  `PositionController_update()` on an unhealthy/stale sample) this codebase already deliberately
  avoids; setting the flag directly from `foc_controller.c`, which already owns
  `s_encoder_gap_since_last_position_update` and directly touches other `PositionController`/
  `CurrentController` fields elsewhere in this same file, is simpler and doesn't touch
  `position_controller.c` at all.
- **Selected implementation:** `s_pc.velocity_valid = 0U;` added to the existing `if
  (!encoder_ready) { s_encoder_gap_since_last_position_update = 1U; ... }` branch — fires every
  tick the loss is observed, not just at the next decimated tick.
- **Verification performed:** clean full rebuild (`--clean-first`, 46/46 objects, zero warnings,
  link succeeds). `tests/test_pure_logic.c`'s new
  `test_encoder_loss_immediately_invalidates_velocity()` reproduces the reviewer's own scenario (a
  loss-then-recovery sequence with no decimated update running in between): confirms the fixed
  logic invalidates velocity on the loss tick itself and keeps it invalid through recovery, versus a
  bug-reproduction case showing the OLD logic leaves it untouched (still valid) throughout — 82/82
  tests pass.
- **Remaining limitations:** not bench-verified against every possible position-decimator-phase
  alignment of an injected loss/recovery, per the reviewer's own suggested verification method (a
  real induced multi-phase test needs hardware or a cycle-accurate simulator neither of which this
  pass has). SW-035's still-open Owner decision (explicit recovery action after a sufficiently long
  dropout) is unaffected and remains open.

---

## SW-044 — A failed pre-sweep settling check could still start the forward calibration sweep

- **Status:** FIXED
- **Severity:** High / **Confidence:** 99%
- **Files/lines:** `Core/Src/foc_controller.c` (`runCalibrationSequence()`'s forward-sweep `for`
  loop condition).
- **Trigger/execution path:** the pre-forward-sweep `calibrationServiceWait()` call correctly sets
  `cal_failed` (via its `&cal_failed` output parameter) if bus-voltage acquisition or encoder
  freshness fails during that 500ms settle — its own return value is discarded (`(void)`) by design
  (the caller only needs the two flags it writes), matching the other three
  `calibrationServiceWait()` call sites. But the forward loop immediately following it checked only
  `i < FOC_CAL_SWEEP_STEPS && !cal_aborted` — `!cal_failed` was missing from this ONE loop's
  condition, unlike the backward/reverse loop just below it, which already correctly checks both
  `!cal_aborted && !cal_failed`. Consequence: if the settling-check failure was transient (e.g. one
  bad bus-voltage acquisition that had already cleared by the time the loop's own first-iteration
  checks ran), the forward sweep would proceed to command a full sequence of real open-loop
  voltages and angles — persistence was still correctly blocked by the existing
  `if (!cal_aborted && !cal_failed)` gates further down the function, but continued commanded
  motion after an already-detected failure is a defect independent of whether the eventual result
  is ever persisted.
- **Independent solution considered vs. supplied recommendation:** the recommendation offered two
  options — "route any failed wait directly to cleanup, or consistently guard every subsequent
  stage with both failure and cancellation status." The second option is the minimal, most
  consistent fix: this codebase already has the exact right pattern one loop away (the backward
  loop's `!cal_aborted && !cal_failed`), so bringing the forward loop in line with its own sibling
  is more surgical than introducing a new early-return/cleanup-jump structure into a function that
  doesn't otherwise use one (every other detected failure in this function is handled by setting
  the flag and letting the existing loop conditions/post-loop `if` gates naturally short-circuit,
  not by jumping to a shared cleanup label).
- **Selected implementation:** added `&& !cal_failed` to the forward loop's condition:
  `for (uint32_t i = 0U; i < FOC_CAL_SWEEP_STEPS && !cal_aborted && !cal_failed; i++)` — now
  identical in structure to the backward loop's own condition.
- **Verification performed:** clean full rebuild (`--clean-first`, 46/46 objects, zero warnings,
  link succeeds). No new host test — the underlying decision (`!cal_aborted && !cal_failed` gates
  energizing) is already characterized generically by the existing
  `test_calibration_failed_blocks_energizing()` (SW-023); this fix applies that same,
  already-tested rule to a call site that had been missing it, rather than introducing new decision
  logic. 82/82 existing tests still pass.
- **Remaining limitations:** none beyond this codebase's existing, already-logged calibration
  limitations (SW-035's Owner decision, etc., unaffected by this fix).

---

## SW-045 — Superseded calibration could still change the replacement session's outputs (previously reported, still open after SW-037/SW-038)

- **Status:** FIXED
- **Severity:** High / **Confidence:** 98%
- **Files/lines:** `Core/Inc/mode_state_machine.h`/`Core/Src/mode_state_machine.c` (new
  `ModeStateMachine_releaseCalibrationOutputsIfCurrent()`), `Core/Src/foc_controller.c`
  (`runCalibrationSequence()`'s tail).
- **Trigger/execution path:** SW-037/SW-038 closed the ownership race for FLASH PERSISTENCE and
  for the redundant main-loop-context controller reset, but the reviewer correctly identified that
  the completion tail's OTHER output-affecting writes were never brought under the same
  generation-aware ownership discipline. Confirmed by direct read of the pre-fix tail: (1) `MotorHAL_
  setPhaseDuty(0.5f,0.5f,0.5f); MotorHAL_setPolePairs(pole_pairs);` ran completely unconditionally
  ("release the motor regardless of outcome"), before any ownership check of any kind; (2) the
  `cal_aborted`/`cal_failed` branches each separately, also unconditionally, restored
  `prior_flux_offset`; (3) a standalone `MotorHAL_disablePWM()` call — whose OWN failure path
  unconditionally forced `MODE_IDLE`/`ERROR_POWERSTAGE_ERROR` — ran BEFORE
  `ModeStateMachine_completeCalibrationAndReserveFlash()`'s already-correct generation check ever
  got a chance to run. Concrete sequence: attempt A reaches its tail; a racing CAN request hands
  MODE_CALIBRATION to a new attempt B (generation advances, PWM re-enabled for B's own sweep); A
  resumes and its unconditional cleanup (duty/pole_pairs/flux_offset, or the standalone
  `disablePWM()`) directly corrupts B's live outputs/parameters — even though the LATER generation
  check would have correctly refused persistence. `runCalibrationSequence()`'s own success-path
  restart (`FocController_service()`'s `if (s_calibration_requested && ModeStateMachine_getMode()
  == MODE_CALIBRATION)` gate) does not itself re-enable PWM, so B's own dispatched sequence would
  then silently run its entire sweep with PWM disabled if A's stray disable landed after B's own
  entry-time enable.
- **Independent solution considered vs. supplied recommendation:** the recommendation's core
  point — "a separate ownership check followed by an unprotected write would retain the race" —
  ruled out the obvious shortcut (a plain `if (calibrationAborted(my_generation)) return;` guard
  immediately before the existing writes): that still leaves a fresh, if narrower, TOCTOU window
  between the check and the write for exactly the same class of racing CAN-triggered transition to
  land in. The mechanically correct fix is therefore to make the check and every output write ONE
  atomic step, exactly matching `ModeStateMachine_completeCalibrationAndReserveFlash()`'s own
  established pattern — implemented as a new function rather than widening that one, since its
  scope (mode-set + flash-reserve, success path only) is deliberately different from this fix's
  scope (duty/pole_pairs/flux_offset restore, every exit path). Considered whether the
  `cal_failed` path's `ModeStateMachine_setErrorBits()`/`setMode(MODE_IDLE)` calls (which run a few
  instructions after the new atomic release, not inside it) should also be folded into the same
  critical section — decided not to: those are mode/error bookkeeping, not the PHYSICAL PWM/duty/
  parameter writes the reviewer's own evidence citations and verification method ("Assert that A
  cannot change B's PWM or parameters") are about, and the residual window between them is now a
  few instructions, not a full sweep or a ~22ms flash write — a qualitatively different, and
  already-accepted-elsewhere-in-this-codebase, class of risk, not silently ignored (logged as a
  Remaining limitation below rather than left undocumented). Considered also having
  `ModeStateMachine_releaseCalibrationOutputsIfCurrent()` call `MotorHAL_disablePWM()` itself for
  every path (not just success) — rejected as unrelated scope creep: cal_aborted/cal_failed never
  disabled PWM even before this fix (neutral duty was always the accepted mechanism for those
  paths), and changing that is an independent design question this finding did not raise.
- **Selected implementation:** `ModeStateMachine_releaseCalibrationOutputsIfCurrent(expected_
  generation, restore_pole_pairs, restore_flux_offset_rad)` atomically checks `s_mode ==
  MODE_CALIBRATION && s_calibration_generation == expected_generation` and, only if true, sets
  neutral duty and restores pole_pairs/flux_offset, all inside one PRIMASK critical section
  (matching this file's established precedent of calling `MotorHAL_*` register/scalar writes from
  inside a critical section). `runCalibrationSequence()` now calls this FIRST, before anything else
  in its tail, and returns immediately (touching nothing further — no error bits, no forced mode,
  no persistence attempt) if it reports "not ours." The separate, early, unprotected
  `MotorHAL_disablePWM()` call that used to precede
  `ModeStateMachine_completeCalibrationAndReserveFlash()` is REMOVED entirely (not fenced) — it was
  always redundant with that function's own internal, atomic, ownership-gated disablePWM(), and
  removing it is what actually closes "the completion path still disables PWM before the
  generation-aware ownership check."
- **Verification performed:** clean full rebuild (`--clean-first`, 46/46 objects, zero warnings,
  link succeeds). `tests/test_pure_logic.c`'s new
  `test_calibration_release_outputs_guards_against_session_confusion()` mirrors the atomic
  ownership decision with a bug-reproduction case reconstructing the exact A/B interleaving —
  confirms the OLD unconditional cleanup would touch outputs regardless of session identity, while
  the fixed check correctly refuses once a different attempt has taken over — 86/86 tests pass.
- **Remaining limitations:** the `cal_failed` path's `ModeStateMachine_setErrorBits()`/
  `setMode(MODE_IDLE)` calls run a few instructions after the atomic release confirms ownership,
  not inside the same critical section — a residual, few-instruction-scale race remains there
  (a different attempt would need to take over MODE_CALIBRATION in that exact narrow window for
  A's stale error/mode-force to reach it), qualitatively different from the sweep- or
  flash-write-duration windows this fix closes. Not bench-verified against a real induced
  replacement-session transition at each completion-tail output operation, per the reviewer's own
  suggested verification method.
- **PARTIALLY SUPERSEDED (2026-09-13, see SW-046 below):**
  `ModeStateMachine_releaseCalibrationOutputsIfCurrent()` as introduced here skipped restoring
  `pole_pairs`/`flux_offset` on ANY ownership-lost outcome, reasoning that "whoever now owns the
  transition is responsible for its own state." A further reviewer finding caught that this
  reasoning only holds when ownership was lost to ANOTHER calibration attempt (which does set up
  its own pole_pairs/flux_offset before using them) — if ownership was lost to a mode that is NOT
  calibration at all (IDLE, DAMPING, a closed-loop mode), nothing in this codebase ever restores
  those parameters, leaving live commutation stuck at the temporary raw-angle values (pole_pairs=1,
  flux_offset=0) indefinitely. SW-046 hardens this function to distinguish the two cases.
- **PARTIALLY SUPERSEDED (2026-09-13, see SW-050 below):** this entry's own "Remaining
  limitations" already named the exact residual a further reviewer finding then confirmed was not
  acceptable as-is: the `cal_failed` path's `ModeStateMachine_setErrorBits()`/
  `ModeStateMachine_setMode(MODE_IDLE)` pair ran as two separate, unprotected steps after this
  entry's own atomic release confirmed ownership — a brand-new calibration attempt could take over
  in the gap between them, and the stale attempt's own `setMode(MODE_IDLE)` call would then
  terminate that new attempt. SW-050 closes this by combining ownership verification, output
  shutdown, failure reporting, and the MODE_IDLE transition into one atomic operation, applied at
  every calibration-failure exit in `runCalibrationSequence()` (not only the one already flagged
  here).

---

## SW-046 — Rejected calibration completion could leave the temporary zero flux offset active (previously reported, still open after SW-045)

- **Status:** FIXED
- **Severity:** High / **Confidence:** 99%
- **Files/lines:** `Core/Inc/mode_state_machine.h`/`Core/Src/mode_state_machine.c`
  (`ModeStateMachine_releaseCalibrationOutputsIfCurrent()`).
- **Trigger/execution path:** `runCalibrationSequence()` unconditionally sets
  `MotorHAL_setPolePairs(1U); MotorHAL_setFluxOffsetRad(0.f);` at the very top of its sweep (a
  raw-mechanical-angle substitute), for the ENTIRE duration of the sequence, before restoring the
  original values at its tail. SW-045's `ModeStateMachine_releaseCalibrationOutputsIfCurrent()`
  only performs that restore when ownership is CONFIRMED still current — on the "not ours" path,
  it restores NOTHING, reasoning that whoever now owns the transition already owns the resulting
  state. That reasoning is correct only when the new owner is ANOTHER calibration attempt (which
  will overwrite pole_pairs/flux_offset itself, unconditionally, at ITS OWN top, before ever using
  them) — but if the mode changed to something that is NOT calibration at all (confirmed by
  reading every `ModeStateMachine_setMode()` case: none of MODE_DISABLED/MODE_IDLE/MODE_DAMPING/
  the closed-loop group ever touch pole_pairs or flux_offset), NOTHING restores them. Concrete
  sequence: start with an existing valid calibration (nonzero flux offset persisted,
  `calibration_valid=true`); begin a re-calibration attempt (stages `prior_flux_offset` locally,
  sets live flux_offset to 0 for the sweep); a mode change (to IDLE, or directly to a closed-loop
  mode) causes `ModeStateMachine_releaseCalibrationOutputsIfCurrent()` to correctly refuse (return
  0) — but, before this fix, also to leave the LIVE flux_offset stuck at 0 forever, while
  `calibration_valid` still (correctly, from the codebase's own point of view) claims a good
  persisted record exists. A subsequently-entered closed-loop mode would pass
  `mode_state_machine.c`'s readiness gate (which only checks the `calibration_valid` flag, not
  whether the LIVE value actually matches it) and commutate using pole_pairs=1/flux_offset=0
  instead of the real calibrated values, with nothing detecting the mismatch.
- **Independent solution considered vs. supplied recommendation:** the recommendation offered two
  options — "prefer local calibration parameters rather than temporarily changing live commutation
  parameters" (i.e. don't mutate `MotorHAL`'s live state at all during the sweep, only at the
  confirmed-success tail) or "restore them through the ownership-safe handoff... before another
  energized mode can use them." The first option is a significantly larger restructuring of
  `runCalibrationSequence()`'s open-loop drive mechanism (`openLoopSetAngleVoltage()` and its
  underlying `MotorHAL_getFeedback()`-derived `theta_e` currently depend on the LIVE
  pole_pairs/flux_offset being temporarily overridden to produce a raw mechanical-angle
  substitute — switching to a fully local angle computation would touch the sweep's core math, not
  just its cleanup path) — out of proportion to this specific finding, which is about a missing
  RESTORE, not the temporary-override technique itself. The second option was already
  substantially in place (SW-045's atomic function); this fix extends it exactly as recommended,
  adding the missing restore case rather than redesigning the sweep. Verified the "new calibration
  attempt will overwrite it anyway" reasoning explicitly by reading `runCalibrationSequence()`'s
  own top (`MotorHAL_setPolePairs(1U); MotorHAL_setFluxOffsetRad(0.f);`, unconditional, first
  lines of the function body) and confirming no path skips it.
- **Selected implementation:** `ModeStateMachine_releaseCalibrationOutputsIfCurrent()` now
  restores `restore_pole_pairs`/`restore_flux_offset_rad` (but not duty) whenever the mode is no
  longer `MODE_CALIBRATION` at all — in addition to its existing behavior of restoring everything
  (duty included) when ownership is fully confirmed, and restoring nothing when superseded by
  ANOTHER calibration attempt (mode still `MODE_CALIBRATION`, different generation). All three
  outcomes are determined and acted on inside the SAME atomic step as before — this hardening adds
  a case to the existing critical section, it does not reopen a separate check-then-write window.
  The function's boolean return-value contract for the caller is unchanged.
- **Verification performed:** clean full rebuild (`--clean-first`, 46/46 objects, zero warnings,
  link succeeds). `tests/test_pure_logic.c`'s new
  `test_calibration_release_restores_parameters_even_when_superseded()` mirrors the three-way
  decision (own session / superseded by new calibration / lost to a non-calibration mode) with a
  bug-reproduction case confirming the OLD (SW-045-only) logic never restores parameters on the
  "lost to a non-calibration mode" outcome — 92/92 tests pass.
- **Remaining limitations:** not bench-verified against a real induced rejection at each
  completion-tail stage with a subsequent closed-loop mode entry, per the reviewer's own suggested
  verification method ("assert consistency between live parameters, stored parameters, and
  validity"). SW-045's own already-logged residual (`cal_failed` path's few-instruction-scale
  window) is unaffected and remains open.
- **PARTIALLY SUPERSEDED (2026-09-13, see SW-048 below):** this entry's `mode_is_calibration`
  special case withheld the pole_pairs/flux_offset restore whenever ownership was lost to ANOTHER
  calibration attempt, reasoning that attempt would overwrite these values itself before using
  them. That reasoning addressed only what the new attempt WRITES — a further reviewer finding
  caught that `runCalibrationSequence()` also READS the live values first (as its own "prior"
  rollback capture) before overwriting them, so withholding the restore handed the new attempt the
  CANCELLED attempt's temporary (1, 0.0) values as if they were the true prior calibration. SW-048
  removes this special case entirely: the restore is now unconditional whenever ownership is lost,
  for any reason.

---

## SW-047 — Controller voltage limit did not account for the final duty clamp

- **Status:** FIXED
- **Severity:** Medium / **Confidence:** 98%
- **Files/lines:** `Core/Inc/foc_math.h` (new `FOC_DUTY_MIN_F`/`FOC_DUTY_MAX_F`/
  `FOC_DUTY_MARGIN_FACTOR_F`/`FOC_REALIZABLE_VOLTAGE_FRACTION_F`), `Core/Src/current_controller.c`
  (`v_limit` computation), `Core/Src/foc_controller.c` (three voltage-override modes' `v_limit`
  computations; `FOC_DUTY_MIN`/`FOC_DUTY_MAX` moved to the shared header).
- **Trigger/execution path:** newly identified, pre-existing since this codebase's control loops
  were first written — not a regression from any prior fix in this pass. `current_controller.c`'s
  `v_limit = v_bus * FOC_ONE_OVER_SQRT3_F` (the linear, non-overmodulated SVPWM voltage-magnitude
  ceiling) implicitly assumes the final PWM stage can realize any duty in the full `[0, 1]` range.
  But `foc_controller.c`'s `applyPhaseVoltages()` clamps duty to `[FOC_DUTY_MIN_F, FOC_DUTY_MAX_F]`
  = `[0.02, 0.98]` (a bootstrap/current-sense-settling margin) — a narrower, physically-enforced
  range. Confirmed numerically (reproducing the reviewer's own worked example exactly via the real
  `FOC_invParkTransform()`/`FOC_invClarkSVPWM()` formulas): `v_bus=24V`, a 30-degree vector at
  magnitude `v_bus/sqrt(3)~=13.856V` produces centered phase commands `+12V/0V/-12V` (requested
  duties `1.00/0.50/0.00`), which the duty clamp reduces to `0.98/0.50/0.02` — a realized A-C
  voltage of `23.04V` against the requested `24V`, a real ~4% clip the controller's own voltage
  limit considered fully admissible. Worse, `current_controller.c`'s anti-windup saturation check
  (`v_mag_unclamped > cc->v_limit`) uses this SAME uncorrected, larger ceiling, so it never
  recognizes this actuator-stage clipping as saturation and keeps integrating as though the full
  commanded voltage were actually delivered — a real integrator wind-up risk whenever a sustained
  command sits in this 4%-wide gap.
- **Independent solution considered vs. supplied recommendation:** the recommendation offered a
  conservative, angle-independent bound — `(DUTY_MAX-DUTY_MIN) * v_bus/sqrt(3)` — as well as two
  more precise alternatives (an angle-dependent realizable-voltage limit, or feeding actual
  modulation saturation back into anti-windup). The conservative bound was adopted directly: it is
  a single multiplicative correction applied at every existing `v_bus/sqrt(3)` call site, requires
  no new per-tick computation (angle-dependent limiting would need sector/angle logic this
  codebase's min-max-centered SVPWM technique doesn't otherwise carry), and is provably safe at
  every vector angle (confirmed by a 360-degree sweep in the new host test, not just the reviewer's
  single 30-degree worked example) — whereas an angle-dependent limit would need its own
  correctness argument and is more complex for a Medium-severity, first-identified finding.
  Feeding real modulation saturation back into anti-windup (the recommendation's third option) is a
  larger architectural change (the anti-windup check currently only sees the pre-duty voltage
  vector, not `applyPhaseVoltages()`'s own per-phase clamp decisions) — logged as a
  possible-future-refinement, not implemented, since the conservative bound already correctly
  closes the actual defect (a real, currently-inadmissible vector no longer being reported as
  admissible).
- **Selected implementation:** `FOC_DUTY_MIN_F`/`FOC_DUTY_MAX_F` (moved from `foc_controller.c`,
  values unchanged) and two new derived constants in `foc_math.h`:
  `FOC_DUTY_MARGIN_FACTOR_F = (FOC_DUTY_MAX_F - FOC_DUTY_MIN_F)` (0.96) and
  `FOC_REALIZABLE_VOLTAGE_FRACTION_F = FOC_ONE_OVER_SQRT3_F * FOC_DUTY_MARGIN_FACTOR_F`. Every
  `v_bus * FOC_ONE_OVER_SQRT3_F` voltage-magnitude ceiling in this codebase now uses
  `v_bus * FOC_REALIZABLE_VOLTAGE_FRACTION_F` instead: `current_controller.c`'s `v_limit` (used for
  both the anti-windup check and the final output clamp — reviewer's request to keep the two
  consistent is satisfied automatically, since both already shared the same field) and
  `foc_controller.c`'s three voltage-override modes (`MODE_VQD_OVERRIDE`, `MODE_VALPHABETA_OVERRIDE`,
  `MODE_VABC_OVERRIDE`) — the reviewer's own "review the override paths for the same consistency"
  point.
- **Verification performed:** clean full rebuild (`--clean-first`, 46/46 objects, zero warnings,
  link succeeds). `tests/test_pure_logic.c`'s new `test_voltage_limit_accounts_for_duty_clamp()`
  hand-mirrors the exact production `FOC_invParkTransform()`/`FOC_invClarkSVPWM()` formulas (read
  verbatim from `foc_math.c`) plus `applyPhaseVoltages()`'s duty formula: (1) reproduces the
  reviewer's own +12V/0V/-12V worked example exactly at the OLD ceiling, confirming it requires
  duty clipping (bug reproduction); (2) confirms the SAME 30-degree vector at the NEW, corrected
  ceiling does not require clipping; (3) sweeps a full 360-degree vector-angle rotation at the new
  ceiling and confirms none of the 72 sampled angles require clipping, per the reviewer's own
  general verification method (not just the single worked example) — 96/96 tests pass.
- **Remaining limitations:** the fix is intentionally conservative (worst-case-angle bound, not an
  exact per-angle realizable-voltage limit) — actual usable voltage headroom is slightly less than
  the theoretical maximum at most vector angles (exactly matching at the 30-degree/90-degree/etc.
  worst-case angles, per the host test). Feeding real modulation saturation back into anti-windup
  (the recommendation's alternative) is not implemented — logged as a possible future refinement,
  not a current defect. Not bench-verified against real hardware; this is a pure control-math
  correction, no hardware dependency either way.
- **PARTIALLY SUPERSEDED (2026-09-13, see SW-051 below):** the corrected
  `FOC_REALIZABLE_VOLTAGE_FRACTION_F` ceiling was applied uniformly to all three voltage-override
  modes, including `MODE_VABC_OVERRIDE` — but that mode deliberately bypasses the CENTERED SVPWM
  technique (`FOC_invClarkSVPWM()`) this ceiling's 0.96 margin was actually derived against. A
  further reviewer finding caught that the SAME correction, applied through
  `MODE_VABC_OVERRIDE`'s pre-existing Clarke-transform-equivalent-magnitude check, does not
  actually bound this mode's realized per-phase duty — both because raw (uncentered) commands have
  a worse peak-to-magnitude ratio than centered ones, and because the Clarke transform is
  mathematically blind to any common-mode component. SW-051 replaces that mode's check with a
  direct peak-per-phase-voltage check instead of reusing this entry's magnitude-based ceiling.

---

## SW-048 — Replacement calibration inherited temporary parameters from the cancelled attempt (previously reported, still open after SW-046)

- **Status:** FIXED
- **Severity:** High / **Confidence:** 99%
- **Files/lines:** `Core/Inc/mode_state_machine.h`/`Core/Src/mode_state_machine.c`
  (`ModeStateMachine_releaseCalibrationOutputsIfCurrent()`).
- **Trigger/execution path:** SW-046's `mode_is_calibration` special case withheld the
  pole_pairs/flux_offset restore whenever ownership was lost to ANOTHER calibration attempt B,
  reasoning "B's own `runCalibrationSequence()` will overwrite pole_pairs=1/flux_offset=0 itself
  before using them, so leaving them untouched here is safe." That reasoning addressed only what B
  WRITES — a further reviewer finding caught that `runCalibrationSequence()`'s own first lines
  (`pole_pairs = MotorHAL_getPolePairs(); prior_flux_offset = MotorHAL_getFluxOffsetRad();`) READ
  the live values FIRST, capturing them as B's own "prior"/rollback values, BEFORE overwriting them
  to the temporary raw-angle substitute. Concrete sequence, matching the reviewer's own numbered
  walkthrough exactly: (1) attempt A captures the real pole_pairs=14/nonzero flux offset locally,
  then sets the live values to (1, 0.0) for its own sweep; (2) a racing CAN request hands
  MODE_CALIBRATION to attempt B (generation advances); (3) A's cleanup sees the generation mismatch
  and, per SW-046's `mode_is_calibration` special case, does NOT restore; (4) B starts and captures
  `pole_pairs=1`/`prior_flux_offset=0` — A's cancelled TEMPORARY values, not the true originals; (5)
  B's sweep math and, if its own checks pass, its PERSISTED result all use the wrong pole-pair
  count, and even a failed B would roll back to (1, 0.0) rather than the true original 14/nonzero
  offset. Confirmed by direct read of `runCalibrationSequence()`'s own first lines and
  `ModeStateMachine_releaseCalibrationOutputsIfCurrent()`'s (SW-046) branch structure.
- **Independent solution considered vs. supplied recommendation:** the recommendation offered two
  options — "keep authoritative calibration parameters separate from temporary working values" (a
  larger restructuring, same category already declined for the SAME reason in SW-046: it would
  touch the sweep's own open-loop angle computation, not just this cleanup path) or "complete
  restoration before dispatching the replacement session." The second option was already
  substantially in place (SW-045/046's atomic function); this fix corrects it rather than adding a
  new mechanism. Re-derived SW-046's own "B will overwrite them, so it's safe to skip" reasoning
  from first principles and found it incomplete in exactly the way the reviewer describes: since
  `runCalibrationSequence()` calls for two different calibration attempts are PROVABLY serialized
  (both dispatched from the same single-threaded `FocController_service()` call site — B's own
  sequence cannot begin executing until A's blocking call fully returns), restoring the TRUE
  original values here, atomically, before A returns, can NEVER race B's own capture (which
  provably has not run yet) — removing the special case is strictly safe, not just safe-enough.
- **Selected implementation:** `ModeStateMachine_releaseCalibrationOutputsIfCurrent()`'s
  `mode_is_calibration`-gated branch is removed; `MotorHAL_setPolePairs(restore_pole_pairs)`/
  `MotorHAL_setFluxOffsetRad(restore_flux_offset_rad)` now run unconditionally whenever ownership
  has been lost (in addition to the existing unconditional restore when ownership is confirmed
  still current) — only the DUTY restore remains conditional on still owning the session, since
  duty is the one output actually contended with whatever mode/attempt is CURRENTLY driving it.
  This simplifies the function (one fewer branch) rather than complicating it further.
- **Verification performed:** clean full rebuild (`--clean-first`, 46/46 objects, zero warnings,
  link succeeds — FLASH usage decreased slightly, consistent with removing a branch). Updated
  `tests/test_pure_logic.c`'s existing
  `test_calibration_release_restores_parameters_even_when_superseded()` to assert the corrected
  outcome (previously asserted the now-wrong SW-046-only behavior) with an explicit
  bug-reproduction case, and added a new
  `test_calibration_replacement_captures_true_prior_not_temporary_values()` that directly
  simulates the reviewer's own suggested software test (`pole_pairs=14`, nonzero offset, A
  superseded mid-sweep, confirms B captures 14 and the original offset, not 1 and 0) — 99/99 tests
  pass.
- **Remaining limitations:** not bench-verified against a real induced replacement-session
  interleave with a subsequent successful (persisting) B attempt. SW-045's own already-logged
  `cal_failed`-path residual (few-instruction-scale window) is unaffected and remains open.

---

## SW-049 — Closed-loop operation could begin before cancelled calibration restored parameters

- **Status:** FIXED
- **Severity:** High / **Confidence:** 98%
- **Files/lines:** `Core/Inc/mode_state_machine.h`/`Core/Src/mode_state_machine.c` (new
  `s_calibration_params_pending_cleanup`, `ModeStateMachine_beginCalibrationParamOverride()`,
  the closed-loop/override group's readiness gate, and
  `ModeStateMachine_releaseCalibrationOutputsIfCurrent()`'s flag clear), `Core/Src/foc_controller.c`
  (`runCalibrationSequence()`, new call to `ModeStateMachine_beginCalibrationParamOverride()`).
- **Trigger/execution path:** SW-045/046/048 correctly close the race around RESTORING
  pole_pairs/flux_offset once a calibration attempt ends, but a further reviewer finding identified
  a deeper, structural gap those fixes don't touch: `runCalibrationSequence()`'s temporary
  pole_pairs=1/flux_offset=0 substitution stays LIVE in `MotorHAL` for the sweep's ENTIRE blocking
  duration, and `s_mode` can be moved away from `MODE_CALIBRATION` by a racing CAN request (the
  already-established two-step "illegal transition forces MODE_IDLE, a second queued request then
  legally enters the target mode" pattern, SW-037) well BEFORE this main-loop-blocking sequence
  ever notices the abort and reaches its own cleanup. Concrete sequence, matching the reviewer's own
  numbered walkthrough: on a PREVIOUSLY-calibrated unit (`calibration_valid`/encoder/current-offsets
  all still valid from a prior session, none of which know or care that a NEW calibration is
  currently mid-flight), a CAN request into e.g. `MODE_CURRENT` can legally succeed while the
  temporary substitute is still live — the very next 10kHz `FocController_tick()` then commutates
  using the WRONG (temporary) pole_pairs/flux_offset, applying real, physically-wrong current, for
  however long it takes the abandoned calibration sequence to notice and restore. Restoring
  eventually (already correctly handled) does not undo whatever incorrect control action already
  happened during that window.
- **Independent solution considered vs. supplied recommendation:** the recommendation offered two
  options — "introduce a calibration-active/cleanup-pending inhibit that remains asserted until
  cleanup finishes" or "eliminate temporary changes to live commutation parameters." The second
  option is the same larger sweep-math restructuring already declined twice for the same
  proportionality reason (SW-046, SW-048); the first option matches this codebase's own existing,
  proven pattern (`s_flash_op_in_progress`/`ModeStateMachine_beginFlashOp()`/`endFlashOp()`, SW-024)
  almost exactly, so it was adopted directly rather than inventing a new mechanism shape. Explicitly
  verified the new flag does NOT need to gate `MODE_CALIBRATION`'s own entry (a second attempt
  legitimately superseding a first is already correctly handled via `s_calibration_generation`, an
  intentionally different, already-working mechanism) or `MODE_DAMPING`'s entry (commands zero duty
  unconditionally and does not depend on pole_pairs/flux_offset for correctness, matching that
  mode's own pre-existing exemption from the encoder/current-offset/calibration-validity checks in
  the same gate). Considered the recommendation's second sentence ("cancellation can also occur
  between a calibration ownership check and its next unprotected duty write") as describing why
  patching the sweep loop with MORE per-iteration ownership checks would not fully solve this
  (the same TOCTOU class already established) rather than as a wholly separate defect — the
  inhibit, not more checks, is the fix that actually closes the window.
- **Selected implementation:** `s_calibration_params_pending_cleanup` (mode_state_machine.c), set
  by the new `ModeStateMachine_beginCalibrationParamOverride()` (called by
  `runCalibrationSequence()` immediately before it overrides `pole_pairs`/`flux_offset`) and
  cleared atomically, together with the actual restore, inside the existing
  `ModeStateMachine_releaseCalibrationOutputsIfCurrent()` (already required on every exit path by
  SW-045/046/048 — no new call site needed for the clear). The closed-loop/override group's
  readiness gate now additionally requires `!s_calibration_params_pending_cleanup`, refusing entry
  with the existing `ERROR_NOT_READY` bit, exactly matching the `s_flash_op_in_progress` precedent
  already present in the same gate.
- **Verification performed:** clean full rebuild (`--clean-first`, 46/46 objects, zero warnings,
  link succeeds). Traced every `return` path inside `runCalibrationSequence()` after the flag is
  set, confirming all of them pass through `ModeStateMachine_releaseCalibrationOutputsIfCurrent()`
  first (so the flag is always cleared once set). `tests/test_pure_logic.c`'s new
  `test_readiness_gate_blocks_during_calibration_param_override()` mirrors the gate decision with a
  bug-reproduction case (the OLD gate reports "ready" on a previously-calibrated unit regardless of
  whether a calibration is currently overriding live parameters, since it had no way to observe
  that fact) and confirms the fixed gate correctly refuses, then re-allows entry once the flag
  clears — 103/103 tests pass.
- **Remaining limitations:** the residual, narrower risk the recommendation's second sentence
  describes (a mid-sweep duty write from a superseded calibration attempt landing during a
  DIFFERENT, currently-active calibration attempt's own sweep) is not separately solved here —
  MODE_DAMPING/MODE_IDLE entries during this window are already safe by construction (PWM is
  disabled on any mode transition, and MODE_DAMPING's own 10kHz duty=0 reassertion self-corrects
  within one tick), and a calibration-vs-calibration mid-sweep duty collision is a narrower,
  lower-consequence variant of the SAME class of race already tracked since SW-037/045, not
  specific to closed-loop entry. Not bench-verified against a real induced IDLE-to-CURRENT
  transition injected during each blocking calibration stage, per the reviewer's own suggested
  verification method.
- **PARTIALLY SUPERSEDED (2026-09-13, see SW-052 and SW-053 below):** two further reviewer
  findings identified that this entry's own mechanisms were incomplete. First,
  `ModeStateMachine_beginCalibrationParamOverride()` as introduced here was a bare, unconditional
  flag set with NO ownership check — the blocking encoder poll between the caller's last
  `calibrationAborted()` check and this call gives a racing CAN request room to move a
  previously-calibrated unit into a closed-loop mode before the pending-cleanup flag (and the
  temporary override) was ever applied, letting the stale attempt corrupt that new mode's live
  parameters (SW-052). Second, this entry's own "Remaining limitations" above under-assessed the
  mid-sweep-duty-write residual as merely a narrower, lower-consequence variant not worth separate
  attention — a further finding showed it can corrupt a genuinely NEW calibration attempt's own
  current-offset calibration, not just cause a transient one-tick glitch (SW-053).

---

## SW-050 — Failed calibration could still force a replacement session into IDLE (already acknowledged, now closed)

- **Status:** FIXED
- **Severity:** High / **Confidence:** 99%
- **Files/lines:** `Core/Inc/mode_state_machine.h`/`Core/Src/mode_state_machine.c` (new
  `ModeStateMachine_failCalibrationIfCurrent()`), `Core/Src/foc_controller.c`
  (`runCalibrationSequence()`'s three calibration-failure exits).
- **Trigger/execution path:** SW-045's own "Remaining limitations" already named this exact
  residual and left it open, reasoning the window was short enough to accept: every
  calibration-failure exit reported `ERROR_CALIBRATION_ERROR` and forced `MODE_IDLE` via two
  SEPARATE, unprotected calls (`ModeStateMachine_setErrorBits()` then
  `ModeStateMachine_setMode(MODE_IDLE)`), with no ownership check covering the gap between them (or,
  for the site right after `ModeStateMachine_releaseCalibrationOutputsIfCurrent()` confirms
  ownership, between that confirmation and this later, separate transition). A further reviewer
  finding pressed on this directly: a brand-new calibration attempt B can take over
  `MODE_CALIBRATION` in that gap (the ordinary `MODE_CALIBRATION -> MODE_IDLE -> MODE_CALIBRATION`
  two-step, generation advances, already established as reachable within one FDCAN ISR drain since
  SW-037), and the stale attempt A's own unprotected `setMode(MODE_IDLE)` call would then force B's
  brand-new, legitimate session back to `MODE_IDLE` too, terminating it. Auditing every calibration
  failure exit (per the reviewer's own explicit request) found this same unprotected
  `setErrorBits()`-then-`setMode()` shape at THREE sites, not just the one already flagged: the
  bus-voltage-wait-timeout exit, the encoder-freshness-check exit (both before the temporary
  pole_pairs/flux_offset override is ever applied), and the `cal_failed` tail exit (after the
  atomic release call). A fourth site — the persistence save-failure branch — was confirmed safe
  as-is: it runs while the flash-op reservation is still held, which already structurally refuses
  any new `MODE_CALIBRATION` entry, so no new attempt can take over during that specific window.
- **Independent solution considered vs. supplied recommendation:** the recommendation ("combine
  ownership verification, failure reporting, output shutdown, and the transition to IDLE into one
  generation-aware operation. Audit the earlier calibration failure exits for the same pattern") was
  adopted directly — both the mechanical shape (matching
  `ModeStateMachine_completeCalibrationAndReserveFlash()`'s own established atomic pattern) and the
  explicit audit request, which surfaced two additional vulnerable sites beyond the one originally
  cited. Verified the "output shutdown" component specifically: the ORIGINAL code's
  `ModeStateMachine_setMode(MODE_IDLE)` call already disabled PWM as an automatic side effect (that
  function unconditionally calls `MotorHAL_disablePWM()` at the top of its own critical section for
  every transition) — the new atomic function replicates this explicitly (with the same
  emergency-disable/`ERROR_POWERSTAGE_ERROR` fallback already used elsewhere in this file) rather
  than calling the full, heavier `ModeStateMachine_setMode()` function itself (which would
  redundantly attempt to disable PWM a second time and re-run switch-case logic this call site does
  not need) — a direct `s_mode = MODE_IDLE` write, matching the SAME pattern already used in
  `ModeStateMachine_completeCalibrationAndReserveFlash()`'s own disablePWM-failure branch.
- **Selected implementation:** `ModeStateMachine_failCalibrationIfCurrent(expected_generation)`
  atomically checks `s_mode == MODE_CALIBRATION && s_calibration_generation == expected_generation`
  and, only if true, disables PWM, reports `ERROR_CALIBRATION_ERROR`, and forces `s_mode =
  MODE_IDLE` — all inside one critical section. Replaces the separate
  `ModeStateMachine_setErrorBits(ERROR_CALIBRATION_ERROR); ModeStateMachine_setMode(MODE_IDLE);`
  pair at all three vulnerable exits in `runCalibrationSequence()`. The caller does not need to
  branch on the return value (unlike `ModeStateMachine_completeCalibrationAndReserveFlash()`,
  whose caller must apply/skip persistence based on the result) — either outcome, the correct
  action is simply to return.
- **Verification performed:** clean full rebuild (`--clean-first`, 46/46 objects, zero warnings,
  link succeeds). `tests/test_pure_logic.c`'s new
  `test_calibration_failure_transition_guards_against_session_confusion()` mirrors the ownership
  decision with a bug-reproduction case, and
  `test_calibration_replacement_survives_prior_attempt_failure_handling()` directly simulates the
  reviewer's own suggested software test ("start B immediately after A's release helper returns; A's
  failure handling must not alter B's mode or outputs") — 109/109 tests pass.
- **Remaining limitations:** not bench-verified against a real induced replacement-session
  interleave landing specifically between the release call and the failure-transition call. No new
  fault-philosophy question raised — this is the same category of mechanical ownership-race fix as
  SW-037/045/046/048/049, not a new threshold or response-policy decision.

---

## SW-051 — The corrected voltage limit still did not protect raw ABC override from clipping

- **Status:** FIXED
- **Severity:** Medium / **Confidence:** 99%
- **Files/lines:** `Core/Src/foc_controller.c` (`MODE_VABC_OVERRIDE`'s limiting logic).
- **Trigger/execution path:** SW-047 applied `FOC_REALIZABLE_VOLTAGE_FRACTION_F` (v_bus/sqrt(3)
  scaled by the duty-clamp margin) uniformly to all three voltage-override modes' limiting checks.
  For `MODE_VQD_OVERRIDE`/`MODE_VALPHABETA_OVERRIDE` (both route through `FOC_invClarkSVPWM()`'s
  centering injection) this is correct — the 0.96 margin was specifically derived against
  CENTERED SVPWM's own worst-case magnitude-to-peak-phase ratio. `MODE_VABC_OVERRIDE` deliberately
  does NOT route through that centering (by design, to preserve raw phase semantics — its own
  existing doc comment already explains why), yet its pre-existing limiting check reused the SAME
  Clarke-transform-equivalent-magnitude approach and the SAME corrected ceiling. A further reviewer
  finding identified two compounding reasons this doesn't work: (1) an uncentered command has a
  WORSE (larger) peak-phase-to-magnitude ratio than a centered one for the same nominal magnitude —
  confirmed via the reviewer's own reproduction: `v_bus=24V`, `(va,vb,vc)=(12,-6,-6)V` has
  Clarke-equivalent magnitude exactly 12V (comfortably under the 13.302V limit, left unscaled), yet
  `duty_a = 0.5+12/24 = 1.00` still clips to 0.98, realizing 17.52V of the intended 18V A-B
  difference; (2) more fundamentally, the Clarke transform is mathematically BLIND to any
  common-mode/zero-sequence component added equally to all three phases (verified algebraically:
  both `v_alpha`'s and `v_beta`'s formulas subtract equal contributions from all three inputs,
  canceling any shared offset exactly) — a command with a large common-mode component can drive one
  phase's absolute voltage (and duty) far out of range while the computed "magnitude" never moves.
- **Independent solution considered vs. supplied recommendation:** the recommendation ("give raw
  ABC mode its own realizability check against each phase's available voltage range. Reject
  out-of-range commands or scale all three consistently... do not silently introduce centering if
  preserving raw ABC commands is intentional") was adopted directly, choosing the "scale
  consistently" option over "reject" to preserve this mode's existing, established philosophy
  (uniform 3-phase attenuation preserving relative shape, already the behavior for the
  magnitude-exceeded case before this fix) rather than introducing a new, more disruptive
  all-or-nothing behavior. Explicitly did NOT introduce centering (`FOC_invClarkSVPWM()`) into this
  path, matching the recommendation's own closing instruction and this mode's own pre-existing,
  documented rationale for staying uncentered.
- **Selected implementation:** replaced the Clarke-transform-equivalent-magnitude check with a
  direct peak-per-phase-voltage check: `v_phase_limit = v_bus * (FOC_DUTY_MARGIN_FACTOR_F * 0.5f)`
  (the exact symmetric per-phase voltage range `applyPhaseVoltages()`'s duty clamp can realize,
  derived directly from the SAME `FOC_DUTY_MARGIN_FACTOR_F` SW-047 introduced, applied to the
  correct quantity for this mode instead of reusing the centered-SVPWM-specific combined fraction).
  If `max(|va|,|vb|,|vc|)` exceeds this limit, all three phases are scaled down by the same factor
  (unchanged uniform-scaling philosophy) — otherwise left untouched. This check is immune to both
  failure modes above: it reacts directly to whatever the true worst phase voltage is (common-mode
  included), and does not rely on any centering-specific ratio that never applied to this mode.
- **Verification performed:** clean full rebuild (`--clean-first`, 46/46 objects, zero warnings,
  link succeeds). `tests/test_pure_logic.c`'s new
  `test_vabc_override_uses_peak_phase_realizability_check()` reproduces the reviewer's own
  `(12,-6,-6)V` worked example exactly (confirms the OLD check reports it as safe while duty_a
  genuinely exceeds the clamp, and the NEW check correctly scales it so no further clipping is
  needed), plus a separate common-mode-component case (per the reviewer's own suggested test
  scope) confirming the OLD check is blind to a large shared offset while the NEW check correctly
  detects and scales it — 116/116 tests pass.
- **Remaining limitations:** none beyond this codebase's existing, already-logged calibration/
  control-math limitations; this is a self-contained, single-mode correctness fix. Not
  bench-verified against real hardware — a pure control-math correction, no hardware dependency
  either way.

---

## SW-052 — A cancelled calibration could begin overriding parameters after another mode had started

- **Status:** FIXED
- **Severity:** High / **Confidence:** 99%
- **Files/lines:** `Core/Inc/mode_state_machine.h`/`Core/Src/mode_state_machine.c`
  (`ModeStateMachine_beginCalibrationParamOverride()`), `Core/Src/foc_controller.c`
  (`runCalibrationSequence()`'s call to it).
- **Trigger/execution path:** SW-049 introduced `s_calibration_params_pending_cleanup` specifically
  to close the window between "a racing mode change succeeds" and "the calibration sequence
  notices and restores its temporary parameters," but `ModeStateMachine_beginCalibrationParamOverride()`
  itself — the function that SETS that flag and applies the temporary pole_pairs=1/flux_offset=0
  substitute — was a bare, unconditional write with no ownership check of its own. A further
  reviewer finding traced the exact sequence: calibration passes its ownership check, then performs
  the blocking initial encoder poll (`pollEncoderAndCheckFresh()`, a real I2C transaction); DURING
  that poll, a racing CAN request can legally move a previously-calibrated unit into a closed-loop
  mode, since the pending-cleanup flag isn't set yet — SW-049's own gate cannot block what it
  doesn't yet know is happening. The old calibration attempt then resumes, calls the unconditional
  `beginCalibrationParamOverride()`, and applies its temporary substitute directly on top of that
  now-active mode's live commutation parameters — with the 10kHz control ISR free to commutate on
  them before the stale attempt ever detects the supersession and restores. Confirmed the exact
  mechanism the reviewer's own framing highlights: "setting an entry-inhibit flag does not stop a
  mode that has already entered."
- **Independent solution considered vs. supplied recommendation:** the recommendation ("make
  beginning calibration's temporary override a generation-aware atomic operation... verify the
  expected generation still owns calibration... establish the inhibit and temporary parameters
  within the protected operation... alternatively, eliminate temporary changes to live commutation
  parameters") was adopted directly, choosing the atomic-operation option over eliminating the
  temporary-override technique for the same proportionality reason already applied twice before
  (SW-046, SW-048): redesigning the sweep's own open-loop angle math is a materially larger change
  than closing a missing ownership check.
- **Selected implementation:** `ModeStateMachine_beginCalibrationParamOverride()` now takes
  `expected_generation`, atomically re-verifies `s_mode == MODE_CALIBRATION &&
  s_calibration_generation == expected_generation`, and ONLY if true, sets the pending-cleanup flag
  AND applies the temporary substitute together, inside the same critical section — matching
  `ModeStateMachine_completeCalibrationAndReserveFlash()`'s and
  `ModeStateMachine_releaseCalibrationOutputsIfCurrent()`'s established shape. Returns 0 (nothing
  touched at all) if a different mode/attempt already owns the controller; the caller treats this
  exactly like `calibrationAborted()` returning true.
- **Verification performed:** clean full rebuild (`--clean-first`, 46/46 objects, zero warnings,
  link succeeds). `tests/test_pure_logic.c`'s new
  `test_calibration_param_override_guards_against_session_confusion()` mirrors the ownership
  decision with a bug-reproduction case — 122/122 tests pass (combined with SW-053's own new test,
  documented below).
- **Remaining limitations:** not bench-verified against a real induced IDLE-to-CURRENT transition
  injected immediately before override setup, per the reviewer's own suggested verification method.

---

## SW-053 — An obsolete calibration could still write non-neutral duty into its replacement session

- **Status:** FIXED
- **Severity:** High / **Confidence:** 98%
- **Files/lines:** `Core/Inc/mode_state_machine.h`/`Core/Src/mode_state_machine.c` (new
  `ModeStateMachine_setCalibrationDutyIfCurrent()`), `Core/Src/foc_controller.c`
  (`applyPhaseVoltages()` split into a pure `computePhaseDuty()` plus a new
  `applyCalibrationPhaseVoltagesIfCurrent()`, `openLoopSetAngleVoltage()` and all four of its call
  sites).
- **Trigger/execution path:** every prior fix in this ownership-race series (SW-037/045/046/048/049/
  050/052) protected the calibration sequence's ENTRY, CLEANUP, and PARAMETER-OVERRIDE steps, but
  the sweep/ramp loops' own per-iteration OPEN-LOOP DUTY COMMANDS were never brought under the same
  discipline. Each iteration checks `calibrationAborted(my_generation)` once at the top, then
  performs one or more blocking operations (`MotorHAL_serviceBusVoltage()`, `HAL_Delay()`,
  `pollEncoderAndCheckFresh()`'s I2C transaction) BEFORE actually calling
  `openLoopSetAngleVoltage()` — any of which gives a racing CAN request room to hand
  `MODE_CALIBRATION` to a brand-new attempt B (whose own mode-entry atomically sets neutral duty)
  before the stale attempt's OWN duty write runs. That write, calling `MotorHAL_setPhaseDuty()`
  directly with no ownership check, would then silently overwrite B's just-established neutral duty
  with the stale attempt's own non-neutral open-loop voltage. Because
  `ModeStateMachine_releaseCalibrationOutputsIfCurrent()` deliberately never touches duty on the
  "not ours" path (by design — B now owns it), NOTHING corrects this before B's own sequence reaches
  `MotorHAL_calibrateCurrentOffsets()`, sampling "zero-current" ADC offsets while the stale
  attempt's real, non-zero voltage command is still applied — silently corrupting B's current-sense
  zero-offset calibration for its entire session. This is precisely the residual SW-049's own
  "Remaining limitations" had dismissed as a narrower, lower-consequence variant not worth separate
  attention; this finding shows it corrupts a whole downstream calibration step, not merely a
  transient one-tick glitch.
- **Independent solution considered vs. supplied recommendation:** the recommendation offered
  "protect every calibration output commit with a fresh generation check in the same bounded
  operation as the duty write," an alternative of "prevent a replacement session from acquiring
  outputs until the old session acknowledges cancellation," and explicitly warned against holding
  interrupts disabled across ADC polling, I2C transactions, or calibration delays. The
  per-write-atomic-check option was adopted: it requires no new cross-attempt handshake/acknowledgment
  protocol (the "prevent acquisition" alternative would need one), and, critically, VERIFIED that
  once B's mode-entry atomically establishes neutral duty together with its own generation
  increment (both already one PRIMASK critical section, pre-existing), PRIMASK's own
  priority-independent exclusion means A's later generation-gated write attempt and B's mode-entry
  can never observe inconsistent state — REGARDLESS of which runs first, the interleaving is always
  resolved correctly, fully confirming B's neutral duty can never be corrupted again once
  established. This also directly satisfies the recommendation's explicit "do not hold interrupts
  disabled across ADC polling, I2C transactions, or calibration delays": each new atomic operation
  wraps only a fast register write, never any of those.
- **Selected implementation:** `applyPhaseVoltages()`'s voltage-to-duty conversion was split out
  into a pure `computePhaseDuty()` helper (no `MotorHAL` call), shared by the existing
  `applyPhaseVoltages()` (used by `FocController_tick()`'s real-time paths, unchanged) and a new
  `applyCalibrationPhaseVoltagesIfCurrent()`, which routes the actual duty write through the new
  `ModeStateMachine_setCalibrationDutyIfCurrent(expected_generation, ...)` — an atomic
  ownership-check-and-write, returning 0 with duty left completely untouched if a different
  attempt/mode now owns `MODE_CALIBRATION`. `openLoopSetAngleVoltage()` now takes `my_generation`
  and returns this result; all four call sites (the initial voltage apply, the ramp loop, and both
  sweep loops) now check the return value and treat a 0 exactly like `calibrationAborted()`
  returning true (`cal_aborted = 1U; break;`, or an equivalent early return at the non-loop call
  site).
- **Verification performed:** clean full rebuild (`--clean-first`, 46/46 objects, zero warnings,
  link succeeds). Confirmed no stray unguarded `openLoopSetAngleVoltage()` call sites remain (all
  four now pass `my_generation` and check the return value). `tests/test_pure_logic.c`'s new
  `test_calibration_duty_write_guards_against_session_confusion()` mirrors the ownership decision
  with a bug-reproduction case matching the reviewer's own forward-sweep scenario — 122/122 tests
  pass.
- **Remaining limitations:** not bench-verified against a real induced replacement-session entry
  landing between every specific calibration ownership check and its subsequent duty write, per the
  reviewer's own suggested verification method.

---

## Build and static-verification results (third pass, findings 1-8 + SW-031 through SW-053 follow-ups)

`cmake --build --preset Debug --clean-first` — clean, zero warnings, zero errors, link succeeds.
`tests/test_pure_logic.c` (MSVC `cl.exe`, `/W4`) — 122/122 characterization tests pass, zero
warnings. See `docs/decisions.md` (`D-FW-2026-09-12-05` through `D-FW-2026-09-13-08`) for the
corresponding decision entries.

## Remaining software limitations (third pass)

- SW-024's flash/CAN race fix removes the race structurally but was not bench-verified against real
  FDCAN-ISR timing.
- SW-025's tracker is intentionally scoped to `FocController_tick()` only —
  `mode_state_machine.c`'s one-shot mode-entry gate retains the same narrow, documented periodicity
  limitation as before this pass.
- SW-028's fix roughly doubles the effective control-loop gain relationship versus what the
  existing (already-flagged-conservative) gains were chosen against — bench retuning required.
- SW-029's residual multi-turn-unwrap-direction ambiguity across a long dropout is inherent, not
  newly introduced.
- SW-030's escalated-recovery gap (indefinite `START_FAILED` if `ADC_ConversionStop()` itself fails)
  is not resolved, only made diagnosable.
- SW-033's `MOTOR_HAL_BUS_VOLTAGE_MAX_STALE_TICKS` (500 calls) assumes `FocController_tick()`'s
  actual driving rate stays at its documented nominal 10kHz — not bench-verified.
- SW-035's Owner decision (should a long-enough encoder dropout invalidate accumulated position and
  require an explicit recovery action before `MODE_POSITION` resumes?) is open, not decided or
  invented here.
- SW-036's Owner decision (bounded retry vs. a new persistent-inhibit ADC-recovery policy, and
  whether/how a full ADC reinitialization should ever be attempted) is open, not decided or invented
  here.
- SW-037's fix is a static trace of the FDCAN-ISR-drain / mode-state-machine / calibration-sequence
  interaction, not bench-verified against a real induced multi-CAN-request interleave.
- SW-038's fix is likewise a static trace of ISR-vs-main-loop timing, not bench-verified against a
  real induced energized-mode-at-completion-boundary race.
- SW-039's `FOC_CAL_WAIT_CHUNK_MS` (10ms) response budget is a first-cut choice, not bench-tuned.
- SW-040's Owner decision (carried forward from SW-035, unchanged: should a sufficiently long
  dropout require an explicit recovery action rather than silently resuming?) is open, not decided
  or invented here.
- SW-041's Owner decision (carried forward from SW-036, unchanged: auto-clear vs. explicit
  acknowledgment, and whether persistence should escalate to an actual inhibit) is open, not decided
  or invented here.
- SW-042's fix is not bench-verified against this board's real AS5600L I2C poll timing — the
  ~800-900us figure it's motivated by is `position_controller.h`'s own documented estimate.
- SW-043's fix is not bench-verified against every possible position-decimator-phase alignment of
  an injected encoder loss/recovery.
- SW-045's residual few-instruction-scale race on the `cal_failed` path's error/mode-force calls
  (see its own entry) is a considered, bounded gap, not fully eliminated.
- SW-046's fix is not bench-verified against a real induced rejection with a subsequent
  closed-loop mode entry.
- SW-047's fix is intentionally conservative (worst-case-angle bound); an exact per-angle
  realizable-voltage limit, or feeding real modulation saturation back into anti-windup, are logged
  as possible future refinements, not implemented.
- SW-048's fix is not bench-verified against a real induced replacement-session interleave with a
  subsequent successful (persisting) replacement attempt.
- SW-049's residual calibration-vs-calibration mid-sweep duty-write collision (see its own entry)
  is a narrower, lower-consequence variant of an already-tracked race class, not separately solved.
- SW-050's fix is not bench-verified against a real induced replacement-session interleave landing
  specifically between the release call and the failure-transition call.
- SW-051's fix is a self-contained control-math correction, not bench-verified against real
  hardware.
- SW-052's fix is not bench-verified against a real induced IDLE-to-CURRENT transition injected
  immediately before override setup.
- SW-053's fix is not bench-verified against a real induced replacement-session entry landing
  between every specific calibration ownership check and its subsequent duty write.
- Do not claim hardware validation from a clean build or passing host tests — none of the fixes in
  this pass have been exercised on real hardware.
