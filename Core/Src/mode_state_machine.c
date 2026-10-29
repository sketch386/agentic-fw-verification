/*
 * mode_state_machine.c
 *
 * See mode_state_machine.h for full context/citations. Also overrides (strong symbols)
 * CANDispatch_onModeChangeRequested() and CANDispatch_onHostTrafficReceived(), declared weak in
 * can_dispatch.c, per decisions.md D-2026-09-10-01.
 */

#include "mode_state_machine.h"
#include "can_dispatch.h"
#include "motor_hal.h"
#include "foc_controller.h"
#include "config_store.h"

/* TIM2: dedicated watchdog timer. Global (not static) so stm32g4xx_it.c's TIM2_IRQHandler can
 * reach it -- matches this project's existing convention for CubeMX-generated peripheral handles
 * (hadc1, hfdcan1, htim1, etc. in main.c). NOT CubeMX-managed (TIM2 isn't in the .ioc -- this
 * session has no CubeMX GUI access); see mode_state_machine.h's file header for the reconciliation
 * note if the Owner later adds TIM2 via CubeMX. */
TIM_HandleTypeDef htim2;

static volatile MSM_Mode s_mode = MODE_DISABLED;
static volatile uint32_t s_error = ERROR_NO_ERROR;
static uint32_t s_watchdog_timeout_ms = 1000U;   /* BHL app.c's own default */

/* *** NEW (2026-09-12, independent verification finding #2/SW-024, see docs/decisions.md) ***: see
 * ModeStateMachine_beginFlashOp()'s doc comment in mode_state_machine.h. */
static volatile uint8_t s_flash_op_in_progress = 0U;

/* *** NEW (2026-09-13, independent verification finding "closed-loop operation can begin before
 * cancelled calibration restores parameters"/SW-049, see docs/decisions.md and
 * ModeStateMachine_beginCalibrationParamOverride()'s doc comment in mode_state_machine.h) ***: true
 * for the entire window `runCalibrationSequence()` (foc_controller.c) holds the LIVE
 * pole_pairs/flux_offset overridden to its temporary raw-angle substitute (1, 0.0) -- set right
 * before that override is applied, cleared atomically inside
 * ModeStateMachine_releaseCalibrationOutputsIfCurrent() (together with the actual restore, so
 * there is no gap between "values restored" and "flag says so"). Independent of `s_mode`/
 * `s_calibration_generation`: a racing CAN request can already force `s_mode` away from
 * MODE_CALIBRATION well before this blocking, main-loop-context sequence ever notices and cleans
 * up. */
static volatile uint8_t s_calibration_params_pending_cleanup = 0U;

/* *** NEW (2026-09-12, independent verification finding "calibration can reserve flash after a
 * different calibration session re-enables PWM"/SW-037, see docs/decisions.md and
 * ModeStateMachine_getCalibrationGeneration()'s doc comment in mode_state_machine.h) ***:
 * incremented every time this function actually dispatches a MODE_CALIBRATION entry (see the
 * MODE_CALIBRATION case below). Lets runCalibrationSequence() (foc_controller.c) tell "the mode is
 * still MODE_CALIBRATION because it's still MY attempt" apart from "the mode is MODE_CALIBRATION
 * again because a DIFFERENT attempt started after mine ended" -- a plain `s_mode == MODE_CALIBRATION`
 * check can't distinguish those, since both look identical from the outside. Monotonic, never reset;
 * a 32-bit counter incremented only on an actual calibration-entry event (not every tick) will not
 * wrap in the lifetime of this device. */
static volatile uint32_t s_calibration_generation = 0U;

/* Matches BHL's `autoreload = watchdog_timeout_ms * 10 - 1` formula (decisions.md
 * D-2026-09-10-01), i.e. a 10 ticks/ms = 10kHz TIM2 tick rate. */
#define WATCHDOG_TICK_HZ   10000U

/* *** NEW (2026-09-11, independent verification finding #12, see docs/decisions.md) ***: bounds
 * for timeout_ms, enforced by clampWatchdogTimeoutMs() below in both places timeout_ms reaches the
 * `* (WATCHDOG_TICK_HZ / 1000U) - 1U` arithmetic. Without this, timeout_ms=0 underflows to
 * 0xFFFFFFFF (TIM2 is a 32-bit timer, so this is representable, not truncated -- an effective
 * ~119-hour watchdog period, silently disabling practical protection), and
 * timeout_ms > ~429496729 overflows the multiplication, producing an unpredictable ARR value. Not
 * currently reachable via a live CAN write (PARAM_WATCHDOG_TIMEOUT is defined in can_dispatch.h but
 * not yet wired into any param table), but IS reachable via ConfigStore's loaded
 * watchdog_timeout_ms field if that field were ever corrupted (config_store.c's own
 * isConfigDataValid() now range-checks it to this exact same [10,60000] range, independently, as
 * defense-in-depth -- this clamp protects this function regardless of what any caller validated).
 * Range chosen generously: 10ms floor avoids a watchdog that fires faster than any realistic
 * control-loop-health-check cadence; 60000ms (60s) ceiling keeps a "disabled-in-practice" timeout
 * from silently reaching multi-hour territory. */
#define WATCHDOG_TIMEOUT_MIN_MS   10U
#define WATCHDOG_TIMEOUT_MAX_MS   60000U

static uint32_t clampWatchdogTimeoutMs(uint32_t timeout_ms) {
  if (timeout_ms < WATCHDOG_TIMEOUT_MIN_MS) {
    return WATCHDOG_TIMEOUT_MIN_MS;
  }
  if (timeout_ms > WATCHDOG_TIMEOUT_MAX_MS) {
    return WATCHDOG_TIMEOUT_MAX_MS;
  }
  return timeout_ms;
}

static void configureWatchdogTimer(uint32_t timeout_ms) {
  timeout_ms = clampWatchdogTimeoutMs(timeout_ms);
  htim2.Instance = TIM2;
  /* SystemCoreClock == 160MHz per main.c's SystemClock_Config(); TIM2 sits on APB1, whose
   * prescaler is DIV1 (RCC_ClkInitStruct.APB1CLKDivider = RCC_HCLK_DIV1 in main.c) -- when the
   * APB prescaler is 1, the timer kernel clock equals the APB clock itself (not 2x). This
   * Prescaler value must be revisited if APB1's prescaler ever changes from /1. */
  htim2.Init.Prescaler = (uint32_t)(SystemCoreClock / WATCHDOG_TICK_HZ) - 1U;
  htim2.Init.CounterMode = TIM_COUNTERMODE_UP;
  htim2.Init.Period = (timeout_ms * (WATCHDOG_TICK_HZ / 1000U)) - 1U;
  htim2.Init.ClockDivision = TIM_CLOCKDIVISION_DIV1;
  htim2.Init.AutoReloadPreload = TIM_AUTORELOAD_PRELOAD_DISABLE;
  /* *** FIX (2026-09-11, independent verification finding #13, see docs/decisions.md) ***: both
   * return values were previously discarded. A silent failure here (e.g. HAL_ERROR from a bad
   * parameter) would leave the watchdog timer either unconfigured or not actually counting, with
   * zero diagnostic trace -- the whole safety mechanism silently absent. This file has no local
   * Error_Handler()-style convention (unlike main.c's CubeMX-generated init functions), so failures
   * here are reported the same way every other runtime fault in this codebase is: setting
   * ERROR_INITIALIZATION_ERROR (already defined in this enum, previously never set anywhere) via
   * the now-atomic ModeStateMachine_setErrorBits(). This runs during ModeStateMachine_init(), at
   * boot before other interrupt sources are active, so the setErrorBits() critical section has
   * no reentrancy concern here. */
  if (HAL_TIM_Base_Init(&htim2) != HAL_OK) {
    ModeStateMachine_setErrorBits(ERROR_INITIALIZATION_ERROR);
    return;
  }
  if (HAL_TIM_Base_Start_IT(&htim2) != HAL_OK) {
    ModeStateMachine_setErrorBits(ERROR_INITIALIZATION_ERROR);
  }
}

