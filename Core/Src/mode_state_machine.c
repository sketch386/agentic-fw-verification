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
  s_error |= bits;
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
      /* BHL calls MotorController_reset() + PowerStage_enablePWM() here, then a separate
       * MotorController_runCalibrationSequence() elsewhere performs the actual flux-angle sweep.
       * That sequence (and the pole-pair/flux-offset values it produces) is FOC-specific and out
       * of scope here -- see MotorHAL_setPolePairs()/setFluxOffsetRad() for where the Motor
       * Controls Engineer's calibration routine should feed its results back in. This only
       * performs the mode-transition bookkeeping + PWM-enable side effect; there is deliberately
       * no calibration sequence body called from here. */
      MotorHAL_setPhaseDuty(0.5f, 0.5f, 0.5f);
      MotorHAL_enablePWM();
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
        MotorHAL_enablePWM();
      } else {
        s_mode = MODE_IDLE;
        s_error |= ERROR_INVALID_MODE;
        return;   /* matches BHL: return directly, do not apply the requested mode */
      }
      break;

    case MODE_DEBUG:
      break;

    default:
      s_mode = MODE_IDLE;
      s_error |= ERROR_INVALID_MODE;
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
      s_error |= ERROR_WATCHDOG_TIMEOUT;
    }
  }
  /* TODO: TIM1 branch (10kHz FOC control-loop tick) belongs here (or in a shared dispatcher) once
   * the Motor Controls Engineer's control loop is implemented -- out of scope for this module. */
}
