/*
 * mode_state_machine.h
 *
 * Owns the controller Mode/ErrorCode state and the safety watchdog (TIM2), per this session's
 * task brief item 4 and decisions.md D-2026-09-10-01 (Item 4 sub-decision 1, watchdog timeout --
 * Option A, BHL's own mechanism, more precisely characterized than the original options memo).
 *
 * Mode/ErrorCode numeric values are adopted verbatim from reference/BHL_Recoil/
 * motor_controller_conf.h. These values travel over the wire in NMT frames (requested-mode byte)
 * and would back PARAM_MODE/PARAM_ERROR SDO reads, so they are effectively part of "keep BHL's
 * CAN protocol" (decisions.md D-2026-09-03-01/05) rather than an internal detail this board is
 * free to renumber -- a host (Jetson) built against BHL's protocol semantics expects these codes.
 *
 * TIM2 setup: BHL's own sourced mechanism (decisions.md D-2026-09-10-01, from app.c +
 * motor_controller.c) is a dedicated free-running hardware timer, kicked by host traffic
 * (heartbeat + PDO writes via CANDispatch_onHostTrafficReceived(), wired from can_dispatch.c),
 * whose own period-elapsed ISR forces MODE_DAMPING + sets ERROR_WATCHDOG_TIMEOUT when it expires,
 * gated off in MODE_DISABLED/IDLE/CALIBRATION. TIM2 is NOT currently in this project's .ioc file
 * (CubeMX has no access in this session) -- it is initialized by hand in mode_state_machine.c.
 * If/when the Owner adds TIM2 to the .ioc via CubeMX and regenerates, this hand-written init must
 * be reconciled with whatever CubeMX produces rather than silently duplicated (two HAL_TIM_Base_
 * Init calls against the same peripheral would conflict).
 */

#ifndef INC_MODE_STATE_MACHINE_H_
#define INC_MODE_STATE_MACHINE_H_

#include <stdint.h>
#include "stm32g4xx_hal.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Mode enum, values from reference/BHL_Recoil/motor_controller_conf.h, unchanged. */
typedef enum {
  MODE_DISABLED             = 0x00U,   /* safe */
  MODE_IDLE                 = 0x01U,   /* safe, operational */

  MODE_DAMPING               = 0x02U,   /* special: stopped */
  MODE_CALIBRATION           = 0x05U,   /* special */

  MODE_CURRENT                = 0x10U,  /* closed-loop */
  MODE_TORQUE                 = 0x11U,
  MODE_VELOCITY               = 0x12U,
  MODE_POSITION               = 0x13U,

  MODE_VABC_OVERRIDE          = 0x20U,  /* open-loop */
  MODE_VALPHABETA_OVERRIDE    = 0x21U,
  MODE_VQD_OVERRIDE           = 0x22U,

  MODE_DEBUG                  = 0x80U,  /* pre-operational */
} MSM_Mode;

