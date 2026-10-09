# Software issue log

> Closed entries moved to `software_issues_archive.md` on 2026-09-26 (context_budget.md S4). Search either file by ID.

Independent verification + fix pass, 2026-09-12 (SW-001 through SW-014). See
`docs/decisions.md` D-FW-2026-09-12-03 for the summary decision entry and build results. This log
is append-only per project convention; update an existing issue by its ID and preserve its
history rather than duplicating entries in future passes.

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
- **Status update 2026-10-09:** HW-007 passed on board 2: the DWT timestamps ran through about 11 counter wraps (305 s soak) under the SWD debug session without a timestamp or freshness fault. Closed.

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
- **Status update 2026-10-09 (partly addressed, D-FW-2026-10-09-18):** latched error bits are now cleared when the host successfully re-enters a closed-loop mode (previously nothing cleared them after boot), and the new protections (D-FW-2026-10-09-11 to -13) disable the outputs and force MODE_IDLE through the mode state machine. Which error bits should BLOCK a mode entry beyond the existing readiness gate remains an Owner decision (deferred).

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
- **Status update 2026-10-09:** HW-016 escalation path tested (stale bus reading -> ERROR_POWERSTAGE_ERROR in 10 ms, D-FW-2026-10-09-11). Whether a persistent genuine ADC failure should latch or trigger a full ADC re-init stays an Owner question; no ADC fault was injected.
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