void ModeStateMachine_init(void) {
  s_mode = MODE_DISABLED;
  s_error = ERROR_NO_ERROR;
  configureWatchdogTimer(s_watchdog_timeout_ms);
}

void ModeStateMachine_setWatchdogTimeoutMs(uint32_t timeout_ms) {
  timeout_ms = clampWatchdogTimeoutMs(timeout_ms);
  s_watchdog_timeout_ms = timeout_ms;
  __HAL_TIM_SET_AUTORELOAD(&htim2, (timeout_ms * (WATCHDOG_TICK_HZ / 1000U)) - 1U);
  __HAL_TIM_SET_COUNTER(&htim2, 0);
}

uint32_t ModeStateMachine_getWatchdogTimeoutMs(void) {
  return s_watchdog_timeout_ms;
}

MSM_Mode ModeStateMachine_getMode(void) {
  return s_mode;
}

uint8_t ModeStateMachine_isEnergized(void) {
  return (s_mode != MODE_DISABLED && s_mode != MODE_IDLE && s_mode != MODE_DEBUG) ? 1U : 0U;
}

uint32_t ModeStateMachine_getError(void) {
  return s_error;
}

void ModeStateMachine_setErrorBits(uint32_t bits) {
  /* *** FIX (2026-09-11, code-review finding, see docs/decisions.md) ***: `s_error |= bits` is a
   * non-atomic read-modify-write, and this function (plus the other s_error-writing call sites in
   * this file, now routed through it -- see ModeStateMachine_setMode()'s ERROR_INVALID_MODE paths
   * and HAL_TIM_PeriodElapsedCallback()'s ERROR_WATCHDOG_TIMEOUT set below) is called from at least
   * 3 different priority contexts: the main loop (via motor_hal.c's ERROR_ENCODER_FAULT report and
   * foc_controller.c's ERROR_CALIBRATION_ERROR), TIM2's watchdog ISR (priority 3), and the FDCAN
   * ISR (priority 5, via CANDispatch_onModeChangeRequested() -> ModeStateMachine_setMode()). A
   * preemption mid-RMW (e.g. TIM2, priority 3, firing while the main loop has already loaded the
   * old s_error but not yet stored the OR'd result) lets the preempting context's own complete
   * load-modify-store finish and return, after which the preempted context resumes and stores its
   * now-stale-based value -- silently overwriting whatever bit the preempting context just set.
   *
   * *** FIX (2026-09-11, independent verification finding #15, see docs/decisions.md) ***: this
   * critical section previously used bare __disable_irq()/__enable_irq(), which unconditionally
   * clears/sets PRIMASK rather than saving and restoring the CALLER's prior PRIMASK state (CMSIS
   * __enable_irq()/__disable_irq() are plain `cpsie i`/`cpsid i` -- confirmed by direct read of
   * Drivers/CMSIS/Include/cmsis_gcc.h). This function is called from ModeStateMachine_setMode(),
   * which (per its own fix below) now holds its own PRIMASK-save/restore critical section around
   * its entire body -- calling the OLD bare __enable_irq() version of this function from inside
   * that would have incorrectly re-enabled interrupts the outer call intentionally wanted to keep
   * masked. __get_PRIMASK()/__set_PRIMASK() (also in cmsis_gcc.h) are the correct nesting-safe
   * primitives: save the actual prior state, do the RMW, restore exactly what was there before --
   * safe to call standalone OR nested inside another such critical section. */
  uint32_t primask = __get_PRIMASK();
  __disable_irq();
  s_error |= bits;
  __set_PRIMASK(primask);
}

void ModeStateMachine_clearErrorBits(uint32_t bits) {
  uint32_t primask = __get_PRIMASK();
  __disable_irq();
  s_error &= ~bits;
  __set_PRIMASK(primask);
}

void ModeStateMachine_clearError(void) {
  s_error = ERROR_NO_ERROR;
}

/* *** NEW (2026-09-12, independent verification finding #2/SW-024, see docs/decisions.md) ***: see
 * this function's doc comment in mode_state_machine.h. Short, bounded, non-blocking critical
 * section -- matches ModeStateMachine_setErrorBits()'s own nesting-safe PRIMASK-save/restore
 * idiom. */
uint8_t ModeStateMachine_beginFlashOp(void) {
  uint32_t primask = __get_PRIMASK();
  __disable_irq();
  uint8_t ok = 0U;
  if (!s_flash_op_in_progress && !ModeStateMachine_isEnergized()) {
    s_flash_op_in_progress = 1U;
    ok = 1U;
  }
  __set_PRIMASK(primask);
  return ok;
}

void ModeStateMachine_endFlashOp(void) {
  uint32_t primask = __get_PRIMASK();
  __disable_irq();
  s_flash_op_in_progress = 0U;
  __set_PRIMASK(primask);
}

uint32_t ModeStateMachine_getCalibrationGeneration(void) {
  return s_calibration_generation;
}

/* *** NEW (2026-09-12, independent verification finding "superseded calibration still changes the
 * replacement session's outputs"/SW-045, see docs/decisions.md) ***: SW-037/SW-038 closed the
 * ownership race for FLASH PERSISTENCE (ModeStateMachine_completeCalibrationAndReserveFlash()
 * above) and for the redundant main-loop-context controller reset, but a further reviewer finding
 * caught that `runCalibrationSequence()`'s tail still performed several OTHER output-affecting
 * writes -- the unconditional "release the motor" neutral duty + pole_pairs restore, and (in the
 * cal_aborted/cal_failed paths) the flux_offset restore -- completely UNGATED by session
 * ownership, and a SEPARATE, unprotected `MotorHAL_disablePWM()` call that ran BEFORE
 * ModeStateMachine_completeCalibrationAndReserveFlash()'s own atomic ownership check even got a
 * chance to run. Concretely: attempt A reaches its tail; a racing CAN request(s) hand
 * MODE_CALIBRATION to a brand-new attempt B (generation advances, PWM re-enabled for B's own
 * sweep); A resumes and unconditionally sets neutral duty / restores pole_pairs / (on the
 * cal_aborted/cal_failed path) restores flux_offset, or (on the path toward persistence) calls
 * MotorHAL_disablePWM() -- ALL of which corrupt B's now-active session's outputs/parameters, even
 * though the LATER, already-correct generation check would have refused persistence. The
 * reviewer's own closing point ("a separate ownership check followed by an unprotected write would
 * retain the race") rules out simply adding a plain `if
 * (ModeStateMachine_getCalibrationGeneration() == expected) {...}` guard immediately before these
 * writes -- that leaves a fresh (if narrower) TOCTOU window in the gap between the check and the
 * write, into which the exact same kind of racing CAN-triggered mode transition can land.
 *
 * This function closes it by making the check AND every output write ONE atomic step, exactly
 * like ModeStateMachine_completeCalibrationAndReserveFlash() already does for the persist step,
 * so runCalibrationSequence() now calls it FIRST, before anything else in its tail: verifies
 * `s_mode == MODE_CALIBRATION && s_calibration_generation == expected_generation` and, only if
 * true, atomically sets neutral duty and restores pole_pairs/flux_offset to the caller-supplied
 * values -- all inside the SAME PRIMASK critical section as the check (matching this file's
 * established precedent of calling MotorHAL_* register/scalar writes from inside a critical
 * section: fast, non-blocking, no HAL call that can stall). Returns 0 immediately, having touched
 * NOTHING, if ownership has already been lost -- the caller (runCalibrationSequence()) must then
 * return without any further action: no error bits, no forced mode, no persistence attempt --
 * matching this function's own long-standing cal_aborted principle ("whoever changed the mode away
 * already owns that transition"), now enforced for every exit path, not just the ones that
 * happened to already check it.
 *
 * Deliberately does NOT itself call MotorHAL_disablePWM() -- that stays exclusively inside
 * ModeStateMachine_completeCalibrationAndReserveFlash(), called separately, only on the path toward
 * persistence (the cal_aborted/cal_failed paths never disabled PWM even before this fix, only set
 * neutral duty -- preserving that existing, unrelated behavior rather than changing it as a side
 * effect of this race fix). The standalone, EARLY `MotorHAL_disablePWM()` call that used to run in
 * runCalibrationSequence() BEFORE reaching ModeStateMachine_completeCalibrationAndReserveFlash() is
 * removed entirely by this fix (not replaced) -- it was always redundant with that function's own
 * internal, atomic, ownership-gated disablePWM(), and being unprotected, it was the specific
 * mechanism the reviewer's "still disables PWM before the generation-aware ownership check"
 * framing describes. */
