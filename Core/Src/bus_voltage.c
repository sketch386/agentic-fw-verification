/*
 * bus_voltage.c
 *
 * See bus_voltage.h for full context/citations.
 */

#include "bus_voltage.h"

static ADC_HandleTypeDef *s_hadc1 = 0;
/* *** NEW (2026-09-12, independent verification finding SW-003, see docs/decisions.md) ***: latest
 * value BusVoltage_service() has successfully measured. A single aligned `float` read/write is
 * atomic on this Cortex-M4 target -- no critical section needed for THIS variable specifically
 * (consistent with motor_hal.c's existing s_pole_pairs/s_flux_offset_rad volatile-scalar pattern).
 * Starts at 0.f, matching this module's existing "0.0f = not a valid reading yet" convention. */
static volatile float s_last_v_bus = 0.f;
/* Per-board one-point gain calibration (library D-KB-2026-10-02-02): measured DMM voltage / raw ADC voltage.
 * Applied when a reading is latched; 1.0 = uncalibrated. */
static volatile float s_gain = 1.f;

/* *** NEW (2026-09-12, independent verification finding #4/SW-026, see docs/decisions.md) ***: raw
 * DWT cycle count of the most recent successful measurement -- see BusVoltage_getLastSampleTickCycles()'s
 * doc comment (bus_voltage.h). Stamped in BusVoltage_service() below via a direct DWT->CYCCNT read,
 * duplicated here rather than a cross-call into motor_hal.c, matching motor_hal.c's own
 * MotorHAL_getCycleCount() doc comment's stated reason for doing the same. Safe: DWT is enabled by
 * AS5600_init() (called from MotorHAL_init(), before the main loop ever calls
 * MotorHAL_serviceBusVoltage()) -- BusVoltage_init() itself, called earlier in the same
 * MotorHAL_init() body, only zeroes this field, it does not read DWT. */
static volatile uint32_t s_last_v_bus_tick_cycles = 0U;

/* *** NEW (2026-09-12, independent verification finding "bus-voltage freshness reaccepts a frozen
 * reading after counter wrap"/SW-033, see docs/decisions.md and BusVoltage_hasEverSucceeded()'s
 * doc comment, bus_voltage.h) ***: explicit latch, separate from the 0-cycles-at-boot value of
 * `s_last_v_bus_tick_cycles` above -- a freshness TRACKER's own "first call ever" rule (see
 * MotorHAL_checkFreshnessTracked(), motor_hal.c) would otherwise report "fresh" the very first time
 * it's invoked, even if that first invocation happens before BusVoltage_service() has ever actually
 * succeeded (i.e. genuinely no real measurement exists yet, not merely an old one). */
static volatile uint8_t s_v_bus_ever_valid = 0U;

/* *** NEW (2026-09-12, independent verification finding "ADC recovery failure is distinguished
 * internally but still has no persistent recovery state"/SW-036, see docs/decisions.md) ***: the
 * detailed BusVoltage_Result computed inside BusVoltage_service() below (which now includes
 * BUSVOLTAGE_RESULT_RECOVERY_FAILED, SW-030) was being discarded the moment it reached
 * MotorHAL_serviceBusVoltage() -- collapsed to a plain success/failure boolean, with no way for
 * anything (a future diagnostic, a debugger, a log) to tell "an ordinary start failure" apart from
 * "the regular-group recovery itself just failed, ADSTART may still be stuck" after the fact.
 * Retained here (not re-exposed through motor_hal.h -- see BusVoltage_getLastResult()'s own doc
 * comment) so that detail survives past the single call that produced it. */
static volatile BusVoltage_Result s_last_result = BUSVOLTAGE_RESULT_NOT_INITIALIZED;

/* *** NEW (2026-09-12, independent verification finding "ADC recovery-failure history is
 * overwritten by the next start failure"/SW-041, see docs/decisions.md and
 * BusVoltage_hasRecoveryEverFailed()'s doc comment, bus_voltage.h) ***: latched separately from
 * s_last_result above precisely so a later, unrelated call's result (e.g. the entirely predictable
 * follow-up BUSVOLTAGE_RESULT_START_FAILED once ADSTART is genuinely stuck) cannot silently erase
 * the fact that a regular-group recovery failed at some point. Never cleared by this module -- see
 * that doc comment for why (an unimplemented, explicitly-deferred fault-response policy question,
 * not a mechanical omission). */
static volatile uint8_t s_recovery_ever_failed = 0U;
static volatile uint32_t s_recovery_failure_tick_cycles = 0U;

void BusVoltage_init(ADC_HandleTypeDef *hadc1) {
  s_hadc1 = hadc1;
  s_last_v_bus = 0.f;
  s_last_v_bus_tick_cycles = 0U;
  s_v_bus_ever_valid = 0U;
  s_last_result = BUSVOLTAGE_RESULT_NOT_INITIALIZED;
  s_recovery_ever_failed = 0U;
  s_recovery_failure_tick_cycles = 0U;
}

void BusVoltage_setGain(float gain) {
  s_gain = gain;
}

float BusVoltage_getGain(void) {
  return s_gain;
}

float BusVoltage_read(void) {
  return s_last_v_bus;
}

