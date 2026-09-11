/*
 * current_controller.h
 *
 * Iq/Id current PI controller, clean-sheet implementation. Struct field naming/shape mirrors
 * reference/BHL_Recoil/current_controller.h (adopted per the standing rule -- a proven FOC
 * software-structure pattern, logged in docs/decisions.md), but the PI math, gain-selection
 * methodology and anti-windup scheme below are written independently -- BHL's own
 * current_controller.c (the body implementation) was never supplied to this repo, only the
 * header, so there is no reference implementation to diverge from or copy.
 *
 * Runs at the 10 kHz commutation rate (foc_controller.c's TIM1-ISR tick), matching the
 * already-decided TIM1 PWM period/rep-counter configuration (docs/decisions.md D-2026-09-07-14,
 * 160MHz / 4000 / 4 = 10kHz -- a real, decided hardware fact for this board, not the
 * reference-timing-constant placeholder firmware_design_kickoff.md Section 4 originally flagged).
 *
 * Gain selection (see current_controller.c for the full derivation): standard bandwidth-based PI
 * tuning (kp = L*wc, ki = R*wc) using MAD M6C12 150KV's characterized phase resistance/inductance
 * from reference/BHL_Recoil/motor_profiles.h. Per this session's pole-pairs decision
 * (docs/decisions.md), this motor identity is CKE's best available evidence for "which actuator
 * this board drives," NOT a confirmed spec -- these gains are therefore a documented,
 * sourced-but-unconfirmed STARTING POINT requiring real bench tuning, not a final calibrated
 * value. wc itself (the target current-loop bandwidth) is this role's own conservative choice
 * (500 Hz), deliberately well below the 10kHz sample rate for stability margin without hardware
 * validation.
 *
 * Current limit: bound to config_store.h's `current_limit_placeholder_mA` (see foc_controller.c
 * for the wiring) -- an explicitly-marked conservative placeholder pending KGR-20260830-01 (motor
 * current rating, still unconfirmed org-wide), never a final number.
 */

#ifndef INC_CURRENT_CONTROLLER_H_
#define INC_CURRENT_CONTROLLER_H_

#include "stm32g4xx_hal.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
  /* parameters */
  float i_limit;    /* amps, vector (iq,id) magnitude clamp -- see foc_controller.c for source */
  float i_kp;       /* V/A */
  float i_ki;       /* V/(A*s) */
  float v_limit;    /* volts, output voltage-vector magnitude clamp (bus-voltage derived) */

  /* measured (set by foc_controller.c each tick from MotorHAL_getFeedback() + FOC_clarkTransform/
   * FOC_parkTransform) */
  float i_a_measured;
  float i_b_measured;
  float i_c_measured;
  float i_alpha_measured;
  float i_beta_measured;
  float i_q_measured;
  float i_d_measured;

  /* targets (set by foc_controller.c from the position/velocity/torque cascade, or directly by
   * MODE_CURRENT / a future CAN SDO write) */
  float i_q_target;
  float i_d_target;

  /* internal PI state */
  float i_q_integrator;
  float i_d_integrator;

  /* outputs */
  float v_q_setpoint;
  float v_d_setpoint;
  float v_alpha_setpoint;
  float v_beta_setpoint;
  float v_a_setpoint;
  float v_b_setpoint;
  float v_c_setpoint;
} CurrentController;

/* Fills in the gains derived in current_controller.c (see that file's header comment for the
 * full citation/derivation) and zeroes all state. */
void CurrentController_init(CurrentController *cc);

/* Zeroes targets/integrators/setpoints -- call on every mode transition into/out of a
 * current-controlling mode (matches BHL's CurrentController_reset() concept, adapted). */
void CurrentController_reset(CurrentController *cc);

/* Runs one 10kHz PI update: clamps (i_q_target, i_d_target) to i_limit, computes the PI voltage
 * setpoints with clamped-integrator anti-windup against v_limit (derived from v_bus), then
 * FOC_invParkTransform + FOC_invClarkSVPWM into v_a/b/c_setpoint. Does NOT read MotorHAL or write
 * duty -- caller (foc_controller.c) is responsible for populating the *_measured fields beforehand
 * and converting v_a/b/c_setpoint to duty afterward (bus-voltage normalization + bootstrap clamp,
 * per motor_hal.h's documented layering).
 *
 * dt_s: fixed at 1/10000 by foc_controller.c (this module does not assume a specific rate itself).
 */
void CurrentController_update(CurrentController *cc, float sin_theta, float cos_theta,
                               float v_bus, float dt_s);

#ifdef __cplusplus
}
#endif

#endif /* INC_CURRENT_CONTROLLER_H_ */