/* ErrorCode bitmask, values from reference/BHL_Recoil/motor_controller_conf.h, unchanged. */
typedef enum {
  ERROR_NO_ERROR                = 0x0000U,
  ERROR_GENERAL                 = 0x0001U,
  ERROR_ESTOP                   = 0x0002U,
  ERROR_INITIALIZATION_ERROR    = 0x0004U,
  ERROR_CALIBRATION_ERROR       = 0x0008U,
  ERROR_POWERSTAGE_ERROR        = 0x0010U,
  ERROR_INVALID_MODE            = 0x0020U,
  ERROR_WATCHDOG_TIMEOUT        = 0x0040U,
  ERROR_OVER_VOLTAGE            = 0x0080U,
  ERROR_OVER_CURRENT            = 0x0100U,
  ERROR_OVER_TEMPERATURE        = 0x0200U,
  /* Must stay numerically equal to can_dispatch.h's CAN_ERROR_RX_FAULT/CAN_ERROR_TX_FAULT -- see
   * that header's D-FW-2026-09-12-02 comment. main.c ORs both enums into one PARAM_ERROR word. */
  ERROR_CAN_RX_FAULT            = 0x0400U,
  ERROR_CAN_TX_FAULT            = 0x0800U,
  ERROR_I2C_FAULT               = 0x1000U,
  ERROR_ENCODER_FAULT           = 0x2000U,
  /* *** NEW (2026-09-12, independent verification finding #9, see docs/decisions.md) ***: set when
   * a CAN-triggered flash store/load request is rejected because the controller is energized (see
   * ModeStateMachine_isEnergized()), or when ConfigStore_save() itself fails (HAL_FLASH_Unlock/
   * Erase/Program/Lock). Module-local bit, same "passive reporting, host polls PARAM_ERROR" model
   * as every other bit here (D-2026-09-10-02) -- not a new fault-philosophy decision.
   *
   * *** UPDATED (2026-09-12, independent verification finding #2/SW-024, see docs/decisions.md) ***:
   * also set when ModeStateMachine_beginFlashOp() refuses a flash request because one is already
   * in progress (should be unreachable in practice -- config_store.c's flash hooks are only ever
   * called from the main loop, never re-entrantly -- included for completeness of the atomic
   * check). The energized-at-request-time case above is now checked atomically via
   * ModeStateMachine_beginFlashOp() instead of a bare ModeStateMachine_isEnergized() read, closing
   * a check-then-act race against a mode-change request landing from the FDCAN ISR in between. */
  ERROR_FLASH_FAULT             = 0x4000U,
  /* *** NEW (2026-09-12, independent verification finding #3, see docs/decisions.md) ***: set when
   * a mode request into a closed-loop/override mode (POSITION/VELOCITY/TORQUE/CURRENT/
   * VQD_OVERRIDE/VALPHABETA_OVERRIDE/VABC_OVERRIDE) is refused because a required software
   * precondition is not yet satisfied (no calibration has ever completed/persisted, or the encoder
   * is not currently healthy) -- see ModeStateMachine_setMode()'s readiness check. Distinct from
   * ERROR_INVALID_MODE, which means the MODE value/transition itself is invalid; this means the
   * mode is a legal target but its prerequisites are not met yet. */
  ERROR_NOT_READY                = 0x8000U,
  /* Rotor speed above the overspeed trip (foc_controller.c FocController_setOverspeedTripRadS()). */
  ERROR_OVER_SPEED               = 0x10000U,
  /* Bus policy (library D-KB-2026-10-02-02, foc_controller.c): warning below 21.0 V (current limit scaled), latched
   * fault below 20.0 V for 300 ms (current ramped to zero, then coast). ERROR_OVER_VOLTAGE (0x80) is set when the
   * regen cut engages above 25.6 V. */
  ERROR_UNDER_VOLTAGE_WARN       = 0x20000U,
  ERROR_UNDER_VOLTAGE_FAULT      = 0x40000U,
  /* Calibration rejections (Owner decision 2026-10-21, HW-003, D-FW-2026-10-21-01). Both are reported together with
   * ERROR_CALIBRATION_ERROR when a calibration is rejected and nothing is stored: the resultant-vector magnitude was
   * below FOC_CAL_MIN_RESULTANT_MAGNITUDE (the encoder angle did not follow the commanded sweep), and/or the AS5600
   * STATUS "magnet too weak" (ML) bit was set during the sweep. */
  ERROR_CALIBRATION_QUALITY      = 0x80000U,
  ERROR_ENCODER_MAGNET_WEAK      = 0x100000U,
  /* The phase-current ADC samples stopped updating while a commutated mode was running (no injected conversion completed for FOC_CURRENT_SENSE_TRIP_TICKS control ticks):
   * the current loop and the software overcurrent trip would have been working on frozen values. The tick coasts, then trips to IDLE (D-FW-2026-10-29-05). */
  ERROR_CURRENT_SENSE_FAULT      = 0x200000U,
  /* A closed-loop mode (CURRENT, TORQUE, VELOCITY, POSITION) held the current at its limit with the rotor (nearly) stopped for FOC_STALL_TRIP_TICKS: a blocked rotor or a lost
   * encoder. The board has no thermal limit, so sustained limit current would only heat the windings (D-FW-2026-10-30-03). Trips to IDLE. */
  ERROR_STALL                    = 0x400000U,
} MSM_ErrorCode;

/* --- Lifecycle --- */