uint32_t BusVoltage_getLastSampleTickCycles(void) {
  return s_last_v_bus_tick_cycles;
}

uint8_t BusVoltage_hasEverSucceeded(void) {
  return s_v_bus_ever_valid;
}

BusVoltage_Result BusVoltage_getLastResult(void) {
  return s_last_result;
}

uint8_t BusVoltage_hasRecoveryEverFailed(void) {
  return s_recovery_ever_failed;
}

uint32_t BusVoltage_getRecoveryFailureTickCycles(void) {
  return s_recovery_failure_tick_cycles;
}

BusVoltage_Result BusVoltage_service(void) {
  if (!s_hadc1) {
    s_last_result = BUSVOLTAGE_RESULT_NOT_INITIALIZED;
    return s_last_result;
  }

  /* See bus_voltage.h's doc comment on this function for the full SW-015 (PRIMASK removal) and
   * SW-016 (HAL_ADC_Stop injected-group defect) rationale -- summary: no critical section (this
   * function is the sole owner of ADC1's regular group, single caller context, no register race
   * to protect), and the success path calls no stop function at all (ADSTART self-clears in
   * hardware for this single-conversion, software-triggered configuration). */
  if (HAL_ADC_Start(s_hadc1) != HAL_OK) {
    s_last_result = BUSVOLTAGE_RESULT_START_FAILED;
    return s_last_result;
  }
  if (HAL_ADC_PollForConversion(s_hadc1, 10) != HAL_OK) {
    /* *** FIX (2026-09-12, independent verification finding SW-016, see docs/decisions.md) ***:
     * was HAL_ADC_Stop(s_hadc1) -- stops BOTH regular and injected groups and can disable ADC1
     * entirely (see the doc comment above). ADC_ConversionStop(hadc, ADC_REGULAR_GROUP) is the
     * HAL's own regular-group-only recovery primitive (declared with external linkage,
     * stm32g4xx_hal_adc.h) -- verified by reading its full body: touches only ADSTART, never
     * JADSTART/ADEN, waits with its own bounded HAL_GetTick() timeout, and safely no-ops if the
     * regular group isn't actually active (e.g. if ADSTART already self-cleared between the
     * timeout and this call) -- safe to call unconditionally on this failure path. Recovers a
     * stuck regular group so a future BusVoltage_service() call doesn't itself return HAL_BUSY
     * from HAL_ADC_Start().
     *
     * *** FIX (2026-09-12, independent verification finding #8/SW-030, see docs/decisions.md) ***:
     * this return value was previously discarded unconditionally ("intentionally not escalated
     * further... on either outcome, this function already reports BUSVOLTAGE_RESULT_TIMEOUT").
     * Now distinguished: a recovery FAILURE (ADSTART likely still set) is reported as the new
     * BUSVOLTAGE_RESULT_RECOVERY_FAILED instead of being folded into the ordinary-timeout value, so
     * a caller/log can tell "timed out, cleanly recovered" apart from "timed out, and the regular
     * group may now be stuck." No escalated recovery attempted here (e.g. ADC peripheral re-init)
     * -- both outcomes are still failures from MotorHAL_serviceBusVoltage()'s point of view, and
     * foc_controller.c's bus-voltage freshness gate (finding #4/SW-026, hardened SW-033) already
     * bounds the real-world consequence of a stuck regular group by suppressing commutated output
     * once v_bus goes stale, the same way an unhealthy encoder does; the residual
     * indefinite-recovery-failure case is logged in docs/hardware_validation_issues.md, not solved
     * here. */
    if (ADC_ConversionStop(s_hadc1, ADC_REGULAR_GROUP) != HAL_OK) {
      s_last_result = BUSVOLTAGE_RESULT_RECOVERY_FAILED;
      /* *** FIX (2026-09-12, independent verification finding "ADC recovery-failure history is
       * overwritten by the next start failure"/SW-041, see docs/decisions.md) ***: latch this
       * separately from s_last_result -- the next call's HAL_ADC_Start() failing (predictable,
       * since ADSTART likely just stayed set) would otherwise overwrite s_last_result with
       * BUSVOLTAGE_RESULT_START_FAILED, an indistinguishable-looking ordinary failure, losing this
       * specific, more serious condition entirely. */
      s_recovery_ever_failed = 1U;
      s_recovery_failure_tick_cycles = DWT->CYCCNT;
      return s_last_result;
    }
    s_last_result = BUSVOLTAGE_RESULT_TIMEOUT;
    return s_last_result;
  }
  uint32_t raw = HAL_ADC_GetValue(s_hadc1);

  s_last_v_bus = (float)raw * BUS_VOLTAGE_ADC_COEFFICIENT * s_gain;
  /* *** NEW (2026-09-12, independent verification finding #4/SW-026, see docs/decisions.md) ***:
   * stamp the sample timestamp on the same success path that latches the value -- see
   * BusVoltage_getLastSampleTickCycles()'s doc comment. */
  s_last_v_bus_tick_cycles = DWT->CYCCNT;
  s_v_bus_ever_valid = 1U;
  s_last_result = BUSVOLTAGE_RESULT_OK;
  return s_last_result;
}