uint8_t ModeStateMachine_releaseCalibrationOutputsIfCurrent(uint32_t expected_generation,
                                                             uint32_t restore_pole_pairs,
                                                             float restore_flux_offset_rad) {
  uint32_t primask = __get_PRIMASK();
  __disable_irq();
  uint8_t ok = (s_mode == MODE_CALIBRATION && s_calibration_generation == expected_generation);
  if (ok) {
    MotorHAL_setPhaseDuty(0.5f, 0.5f, 0.5f);
  }
  /* *** FIX (2026-09-13, independent verification finding "replacement calibration inherits
   * temporary parameters from the cancelled attempt"/SW-048, see docs/decisions.md) ***:
   * pole_pairs/flux_offset are now restored UNCONDITIONALLY whenever ownership has been lost, not
   * only when the new owner is something other than another calibration attempt (SW-046's
   * `mode_is_calibration` special case, REMOVED here). That special case's reasoning -- "a
   * different calibration attempt B will overwrite pole_pairs=1/flux_offset=0 itself before using
   * them, so leaving them untouched here is safe" -- addressed only what B WRITES, not what B
   * READS first: `runCalibrationSequence()`'s own very first lines capture the CURRENT live
   * pole_pairs/flux_offset as `pole_pairs`/`prior_flux_offset` (the values B will use for its own
   * sweep math and, if B itself later fails, restore on ITS OWN rollback) BEFORE overwriting them
   * to the temporary (1, 0.0) raw-angle substitute. If attempt A's cleanup leaves the live values
   * at A's OWN temporary (1, 0.0) instead of restoring the true original, B captures THOSE
   * temporary values as if they were the real prior calibration -- B's sweep then runs (and, if
   * its own checks pass, PERSISTS) using the wrong pole-pair count, and even a subsequently-failed
   * B would roll back to (1, 0.0) rather than the true original. Since B's own
   * `runCalibrationSequence()` call provably cannot be executing concurrently with A's (both are
   * dispatched serially from the same single-threaded `FocController_service()` call site -- B
   * cannot start until A's blocking call returns), restoring the true values here, atomically,
   * before A returns, is always safe: it happens strictly before B's own capture ever runs, and
   * duty/PWM (B's own mode-entry already set duty to neutral and enabled PWM, untouched by this)
   * is deliberately still excluded from this unconditional restore -- exactly the same reasoning
   * SW-045/046 already established for why duty specifically must stay whichever mode currently
   * owns it. */
  MotorHAL_setPolePairs(restore_pole_pairs);
  MotorHAL_setFluxOffsetRad(restore_flux_offset_rad);
  /* *** NEW (2026-09-13, independent verification finding "closed-loop operation can begin before
   * cancelled calibration restores parameters"/SW-049, see docs/decisions.md) ***: clears the
   * pending-cleanup inhibit atomically together with the actual restore above -- by the time this
   * critical section ends, pole_pairs/flux_offset are ALREADY back to a safe (either the true
   * original, or -- on the success path, via the caller's subsequent
   * ModeStateMachine_completeCalibrationAndReserveFlash() call -- soon to be the newly-computed)
   * value, so it is safe for a closed-loop/override mode entry to proceed the instant this flag
   * clears. Cleared unconditionally (every exit path -- cal_aborted, cal_failed, and success all
   * reach this same restore before this point), matching that the dangerous window (pole_pairs/
   * flux_offset genuinely holding the temporary raw-angle substitute) is fully closed by here
   * regardless of outcome. */
  s_calibration_params_pending_cleanup = 0U;
  __set_PRIMASK(primask);
  return ok;
}

/* *** NEW (2026-09-13, independent verification finding "closed-loop operation can begin before
 * cancelled calibration restores parameters"/SW-049, see docs/decisions.md) ***:
 * `runCalibrationSequence()` (foc_controller.c) must call this immediately BEFORE it overrides the
 * live pole_pairs/flux_offset to its temporary raw-angle substitute (1, 0.0) for the sweep. Sets
 * `s_calibration_params_pending_cleanup`, which `ModeStateMachine_setMode()`'s closed-loop/override
 * group readiness gate now checks (refusing entry with the existing `ERROR_NOT_READY` bit,
 * matching the `s_flash_op_in_progress` precedent) until
 * `ModeStateMachine_releaseCalibrationOutputsIfCurrent()` clears it again, atomically together with
 * the actual restore.
 *
 * *** HARDENED (2026-09-13, independent verification finding "a cancelled calibration can begin
 * overriding parameters after another mode has started"/SW-052, see docs/decisions.md) ***: this
 * function used to be a bare, unconditional flag set, with NO ownership check at all -- the SW-049
 * doc comment's own reasoning ("no interleaving is possible between 'set this flag' and 'the very
 * next two statements' from this SAME thread of execution") was correct as far as it went, but
 * never asked whether THIS thread of execution still owned the calibration attempt by the time it
 * got here in the first place. The caller's own preceding `calibrationAborted()` check (main-loop
 * context) can be arbitrarily stale by the time control reaches this call, since a blocking I2C
 * poll (`pollEncoderAndCheckFresh()`) or bus-voltage wait runs in between -- a racing CAN request
 * can legally move a previously-calibrated unit into a closed-loop mode during that exact window
 * (the pending-cleanup flag isn't set yet, so SW-049's own gate does not yet block it), and the
 * stale calibration attempt would then apply its temporary pole_pairs=1/flux_offset=0 substitute
 * directly on top of that now-active mode's live commutation parameters. This function now
 * atomically re-verifies `expected_generation` still owns `MODE_CALIBRATION` and, ONLY if so,
 * establishes the inhibit AND the temporary override together, inside the SAME critical section --
 * matching `ModeStateMachine_completeCalibrationAndReserveFlash()`'s and
 * `ModeStateMachine_releaseCalibrationOutputsIfCurrent()`'s own established shape. Returns 1 if it
 * was still the caller's attempt (override applied), or 0 if a different mode/attempt already owns
 * the controller (NOTHING touched at all -- the caller must return immediately, exactly like
 * `calibrationAborted()` returning true, without ever having disturbed the mode that now owns it).
 *
 * The hardcoded (1U, 0.f) here (rather than caller-supplied parameters, unlike
 * ModeStateMachine_releaseCalibrationOutputsIfCurrent()'s restore values, which genuinely vary per
 * call) matches this raw-mechanical-angle technique's own fixed mathematical requirement -- these
 * two literals never vary between calibration attempts, only the values being TEMPORARILY
 * displaced (captured by the caller beforehand) do. */