/* Starts TIM2 (10kHz internal tick, autoreload = watchdog_timeout_ms * 10 - 1, matching BHL's own
 * sourced formula exactly) in interrupt mode, and sets mode = MODE_DISABLED. Call once, after
 * MotorHAL_init() (this module calls MotorHAL_disablePWM()/setPhaseDuty() during mode
 * transitions, so MotorHAL must already be initialized). Default watchdog timeout: 1000ms,
 * matching BHL's app.c default. */
void ModeStateMachine_init(void);

/* --- Mode control --- */
MSM_Mode ModeStateMachine_getMode(void);

/* Real state-transition logic, adapted from BHL's MotorController_setMode
 * (reference/BHL_Recoil/motor_controller.c): disables PWM before any transition; only allows
 * entry into the closed-loop/override mode group (MODE_DAMPING and beyond) from
 * {IDLE, DAMPING, <any closed-loop/override mode>} -- otherwise forces MODE_IDLE +
 * ERROR_INVALID_MODE and returns without applying the requested mode; zeroes phase duty (0.5,
 * 0.5, 0.5 -- 0V differential) and re-enables PWM on entry to that group or to MODE_CALIBRATION.
 * Does NOT implement FOC/flux-angle calibration math, encoder offset determination, or any
 * closed-loop control -- those are the Motor Controls Engineer's mandate. This function only
 * owns mode bookkeeping and the PWM enable/disable/zero side effects, which are driver-layer
 * concerns per this role's charter ("deterministic control execution" / "calibration flows"),
 * not control-algorithm content. */
void ModeStateMachine_setMode(MSM_Mode mode);

/* *** NEW (2026-09-12, independent verification finding #9, see docs/decisions.md) ***: true for
 * every mode except MODE_DISABLED/MODE_IDLE/MODE_DEBUG, i.e. every mode where
 * ModeStateMachine_setMode() calls MotorHAL_enablePWM() (MODE_CALIBRATION included -- the sweep
 * genuinely drives the motor). Used by config_store.c to refuse a CAN-triggered flash store/load
 * while PWM is live (finding #9: flash erase/program stalls all code execution for ~22-24.5ms,
 * D-2026-09-07-20, and reapplying a loaded pole_pairs/flux_offset/watchdog_timeout live into a
 * spinning closed loop would itself be a discontinuity) -- NOT used to gate
 * ConfigStore_save()/ConfigStore_load() themselves, which have their own internal callers with
 * their own already-reviewed safety reasoning (e.g. runCalibrationSequence()'s end-of-sequence
 * save, called with duty already neutral AND PWM explicitly disabled just before the save --
 * independent verification finding SW-006 -- rather than relying on neutral-duty-while-still-
 * enabled the way this comment previously described). */
uint8_t ModeStateMachine_isEnergized(void);

/* *** NEW (2026-09-12, independent verification finding #2/SW-024, see docs/decisions.md) ***:
 * closes a check-then-act race between config_store.c's CAN-triggered flash store/load hooks and a
 * mode-change request racing in from the FDCAN ISR. Previously those hooks only checked
 * ModeStateMachine_isEnergized() (a plain, unprotected read) and then proceeded straight into the
 * ~22-24.5ms flash erase/program -- nothing stopped a host NMT frame from being processed directly
 * in the FDCAN ISR (per can_dispatch.h's documented "dispatch runs directly in the FDCAN ISR"
 * contract) in the brief window between that check and the flash operation actually starting,
 * calling ModeStateMachine_setMode() to enter an energized mode before the flash hook's own check
 * had any way to see it. ModeStateMachine_beginFlashOp()/EndFlashOp() below make the
 * check-and-reserve atomic (PRIMASK-protected, matching this file's existing
 * setErrorBits()/setMode() critical-section idiom) without holding interrupts disabled across the
 * actual lengthy flash operation -- only the brief flag set/clear is protected.
 *
 * ModeStateMachine_beginFlashOp(): returns 0 (refuse) if the controller is already energized OR a
 * flash op is already in progress, else atomically marks one in progress and returns 1.
 * ModeStateMachine_setMode()'s two energizing branches (MODE_CALIBRATION entry, and the closed-loop/
 * override group) now also refuse entry while a flash op is in progress (ERROR_NOT_READY, the
 * existing "legal target, precondition not met" bit), closing the race from the other direction.
 * Caller MUST call ModeStateMachine_endFlashOp() exactly once for every successful
 * ModeStateMachine_beginFlashOp() call, on every return path (success and failure alike). */
