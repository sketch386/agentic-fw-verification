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