uint8_t ModeStateMachine_beginCalibrationParamOverride(uint32_t expected_generation) {
  uint32_t primask = __get_PRIMASK();
  __disable_irq();
  uint8_t ok = (s_mode == MODE_CALIBRATION && s_calibration_generation == expected_generation);
  if (ok) {
    s_calibration_params_pending_cleanup = 1U;
    MotorHAL_setPolePairs(1U);
    MotorHAL_setFluxOffsetRad(0.f);
  }
  __set_PRIMASK(primask);
  return ok;
}

/* *** NEW (2026-09-13, independent verification finding "an obsolete calibration can still write
 * non-neutral duty into its replacement session"/SW-053, see docs/decisions.md) ***:
 * `runCalibrationSequence()`'s ramp/sweep loops check `calibrationAborted(my_generation)` once at
 * the TOP of each iteration, but then perform one or more blocking operations (bus-voltage
 * service, an encoder I2C poll, `HAL_Delay()`) before actually committing a duty write -- any of
 * which gives a racing CAN request room to hand `MODE_CALIBRATION` to a brand-new attempt B
 * (generation advances, B's own mode-entry atomically sets neutral duty) before the stale
 * attempt's OWN next duty write runs. That write, being unprotected, would then silently overwrite
 * B's just-established neutral duty with the stale attempt's own non-neutral open-loop voltage --
 * and since `ModeStateMachine_releaseCalibrationOutputsIfCurrent()` deliberately never touches duty
 * on the "not ours" path (B now owns it), nothing corrects this before B's own sequence reaches
 * `MotorHAL_calibrateCurrentOffsets()`, sampling "zero-current" ADC offsets while a real, non-zero
 * voltage the stale attempt applied is still driving the motor.
 *
 * This function makes the check and the ACTUAL duty write one atomic step (fast register writes
 * only -- no ADC polling, I2C transaction, or delay is ever inside this critical section, matching
 * this file's standing rule and the recommendation's explicit "do not hold interrupts disabled
 * across ADC polling, I2C transactions, or calibration delays"). `foc_controller.c`'s calibration
 * sequence must route every one of its open-loop duty commands through this function (never call
 * `MotorHAL_setPhaseDuty()` directly from that context) so that once a different attempt's
 * generation becomes current, this attempt's OWN write is refused outright rather than racing it.
 * Combined with B's mode-entry atomically setting neutral duty in the SAME critical section as its
 * own generation increment, this closes the gap completely: the instant B's generation is live, any
 * further call from the superseded attempt (still holding the OLD generation number it captured at
 * its own start) can only ever find a mismatch and change nothing -- B's neutral duty, once
 * established, can never be overwritten by a stale attempt again, so B's own current-offset
 * calibration always begins from the neutral state its own mode-entry established. Returns 1 if the
 * write was applied (still the caller's attempt), or 0 if a different attempt/mode now owns
 * MODE_CALIBRATION (duty left untouched -- the caller must treat this exactly like
 * `calibrationAborted()` returning true: discard this step and unwind). */
uint8_t ModeStateMachine_setCalibrationDutyIfCurrent(uint32_t expected_generation, float duty_a,
                                                       float duty_b, float duty_c) {
  uint32_t primask = __get_PRIMASK();
  __disable_irq();
  uint8_t ok = (s_mode == MODE_CALIBRATION && s_calibration_generation == expected_generation);
  if (ok) {
    MotorHAL_setPhaseDuty(duty_a, duty_b, duty_c);
  }
  __set_PRIMASK(primask);
  return ok;
}

/* *** NEW (2026-09-13, independent verification finding "failed calibration can still force a
 * replacement session into IDLE"/SW-050, see docs/decisions.md) ***: SW-045's own "Remaining
 * limitations" already flagged this exact residual, narrowed but not closed: every calibration
 * failure exit in `runCalibrationSequence()` (foc_controller.c) reported the error and forced
 * MODE_IDLE via two SEPARATE steps -- `ModeStateMachine_setErrorBits(ERROR_CALIBRATION_ERROR)`
 * then `ModeStateMachine_setMode(MODE_IDLE)` -- with no ownership check immediately covering the
 * gap between them (or, for the site right after
 * ModeStateMachine_releaseCalibrationOutputsIfCurrent() confirms ownership, between THAT
 * confirmation and this later, separate transition). A brand-new calibration attempt B can take
 * over MODE_CALIBRATION in that gap (the ordinary MODE_CALIBRATION -> MODE_IDLE -> MODE_CALIBRATION
 * two-step, generation advances), and the stale attempt A's own unprotected
 * `ModeStateMachine_setMode(MODE_IDLE)` call would then force B's brand-new, legitimate session
 * back to MODE_IDLE too -- terminating it. A short window reduces how often this can be hit; it
 * does not make the transition correct, per the reviewer's own framing.
 *
 * This function combines ownership verification, output shutdown, failure reporting, and the
 * transition to MODE_IDLE into ONE atomic step, matching
 * ModeStateMachine_completeCalibrationAndReserveFlash()'s own established shape: verifies
 * `s_mode == MODE_CALIBRATION && s_calibration_generation == expected_generation` and, ONLY if
 * true, disables PWM (falling back to MotorHAL_emergencyDisableOutputs() +
 * ERROR_POWERSTAGE_ERROR on failure, matching this file's existing disablePWM-failure precedent),
 * sets ERROR_CALIBRATION_ERROR, and forces `s_mode = MODE_IDLE` directly (not by calling the full
 * ModeStateMachine_setMode(), which would redundantly attempt to disable PWM a second time and
 * re-run switch-case logic this call site does not need) -- all inside the SAME critical section
 * as the ownership check. Returns 1 if it was still the caller's attempt (transition applied), or
 * 0 if a different attempt now owns MODE_CALIBRATION (nothing touched at all -- that attempt's own
 * state is left completely alone). The caller does not need to branch on the return value: either
 * way, the correct action is simply to return, exactly like `calibrationAborted()` returning true.
 *
 * Used at every calibration-failure exit in `runCalibrationSequence()` -- not just the one the
 * reviewer specifically cited -- per the reviewer's own "audit the earlier calibration failure
 * exits for the same pattern" request: the bus-voltage-wait-timeout and encoder-freshness-check
 * failure exits (both BEFORE the temporary pole_pairs/flux_offset override is ever applied, so
 * this function does not need to touch those) had the identical unprotected
 * setErrorBits()-then-setMode() shape. */
uint8_t ModeStateMachine_failCalibrationWithReasonIfCurrent(uint32_t expected_generation, uint32_t reason_bits) {
  uint32_t primask = __get_PRIMASK();
  __disable_irq();
  uint8_t ok = (s_mode == MODE_CALIBRATION && s_calibration_generation == expected_generation);
  if (ok) {
    if (MotorHAL_disablePWM() != HAL_OK) {
      MotorHAL_emergencyDisableOutputs();
      ModeStateMachine_setErrorBits(ERROR_POWERSTAGE_ERROR);
    }
    s_mode = MODE_IDLE;
    ModeStateMachine_setErrorBits(ERROR_CALIBRATION_ERROR | reason_bits);
  }
  __set_PRIMASK(primask);
  return ok;
}

uint8_t ModeStateMachine_failCalibrationIfCurrent(uint32_t expected_generation) {
  return ModeStateMachine_failCalibrationWithReasonIfCurrent(expected_generation, 0U);
}

