/*
 * current_controller.c
 *
 * See current_controller.h for full context/citations.
 *
 * --------------------------------------------------------------------------------------------
 * Gain derivation (bandwidth/pole-placement method, standard for a series R-L electrical plant
 * driven by a discrete PI current loop):
 *
 *   Plant: v = R*i + L*di/dt  =>  closed-loop pole at s = -wc with a PI controller
 *   kp = L * wc          [V/A]
 *   ki = R * wc          [V/(A*s)]
 *
 *   R, L: reference/BHL_Recoil/motor_profiles.h, MOTORPROFILE_MAD_M6C12_150KV (the un-commented,
 *   i.e. currently-selected, profile in that file):
 *     MOTOR_PHASE_RESISTANCE  = 0.1379327499999995  ohm   (newer of BHL's two recorded
 *                                                           measurements for this motor)
 *     MOTOR_PHASE_INDUCTANCE  = 3.039166666666666668e-05  henry
 *   Per docs/decisions.md (this session's pole-pairs decision), this motor identity is CKE's
 *   best available evidence for which actuator this board drives -- NOT a confirmed spec for
 *   THIS board's actual motor. These R/L values, and therefore the gains below, carry that same
 *   "sourced but unconfirmed" caveat. Do not treat as bench-calibrated.
 *
 *   wc (target current-loop bandwidth): 2*pi*500 rad/s (500 Hz). This is this role's own
 *   conservative choice, not sourced from BHL -- picked well below the 10kHz sample rate
 *   (Nyquist/20) for stability margin given a simple forward-Euler discretization and zero bench
 *   validation. Revisit once real current-step-response data exists.
 *
 *   kp = L * wc = 3.039166666666666668e-05 * 3141.592653589793  ~= 0.09549   V/A
 *   ki = R * wc = 0.1379327499999995       * 3141.592653589793  ~= 433.36    V/(A*s)
 * --------------------------------------------------------------------------------------------
 */

#include "current_controller.h"
#include "foc_math.h"

#define CURRENT_CONTROLLER_KP_V_PER_A        0.09549f
#define CURRENT_CONTROLLER_KI_V_PER_A_S       433.36f

/* Conservative startup default; foc_controller.c overrides this from config_store.h's
 * current_limit_placeholder_mA (see that file). Not the source of truth. */
#define CURRENT_CONTROLLER_DEFAULT_I_LIMIT_A  1.0f

void CurrentController_init(CurrentController *cc) {
  cc->i_limit = CURRENT_CONTROLLER_DEFAULT_I_LIMIT_A;
  cc->i_kp = CURRENT_CONTROLLER_KP_V_PER_A;
  cc->i_ki = CURRENT_CONTROLLER_KI_V_PER_A_S;
  cc->v_limit = 0.f;
  CurrentController_reset(cc);
  cc->i_a_measured = 0.f;
  cc->i_b_measured = 0.f;
  cc->i_c_measured = 0.f;
  cc->i_alpha_measured = 0.f;
  cc->i_beta_measured = 0.f;
  cc->i_q_measured = 0.f;
  cc->i_d_measured = 0.f;
}

void CurrentController_reset(CurrentController *cc) {
  cc->i_q_target = 0.f;
  cc->i_d_target = 0.f;
  cc->i_q_integrator = 0.f;
  cc->i_d_integrator = 0.f;
  cc->v_q_setpoint = 0.f;
  cc->v_d_setpoint = 0.f;
  cc->v_alpha_setpoint = 0.f;
  cc->v_beta_setpoint = 0.f;
  cc->v_a_setpoint = 0.f;
  cc->v_b_setpoint = 0.f;
  cc->v_c_setpoint = 0.f;
}

