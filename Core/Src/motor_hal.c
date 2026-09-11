/*
 * motor_hal.c
 *
 * See motor_hal.h for full context/citations/flags.
 */

#include "motor_hal.h"
#include "current_sense.h"
#include "bus_voltage.h"
#include "as5600.h"
#include <math.h>

#define MOTOR_HAL_TWO_PI   6.28318530717958647692f

static TIM_HandleTypeDef *s_htim1 = 0;
static CurrentSense s_current_sense;
static AS5600_HandleTypeDef s_encoder;

/* 14 = MOTOR_POLE_PAIRS for MOTORPROFILE_MAD_M6C12_150KV, reference/BHL_Recoil/motor_profiles.h --
 * sourced-but-UNCONFIRMED default, see motor_hal.h's doc comment and docs/decisions.md. */
static uint32_t s_pole_pairs = 14U;
static float s_flux_offset_rad = 0.f;   /* uncalibrated default */
static uint32_t s_encoder_sample_tick_ms = 0U;   /* see MotorHAL_getEncoderSampleTimestampMs() */

void MotorHAL_init(ADC_HandleTypeDef *hadc1, ADC_HandleTypeDef *hadc2,
                    TIM_HandleTypeDef *htim1, I2C_HandleTypeDef *hi2c1) {
  s_htim1 = htim1;
  CurrentSense_init(&s_current_sense, hadc1, hadc2);
  BusVoltage_init(hadc1);
  AS5600_init(&s_encoder, hi2c1);
}

void MotorHAL_enablePWM(void) {
  if (!s_htim1) {
    return;
  }
  /* See motor_hal.h's MotorHAL_enablePWM doc comment: TIM1's DeadTime=0/BreakState=DISABLE is an
   * unreviewed power-stage assumption, flagged there for Motor Controls Engineer / Owner review,
   * not fixed here. */
  HAL_TIM_PWM_Start(s_htim1, TIM_CHANNEL_1);
  HAL_TIMEx_PWMN_Start(s_htim1, TIM_CHANNEL_1);
  HAL_TIM_PWM_Start(s_htim1, TIM_CHANNEL_2);
  HAL_TIMEx_PWMN_Start(s_htim1, TIM_CHANNEL_2);
  HAL_TIM_PWM_Start(s_htim1, TIM_CHANNEL_3);
  HAL_TIMEx_PWMN_Start(s_htim1, TIM_CHANNEL_3);
}

void MotorHAL_disablePWM(void) {
  if (!s_htim1) {
    return;
  }
  HAL_TIM_PWM_Stop(s_htim1, TIM_CHANNEL_1);
  HAL_TIMEx_PWMN_Stop(s_htim1, TIM_CHANNEL_1);
  HAL_TIM_PWM_Stop(s_htim1, TIM_CHANNEL_2);
  HAL_TIMEx_PWMN_Stop(s_htim1, TIM_CHANNEL_2);
  HAL_TIM_PWM_Stop(s_htim1, TIM_CHANNEL_3);
  HAL_TIMEx_PWMN_Stop(s_htim1, TIM_CHANNEL_3);
}

static float clamp01(float x) {
  if (x < 0.f) return 0.f;
  if (x > 1.f) return 1.f;
  return x;
}

void MotorHAL_setPhaseDuty(float duty_a, float duty_b, float duty_c) {
  if (!s_htim1) {
    return;
  }
  duty_a = clamp01(duty_a);
  duty_b = clamp01(duty_b);
  duty_c = clamp01(duty_c);

  /* CCR = duty * (ARR + 1), matching BHL's PowerStage_setOutputVoltage/setOutputPWM CCR
   * calculation (reference/BHL_Recoil/powerstage.c), adapted to take duty directly instead of a
   * voltage setpoint (voltage->duty conversion, including bus-voltage normalization and bootstrap
   * clamping, is the Motor Controls Engineer's responsibility -- this function only owns the
   * duty->CCR register write). */
  uint32_t arr = __HAL_TIM_GET_AUTORELOAD(s_htim1) + 1U;
  __HAL_TIM_SET_COMPARE(s_htim1, TIM_CHANNEL_1, (uint32_t)(duty_a * (float)arr));
  __HAL_TIM_SET_COMPARE(s_htim1, TIM_CHANNEL_2, (uint32_t)(duty_b * (float)arr));
  __HAL_TIM_SET_COMPARE(s_htim1, TIM_CHANNEL_3, (uint32_t)(duty_c * (float)arr));
}