uint8_t ModeStateMachine_beginFlashOp(void);
void ModeStateMachine_endFlashOp(void);

/* *** NEW (2026-09-12, independent verification finding "calibration's flash save does not
 * acquire the new reservation"/SW-032, see docs/decisions.md) ***: `ModeStateMachine_beginFlashOp()`
 * above requires `!ModeStateMachine_isEnergized()`, which MODE_CALIBRATION itself always fails --
 * so `runCalibrationSequence()` (foc_controller.c) cannot use it directly for its own end-of-
 * sequence `ConfigStore_save()` call, and previously called that function with NO reservation held
 * at all.
 *
 * *** HARDENED (2026-09-12, independent verification finding "calibration can reserve flash after
 * a different calibration session re-enables PWM"/SW-037, see docs/decisions.md and this
 * function's definition in mode_state_machine.c for the full race trace) ***: a plain `s_mode ==
 * MODE_CALIBRATION` check (this function's original SW-032 form) cannot tell the caller's own
 * calibration attempt apart from a DIFFERENT, later attempt that also happens to be sitting in
 * MODE_CALIBRATION -- two queued CAN mode-change requests can be processed back-to-back in one
 * FDCAN ISR invocation (HAL_FDCAN_RxFifo0Callback's drain loop), taking the mode IDLE then back to
 * CALIBRATION (a brand-new attempt) while the ORIGINAL attempt is still paused between its own
 * MotorHAL_disablePWM() call and this function. This function now additionally requires the exact
 * calibration-generation the caller captured when its OWN request was dispatched
 * (ModeStateMachine_getCalibrationGeneration(), below) to still match, and re-disables PWM itself
 * inside the same atomic step (rather than trusting the caller's separate, earlier
 * MotorHAL_disablePWM() call to still hold) -- see the .c file for the full reasoning on both
 * points, including the SW-019-matching failure response if that internal disable itself fails.
 *
 * This function atomically, in ONE PRIMASK critical section: verifies `s_mode` is STILL
 * MODE_CALIBRATION AND the generation still matches (i.e. this is genuinely still the caller's own
 * attempt, not a same-mode different attempt), confirms PWM is disabled, transitions to MODE_IDLE,
 * and reserves the flash-op inhibit -- closing the gap between "decided to persist" and "the
 * reservation that blocks a racing PWM-enable is actually held, against the actual attempt that
 * earned it" entirely. Returns 1 on success (mode is now MODE_IDLE, PWM confirmed disabled, flash
 * op reserved -- caller MUST call ModeStateMachine_endFlashOp() on every subsequent exit path,
 * success or failure), or 0 otherwise (session mismatch, a flash op was already in progress, or the
 * internal PWM-disable confirmation failed -- in the last of these, this function has already
 * forced MODE_IDLE and reported ERROR_POWERSTAGE_ERROR itself). On 0, the caller must treat this
 * exactly like its own `calibrationAborted()` returning true: discard the computed result, do not
 * persist, do not touch mode or PWM further.
 *
 * Per the reviewer's "stage results locally until ownership is confirmed" point: the caller
 * (runCalibrationSequence()) must not call MotorHAL_setFluxOffsetRad()/ConfigStore_setPolePairs()/
 * ConfigStore_setFluxOffsetRad() until AFTER this function returns 1 -- this function does not do
 * so itself, so an aborted/superseded attempt's locally-computed result never reaches live
 * MotorHAL/ConfigStore state. */
uint8_t ModeStateMachine_completeCalibrationAndReserveFlash(uint32_t expected_generation);

