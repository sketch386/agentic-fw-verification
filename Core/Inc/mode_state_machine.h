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
  ERROR_CAN_RX_FAULT            = 0x0400U,
  ERROR_CAN_TX_FAULT            = 0x0800U,
  ERROR_I2C_FAULT               = 0x1000U,
  ERROR_ENCODER_FAULT           = 0x2000U,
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

/* --- Error flags --- */
uint32_t ModeStateMachine_getError(void);
void ModeStateMachine_setErrorBits(uint32_t bits);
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