void MotorHAL_calibrateCurrentOffsets(void) {
  CurrentSense_calibrateOffset(&s_current_sense);
}

void MotorHAL_setPolePairs(uint32_t pole_pairs) {
  s_pole_pairs = pole_pairs;
}

void MotorHAL_setFluxOffsetRad(float flux_offset_rad) {
  s_flux_offset_rad = flux_offset_rad;
}

uint32_t MotorHAL_getPolePairs(void) {
  return s_pole_pairs;
}

float MotorHAL_getFluxOffsetRad(void) {
  return s_flux_offset_rad;
}

static float wrapTo2Pi(float theta) {
  theta = fmodf(theta, MOTOR_HAL_TWO_PI);
  if (theta < 0.f) {
    theta += MOTOR_HAL_TWO_PI;
  }
  return theta;
}

void MotorHAL_getFeedback(MotorHAL_Feedback *out) {
  if (!out) {
    return;
  }

  CurrentSense_update(&s_current_sense);
  out->i_a = s_current_sense.i_a_measured;
  out->i_b = s_current_sense.i_b_measured;
  out->i_c = s_current_sense.i_c_measured;

  out->v_bus = BusVoltage_read();

  /* No AS5600_update() call here -- see motor_hal.h's *** ISR-SAFETY EDIT *** doc comment on this
   * function. theta_e uses whatever raw angle MotorHAL_pollEncoder() last captured (zero-order
   * hold between polls). */
  float theta_m = AS5600_getAngleRad(&s_encoder);
  out->theta_e = wrapTo2Pi((float)s_pole_pairs * theta_m - s_flux_offset_rad);
}

void MotorHAL_pollEncoder(void) {
  /* *** FIX (2026-09-11, code-review findings, see docs/decisions.md) ***: only stamp the sample
   * timestamp when AS5600_update() returns HAL_OK, which as5600.h now explicitly documents as
   * meaning "dev->raw_angle was refreshed this call" (not "every I2C transaction in this call
   * succeeded" -- a `/code-review high` pass found the original version of this fix still missed
   * the case where the RAW_ANGLE read succeeds but the follow-on STATUS read fails, since
   * AS5600_update() used to return non-OK for that too even though the angle itself was fresh; the
   * contract was fixed at the source in as5600.c/as5600.h rather than duplicating I2C-transaction
   * knowledge here). On a call where the angle genuinely wasn't refreshed, the previous
   * unconditional timestamp write would advance "when this sample was valid" without the angle
   * having actually changed -- on a run of stale polls followed by one real update, this made the
   * real elapsed time since the angle last changed look much shorter than it was, producing an
   * artificially large velocity spike in foc_controller.c's dt-based decimated position/velocity
   * loop (D-FW-2026-09-11-03). Gating the timestamp on a genuinely fresh angle fixes this: a poll
   * that didn't refresh the angle now correctly looks, to the dt calculation, like "no new sample
   * yet". */
  if (AS5600_update(&s_encoder) == HAL_OK) {
    s_encoder_sample_tick_ms = HAL_GetTick();
  }
}

float MotorHAL_getMechanicalAngleRad(void) {
  return AS5600_getAngleRad(&s_encoder);
}

uint32_t MotorHAL_getEncoderSampleTimestampMs(void) {
  return s_encoder_sample_tick_ms;
}