/* *** NEW (2026-09-12, independent verification finding "calibration's flash save does not
 * acquire the new reservation"/SW-032, see this function's doc comment in mode_state_machine.h and
 * docs/decisions.md) ***: mode-set and flash-reserve as ONE atomic step, so there is no window
 * between them for a racing ModeStateMachine_setMode() call to slip through.
 *
 * *** FIX (2026-09-12, independent verification finding "calibration can reserve flash after a
 * different calibration session re-enables PWM"/SW-037, see docs/decisions.md) ***: `s_mode ==
 * MODE_CALIBRATION` alone cannot tell the caller's OWN calibration attempt apart from a DIFFERENT,
 * later attempt that also happens to be sitting in MODE_CALIBRATION -- the exact race the reviewer
 * described: attempt A disables PWM and reaches this call; before it gets here, two queued CAN
 * requests (processed back-to-back in one FDCAN ISR invocation, see
 * HAL_FDCAN_RxFifo0Callback's drain loop) take the mode IDLE then back to CALIBRATION, starting a
 * brand-new attempt B (which re-enables PWM for its own sweep, per the MODE_CALIBRATION case
 * above); A then resumes, sees MODE_CALIBRATION, and -- previously -- reserved flash and persisted
 * A's own (stale, possibly now-physically-invalidated-by-B's-re-energizing) result as if it were a
 * valid completed calibration, silently discarding B's in-flight attempt in the process.
 *
 * Now takes the exact generation the caller captured when ITS OWN request was dispatched
 * (ModeStateMachine_getCalibrationGeneration(), read by FocController_service() at the same moment
 * it consumes the request flag that launched this specific runCalibrationSequence() call) and
 * requires it still match. Since the generation only advances on a genuine new MODE_CALIBRATION
 * dispatch, a match here proves nobody else's attempt has taken over MODE_CALIBRATION in the
 * meantime -- mode alone could never prove that.
 *
 * Also establishes output disablement as part of this SAME atomic transition (the reviewer's
 * second point) instead of relying solely on the caller's own earlier, separate
 * MotorHAL_disablePWM() call staying in effect -- that earlier call is still valuable (it minimizes
 * energized time as soon as the sweep itself ends), but by itself it can't prove outputs are STILL
 * off by the time this function actually commits, since exactly the same race window that can hand
 * MODE_CALIBRATION to a different attempt can also have that different attempt's own
 * MotorHAL_enablePWM() call re-energize the outputs in between. On a generation/mode match, this
 * function disables PWM again, inside the same critical section as the mode/generation check --
 * matching ModeStateMachine_setMode()'s own established precedent of calling
 * MotorHAL_disablePWM()/enablePWM() from inside a PRIMASK section (both are fast register writes,
 * not blocking HAL calls). If THAT disable fails, this function cannot prove outputs are off, so it
 * must not proceed into a flash reservation with the power stage in an unconfirmed state: same
 * response as every other "MotorHAL_disablePWM() failed" site in this codebase (SW-019) --
 * MotorHAL_emergencyDisableOutputs() (unconditional BDTR.MOE clear), ERROR_POWERSTAGE_ERROR, forced
 * to MODE_IDLE, and refuse the flash reservation (ok=0U). The caller's existing "0 means someone
 * else owns this transition now, don't touch mode/PWM further" handling is still correct for this
 * sub-case too: this function has already forced MODE_IDLE and reported the error itself, so there
 * is nothing left for the caller to do.
 *
 * Returns 1 on success (mode is now MODE_IDLE, PWM confirmed disabled, flash op reserved -- caller
 * MUST call ModeStateMachine_endFlashOp() on every subsequent exit path), or 0 otherwise (session
 * mismatch, a flash op was already in progress, or the internal disable-PWM confirmation failed).
 *
 * Per the reviewer's third point ("stage calibration results locally until ownership is
 * confirmed"): this function intentionally does NOT touch MotorHAL_setFluxOffsetRad()/
 * ConfigStore_setPolePairs()/ConfigStore_setFluxOffsetRad() itself -- runCalibrationSequence() now
 * calls those only AFTER this function returns 1, never before, so an aborted/superseded attempt's
 * locally-computed result can never reach live MotorHAL/ConfigStore state in the first place. */
uint8_t ModeStateMachine_completeCalibrationAndReserveFlash(uint32_t expected_generation) {
  uint32_t primask = __get_PRIMASK();
  __disable_irq();
  uint8_t ok = 0U;
  if (s_mode == MODE_CALIBRATION && s_calibration_generation == expected_generation
      && !s_flash_op_in_progress) {
    if (MotorHAL_disablePWM() == HAL_OK) {
      s_mode = MODE_IDLE;
      s_flash_op_in_progress = 1U;
      ok = 1U;
    } else {
      MotorHAL_emergencyDisableOutputs();
      s_mode = MODE_IDLE;
      ModeStateMachine_setErrorBits(ERROR_POWERSTAGE_ERROR);
    }
  }
  __set_PRIMASK(primask);
  return ok;
}

/* Adapted from BHL's MotorController_setMode (reference/BHL_Recoil/motor_controller.c): no
 * PositionController/CurrentController reset calls (those modules don't exist in this codebase --
 * FOC state reset is the Motor Controls Engineer's responsibility). Phase-duty "reset" uses
 * MotorHAL_setPhaseDuty(0.5,0.5,0.5) (0V differential), matching what BHL's own
 * PowerStage_setOutputVoltage(0,0,0,...) computes (ccr = ARR/2 when the commanded voltage is 0),
 * instead of going through a PowerStage struct this project doesn't have. */
