/*
 * bus_voltage.c
 *
 * See bus_voltage.h for full context/citations.
 */

#include "bus_voltage.h"

static ADC_HandleTypeDef *s_hadc1 = 0;

void BusVoltage_init(ADC_HandleTypeDef *hadc1) {
  s_hadc1 = hadc1;
}

float BusVoltage_read(void) {
  if (!s_hadc1) {
    return 0.f;
  }

  /* *** FIX (2026-09-11, code-review finding, see docs/decisions.md) ***: this whole
   * Start/PollForConversion/GetValue/Stop transaction on ADC1's regular group (software-triggered,
   * single-conversion, PA0/bus-voltage) is wrapped in a global-IRQ critical section. Unlike
   * current_sense.c's CurrentSense_update() (which only ever reads an already-latched, hardware-
   * autonomous TIM1-TRGO-triggered INJECTED conversion register -- inherently reentrant-safe, no
   * software Start/Stop involved), this function is called from BOTH the main loop
   * (MotorHAL_getFeedback(), runCalibrationSequence()) and the 10kHz TIM1 ISR
   * (FocController_tick()) with no synchronization. Regular-group ADSTART auto-clears once a
   * single conversion completes (confirmed via stm32g4xx_ll_adc.h), so a TIM1 preemption landing
   * between the main loop's PollForConversion returning and its GetValue() call would see
   * "no conversion ongoing," start a brand-new one, and race the main loop for the same DR
   * register -- reading a value from whichever conversion happens to land in DR, not necessarily
   * the one either caller intended. A short global-IRQ-disable window (bounded by this single
   * 12-bit conversion's real duration, on the order of a few ADC clock cycles at this board's
   * ADC_CLOCK_SYNC_PCLK_DIV4 setting -- not the 10ms PollForConversion timeout, which is only a
   * worst-case ceiling, not the expected duration) is the standard, minimal fix for a genuinely
   * short hardware critical section like this, without changing this board's ADC channel/CubeMX
   * configuration (a bus-voltage-onto-injected-conversion redesign, matching current-sense's
   * pattern, would be the more architecturally consistent fix but is a bigger, CubeMX-touching
   * change deliberately not made here).
   *
   * *** FIX (2026-09-11, independent verification finding #15, see docs/decisions.md) ***: this
   * critical section previously used bare __disable_irq()/__enable_irq(), which unconditionally
   * clears/sets PRIMASK (CMSIS __enable_irq()/__disable_irq() are plain `cpsie i`/`cpsid i`,
   * confirmed by direct read of Drivers/CMSIS/Include/cmsis_gcc.h) rather than saving/restoring the
   * CALLER's prior PRIMASK state. This function is called from both the main loop and the 10kHz
   * TIM1 ISR -- if either caller is ever itself already inside another __disable_irq()-protected
   * region (not the case anywhere in this codebase's current call graph, but a latent hazard for
   * any future caller), the old bare __enable_irq() on exit would have incorrectly re-enabled
   * interrupts the outer context wanted kept masked. __get_PRIMASK()/__set_PRIMASK() save and
   * restore the exact prior state instead, making this critical section safe to nest. */
  uint32_t primask = __get_PRIMASK();
  __disable_irq();
  if (HAL_ADC_Start(s_hadc1) != HAL_OK) {
    __set_PRIMASK(primask);
    return 0.f;
  }
  if (HAL_ADC_PollForConversion(s_hadc1, 10) != HAL_OK) {
    HAL_ADC_Stop(s_hadc1);
    __set_PRIMASK(primask);
    return 0.f;
  }
  uint32_t raw = HAL_ADC_GetValue(s_hadc1);
  HAL_ADC_Stop(s_hadc1);
  __set_PRIMASK(primask);

  return (float)raw * BUS_VOLTAGE_ADC_COEFFICIENT;
}
