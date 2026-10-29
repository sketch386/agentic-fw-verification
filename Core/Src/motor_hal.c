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
#include "encoder_fault_policy.h"
#include <math.h>

#define MOTOR_HAL_TWO_PI   6.28318530717958647692f
/* Fixed forward lead (microseconds) added to the encoder angle projection to cover the readout and
 * output latency. Bench-determined (D-FW-2026-10-01-01): sweeping 0 to 1800 us at 14 to 54 rad/s, the
 * d-axis voltage is zero at 1600 us at every speed, i.e. the whole commutation angle lag is a fixed
 * 1.6 ms delay. It depends on the I2C poll timing (about 103 kHz, ~0.5 ms per read): re-measure if
 * the bus speed or polling changes. */
#ifndef MOTOR_HAL_ENCODER_LEAD_US
#define MOTOR_HAL_ENCODER_LEAD_US   1600U
#endif

static TIM_HandleTypeDef *s_htim1 = 0;
static CurrentSense s_current_sense;
/* *** FIX (2026-09-11, code-review finding, "s_encoder not volatile", see docs/decisions.md) ***:
 * qualified `volatile` -- written from the main loop (MotorHAL_pollEncoder()) and read every 10kHz
 * tick from the TIM1 ISR (MotorHAL_getFeedback()'s theta_e computation via AS5600_getAngleRad(),
 * and MotorHAL_getEncoderSnapshot()'s direct field reads below). This was flagged as a
 * known remaining gap when s_pole_pairs/s_flux_offset_rad were fixed the same way just below
 * (D-FW-2026-09-11-12 finding 13) specifically because closing it requires updating every
 * AS5600_*() function signature to accept a `volatile`-qualified pointer too (done in
 * as5600.h/.c) -- passing this object's address to a function expecting a plain pointer would
 * otherwise silently discard the qualifier and defeat the point of marking it volatile at all. */
static volatile AS5600_HandleTypeDef s_encoder;
static EncFaultPolicy s_enc_fault_policy;   /* D-FW-2026-10-24-08, bench: s_enc_fault_policy.auto_clears counts the idle clears */

/* 14 = MOTOR_POLE_PAIRS for MOTORPROFILE_MAD_M6C12_150KV, reference/BHL_Recoil/motor_profiles.h --
 * sourced-but-UNCONFIRMED default, see motor_hal.h's doc comment and docs/decisions.md.
 *
 * *** FIX (2026-09-11, code-review finding, see docs/decisions.md) ***: both qualified `volatile`.
 * Written from the main loop/calibration context (MotorHAL_setPolePairs()/setFluxOffsetRad(),
 * runCalibrationSequence()) and read every 10kHz tick from the TIM1 ISR (MotorHAL_getFeedback()'s
 * theta_e computation), like s_mode/s_error/s_calibration_requested elsewhere in this codebase
 * (all already volatile) -- but these two were not. Currently masked in practice: this project
 * builds at -O0/-Os without LTO (see CMakePresets.json), and every access goes through a real
 * cross-translation-unit function call (MotorHAL_getPolePairs()/getFluxOffsetRad()), which the
 * compiler cannot see through or assume unchanging across -- so no stale-read miscompilation is
 * currently possible. Fragile, not actively wrong: enabling LTO on the Release preset, or a future
 * refactor that makes these accessors `static inline` in the header (a natural embedded-size
 * optimization), would let the compiler legally cache a stale value across the ISR/main-loop
 * boundary with no warning -- exactly the class of bug the encoder-timestamp fixes earlier in this
 * session (D-FW-2026-09-11-07/-08/-11) already had to fix once for a similar reason. Fixed
 * defensively now rather than waiting for that to actually happen. `s_encoder` above (declared with
 * the other statics) was extended the same way in a follow-up fix -- see its own comment. */
static volatile uint32_t s_pole_pairs = 14U;
static volatile float s_flux_offset_rad = 0.f;   /* uncalibrated default */

/* *** NEW (2026-09-12, independent verification finding SW-001, see docs/decisions.md) ***:
 * RAM-only, reset every boot -- see MotorHAL_areCurrentOffsetsValid()'s doc comment in motor_hal.h. */
static uint8_t s_current_offsets_valid = 0U;

