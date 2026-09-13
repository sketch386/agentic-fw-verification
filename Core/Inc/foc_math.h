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

/* Bootstrap/low-side-sampling duty clamp -- structurally adapted from
 * reference/BHL_Recoil/powerstage.c's PowerStage_setOutputVoltage clamp (0.02/0.98). This is a
 * generic technique (minimum on-time margin for a bootstrap-supplied high-side gate driver and
 * for low-side current-sense settling), not a board-specific electrical constant -- reused as the
 * same structural choice, not a blindly-copied literal tied to BHL's own hardware. Worth a bench
 * check against STDRIVE101TR's actual bootstrap capacitor sizing once hardware exists (not in
 * evidence anywhere in this project's docs/). Lives here (not foc_controller.c, where it
 * originated) so current_controller.c can share it too -- see FOC_REALIZABLE_VOLTAGE_FRACTION_F
 * below. */
#define FOC_DUTY_MIN_F                     0.02f
#define FOC_DUTY_MAX_F                     0.98f

/* *** NEW (2026-09-13, independent verification finding "controller voltage limit does not
 * account for the final duty clamp"/SW-047, see docs/decisions.md) ***: the final PWM stage
 * (foc_controller.c's applyPhaseVoltages()) clamps duty to [FOC_DUTY_MIN_F, FOC_DUTY_MAX_F], not
 * the full [0, 1] range a plain `v_bus * FOC_ONE_OVER_SQRT3_F` linear-SVPWM voltage-magnitude
 * ceiling implicitly assumes -- a vector sitting exactly at that ceiling can still be clipped at
 * the duty stage. Confirmed numerically (the reviewer's own reproduction): v_bus=24V, a
 * 30-degree vector at magnitude v_bus/sqrt(3)~=13.856V produces centered phase commands
 * +12V/0V/-12V (requested duties 1.00/0.50/0.00); the duty clamp reduces the realized A-C voltage
 * to 23.04V of the requested 24V -- exactly the (FOC_DUTY_MAX_F-FOC_DUTY_MIN_F)=0.96 ratio. Worse,
 * current_controller.c's anti-windup saturation check compared against the SAME uncorrected,
 * larger ceiling, so it never recognized this actuator-stage clipping as saturation and kept
 * integrating as though the full commanded voltage were actually delivered.
 *
 * FOC_DUTY_MARGIN_FACTOR_F is a CONSERVATIVE, vector-angle-independent correction -- the reviewer's
 * own recommended "all-angle limit," not an exact per-angle realizable-voltage computation (which
 * would need sector-dependent logic this codebase's min-max-centered SVPWM technique doesn't
 * otherwise require). FOC_REALIZABLE_VOLTAGE_FRACTION_F folds this into the existing
 * `v_bus * FOC_ONE_OVER_SQRT3_F` ceiling shape so every call site needs only the one multiplier
 * change. ALL v_bus/sqrt(3) voltage-magnitude ceilings in this codebase (current_controller.c's
 * v_limit -- used for both the anti-windup check and the final output clamp -- and
 * foc_controller.c's three voltage-override modes) must use this corrected fraction, not the raw
 * FOC_ONE_OVER_SQRT3_F alone, so the ceiling the controller and anti-windup logic enforce is never
 * larger than what the actuator can actually deliver. */
#define FOC_DUTY_MARGIN_FACTOR_F           (FOC_DUTY_MAX_F - FOC_DUTY_MIN_F)
#define FOC_REALIZABLE_VOLTAGE_FRACTION_F  (FOC_ONE_OVER_SQRT3_F * FOC_DUTY_MARGIN_FACTOR_F)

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

/* *** NEW (2026-09-11, code-review finding, see docs/decisions.md) ***: shared 2D vector-magnitude
 * clamp -- scales (*x, *y) down (preserving direction) so sqrt(x^2+y^2) <= limit, leaving it
 * unchanged if already within limit. Factored out here after a code review found
 * current_controller.c's anti-windup final-clamp and foc_controller.c's voltage-override magnitude
 * clamp had each implemented the identical mag/scale math independently -- both now call this one
 * copy instead of maintaining two that could silently drift apart. */
static inline void FOC_clampVectorMagnitude(float *x, float *y, float limit) {
  /* *** FIX (2026-09-11, code-review finding, "missing sign-guard on v_limit", see
   * docs/decisions.md) ***: guard against limit <= 0. Every call site derives `limit` from
   * v_bus*FOC_ONE_OVER_SQRT3_F, and BusVoltage_read() cannot return a negative value under its
   * current implementation (unsigned raw ADC count * a positive coefficient, or 0.f on failure) --
   * so this is a defensive fix, not a currently-reachable bug. Without it: `mag` (sqrtf(...)) is
   * always >= 0, so if `limit` were ever negative, `mag > limit` would be true for any nonzero
   * vector and the scale factor `limit / mag` would ALSO be negative -- silently flipping (*x, *y)'s
   * SIGN/direction instead of safely reducing their magnitude, a much worse failure mode than "not
   * clamped enough." limit == 0 was already handled correctly by the existing logic (scale becomes
   * 0, zeroing the vector) and doesn't need this guard, but is included in the check anyway since
   * "commanded voltage ceiling is exactly zero" and "commanded voltage ceiling is undefined/
   * negative" should both resolve to the same safe "zero output" outcome. */
  if (limit <= 0.f) {
    *x = 0.f;
    *y = 0.f;
    return;
  }
  float mag = sqrtf((*x) * (*x) + (*y) * (*y));
  if (mag > limit && mag > 1e-6f) {
    float scale = limit / mag;
    *x *= scale;
    *y *= scale;
  }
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