/* *** NEW (2026-09-12, independent verification finding "calibration can reserve flash after a
 * different calibration session re-enables PWM"/SW-037, see docs/decisions.md) ***: a monotonic
 * counter incremented once per genuine MODE_CALIBRATION dispatch (see
 * ModeStateMachine_setMode()'s MODE_CALIBRATION case) -- the calibration-attempt "session ID" this
 * finding's fix needs. FocController_service() reads this at the exact moment it consumes the
 * request flag that launches a given runCalibrationSequence() call, and that value is threaded
 * through the whole sequence (replacing the old bare `ModeStateMachine_getMode() ==
 * MODE_CALIBRATION` identity check in calibrationAborted() and in
 * ModeStateMachine_completeCalibrationAndReserveFlash() above) so this specific attempt can always
 * tell whether MODE_CALIBRATION still means ITS attempt or a different one that started later.
 * Single 32-bit volatile read -- atomic on this Cortex-M4 target, no critical section needed to
 * READ it (matches this file's existing volatile-scalar precedent); the increment itself already
 * runs inside ModeStateMachine_setMode()'s existing critical section. */
uint32_t ModeStateMachine_getCalibrationGeneration(void);

/* *** NEW (2026-09-12, independent verification finding "superseded calibration still changes the
 * replacement session's outputs"/SW-045, see docs/decisions.md and this function's definition in
 * mode_state_machine.c for the full race trace) ***: `runCalibrationSequence()`'s tail must call
 * this FIRST, before touching PWM/duty/pole_pairs/flux_offset in any way -- it atomically verifies
 * `expected_generation` still owns MODE_CALIBRATION and, ONLY if so, applies neutral duty and
 * restores `restore_pole_pairs`/`restore_flux_offset_rad`, all inside ONE critical section. A plain
 * ownership check followed by a separate, unprotected write would still leave a race window for a
 * different attempt's mode transition to land in between -- this function exists specifically so
 * that window does not exist. Returns 1 if it was still the caller's attempt (duty, pole_pairs, and
 * flux_offset all restored/applied as requested), or 0 if a different attempt now owns
 * MODE_CALIBRATION or the mode changed to something else entirely -- either way the caller must
 * return immediately without setting error bits, forcing a mode, or attempting persistence, exactly
 * like `calibrationAborted()` returning true. Does NOT disable PWM itself -- that stays the
 * exclusive responsibility of ModeStateMachine_completeCalibrationAndReserveFlash() on the path
 * toward persistence; this function's job is only the duty/parameter restore common to every exit
 * path.
 *
 * *** HARDENED (2026-09-13, independent verification finding "rejected completion can leave the
 * temporary zero flux offset active"/SW-046, see docs/decisions.md and this function's definition
 * in mode_state_machine.c) ***: on a 0 return, `restore_pole_pairs`/`restore_flux_offset_rad` are
 * STILL applied (duty is not) -- otherwise NOTHING else in this codebase ever restores the
 * temporary raw-angle pole_pairs=1/flux_offset=0 values `runCalibrationSequence()` applies for its
 * whole sweep, and a subsequently-entered closed-loop mode would silently commutate against them
 * forever, with `calibration_valid` still (correctly) claiming a good persisted record exists.
 *
 * *** HARDENED FURTHER (2026-09-13, independent verification finding "replacement calibration
 * inherits temporary parameters from the cancelled attempt"/SW-048, see docs/decisions.md and this
 * function's definition in mode_state_machine.c) ***: the restore above is now UNCONDITIONAL on a
 * 0 return, including when a DIFFERENT calibration attempt now owns MODE_CALIBRATION (SW-046's
 * original "that attempt will overwrite these itself" reasoning addressed only what the new
 * attempt WRITES, not that it also READS the live values first, at its own very first lines,
 * before overwriting them -- an un-restored caller here would hand the new attempt the CANCELLED
 * attempt's temporary values as if they were the true prior calibration). The caller's 0/1
 * return-value CONTRACT is unchanged by either hardening -- only whether pole_pairs/flux_offset
 * get restored on the 0 path differs, and after SW-048 they always do. */
uint8_t ModeStateMachine_releaseCalibrationOutputsIfCurrent(uint32_t expected_generation,
                                                             uint32_t restore_pole_pairs,
                                                             float restore_flux_offset_rad);