void MotorHAL_init(ADC_HandleTypeDef *hadc1, ADC_HandleTypeDef *hadc2,
                    TIM_HandleTypeDef *htim1, I2C_HandleTypeDef *hi2c1) {
  s_htim1 = htim1;
  s_current_offsets_valid = 0U;
  CurrentSense_init(&s_current_sense, hadc1, hadc2);
  BusVoltage_init(hadc1);
  AS5600_init(&s_encoder, hi2c1);
}

HAL_StatusTypeDef MotorHAL_enablePWM(void) {
  if (!s_htim1) {
    return HAL_ERROR;
  }
  /* See motor_hal.h's MotorHAL_enablePWM doc comment: TIM1's DeadTime=0/BreakState=DISABLE is an
   * unreviewed power-stage assumption, flagged there for Motor Controls Engineer / Owner review,
   * not fixed here. */
  HAL_StatusTypeDef status = HAL_OK;
  if (HAL_TIM_PWM_Start(s_htim1, TIM_CHANNEL_1) != HAL_OK) { status = HAL_ERROR; }
  if (HAL_TIMEx_PWMN_Start(s_htim1, TIM_CHANNEL_1) != HAL_OK) { status = HAL_ERROR; }
  if (HAL_TIM_PWM_Start(s_htim1, TIM_CHANNEL_2) != HAL_OK) { status = HAL_ERROR; }
  if (HAL_TIMEx_PWMN_Start(s_htim1, TIM_CHANNEL_2) != HAL_OK) { status = HAL_ERROR; }
  if (HAL_TIM_PWM_Start(s_htim1, TIM_CHANNEL_3) != HAL_OK) { status = HAL_ERROR; }
  if (HAL_TIMEx_PWMN_Start(s_htim1, TIM_CHANNEL_3) != HAL_OK) { status = HAL_ERROR; }

  /* *** NEW (2026-09-12, independent verification finding SW-009, see docs/decisions.md) ***: on
   * any partial failure above, force every channel back off rather than leaving whichever channels
   * DID start live while the caller believes the whole enable attempt failed. */
  if (status != HAL_OK) {
    (void)MotorHAL_disablePWM();
    return status;
  }
  return HAL_OK;
}

HAL_StatusTypeDef MotorHAL_disablePWM(void) {
  if (!s_htim1) {
    return HAL_ERROR;
  }
  HAL_StatusTypeDef status = HAL_OK;
  if (HAL_TIM_PWM_Stop(s_htim1, TIM_CHANNEL_1) != HAL_OK) { status = HAL_ERROR; }
  if (HAL_TIMEx_PWMN_Stop(s_htim1, TIM_CHANNEL_1) != HAL_OK) { status = HAL_ERROR; }
  if (HAL_TIM_PWM_Stop(s_htim1, TIM_CHANNEL_2) != HAL_OK) { status = HAL_ERROR; }
  if (HAL_TIMEx_PWMN_Stop(s_htim1, TIM_CHANNEL_2) != HAL_OK) { status = HAL_ERROR; }
  if (HAL_TIM_PWM_Stop(s_htim1, TIM_CHANNEL_3) != HAL_OK) { status = HAL_ERROR; }
  if (HAL_TIMEx_PWMN_Stop(s_htim1, TIM_CHANNEL_3) != HAL_OK) { status = HAL_ERROR; }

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

  return status;
}

