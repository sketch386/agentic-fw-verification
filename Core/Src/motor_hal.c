/*
 * motor_hal.c
 *
 * See motor_hal.h for full context/citations/flags.
 */

#include "motor_hal.h"
#include "current_sense.h"
#include "bus_voltage.h"
#include "as5600.h"
#include "mode_state_machine.h"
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

  /* *** FIX (2026-09-11, code-review finding, see docs/decisions.md) ***: force TIM1's counter
   * (CR1.CEN) back on immediately after the 6 Stop calls above. stm32g4xx_hal_tim.h's
   * __HAL_TIM_DISABLE() macro (called internally by HAL_TIM_PWM_Stop(), once every CCx/CCxN
   * channel is disabled -- true here, since this function always stops all 6) clears CEN as a side
   * effect once the LAST channel is stopped. That's correct for a plain PWM-output driver, but
   * wrong on this board: TIM1's free-running counter is also what drives TRGO->ADC-injected
   * current-sense sampling and the 10kHz update interrupt that ticks FocController_tick() (see
   * D-2026-09-10-10, which added a one-time HAL_TIM_Base_Start_IT() at boot specifically trying to
   * keep the counter independent of PWM start/stop -- but that fix did not actually hold, since
   * ANY later HAL_TIM_PWM_Stop() call, which this function makes on every single
   * ModeStateMachine_setMode() transition, clears CEN again regardless of how the counter was
   * originally started). Without this line, entering MODE_IDLE/MODE_DISABLED/MODE_DEBUG -- this
   * device's normal resting states, which never call MotorHAL_enablePWM() to restart the counter --
   * permanently stalls the entire control loop and current-sense chain. Safe to re-enable here: the
   * Stop calls above already cleared BDTR.MOE (Main Output Enable), so the physical gate-driver
   * outputs stay forced off regardless of the counter running -- this only keeps the ISR/ADC-sync
   * alive, it does not re-energize anything. */
  __HAL_TIM_ENABLE(s_htim1);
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
  /* Timestamp gating: only stamp on a genuinely fresh angle. See AS5600_update()'s doc comment in
   * as5600.h for the exact HAL_OK contract this relies on and why (docs/decisions.md
   * D-FW-2026-09-11-07/-08) -- not restated here to avoid a third copy of the same rationale. */
  HAL_StatusTypeDef status = AS5600_update(&s_encoder);
  if (status == HAL_OK) {
    s_encoder_sample_tick_ms = HAL_GetTick();
  }

  /* *** NEW (2026-09-11, code-review finding, see docs/decisions.md) ***: passively report an
   * encoder fault via the existing (previously-unused) ERROR_ENCODER_FAULT bit -- s_encoder.fault
   * is set by as5600.c whenever the last I2C transaction failed OR the magnet-detected status bit
   * came back clear, but nothing in this codebase ever read it before this fix, silently defeating
   * as5600.h's own doc-comment claim that "a caller... must check dev->fault separately." This is
   * report-only, matching the already-adopted passive-fault-reporting convention (D-2026-09-10-02)
   * -- it does NOT force a mode change or disable PWM; what response (if any) an encoder fault
   * should trigger is a fault-philosophy decision, same category as the still-open bus
   * over/undervoltage response question, not invented here. */
  if (s_encoder.fault) {
    ModeStateMachine_setErrorBits(ERROR_ENCODER_FAULT);
  }
}

float MotorHAL_getMechanicalAngleRad(void) {
  return AS5600_getAngleRad(&s_encoder);
}

uint32_t MotorHAL_getEncoderSampleTimestampMs(void) {
  return s_encoder_sample_tick_ms;
}