void CurrentController_update(CurrentController *cc, float sin_theta, float cos_theta,
                               float v_bus, float dt_s) {
  /* Vector-clamp the (iq,id) target to i_limit rather than clamping each axis independently --
   * preserves the target vector's direction, standard practice so d-axis (flux) and q-axis
   * (torque) current don't get independently distorted. Shares foc_math.h's
   * FOC_clampVectorMagnitude() with the final-output and voltage-override clamps elsewhere in this
   * file/foc_controller.c -- a `/code-review high` pass found this third copy of the identical
   * mag/scale math had been missed by the dedup in D-FW-2026-09-11-07 (2026-09-11). */
  FOC_clampVectorMagnitude(&cc->i_q_target, &cc->i_d_target, cc->i_limit);

  /* Linear (non-overmodulated) SVPWM voltage-magnitude ceiling: v_bus/sqrt(3). Recomputed every
   * call since v_bus is a live measurement, not a constant.
   *
   * *** FIX (2026-09-13, independent verification finding "controller voltage limit does not
   * account for the final duty clamp"/SW-047, see docs/decisions.md) ***: was
   * `v_bus * FOC_ONE_OVER_SQRT3_F` -- the raw linear-SVPWM ceiling assumes the final PWM stage can
   * realize any duty in [0, 1], but foc_controller.c's applyPhaseVoltages() clamps duty to
   * [FOC_DUTY_MIN_F, FOC_DUTY_MAX_F] (a narrower range, for bootstrap/current-sense-settling
   * margin). A vector sitting exactly at the old ceiling could still be clipped at that later duty
   * stage (confirmed numerically: a 30-degree vector at the old ceiling produces centered phase
   * commands whose duty stage clips to 96% of the requested A-C voltage) -- and since this same
   * v_limit also gates the anti-windup saturation check below (`v_mag_unclamped > cc->v_limit`),
   * that check never recognized the clipping as saturation and let the integrator keep winding up
   * as though the full commanded voltage were actually delivered.
   * FOC_REALIZABLE_VOLTAGE_FRACTION_F (foc_math.h) folds in the reviewer's own recommended
   * conservative, angle-independent correction -- see its doc comment for the full derivation and
   * why every v_bus/sqrt(3) ceiling in this codebase needed the same fix. */
  cc->v_limit = v_bus * FOC_REALIZABLE_VOLTAGE_FRACTION_F;

  float error_q = cc->i_q_target - cc->i_q_measured;
  float error_d = cc->i_d_target - cc->i_d_measured;

  /* Clamped-integrator anti-windup: only accumulate the integral term while doing so would not
   * push the (already-clamped) output further past its limit in the same direction as the new
   * error. Simple, standard technique -- avoids integrator wind-up without a separate
   * back-calculation term.
   *
   * *** FIX (2026-09-11, code-review finding #4/5, see docs/decisions.md) ***: the gate below now
   * compares the new error's sign against the UNCLAMPED OUTPUT's own sign (the actual
   * saturation direction), not against the integrator's own stored sign as the prior version did.
   * The prior "error_q * cc->i_q_integrator <= 0" check could fail to halt integration in exactly
   * the case clamped-integration anti-windup exists to catch: proportional term dominating (large
   * v_q_unclamped from a big error_q), integrator small and opposite-signed, output already
   * saturated -- that combination passes the old check (product <= 0) and keeps integrating even
   * though the output is saturated and the error is pushing further into that same saturated
   * direction. Comparing against v_q_unclamped/v_d_unclamped (the actual saturated quantity)
   * instead of the integrator's own value fixes this. Pure local logic-correctness fix -- no BHL
   * precedent checked/needed (this anti-windup scheme is this role's own design, not ported). */
  float v_q_unclamped = cc->i_kp * error_q + cc->i_q_integrator;
  float v_d_unclamped = cc->i_kp * error_d + cc->i_d_integrator;
  float v_mag_unclamped = sqrtf(v_q_unclamped * v_q_unclamped + v_d_unclamped * v_d_unclamped);
  uint8_t saturated = (v_mag_unclamped > cc->v_limit);

  uint8_t q_pushes_further_into_saturation = saturated && (error_q * v_q_unclamped > 0.f);
  uint8_t d_pushes_further_into_saturation = saturated && (error_d * v_d_unclamped > 0.f);

  if (!q_pushes_further_into_saturation) {
    cc->i_q_integrator += cc->i_ki * error_q * dt_s;
  }
  if (!d_pushes_further_into_saturation) {
    cc->i_d_integrator += cc->i_ki * error_d * dt_s;
  }

  float v_q = cc->i_kp * error_q + cc->i_q_integrator;
  float v_d = cc->i_kp * error_d + cc->i_d_integrator;

  /* Final vector clamp on the combined P+I output (belt-and-braces alongside the anti-windup
   * gating above). Shared with foc_controller.c's voltage-override clamp via foc_math.h's
   * FOC_clampVectorMagnitude() -- a code review found this had been duplicated as two separate
   * inline copies of the same mag/scale math (2026-09-11, docs/decisions.md). */
  FOC_clampVectorMagnitude(&v_q, &v_d, cc->v_limit);

  cc->v_q_setpoint = v_q;
  cc->v_d_setpoint = v_d;

  FOC_invParkTransform(&cc->v_alpha_setpoint, &cc->v_beta_setpoint, v_q, v_d, sin_theta, cos_theta);
  FOC_invClarkSVPWM(&cc->v_a_setpoint, &cc->v_b_setpoint, &cc->v_c_setpoint,
                     cc->v_alpha_setpoint, cc->v_beta_setpoint);
}