void MotorHAL_emergencyDisableOutputs(void) {
  if (!s_htim1) {
    return;
  }
  /* *** NEW (2026-09-12, independent verification finding D/SW-019, see docs/decisions.md) ***: a
   * single, unconditional BDTR.MOE clear -- see this function's doc comment in motor_hal.h. Does
   * not depend on CCx/CCxN channel-enable-state bookkeeping the way __HAL_TIM_MOE_DISABLE() (the
   * conditional variant) or HAL_TIM_PWM_Stop() do, so it remains effective even if
   * MotorHAL_disablePWM() just reported a failure. */
  __HAL_TIM_MOE_DISABLE_UNCONDITIONALLY(s_htim1);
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

uint8_t MotorHAL_calibrateCurrentOffsets(void) {
  /* *** NEW (2026-09-12, independent verification finding F/SW-021, see docs/decisions.md) ***:
   * cleared BEFORE attempting -- a failed re-calibration must not retain an earlier successful
   * attempt's readiness. */
  s_current_offsets_valid = 0U;
  uint8_t ok = CurrentSense_calibrateOffset(&s_current_sense);
  if (ok) {
    /* *** NEW (2026-09-12, independent verification finding SW-001, see docs/decisions.md) ***: see
     * MotorHAL_areCurrentOffsetsValid()'s doc comment in motor_hal.h. */
    s_current_offsets_valid = 1U;
  }
  return ok;
}

uint8_t MotorHAL_areCurrentOffsetsValid(void) {
  return s_current_offsets_valid;
}

void MotorHAL_serviceCurrentSenseFreshness(void) {
  CurrentSense_checkFresh(&s_current_sense);
}

uint8_t MotorHAL_getCurrentSenseStaleTicks(void) {
  return s_current_sense.stale_ticks;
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

  /* *** FIX (2026-09-12, independent verification finding SW-003, see docs/decisions.md) ***: was
   * BusVoltage_read() performing the ADC transaction inline (including from this ISR-context
   * caller); now a fast, ISR-safe cached read -- see MotorHAL_serviceBusVoltage() and
   * bus_voltage.c. */
  out->v_bus = BusVoltage_read();

  /* No AS5600_update() call here -- see motor_hal.h's *** ISR-SAFETY EDIT *** doc comment on this
   * function. theta_e uses whatever raw angle MotorHAL_pollEncoder() last captured (zero-order
   * hold between polls). */
  /* D-FW-2026-10-01-01 (encoder rate): the sample is only ~0.5-1 ms apart and the rotor keeps
   * moving between polls, so project the angle forward by (age of the sample + a fixed lead for the
   * sensor/readout/output latency) x (slope over the last up to 4 intervals, see as5600.c). The
   * projection age is capped at 2x the average sample interval, and there is no projection when
   * the previous sample was missing or the interval implausible (delta_cycles == 0). The slope is
   * quantised to about 1 count over the window. */
  float counts = (float)s_encoder.raw_angle;
  uint32_t span_cycles = s_encoder.delta_cycles;
  uint8_t intervals = s_encoder.delta_intervals;
  if (s_encoder.filt_valid) {
    /* Alpha-beta tracked angle (as5600.c): project from the tracked state by the age of the sample plus the fixed lead. The age cap is the same 6 average intervals
     * (3 ms when there is no slope data). */
    uint32_t age_cycles = DWT->CYCCNT - s_encoder.filt_tick;
    uint32_t cap_cycles = (span_cycles != 0U && intervals != 0U) ? 6U * (span_cycles / intervals) : (SystemCoreClock / 1000U) * 3U;
    if (age_cycles > cap_cycles) {
      age_cycles = cap_cycles;
    }
    age_cycles += (SystemCoreClock / 1000000U) * MOTOR_HAL_ENCODER_LEAD_US;
    counts = s_encoder.filt_pos + s_encoder.filt_vel * (float)age_cycles;
  } else if (span_cycles != 0U && intervals != 0U) {
    uint32_t avg_gap = span_cycles / intervals;
    uint32_t age_cycles = DWT->CYCCNT - s_encoder.raw_angle_tick_cycles;
    /* Up to 6 sample intervals (about 3 ms), the same age after which foc_controller.c stops commutating:
     * a missed sample or two is then ridden through on the measured slope instead of a frozen angle. */
    if (age_cycles > 6U * avg_gap) {
      age_cycles = 6U * avg_gap;
    }
    age_cycles += (SystemCoreClock / 1000000U) * MOTOR_HAL_ENCODER_LEAD_US;
    counts += (float)s_encoder.delta_counts * ((float)age_cycles / (float)span_cycles);
  }
  float theta_m = (counts / 4096.f) * MOTOR_HAL_TWO_PI;
  out->theta_e = wrapTo2Pi((float)s_pole_pairs * theta_m - s_flux_offset_rad);
}

void MotorHAL_pollEncoder(void) {
  /* *** FIX (2026-09-11, code-review finding, see docs/decisions.md) ***: no longer stamps its own
   * timestamp here after AS5600_update() returns -- as5600.c now captures dev->raw_angle_tick_cycles
   * itself, immediately after raw_angle is written (right after the RAW_ANGLE I2C read succeeds),
   * closing a window where this function's old post-return timestamp lagged behind the angle
   * actually becoming fresh (see as5600.h's raw_angle_tick_cycles doc comment for the full
   * rationale). MotorHAL_getEncoderSnapshot() reads that field directly. The previous HAL_OK-gating
   * done here is also now redundant, not just moved: as5600.c only ever writes raw_angle_tick_cycles
   * on the same success path that writes raw_angle itself, so "no new timestamp" and "no new angle"
   * are already the same condition at the source. */
  AS5600_update(&s_encoder);

  /* *** NEW (2026-09-11, code-review finding, see docs/decisions.md) ***: passively report an
   * encoder fault via the existing (previously-unused) ERROR_ENCODER_FAULT bit -- s_encoder.fault
   * is set by as5600.c whenever the last I2C transaction failed OR the magnet-detected status bit
   * came back clear, but nothing in this codebase ever read it before this fix, silently defeating
   * as5600.h's own doc-comment claim that "a caller... must check dev->fault separately." This is
   * report-only, matching the already-adopted passive-fault-reporting convention (D-2026-09-10-02)
   * -- it does NOT force a mode change or disable PWM; what response (if any) an encoder fault
   * should trigger is a fault-philosophy decision, same category as the still-open bus
   * over/undervoltage response question, not invented here. */
  /* D-FW-2026-10-24-08 (Owner decision after D-FW-2026-10-24-07): the bit is raised as before, but a fault raised while
   * DISABLED/IDLE (a cold power-up) is cleared again after ENC_FAULT_CLEAR_POLLS clean polls; a fault raised in any
   * other mode, or by the energized trip, stays latched (encoder_fault_policy.h). The state is read and written with
   * interrupts masked so the 10 kHz trip cannot interleave. */
  {
    uint32_t primask = __get_PRIMASK();
    __disable_irq();
    MSM_Mode mode = ModeStateMachine_getMode();
    uint8_t safe_mode = (mode == MODE_DISABLED || mode == MODE_IDLE) ? 1U : 0U;
    uint8_t bit_set = (ModeStateMachine_getError() & ERROR_ENCODER_FAULT) ? 1U : 0U;
    EncFaultAction act = EncFaultPolicy_onPoll(&s_enc_fault_policy, s_encoder.fault, bit_set, safe_mode);
    if (act == ENC_FAULT_SET) {
      ModeStateMachine_setErrorBits(ERROR_ENCODER_FAULT);
    } else if (act == ENC_FAULT_CLEAR) {
      ModeStateMachine_clearErrorBits(ERROR_ENCODER_FAULT);
    }
    __set_PRIMASK(primask);
  }
}

void MotorHAL_latchEncoderFaultTrip(void) {
  EncFaultPolicy_latchTrip(&s_enc_fault_policy);
}

float MotorHAL_getMechanicalAngleRad(void) {
  return AS5600_getAngleRad(&s_encoder);
}

uint8_t MotorHAL_isEncoderHealthy(void) {
  return s_encoder.fault ? 0U : 1U;
}

uint8_t MotorHAL_getEncoderStatus(void) {
  return s_encoder.status;
}

void MotorHAL_getEncoderSnapshot(float *mech_angle_rad, uint8_t *healthy, uint32_t *tick_cycles) {
  /* *** NEW (2026-09-12, independent verification finding SW-004, see docs/decisions.md) ***: reads
   * all three fields from `s_encoder` together, inside one short PRIMASK critical section, so a
   * caller needing more than one of them never mixes fields from two different
   * MotorHAL_pollEncoder() polls -- see as5600.c's matching atomic-commit fix in AS5600_update().
   * Bounded: 3 plain field reads, no I2C or loop inside the section. */
  uint32_t primask = __get_PRIMASK();
  __disable_irq();
  uint16_t raw_angle = s_encoder.raw_angle;
  uint8_t fault = s_encoder.fault;
  uint32_t tick = s_encoder.raw_angle_tick_cycles;
  __set_PRIMASK(primask);

  if (mech_angle_rad) {
    *mech_angle_rad = ((float)raw_angle / 4096.f) * MOTOR_HAL_TWO_PI;
  }
  if (healthy) {
    *healthy = fault ? 0U : 1U;
  }
  if (tick_cycles) {
    *tick_cycles = tick;
  }
}

uint32_t MotorHAL_getCycleCount(void) {
  /* *** NEW (2026-09-12, independent verification finding B/SW-017, see docs/decisions.md) ***:
   * reads the same DWT->CYCCNT register as5600.c enables (via AS5600_init(), called early in
   * MotorHAL_init()) and stamps encoder samples with. Duplicated here as a trivial one-line
   * register read (not a call into as5600.c) to avoid a motor_hal.c <-> as5600.c circular
   * dependency -- motor_hal.c already calls into as5600.c's functions. */
  return DWT->CYCCNT;
}

uint8_t MotorHAL_isSampleFresh(uint32_t sample_cycles, uint32_t now_cycles, uint32_t max_age_cycles) {
  /* *** NEW (2026-09-12, independent verification finding C/SW-018, see docs/decisions.md) ***:
   * wrap-safe unsigned subtraction -- correct modulo 2^32 regardless of wrap period, as long as
   * the true age never approaches that wrap period (~26.8s at this MCU's 160MHz core clock), which
   * holds for any sane max_age_cycles (the default, ENCODER_MAX_SAMPLE_AGE_MS = 10ms, is many
   * orders of magnitude smaller). Pure function -- no globals -- for host-side testability. */
  uint32_t age_cycles = now_cycles - sample_cycles;
  return (age_cycles <= max_age_cycles) ? 1U : 0U;
}

uint32_t MotorHAL_getEncoderMaxSampleAgeCycles(void) {
  return (SystemCoreClock / 1000U) * ENCODER_MAX_SAMPLE_AGE_MS;
}

uint8_t MotorHAL_checkFreshnessTracked(MotorHAL_FreshnessTracker *tracker, uint32_t sample_cycles,
                                        uint32_t max_stale_ticks) {
  /* *** NEW (2026-09-12, independent verification finding #3/SW-025, see docs/decisions.md) ***:
   * see motor_hal.h's doc comment for the wraparound problem this solves. Pure function -- only
   * mutates `*tracker`, no globals -- for host-side testability. */
  if (!tracker) {
    return 0U;
  }
  if (!tracker->initialized || sample_cycles != tracker->last_seen_tick_cycles) {
    tracker->last_seen_tick_cycles = sample_cycles;
    tracker->stale_ticks = 0U;
    tracker->initialized = 1U;
    return 1U;
  }
  if (tracker->stale_ticks < 0xFFFFFFFFU) {
    tracker->stale_ticks++;
  }
  return (tracker->stale_ticks <= max_stale_ticks) ? 1U : 0U;
}

uint32_t MotorHAL_getBusVoltageSampleTickCycles(void) {
  /* *** NEW (2026-09-12, independent verification finding SW-033, see docs/decisions.md) ***: see
   * this function's doc comment in motor_hal.h. Replaces the removed SW-026
   * MotorHAL_isBusVoltageFresh()/MotorHAL_getBusVoltageMaxSampleAgeCycles() plain-age-check pair,
   * which reintroduced the exact SW-025 wraparound periodicity bug for bus voltage. */
  return BusVoltage_getLastSampleTickCycles();
}

uint8_t MotorHAL_hasBusVoltageEverBeenMeasured(void) {
  return BusVoltage_hasEverSucceeded();
}

void MotorHAL_setBusVoltageGain(float gain) {
  BusVoltage_setGain(gain);
}

float MotorHAL_getBusVoltageGain(void) {
  return BusVoltage_getGain();
}

uint8_t MotorHAL_serviceBusVoltage(void) {
  BusVoltage_Result result = BusVoltage_service();
  if (result != BUSVOLTAGE_RESULT_OK) {
    /* *** NEW (2026-09-12, independent verification finding A/SW-015, see docs/decisions.md) ***:
     * passively report via the existing ERROR_GENERAL bit -- matches the same "report-only,
     * caller decides what to do" convention as MotorHAL_pollEncoder()'s ERROR_ENCODER_FAULT report
     * just below. No new CAN-exposed error bit invented for this: no existing bit semantically
     * means "ADC acquisition fault" (ERROR_I2C_FAULT is unused but named for a different
     * subsystem, and repurposing it would mislead a host debugging via PARAM_ERROR), and adding
     * one is a bigger, reversible-only-one-way decision left for the Owner if a dedicated bit is
     * ever wanted. */
    ModeStateMachine_setErrorBits(ERROR_GENERAL);
  }
  return (result == BUSVOLTAGE_RESULT_OK) ? 1U : 0U;
}
