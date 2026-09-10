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

  if (HAL_ADC_Start(s_hadc1) != HAL_OK) {
    return 0.f;
  }
  if (HAL_ADC_PollForConversion(s_hadc1, 10) != HAL_OK) {
    HAL_ADC_Stop(s_hadc1);
    return 0.f;
  }
  uint32_t raw = HAL_ADC_GetValue(s_hadc1);
  HAL_ADC_Stop(s_hadc1);

  return (float)raw * BUS_VOLTAGE_ADC_COEFFICIENT;
}
