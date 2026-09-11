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

/* TIM2: dedicated watchdog timer. Global (not static) so stm32g4xx_it.c's TIM2_IRQHandler can
 * reach it -- matches this project's existing convention for CubeMX-generated peripheral handles
 * (hadc1, hfdcan1, htim1, etc. in main.c). NOT CubeMX-managed (TIM2 isn't in the .ioc -- this
 * session has no CubeMX GUI access); see mode_state_machine.h's file header for the reconciliation
 * note if the Owner later adds TIM2 via CubeMX. */
TIM_HandleTypeDef htim2;

static volatile MSM_Mode s_mode = MODE_DISABLED;
static volatile uint32_t s_error = ERROR_NO_ERROR;
static uint32_t s_watchdog_timeout_ms = 1000U;   /* BHL app.c's own default */

/* Matches BHL's `autoreload = watchdog_timeout_ms * 10 - 1` formula (decisions.md
 * D-2026-09-10-01), i.e. a 10 ticks/ms = 10kHz TIM2 tick rate. */
#define WATCHDOG_TICK_HZ   10000U

static void configureWatchdogTimer(uint32_t timeout_ms) {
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
  HAL_TIM_Base_Init(&htim2);
  HAL_TIM_Base_Start_IT(&htim2);
}

void ModeStateMachine_init(void) {
  s_mode = MODE_DISABLED;
  s_error = ERROR_NO_ERROR;
  configureWatchdogTimer(s_watchdog_timeout_ms);
}

void ModeStateMachine_setWatchdogTimeoutMs(uint32_t timeout_ms) {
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
   * __disable_irq()/__enable_irq() makes this a true atomic RMW regardless of which context calls
   * it. */
  __disable_irq();
  s_error |= bits;
  __enable_irq();
}

void ModeStateMachine_clearError(void) {
  s_error = ERROR_NO_ERROR;
}

/* Adapted from BHL's MotorController_setMode (reference/BHL_Recoil/motor_controller.c): no
 * PositionController/CurrentController reset calls (those modules don't exist in this codebase --
 * FOC state reset is the Motor Controls Engineer's responsibility). Phase-duty "reset" uses
 * MotorHAL_setPhaseDuty(0.5,0.5,0.5) (0V differential), matching what BHL's own
 * PowerStage_setOutputVoltage(0,0,0,...) computes (ccr = ARR/2 when the commanded voltage is 0),
 * instead of going through a PowerStage struct this project doesn't have. */
void ModeStateMachine_setMode(MSM_Mode mode) {
  if (s_mode == mode) {
    return;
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
      MotorHAL_setPhaseDuty(0.5f, 0.5f, 0.5f);
      /* *** FIX (2026-09-11, code-review finding, see docs/decisions.md) ***: s_mode is set HERE,
       * before MotorHAL_enablePWM(), not left to the common `s_mode = mode` write at the bottom of
       * this function -- see that fix's full rationale below at the other MotorHAL_enablePWM()
       * call site (the closed-loop-mode group), which applies identically here. */
      s_mode = mode;
      MotorHAL_enablePWM();
      FocController_notifyCalibrationRequested();
      break;

    case MODE_DAMPING:
    case MODE_POSITION:
    case MODE_VELOCITY:
    case MODE_TORQUE:
    case MODE_CURRENT:
    case MODE_VQD_OVERRIDE:
    case MODE_VALPHABETA_OVERRIDE:
    case MODE_VABC_OVERRIDE:
      if (s_mode == MODE_IDLE || s_mode == MODE_DAMPING || s_mode == MODE_POSITION
          || s_mode == MODE_VELOCITY || s_mode == MODE_TORQUE || s_mode == MODE_CURRENT
          || s_mode == MODE_VQD_OVERRIDE || s_mode == MODE_VALPHABETA_OVERRIDE
          || s_mode == MODE_VABC_OVERRIDE) {
        /* the only allowed state transitions into this group, matches BHL exactly */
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
        MotorHAL_enablePWM();
      } else {
        s_mode = MODE_IDLE;
        /* Routed through ModeStateMachine_setErrorBits() (atomic RMW fix, see its own doc comment
         * above) instead of writing s_error directly. */
        ModeStateMachine_setErrorBits(ERROR_INVALID_MODE);
        return;   /* matches BHL: return directly, do not apply the requested mode */
      }
      break;

    case MODE_DEBUG:
      break;

    default:
      s_mode = MODE_IDLE;
      /* Routed through ModeStateMachine_setErrorBits() (atomic RMW fix, see its own doc comment
       * above) instead of writing s_error directly. */
      ModeStateMachine_setErrorBits(ERROR_INVALID_MODE);
      return;
  }

  s_mode = mode;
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
