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

/* *** NEW (2026-09-12, independent verification finding #4/SW-026, see docs/decisions.md) ***: raw
 * DWT cycle count of the most recent successful measurement -- see BusVoltage_getLastSampleTickCycles()'s
 * doc comment (bus_voltage.h). Stamped in BusVoltage_service() below via a direct DWT->CYCCNT read,
 * duplicated here rather than a cross-call into motor_hal.c, matching motor_hal.c's own
 * MotorHAL_getCycleCount() doc comment's stated reason for doing the same. Safe: DWT is enabled by
 * AS5600_init() (called from MotorHAL_init(), before the main loop ever calls
 * MotorHAL_serviceBusVoltage()) -- BusVoltage_init() itself, called earlier in the same
 * MotorHAL_init() body, only zeroes this field, it does not read DWT. */
static volatile uint32_t s_last_v_bus_tick_cycles = 0U;

void BusVoltage_init(ADC_HandleTypeDef *hadc1) {
  s_hadc1 = hadc1;
  s_last_v_bus = 0.f;
  s_last_v_bus_tick_cycles = 0U;
}

float BusVoltage_read(void) {
  return s_last_v_bus;
}

uint32_t BusVoltage_getLastSampleTickCycles(void) {
  return s_last_v_bus_tick_cycles;
}

BusVoltage_Result BusVoltage_service(void) {
  if (!s_hadc1) {
    return BUSVOLTAGE_RESULT_NOT_INITIALIZED;
  }

  /* See bus_voltage.h's doc comment on this function for the full SW-015 (PRIMASK removal) and
   * SW-016 (HAL_ADC_Stop injected-group defect) rationale -- summary: no critical section (this
   * function is the sole owner of ADC1's regular group, single caller context, no register race
   * to protect), and the success path calls no stop function at all (ADSTART self-clears in
   * hardware for this single-conversion, software-triggered configuration). */
  if (HAL_ADC_Start(s_hadc1) != HAL_OK) {
    return BUSVOLTAGE_RESULT_START_FAILED;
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
     * the new MotorHAL_isBusVoltageFresh() gate (finding #4/SW-026) already bounds the real-world
     * consequence of a stuck regular group by suppressing commutated output once v_bus goes stale,
     * the same way an unhealthy encoder does; the residual indefinite-failure case is logged in
     * docs/hardware_validation_issues.md, not solved here. */
    if (ADC_ConversionStop(s_hadc1, ADC_REGULAR_GROUP) != HAL_OK) {
      return BUSVOLTAGE_RESULT_RECOVERY_FAILED;
    }
    return BUSVOLTAGE_RESULT_TIMEOUT;
  }
  uint32_t raw = HAL_ADC_GetValue(s_hadc1);

  s_last_v_bus = (float)raw * BUS_VOLTAGE_ADC_COEFFICIENT;
  /* *** NEW (2026-09-12, independent verification finding #4/SW-026, see docs/decisions.md) ***:
   * stamp the sample timestamp on the same success path that latches the value -- see
   * BusVoltage_getLastSampleTickCycles()'s doc comment. */
  s_last_v_bus_tick_cycles = DWT->CYCCNT;
  return BUSVOLTAGE_RESULT_OK;
}