void ModeStateMachine_setMode(MSM_Mode mode) {
  /* *** FIX (2026-09-11, independent verification finding #8, see docs/decisions.md) ***: this
   * function's entire body is now one PRIMASK-save/restore critical section (see the `do { } while
   * (0)` wrapper below, and ModeStateMachine_setErrorBits()'s matching fix, which this function
   * calls internally and which is nesting-safe with this outer section by construction).
   *
   * Without this, the function was reentrant across 3 interrupt priorities (main loop, TIM2
   * watchdog at priority 3, FDCAN1 at priority 5) with no protection, and a prior fix in this same
   * function (moving `s_mode = mode` before MotorHAL_enablePWM(), see the comment on that line
   * below) only closed ONE specific failure mode (FocController_tick() reading a stale mode) --
   * not this broader one: TIM2 (priority 3) can preempt the FDCAN ISR (priority 5) mid-function.
   * Concretely: the FDCAN ISR starts a host-requested transition to MODE_CURRENT, gets preempted
   * after MotorHAL_disablePWM() but before finishing; TIM2's watchdog fires and runs a COMPLETE,
   * uninterrupted ModeStateMachine_setMode(MODE_DAMPING) call (disable -> neutral duty -> s_mode
   * set -> enable PWM), returns; the original FDCAN-context call then RESUMES from where it was
   * interrupted and finishes its own switch-case body, overwriting s_mode back to MODE_CURRENT and
   * re-enabling PWM with a stale target -- silently undoing the watchdog's emergency stop.
   * Wrapping the whole function in a critical section prevents this reentrancy outright: a second
   * call cannot begin until the first has fully committed its mode transition and released the
   * section.
   *
   * Cost: this makes ModeStateMachine_setMode() itself uninterruptible by ANY maskable interrupt,
   * including TIM1's 10kHz tick (PRIMASK masks by priority-independent, unlike NVIC priority
   * masking) -- acceptable here because the function's body is short and non-blocking (register
   * writes and flag sets only, no loops or delays), so the worst-case added latency to the 10kHz
   * loop is on the order of the few instructions this function actually executes, and only during
   * an actual mode transition (a rare, non-periodic event), not every tick. */
  uint32_t primask = __get_PRIMASK();
  __disable_irq();

  do {
  if (s_mode == mode) {
    break;
  }

  /* "No matter what state we want to switch to, it's safe to first disable powerstage
   * temporarily when we are performing state switching" -- BHL's own comment, motor_controller.c. */
  MotorHAL_disablePWM();

  switch (mode) {
    case MODE_DISABLED:
    case MODE_IDLE:
      break;

    case MODE_CALIBRATION:
      /* *** MOTOR CONTROLS ENGINEER EDIT (2026-09-10), see docs/decisions.md *** -- this switch
       * case previously only did mode-transition bookkeeping + PWM-enable, with a comment noting
       * "there is deliberately no calibration sequence body called from here." The actual
       * flux-angle/pole-pair calibration sequence now lives in foc_controller.c
       * (runCalibrationSequence(), adapted from reference/BHL_Recoil/motor_controller.c's
       * MotorController_runCalibrationSequence). It is NOT called directly from here: this
       * function (ModeStateMachine_setMode) can run in FDCAN ISR context (a host NMT frame
       * requesting MODE_CALIBRATION dispatches synchronously from HAL_FDCAN_RxFifo0Callback, per
       * can_dispatch.h's documented "dispatch runs directly in the FDCAN ISR" contract) -- calling
       * a multi-hundred-ms-to-several-second blocking routine from there would stall CAN handling
       * for the whole duration. Instead, FocController_notifyCalibrationRequested() below just
       * sets a flag (safe from any context); the actual blocking sequence runs later from
       * FocController_service(), polled from the main loop (see main.c) -- matching BHL's own
       * split between MotorController_setMode() (quick) and MotorController_updateService() /
       * runCalibrationSequence() (the actual blocking work, main-loop-driven). */
      /* *** NEW (2026-09-12, independent verification finding #2/SW-024, see docs/decisions.md) ***:
       * refuse entry while a CAN-triggered flash store/load is in progress (config_store.c's
       * ModeStateMachine_beginFlashOp() caller) -- closes the race from this direction: without
       * this, a flash op that had already begun (and thus could no longer be refused by its own
       * ModeStateMachine_isEnergized()/beginFlashOp() check) could still be followed moments later
       * by this function energizing the controller mid-operation. */
      /* D-FW-2026-10-29-04: a calibration starts with a neutral-duty current-offset measurement and then an open-loop sweep, so it is only valid from a state in which the
       * rotor is not driven: DISABLED, IDLE, DEBUG. Requested from any energized mode (or DAMPING) it shorted the windings of a spinning rotor (3.99 A 3-tick peak at 30 rad/s,
       * more than the 7.5 A trip would allow at the speed limit). Refused like any other illegal transition: IDLE and ERROR_INVALID_MODE. */
      if (!(s_mode == MODE_DISABLED || s_mode == MODE_IDLE || s_mode == MODE_DEBUG)) {
        s_mode = MODE_IDLE;
        ModeStateMachine_setErrorBits(ERROR_INVALID_MODE);
        goto critical_section_exit;
      }
      if (s_flash_op_in_progress) {
        s_mode = MODE_IDLE;
        ModeStateMachine_setErrorBits(ERROR_NOT_READY);
        goto critical_section_exit;
      }
      MotorHAL_setPhaseDuty(0.5f, 0.5f, 0.5f);
      /* *** FIX (2026-09-11, code-review finding, see docs/decisions.md) ***: s_mode is set HERE,
       * before MotorHAL_enablePWM(), not left to the common `s_mode = mode` write at the bottom of
       * this function -- see that fix's full rationale below at the other MotorHAL_enablePWM()
       * call site (the closed-loop-mode group), which applies identically here. */
      s_mode = mode;
      /* *** NEW (2026-09-12, independent verification finding SW-009, see docs/decisions.md) ***:
       * MotorHAL_enablePWM() now reports partial/total failure instead of being unconditionally
       * trusted -- on failure (already forced fully back off internally by MotorHAL_enablePWM()
       * itself), fall back to MODE_IDLE and report ERROR_POWERSTAGE_ERROR (existing, previously-
       * unused bit) rather than leaving s_mode/FocController_notifyCalibrationRequested() acting as
       * though calibration's energized precondition was actually met. */
      if (MotorHAL_enablePWM() != HAL_OK) {
        s_mode = MODE_IDLE;
        ModeStateMachine_setErrorBits(ERROR_POWERSTAGE_ERROR);
        goto critical_section_exit;
      }
      /* *** NEW (2026-09-12, independent verification finding "calibration can reserve flash after
       * a different calibration session re-enables PWM"/SW-037, see docs/decisions.md) ***:
       * incremented ONLY on this genuine dispatch path (not on the ERROR_POWERSTAGE_ERROR bailout
       * just above, which never notifies FocController at all) -- see
       * ModeStateMachine_getCalibrationGeneration()'s doc comment (mode_state_machine.h). */
      s_calibration_generation++;
      FocController_notifyCalibrationRequested();
      break;

    case MODE_DAMPING:
      /* *** NOTE (2026-09-12, independent verification finding #3/#7, see docs/decisions.md) ***:
       * deliberately NOT readiness-gated below, unlike the true closed-loop/override group
       * (split out into its own case just below this one) -- MODE_DAMPING is this codebase's
       * safe/stopped fallback target (it's exactly what HAL_TIM_PeriodElapsedCallback's TIM2
       * watchdog branch forces on timeout, below). Gating the fail-safe mode itself behind a
       * "calibration has run" precondition would risk the opposite failure: a controller that
       * somehow got PWM enabled without valid calibration (a bug elsewhere) could then be unable
       * to reach its own safe-stop mode. MODE_DAMPING commands zero duty and does not depend on
       * theta_e/calibration validity for correctness, so it doesn't need this gate.
       *
       * *** FIX (2026-09-12, independent verification finding #2-followup/SW-031, see
       * docs/decisions.md) ***: this branch still called MotorHAL_enablePWM() with no
       * s_flash_op_in_progress check, unlike the other two enable sites in this function
       * (MODE_CALIBRATION above, and the closed-loop/override group below) -- a CAN-requested
       * MODE_DAMPING transition landing while a flash op was reserved (only possible starting from
       * MODE_IDLE/DISABLED/DEBUG, since ModeStateMachine_beginFlashOp() requires
       * !ModeStateMachine_isEnergized()) could still enable PWM mid-operation, violating the
       * "outputs stay disabled throughout a flash op" guarantee SW-024 intended. Safe to simply
       * refuse here (same MODE_IDLE + ERROR_NOT_READY response as the other two sites): outputs are
       * already off (MotorHAL_disablePWM() ran unconditionally above), and reaching this branch with
       * a flash op in progress means the controller was never actually energized/spinning in the
       * first place (that's the same precondition beginFlashOp() itself required) -- so there is
       * nothing this transition needs to actively "damp." A genuine watchdog-triggered MODE_DAMPING
       * request (HAL_TIM_PeriodElapsedCallback's TIM2 branch, below) can never race this: it only
       * fires while already energized, which beginFlashOp() itself already refuses to begin a flash
       * op against. If a fourth enable site is ever added to this function, it must include this
       * same check -- there is no single shared gate function to fall through to instead, since each
       * site's response differs slightly and the check must run inside this critical section.
       * Checked AFTER the allowed-source-mode gate just below (not before) so a request from a
       * genuinely illegal source mode still reports ERROR_INVALID_MODE, not ERROR_NOT_READY --
       * flash-op refusal only applies to an otherwise-legal transition. */
      if (s_mode == MODE_IDLE || s_mode == MODE_DAMPING || s_mode == MODE_POSITION
          || s_mode == MODE_VELOCITY || s_mode == MODE_TORQUE || s_mode == MODE_CURRENT
          || s_mode == MODE_VQD_OVERRIDE || s_mode == MODE_VALPHABETA_OVERRIDE
          || s_mode == MODE_VABC_OVERRIDE) {
        /* the only allowed state transitions into this group, matches BHL exactly */
        if (s_flash_op_in_progress) {
          s_mode = MODE_IDLE;
          ModeStateMachine_setErrorBits(ERROR_NOT_READY);
          goto critical_section_exit;
        }
        MotorHAL_setPhaseDuty(0.5f, 0.5f, 0.5f);
        s_mode = mode;
        /* *** NEW (2026-09-12, independent verification finding SW-009, see docs/decisions.md) ***:
         * MODE_DAMPING is this codebase's safe fallback target -- MotorHAL_enablePWM() forces every
         * channel back off internally on any failure, so the physical result of a failed enable
         * here is still "no drive," matching this mode's intent. s_mode is deliberately left at
         * MODE_DAMPING (not reverted to MODE_IDLE) rather than fighting the transition that got us
         * here (e.g. a watchdog timeout); the error bit still surfaces the underlying fault. */
        if (MotorHAL_enablePWM() != HAL_OK) {
          ModeStateMachine_setErrorBits(ERROR_POWERSTAGE_ERROR);
        }
      } else {
        s_mode = MODE_IDLE;
        ModeStateMachine_setErrorBits(ERROR_INVALID_MODE);
        goto critical_section_exit;
      }
      break;

    case MODE_POSITION:
    case MODE_VELOCITY:
    case MODE_TORQUE:
    case MODE_CURRENT:
    case MODE_VQD_OVERRIDE:
    case MODE_VALPHABETA_OVERRIDE:
    case MODE_VABC_OVERRIDE:
      /* *** NEW (2026-09-12, independent verification finding #3, see docs/decisions.md) ***:
       * explicit readiness gate, split out of the combined MODE_DAMPING+closed-loop-group case
       * above. Before this fix, a host could request MODE_CURRENT/VELOCITY/POSITION/TORQUE/any
       * override mode directly from MODE_IDLE with NO calibration ever having run (flux_offset_rad
       * left at its uncalibrated 0.0 default, current-sense offsets left at their all-zero init
       * value) and no check that the encoder is even present -- theta_e would then be a wrong
       * commutation angle from the first tick, and CurrentController_update() would drive real
       * phase voltages through it. Three preconditions checked here (a third,
       * MotorHAL_areCurrentOffsetsValid(), added 2026-09-12 by independent verification finding
       * SW-001 -- see that check's own comment below), all already-existing signals (no new
       * invented threshold, per finding #4's "do not invent arbitrary thresholds"):
       * ConfigStore_isCalibrationValid() (true only once runCalibrationSequence() has completed
       * successfully and persisted a flux_offset/pole_pairs pair -- see config_store.h/.c and
       * foc_controller.c), the encoder's health-AND-freshness snapshot (mirrors as5600.c's own
       * fault flag PLUS a sample-age check -- independent verification finding C/SW-018, see
       * MotorHAL_isEncoderHealthy()'s doc comment for why these are checked separately), and
       * MotorHAL_areCurrentOffsetsValid() (true only once MotorHAL_calibrateCurrentOffsets() has
       * run THIS boot -- see motor_hal.h). MODE_CALIBRATION itself is NOT gated here
       * (see its own case above) -- calibration is how calibration_valid is ESTABLISHED in the
       * first place, so gating entry into it on itself would make it impossible to ever calibrate;
       * runCalibrationSequence() has its own internal encoder-health checks instead (see
       * foc_controller.c). */
      if (!(s_mode == MODE_IDLE || s_mode == MODE_DAMPING || s_mode == MODE_POSITION
            || s_mode == MODE_VELOCITY || s_mode == MODE_TORQUE || s_mode == MODE_CURRENT
            || s_mode == MODE_VQD_OVERRIDE || s_mode == MODE_VALPHABETA_OVERRIDE
            || s_mode == MODE_VABC_OVERRIDE)) {
        s_mode = MODE_IDLE;
        ModeStateMachine_setErrorBits(ERROR_INVALID_MODE);
        goto critical_section_exit;
      }
      /* *** NEW (2026-09-12, independent verification finding SW-001, see docs/decisions.md) ***:
       * added MotorHAL_areCurrentOffsetsValid() to this gate, alongside the two preconditions
       * already checked here. ConfigStore_isCalibrationValid() reflects a PERSISTED rotor/flux
       * calibration from any prior session -- it says nothing about whether THIS boot's
       * current-sense zero-offset (current_sense.c's adc_reading_offset[], RAM-only, reset to zero
       * every boot by CurrentSense_init()) has actually been established. Without this check, a
       * unit that calibrated once, was saved, and was then power-cycled could enter
       * MODE_CURRENT/TORQUE/VELOCITY/POSITION immediately on the new boot with the current
       * controller's measured currents still carrying the full uncalibrated zero-current ADC bias
       * -- CurrentController_update() would then act on a corrupted current measurement from its
       * very first tick. Not a new threshold: reuses the existing MotorHAL_calibrateCurrentOffsets()
       * completion signal (see MotorHAL_areCurrentOffsetsValid()'s doc comment, motor_hal.h). */
      /* *** NEW (2026-09-12, independent verification finding C/SW-018, see docs/decisions.md) ***:
       * encoder readiness now also requires the last sample to be FRESH, not just healthy (last
       * I2C transaction succeeded / magnet detected) -- a stale-but-technically-healthy sample
       * (e.g. if MotorHAL_pollEncoder() stopped being called for some other reason) must not
       * authorize entry into a closed-loop mode. Health and freshness are deliberately separate,
       * independently testable checks -- see MotorHAL_isEncoderHealthy()'s doc comment. */
      float unused_mech_angle;
      uint8_t encoder_healthy;
      uint32_t encoder_tick_cycles;
      MotorHAL_getEncoderSnapshot(&unused_mech_angle, &encoder_healthy, &encoder_tick_cycles);
      uint8_t encoder_fresh = MotorHAL_isSampleFresh(encoder_tick_cycles, MotorHAL_getCycleCount(),
                                                      MotorHAL_getEncoderMaxSampleAgeCycles());
      /* *** NEW (2026-09-12, independent verification finding #2/SW-024, see docs/decisions.md) ***:
       * added `s_flash_op_in_progress` to this gate -- same reasoning as the matching check added
       * to the MODE_CALIBRATION case above.
       *
       * *** NEW (2026-09-13, independent verification finding "closed-loop operation can begin
       * before cancelled calibration restores parameters"/SW-049, see docs/decisions.md) ***: added
       * `s_calibration_params_pending_cleanup`. `runCalibrationSequence()` (foc_controller.c)
       * temporarily overrides the LIVE pole_pairs/flux_offset to a raw-angle substitute (1, 0.0)
       * for its entire blocking sweep -- a completely separate fact from `s_mode`, which a racing
       * CAN request can already change away from MODE_CALIBRATION (forcing MODE_IDLE via the
       * illegal-transition path just above, immediately followed by a second, now-legal request
       * into this very group) well before that blocking main-loop sequence ever notices the abort
       * and reaches its own cleanup to restore the true values. Without this check, entry here
       * could succeed on a previously-calibrated unit (calibration_valid/encoder/current-offsets
       * all still valid from a PRIOR session) while pole_pairs/flux_offset are STILL the temporary
       * substitute -- the very next 10kHz tick would then commutate using the wrong values for
       * real, physically-applied current, for however long it takes the abandoned calibration
       * sequence to notice and clean up (bounded, but nonzero and not attributable to any
       * fixed-duration budget). Restoring the correct values eventually (SW-045/046/048) does not
       * undo whatever incorrect control action already happened during that window -- this check
       * exists specifically to prevent entry from ever happening in the first place while that
       * window is open, matching the SAME `ERROR_NOT_READY`/refuse-entry pattern already used for
       * `s_flash_op_in_progress`. See `ModeStateMachine_beginCalibrationParamOverride()`'s doc
       * comment (mode_state_machine.h) for where this flag is set/cleared. */
      if (!ConfigStore_isCalibrationValid() || !encoder_healthy || !encoder_fresh
          || !MotorHAL_areCurrentOffsetsValid() || s_flash_op_in_progress
          || s_calibration_params_pending_cleanup || !FocController_busEntryAllowed()) {
        s_mode = MODE_IDLE;
        ModeStateMachine_setErrorBits(ERROR_NOT_READY);
        goto critical_section_exit;
      }
      {
        /* A successful (re)entry of a closed-loop mode starts a new session: clear the latched error
         * words (trips, watchdog, CAN faults, NOT_READY from a refused earlier attempt) so a host
         * that has read them is not left with a permanent error. Previously nothing ever cleared
         * them after boot. */
        s_error = ERROR_NO_ERROR;
        CANDispatch_clearErrorFlags();
        /* Watchdog phase at session start (D-FW-2026-10-21-05): TIM2 is only reset by PDO_1/2/3 and heartbeat
         * frames and free-runs while idle, so its phase at this moment was arbitrary and the first host-traffic window of a session could be
         * anywhere from just above 0 to the full timeout; a host that paused after the mode request could be dropped to DAMPING (0x40) well
         * before a full timeout had passed. Restart it here, so the first window is the full configured timeout. The update flag and any
         * pending TIM2 interrupt are cleared too: an expiry that happened before this point (we are inside a PRIMASK section) must not trip
         * the new session. The timeout itself and what happens at expiry are unchanged. */
        __HAL_TIM_SET_COUNTER(&htim2, 0);
        __HAL_TIM_CLEAR_FLAG(&htim2, TIM_FLAG_UPDATE);
        HAL_NVIC_ClearPendingIRQ(TIM2_IRQn);
        MotorHAL_setPhaseDuty(0.5f, 0.5f, 0.5f);
        /* *** FIX (2026-09-11, code-review finding, see docs/decisions.md) ***: s_mode is set HERE,
         * before MotorHAL_enablePWM(), instead of only at this function's common end-of-function
         * `s_mode = mode` write. This function runs at 3 different interrupt priorities (main loop,
         * TIM2 watchdog ISR, FDCAN ISR) with no critical section, and TIM1's 10kHz ISR (priority 2,
         * more urgent than both TIM2's priority 3 and FDCAN1's priority 5) can preempt it between
         * MotorHAL_enablePWM() and the old end-of-function s_mode write. In that window,
         * FocController_tick() would read ModeStateMachine_getMode() and see the STALE
         * pre-transition mode while PWM was already physically live -- e.g. a watchdog-triggered
         * MODE_DAMPING transition preempted right here would let FocController_tick() still see
         * the old MODE_CURRENT (or similar), skip its own reset-on-mode-change logic (mode ==
         * s_prev_mode from its point of view), and run CurrentController_update() with a stale
         * target through applyPhaseVoltages() -- driving real, non-neutral current for one 10kHz
         * tick during what should have been an immediate, neutral-duty stop. Setting s_mode here,
         * before PWM actually goes live, closes the window: any TIM1 preemption from this point
         * onward already sees the new mode (and correctly runs its own reset-on-transition), and
         * any control output FocController_tick() computes before MotorHAL_enablePWM() finishes
         * is harmless -- BDTR.MOE (physical output enable) isn't set yet, so nothing reaches the
         * gate driver until this function's own enablePWM() call completes. The redundant
         * end-of-function `s_mode = mode` write is left in place (harmless no-op here, still needed
         * by the MODE_DISABLED/MODE_IDLE/MODE_DEBUG cases below, which don't touch PWM at all). */
        s_mode = mode;
        /* *** NEW (2026-09-12, independent verification finding SW-009, see docs/decisions.md) ***:
         * check the new return value -- on failure (already forced fully back off internally by
         * MotorHAL_enablePWM() itself), fall back to MODE_IDLE and report ERROR_POWERSTAGE_ERROR
         * (existing, previously-unused bit) instead of leaving s_mode at the just-requested
         * energized mode while no PWM is actually live. */
        if (MotorHAL_enablePWM() != HAL_OK) {
          s_mode = MODE_IDLE;
          ModeStateMachine_setErrorBits(ERROR_POWERSTAGE_ERROR);
          goto critical_section_exit;
        }
      }
      break;

    case MODE_DEBUG:
      break;

    default:
      s_mode = MODE_IDLE;
      /* Routed through ModeStateMachine_setErrorBits() (atomic RMW fix, see its own doc comment
       * above) instead of writing s_error directly. */
      ModeStateMachine_setErrorBits(ERROR_INVALID_MODE);
      goto critical_section_exit;   /* see the goto comment above for why, not a bare `return` */
  }

  s_mode = mode;
  } while (0);

critical_section_exit:
  __set_PRIMASK(primask);
}

