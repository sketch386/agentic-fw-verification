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

## Build and static-verification results

`cmake --preset Debug` (fresh reconfigure) then `cmake --build --preset Debug` — clean, zero
warnings, zero errors, link succeeds. See `docs/decisions.md` D-FW-2026-09-12-03 for the exact
memory-usage figures.

## Remaining software limitations (not hardware-dependent, but out of this pass's scope)

- SW-008's blocking-fault precedence remains unimplemented, per the user's explicit deferral.
- SW-013's `HAL_FDCAN_ActivateNotification()` re-arm return value (end of
  `HAL_FDCAN_RxFifo0Callback()`) is still unchecked — a pre-existing characteristic shared with
  the callback's other early-return path, not newly introduced, and out of this pass's named
  findings.
- `tests/test_pure_logic.c` (see repository root) covers the pure-logic rules touched by this
  pass as host-executable characterization tests, not full integration tests of the linked
  firmware object code (infeasible in this environment — no host gcc, and arm-none-eabi-gcc output
  cannot run natively on this Windows host without an emulator).
