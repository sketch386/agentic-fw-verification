#ifndef INC_STATUS_LED_H_
#define INC_STATUS_LED_H_

#include "main.h"

#ifdef __cplusplus
extern "C" {
#endif

/* D4, PB6, active-high (owner-verified, board 1, library D-KB-2026-09-29-02) -- HIGH = ON. */
static inline void StatusLed_set(uint8_t on)
{
  HAL_GPIO_WritePin(STATUS_GPIO_Port, STATUS_Pin, on ? GPIO_PIN_SET : GPIO_PIN_RESET);
}

static inline void StatusLed_toggle(void)
{
  HAL_GPIO_TogglePin(STATUS_GPIO_Port, STATUS_Pin);
}

#ifdef __cplusplus
}
#endif

#endif /* INC_STATUS_LED_H_ */