/* *** NEW (2026-09-13, independent verification finding "closed-loop operation can begin before
 * cancelled calibration restores parameters"/SW-049, see docs/decisions.md and this function's
 * definition in mode_state_machine.c) ***: `runCalibrationSequence()` must call this immediately
 * BEFORE overriding the live pole_pairs/flux_offset to its temporary raw-angle substitute for the
 * sweep -- SW-045/046/048 correctly close the race around RESTORING those values once a calibration
 * attempt ends, but a racing CAN request can move `s_mode` away from MODE_CALIBRATION (and into a
 * previously-calibrated, now-legally-reachable closed-loop mode) well before this blocking,
 * main-loop-context sequence ever notices the abort and reaches that restore -- during that window
 * the live parameters genuinely ARE the wrong (temporary) values, and restoring them later does not
 * undo whatever commutation already happened on them in the meantime. This function sets a flag
 * `ModeStateMachine_setMode()`'s closed-loop/override group readiness gate now checks (refusing
 * entry with `ERROR_NOT_READY`, matching the existing `s_flash_op_in_progress` precedent) until
 * `ModeStateMachine_releaseCalibrationOutputsIfCurrent()` clears it again, atomically together with
 * the actual restore -- so a new closed-loop/override mode can never be entered while the
 * temporary substitute is live, regardless of what `s_mode` itself already reads. Does NOT gate
 * MODE_CALIBRATION's own entry (a second calibration attempt legitimately superseding a first is
 * already correctly handled via `s_calibration_generation`, a different mechanism) or MODE_DAMPING
 * (which commands zero duty and does not depend on pole_pairs/flux_offset for correctness, per its
 * own existing exemption from the encoder/current-offset/calibration-validity gate).
 *
 * *** HARDENED (2026-09-13, independent verification finding "a cancelled calibration can begin
 * overriding parameters after another mode has started"/SW-052, see docs/decisions.md and this
 * function's definition in mode_state_machine.c) ***: now atomically re-verifies
 * `expected_generation` still owns `MODE_CALIBRATION` and, ONLY if so, establishes BOTH the
 * pending-cleanup flag AND the temporary pole_pairs=1/flux_offset=0 override together, inside the
 * SAME critical section -- a blocking I2C poll or bus-voltage wait between the caller's last
 * `calibrationAborted()` check and this call can otherwise let a racing CAN request move a
 * previously-calibrated unit into a closed-loop mode before this function ever runs (the flag
 * wasn't set yet), so a plain "set the flag" was not enough. Returns 1 if it was still the
 * caller's attempt (override applied), or 0 if a different mode/attempt already owns the
 * controller (nothing touched at all -- caller must return immediately, exactly like
 * `calibrationAborted()` returning true). */
uint8_t ModeStateMachine_beginCalibrationParamOverride(uint32_t expected_generation);

/* *** NEW (2026-09-13, independent verification finding "an obsolete calibration can still write
 * non-neutral duty into its replacement session"/SW-053, see docs/decisions.md and this function's
 * definition in mode_state_machine.c for the full race trace) ***:
 * `runCalibrationSequence()`'s open-loop duty commands (via `foc_controller.c`'s
 * `openLoopSetAngleVoltage()`) must route through this function instead of calling
 * `MotorHAL_setPhaseDuty()` directly -- it atomically re-verifies `expected_generation` still owns
 * `MODE_CALIBRATION` and, ONLY if so, applies the duty write, all inside one critical section (a
 * fast register write only -- never wraps an ADC poll, I2C transaction, or delay). Returns 1 if
 * the write was applied, or 0 if a different attempt/mode now owns the controller (duty left
 * completely untouched -- the caller must treat this exactly like `calibrationAborted()` returning
 * true). */
uint8_t ModeStateMachine_setCalibrationDutyIfCurrent(uint32_t expected_generation, float duty_a,
                                                       float duty_b, float duty_c);

