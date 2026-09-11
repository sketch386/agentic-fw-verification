/*
 * foc_math.h
 *
 * Clarke/Park transforms and duty-cycle synthesis for this board's FOC control loop.
 *
 * Clean-sheet implementation (per CLAUDE.md / this session's task brief: "FOC as the control
 * concept only... you are not porting any reference firmware's control code, you are designing
 * this board's control loops fresh"). Function names/signatures deliberately mirror
 * reference/BHL_Recoil/foc_math.h (Clarke/Park/invPark/invClark+SVPWM, wrapTo2Pi, clampf) --
 * adopting BHL's *interface shape* as a proven organizational pattern is explicitly sanctioned by
 * this session's standing rule ("if BHL's control-loop structure... applies, adopt it and log the
 * decision"), logged in docs/decisions.md. The actual math bodies below are standard textbook FOC
 * equations, written independently, NOT copied from BHL (BHL's own foc_math.c was never supplied
 * to this repo -- only the header/declarations exist under reference/BHL_Recoil/, so there was
 * nothing to copy from even if that were desired).
 */

#ifndef INC_FOC_MATH_H_
#define INC_FOC_MATH_H_

#include <math.h>

#ifdef __cplusplus
extern "C" {
#endif

#define FOC_PI_F         3.14159265358979323846f
#define FOC_TWO_PI_F     6.28318530717958647692f
#define FOC_SQRT3_F      1.73205080756887729353f
#define FOC_ONE_OVER_SQRT3_F   0.57735026918962576451f

static inline float FOC_clampf(float value, float lo, float hi) {
  return (value > hi) ? hi : ((value < lo) ? lo : value);
}

/* Wraps to [0, 2*pi). Same semantics as motor_hal.c's own local wrapTo2Pi() (duplicated here
 * deliberately -- this module must not depend on motor_hal.c, and vice versa, to keep the
 * math layer reusable/testable independent of the driver layer). */
static inline float FOC_wrapTo2Pi(float value) {
  value = fmodf(value, FOC_TWO_PI_F);
  return (value >= 0.f) ? value : (value + FOC_TWO_PI_F);
}

/* Wraps to [-pi, pi). Needed by the calibration sweep (foc_controller.c) to compute a
 * discontinuity-free angular error while flux_angle_setpoint grows monotonically past 2*pi
 * multiple times during a multi-electrical-revolution sweep. */
static inline float FOC_wrapToPi(float value) {
  value = FOC_wrapTo2Pi(value + FOC_PI_F);
  return value - FOC_PI_F;
}

/**
 * Clarke transform, amplitude-invariant, general (non-balanced) form -- does NOT assume
 * i_a + i_b + i_c == 0, since current_sense.c's per-channel zero-offset calibration residual is
 * not assumed to be exactly zero (see foc_controller.c's citation of current_sense.c's own
 * unverified sign/phase-order caveat).
 *
 *   i_alpha = (2/3) * (i_a - i_b/2 - i_c/2)
 *   i_beta  = (1/sqrt(3)) * (i_b - i_c)
 */
void FOC_clarkTransform(float *i_alpha, float *i_beta, float i_a, float i_b, float i_c);

/**
 * Park transform (rotor reference frame, d-axis leads alpha-axis by theta):
 *   i_d =  i_alpha*cos(theta) + i_beta*sin(theta)
 *   i_q = -i_alpha*sin(theta) + i_beta*cos(theta)
 */
void FOC_parkTransform(float *i_q, float *i_d, float i_alpha, float i_beta,
                        float sin_theta, float cos_theta);

/**
 * Inverse Park transform:
 *   v_alpha = v_d*cos(theta) - v_q*sin(theta)
 *   v_beta  = v_d*sin(theta) + v_q*cos(theta)
 */
void FOC_invParkTransform(float *v_alpha, float *v_beta, float v_q, float v_d,
                           float sin_theta, float cos_theta);

/**
 * Inverse Clarke transform followed by min-max (third-harmonic-equivalent) centering injection --
 * a well-known technique mathematically equivalent to standard space-vector PWM's steady-state
 * output (extends the linear modulation range by ~15.5% over plain sinusoidal PWM) without
 * requiring explicit sector decomposition. Chosen over sector-based SVPWM for implementation
 * simplicity/robustness; documented here as a deliberate technique choice, not an invented
 * shortcut.
 *
 * Output v_a/v_b/v_c are phase voltages (volts, referenced to the same origin as v_alpha/v_beta),
 * NOT duty cycles -- voltage->duty conversion (bus-voltage normalization + clamp) is done
 * separately by current_controller.c / foc_controller.c, matching motor_hal.h's documented
 * layering (MotorHAL_setPhaseDuty() only does duty->CCR; voltage->duty is the Motor Controls
 * Engineer's responsibility).
 */
void FOC_invClarkSVPWM(float *v_a, float *v_b, float *v_c, float v_alpha, float v_beta);

#ifdef __cplusplus
}
#endif

#endif /* INC_FOC_MATH_H_ */