/* --- CANDispatch hooks (strong overrides of the weak stubs in can_dispatch.c) --- */

void CANDispatch_onModeChangeRequested(uint8_t requested_mode) {
  ModeStateMachine_setMode((MSM_Mode)requested_mode);
}

void CANDispatch_onHostTrafficReceived(void) {
  __HAL_TIM_SET_COUNTER(&htim2, 0);
}

/* --- Watchdog timeout response (D-2026-09-10-01), sourced from BHL's app.c
 * HAL_TIM_PeriodElapsedCallback htim2 branch: gated off in MODE_DISABLED/IDLE/CALIBRATION, forces
 * MODE_DAMPING + sets ERROR_WATCHDOG_TIMEOUT otherwise.
 *
 * *** INTEGRATION NOTE *** HAL_TIM_PeriodElapsedCallback is a single global weak HAL callback --
 * there can be only ONE strong definition of it in the whole linked program. This is currently
 * that one definition. When the Motor Controls Engineer implements the 10kHz TIM1 control-loop
 * tick, they must NOT define a second HAL_TIM_PeriodElapsedCallback elsewhere (duplicate-symbol
 * link error) -- either add an `else if (htim->Instance == TIM1)` branch to THIS function, or
 * refactor this into a small dispatcher that calls out to per-timer handlers. Flagging
 * prominently since it's an easy integration trap between this module and theirs. */