/* *** NEW (2026-09-13, independent verification finding "failed calibration can still force a
 * replacement session into IDLE"/SW-050, see docs/decisions.md and this function's definition in
 * mode_state_machine.c for the full race trace) ***: every calibration-failure exit in
 * `runCalibrationSequence()` (foc_controller.c) must call this INSTEAD OF the separate
 * `ModeStateMachine_setErrorBits(ERROR_CALIBRATION_ERROR)` +
 * `ModeStateMachine_setMode(MODE_IDLE)` pair it replaces -- that separate pair left a real (if
 * short) window between "ownership last confirmed" and "MODE_IDLE actually forced" into which a
 * brand-new calibration attempt could take over MODE_CALIBRATION, only to have the stale attempt's
 * own unprotected `setMode(MODE_IDLE)` call terminate it moments later. This function atomically
 * verifies `expected_generation` still owns MODE_CALIBRATION and, ONLY if so, disables PWM (with
 * the same emergency-disable/`ERROR_POWERSTAGE_ERROR` fallback used elsewhere in this file if that
 * fails), reports `ERROR_CALIBRATION_ERROR`, and forces the transition to MODE_IDLE, all inside
 * ONE critical section. Returns 1 if it was still the caller's attempt (transition applied), or 0
 * if a different attempt now owns MODE_CALIBRATION (nothing touched at all). The caller does not
 * need to branch on the return value -- either way, the correct action is simply to return. */
uint8_t ModeStateMachine_failCalibrationIfCurrent(uint32_t expected_generation);
/* Same as ModeStateMachine_failCalibrationIfCurrent(), and also reports `reason_bits` (for example
 * ERROR_CALIBRATION_QUALITY / ERROR_ENCODER_MAGNET_WEAK) inside the same critical section, so the host can tell which
 * check rejected the calibration. ModeStateMachine_failCalibrationIfCurrent() is this with reason_bits = 0. */
uint8_t ModeStateMachine_failCalibrationWithReasonIfCurrent(uint32_t expected_generation, uint32_t reason_bits);

/* --- Error flags --- */
uint32_t ModeStateMachine_getError(void);
void ModeStateMachine_setErrorBits(uint32_t bits);
/* Clears only the given bits (D-FW-2026-10-24-08: used by the encoder-fault policy, encoder_fault_policy.h). */
void ModeStateMachine_clearErrorBits(uint32_t bits);

/* *** NOTE (2026-09-12, independent verification finding SW-008, see docs/decisions.md) ***:
 * clears the ENTIRE error word -- there is currently no per-bit clear, and no ordinary mode
 * transition calls this function (confirmed by direct read of every ModeStateMachine_setMode()
 * case). This means a "blocking fault" concept -- e.g. requiring ERROR_WATCHDOG_TIMEOUT to be
 * explicitly cleared before a closed-loop mode can be re-entered -- does NOT exist today: a
 * watchdog timeout forces MODE_DAMPING and sets this bit, but an ordinary subsequent CAN
 * mode-change request can immediately re-enter a closed-loop mode with the bit still set (verified
 * against reference/BHL_Recoil/motor_controller.c -- BHL's own MotorController_setMode() has the
 * identical behavior, so this is not a regression introduced by this codebase). Implementing the
 * invariant "a blocking fault takes precedence over every ordinary mode request" would require
 * deciding WHICH bits block and how they get cleared -- a fault-response-philosophy decision this
 * project's CLAUDE.md explicitly says not to invent unilaterally (same category as the still-open
 * bus over/undervoltage response, D-2026-09-10-03). Raised with the Owner directly during this
 * pass; deferred at their explicit direction (see docs/software_issues.md SW-008). Ready-to-implement
 * minimal design if/when authorized: a `s_blocking_fault` bitset (candidate contents:
 * ERROR_WATCHDOG_TIMEOUT | ERROR_INITIALIZATION_ERROR) checked at the top of the closed-loop/
 * override case in ModeStateMachine_setMode(), cleared only by a new explicit CAN command calling
 * this function (or a new bit-scoped clear) -- not by this function's current whole-word clear,
 * since that's presently uncalled from anywhere reachable over CAN. */
void ModeStateMachine_clearError(void);

/* --- Watchdog config --- */
/* Changes the watchdog timeout at runtime (e.g. from a future PARAM_WATCHDOG_TIMEOUT SDO write --
 * not yet wired into the CAN dispatch parameter table in this pass) and resets the counter. */
void ModeStateMachine_setWatchdogTimeoutMs(uint32_t timeout_ms);
uint32_t ModeStateMachine_getWatchdogTimeoutMs(void);

#ifdef __cplusplus
}
#endif

#endif /* INC_MODE_STATE_MACHINE_H_ */
