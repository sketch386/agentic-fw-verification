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

void BusVoltage_init(ADC_HandleTypeDef *hadc1) {
  s_hadc1 = hadc1;
  s_last_v_bus = 0.f;
}

float BusVoltage_read(void) {
  return s_last_v_bus;
}

void BusVoltage_service(void) {
  if (!s_hadc1) {
    return;
  }

  /* *** FIX (2026-09-11, code-review finding, see docs/decisions.md) ***: this whole
   * Start/PollForConversion/GetValue/Stop transaction on ADC1's regular group (software-triggered,
   * single-conversion, PA0/bus-voltage) is wrapped in a global-IRQ critical section.
   *
   * *** FIX (2026-09-12, independent verification finding SW-003, see docs/decisions.md) ***: this
   * function is now called ONLY from the main loop (main.c's while(1)) and main-loop-context
   * blocking routines (foc_controller.c's calibration sequence) -- see bus_voltage.h's doc comment
   * for why the 10kHz-ISR caller was removed. With no ISR-context caller left, the concurrent-DR-
   * register race this critical section originally closed can no longer happen in practice, but it
   * is kept anyway as cheap defense-in-depth against a future second caller, and because the
   * transaction itself is still genuinely short (a few ADC clock cycles at this board's
   * ADC_CLOCK_SYNC_PCLK_DIV4 setting, not the 10ms PollForConversion timeout, which is only a
   * worst-case ceiling).
   *
   * *** FIX (2026-09-11, independent verification finding #15, see docs/decisions.md) ***: this
   * critical section previously used bare __disable_irq()/__enable_irq(), which unconditionally
   * clears/sets PRIMASK (CMSIS __enable_irq()/__disable_irq() are plain `cpsie i`/`cpsid i`,
   * confirmed by direct read of Drivers/CMSIS/Include/cmsis_gcc.h) rather than saving/restoring the
   * CALLER's prior PRIMASK state. __get_PRIMASK()/__set_PRIMASK() save and restore the exact prior
   * state instead, making this critical section safe to nest. */
  uint32_t primask = __get_PRIMASK();
  __disable_irq();
  if (HAL_ADC_Start(s_hadc1) != HAL_OK) {
    __set_PRIMASK(primask);
    return;
  }
  if (HAL_ADC_PollForConversion(s_hadc1, 10) != HAL_OK) {
    HAL_ADC_Stop(s_hadc1);
    __set_PRIMASK(primask);
    return;
  }
  uint32_t raw = HAL_ADC_GetValue(s_hadc1);
  HAL_ADC_Stop(s_hadc1);
  __set_PRIMASK(primask);

  s_last_v_bus = (float)raw * BUS_VOLTAGE_ADC_COEFFICIENT;
}