void HAL_TIM_PeriodElapsedCallback(TIM_HandleTypeDef *htim) {
  if (htim->Instance == TIM2) {
    if (s_mode != MODE_DISABLED && s_mode != MODE_IDLE && s_mode != MODE_CALIBRATION) {
      ModeStateMachine_setMode(MODE_DAMPING);
      /* Routed through ModeStateMachine_setErrorBits() (atomic RMW fix, see its own doc comment
       * above) instead of writing s_error directly -- this specific call site (TIM2 watchdog ISR)
       * is exactly one of the racing contexts that motivated that fix. */
      ModeStateMachine_setErrorBits(ERROR_WATCHDOG_TIMEOUT);
    }
  }
  /* *** MOTOR CONTROLS ENGINEER EDIT (2026-09-10), see docs/decisions.md *** -- TIM1 branch added
   * per this function's own pre-existing "INTEGRATION NOTE" comment above (added by the Embedded
   * Firmware Engineer, anticipating exactly this addition): HAL_TIM_PeriodElapsedCallback is a
   * single global weak HAL callback, so the 10kHz FOC control-loop tick is wired in as a second
   * branch here rather than a second definition of this function (which would be a duplicate-
   * symbol link error). TIM1 fires this callback at 10kHz once its update interrupt is enabled
   * and its counter is running (main.c's HAL_TIM_Base_Start_IT(&htim1), called once at boot) --
   * see stm32g4xx_hal_msp.c's HAL_TIM_Base_MspInit TIM1 branch (also added by this role) for the
   * matching NVIC priority (2 -- numerically lower than both TIM2's watchdog priority (3) and
   * FDCAN1's priority (5), so the current loop can preempt both, per can_dispatch.h's own
   * documented requirement that "the 10kHz current loop can preempt CAN handling"). */
  else if (htim->Instance == TIM1) {
    FocController_tick();
  }
}
