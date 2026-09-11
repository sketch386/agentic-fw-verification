/*
 * foc_math.c
 *
 * See foc_math.h for full context/citations.
 */

#include "foc_math.h"

void FOC_clarkTransform(float *i_alpha, float *i_beta, float i_a, float i_b, float i_c) {
  *i_alpha = (2.f / 3.f) * (i_a - 0.5f * i_b - 0.5f * i_c);
  *i_beta = FOC_ONE_OVER_SQRT3_F * (i_b - i_c);
}

void FOC_parkTransform(float *i_q, float *i_d, float i_alpha, float i_beta,
                        float sin_theta, float cos_theta) {
  *i_d = i_alpha * cos_theta + i_beta * sin_theta;
  *i_q = -i_alpha * sin_theta + i_beta * cos_theta;
}

void FOC_invParkTransform(float *v_alpha, float *v_beta, float v_q, float v_d,
                           float sin_theta, float cos_theta) {
  *v_alpha = v_d * cos_theta - v_q * sin_theta;
  *v_beta = v_d * sin_theta + v_q * cos_theta;
}

void FOC_invClarkSVPWM(float *v_a, float *v_b, float *v_c, float v_alpha, float v_beta) {
  /* Plain inverse Clarke. */
  float v_a0 = v_alpha;
  float v_b0 = -0.5f * v_alpha + (FOC_SQRT3_F * 0.5f) * v_beta;
  float v_c0 = -0.5f * v_alpha - (FOC_SQRT3_F * 0.5f) * v_beta;

  /* Min-max centering injection: subtract the midpoint of the three phase voltages from all
   * three. Steady-state-equivalent to standard space-vector PWM; see foc_math.h. */
  float v_max = v_a0;
  if (v_b0 > v_max) v_max = v_b0;
  if (v_c0 > v_max) v_max = v_c0;
  float v_min = v_a0;
  if (v_b0 < v_min) v_min = v_b0;
  if (v_c0 < v_min) v_min = v_c0;
  float v_offset = 0.5f * (v_max + v_min);

  *v_a = v_a0 - v_offset;
  *v_b = v_b0 - v_offset;
  *v_c = v_c0 - v_offset;
}
