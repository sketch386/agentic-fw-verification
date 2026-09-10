/*
 * motor_hal.h
 *
 * The driver/peripheral-layer interface the Motor Controls Engineer's FOC/control-loop code runs
 * on top of, per this session's task brief item 7. MotorHAL_Feedback and the two functions below
 * (MotorHAL_getFeedback, MotorHAL_setPhaseDuty) match the required signature exactly, unchanged.
 * Everything else in this header (init/enable/disable/calibrate/pole-pairs/flux-offset) is an
 * addition beyond the minimum required interface, needed to actually wire the driver layer up --
 * documented here rather than silently added.
 *
 * Explicitly OUT OF SCOPE, per this role's charter and the task brief: FOC math, current/
 * velocity/position control loops, and true commutation-angle calibration (determining the
 * flux-angle offset that makes theta_e agree with the rotor's actual electrical d-axis). This
 * file only does a driver-layer mechanical-to-electrical angle SCALING (pole_pairs * theta_m,
 * wrapped to [0, 2*pi)) with a zero default flux offset -- see MotorHAL_getFeedback()'s doc
 * comment below for exactly where that line is drawn.
 */

#ifndef INC_MOTOR_HAL_H_
#define INC_MOTOR_HAL_H_

#include <stdint.h>
#include "stm32g4xx_hal.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Required interface (task brief item 7) -- unchanged from spec. */
typedef struct {
  float i_a, i_b, i_c;   /* measured phase currents, amps, zero-offset calibrated */
  float v_bus;           /* measured bus voltage, volts */
  float theta_e;         /* measured electrical angle, radians, [0, 2*pi) */
} MotorHAL_Feedback;

/* Populates *out with the latest current-sense, bus-voltage, and encoder-derived readings.
 * Polling-based, no ISR ownership assumed here -- safe to call from wherever the Motor Controls
 * Engineer's own control-loop tick lives (e.g. a TIM1 period-elapsed callback they add, not
 * defined in this file/module -- see mode_state_machine.c's own HAL_TIM_PeriodElapsedCallback
 * comment for the duplicate-weak-symbol trap that creates).
 *
 * theta_e is computed as wrapTo2Pi(pole_pairs * theta_mechanical - flux_offset) -- a generic
 * mechanical/unit-conversion formula, not FOC-specific. pole_pairs defaults to 1 (a placeholder;
 * see MotorHAL_setPolePairs, this board's real motor's pole-pair count has not been supplied to
 * this session) and flux_offset defaults to 0.0 rad (uncalibrated). NEITHER the flux-angle
 * zero-calibration ROUTINE (sweeping the rotor with a known voltage vector and recording the
 * resulting encoder reading) NOR the pole-pair count itself is determined by this file -- both
 * are the Motor Controls Engineer's inputs, fed in via the setters below (e.g. from their own
 * calibration sequence, or a motor-profile constant). Until those are set, theta_e is NOT a
 * correct commutation angle -- it is a scaled mechanical angle only. */
void MotorHAL_getFeedback(MotorHAL_Feedback *out);

/* Each duty in [0,1], mapped directly to TIM1 CH1/CH2/CH3 CCR (identity phase order A->CH1,
 * B->CH2, C->CH3 -- NOT verified against this board's actual motor phase wiring, matching the
 * same caveat already flagged in current_sense.c). Values are clamped to [0,1] internally. Does
 * NOT itself enable PWM output -- call MotorHAL_enablePWM() first (see below); writing CCR values
 * while PWM/MOE is disabled is harmless (takes effect once enabled) but produces no switching. */
void MotorHAL_setPhaseDuty(float duty_a, float duty_b, float duty_c);

/* --- Lifecycle / wiring (additions beyond the required interface) --- */

/* Wires this module to the real CubeMX-generated handles and initializes the sub-driver modules
 * it owns (CurrentSense, AS5600 encoder, BusVoltage). Call once, before any other MotorHAL_*
 * call. Does NOT start PWM output -- see MotorHAL_enablePWM(). */
void MotorHAL_init(ADC_HandleTypeDef *hadc1, ADC_HandleTypeDef *hadc2,
                    TIM_HandleTypeDef *htim1, I2C_HandleTypeDef *hi2c1);

/* Starts TIM1's PWM channels (HAL_TIM_PWM_Start + HAL_TIMEx_PWMN_Start for CH1/2/3),
 * matching BHL's PowerStage_start() pattern (reference/BHL_Recoil/powerstage.c), adapted since
 * this project has no PowerStage struct.
 *
 * *** POWER-STAGE ASSUMPTION FLAGGED FOR MOTOR CONTROLS ENGINEER / OWNER REVIEW, NOT DECIDED
 * HERE *** -- main.c's MX_TIM1_Init() (CubeMX-generated, matching decisions.md D-2026-09-07-14's
 * decided Period/RepetitionCounter/CenterAligned1/CH4-TRGO values exactly) currently has
 * DeadTime = 0 and BreakState/OSSR/OSSI = DISABLE in its TIM_BreakDeadTimeConfigTypeDef. With
 * TIM1's hardware complementary-output feature driving all 6 STDRIVE101TR gate lines directly
 * (D-2026-09-07-13/-14), zero dead time between a channel's high-side and low-side complementary
 * outputs is a real shoot-through risk on real hardware. This was NOT part of the decided
 * Period/RepCounter/TRGO configuration and has not been assigned a value by anyone -- calling
 * this function enables switching with that configuration as-is. DO NOT energize the gate driver
 * with this code until dead time has been reviewed and set (a power-stage assumption, per this
 * role's charter, for the Motor Controls Engineer / Owner to weigh in on, not this role to
 * invent). */
void MotorHAL_enablePWM(void);

/* Stops TIM1's PWM channels (HAL_TIM_PWM_Stop + HAL_TIMEx_PWMN_Stop for CH1/2/3). Safe state:
 * gate driver inputs return to their Stop-state (OCIdleState/OCNIdleState = RESET, per main.c's
 * MX_TIM1_Init sConfigOC), i.e. all 6 lines low. */
void MotorHAL_disablePWM(void);

/* Runs CurrentSense_calibrateOffset() (blocking, ~100ms). Caller MUST ensure the motor is
 * de-energized (PWM disabled or duty held at the zero-current point) before calling -- not
 * enforced here, matches current_sense.h's own documented precondition. */
void MotorHAL_calibrateCurrentOffsets(void);

/* Motor-profile / calibration inputs the Motor Controls Engineer's code should set once known --
 * see MotorHAL_getFeedback()'s doc comment above for exactly how these feed into theta_e. Default
 * pole_pairs = 1 (placeholder, NOT this board's real motor spec), flux_offset = 0.0 rad
 * (uncalibrated). */
void MotorHAL_setPolePairs(uint32_t pole_pairs);
void MotorHAL_setFluxOffsetRad(float flux_offset_rad);
uint32_t MotorHAL_getPolePairs(void);
float MotorHAL_getFluxOffsetRad(void);

#ifdef __cplusplus
}
#endif

#endif /* INC_MOTOR_HAL_H_ */
