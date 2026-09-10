/*
 * current_sense.h
 *
 * DRAFT -- written overnight 2026-09-07/08 by Claude (Cowork), NOT bench-validated, NOT reviewed
 * by Owner. Implements Section 5 Item 5 part 5 (decisions.md D-2026-09-07-19) plus the already-
 * decided Item 2 gain chain (D-2026-09-07-02/05/06) and this board's own resistor network.
 *
 * Structure mirrors BHL's Sources/Web/BHL/Recoil/powerstage.c PowerStage_updatePhaseCurrent /
 * PowerStage_calibratePhaseCurrentOffset (read directly, D-2026-09-07-19), adapted for THIS
 * board's own gain-chain math -- NOT BHL's numeric coefficient, which is specific to their
 * untraced resistor network (D-2026-09-07-03 explicitly flags BHL's gain=16 as a coincidental
 * match, not evidence our coefficient should equal theirs).
 *
 * Call CurrentSense_update() from inside the same 10kHz TIM1 periodic ISR that will run the FOC
 * loop -- NOT from a separate ADC injected-conversion-complete interrupt. Sourced confirmation
 * (D-2026-09-07-19): BHL polls HAL_ADCEx_InjectedGetValue() directly at the top of
 * MotorController_update(), which itself runs inside the TIM1 period-elapsed callback; no
 * separate NVIC interrupt for ADC injected-conversion-complete exists anywhere in their source.
 */

#ifndef INC_CURRENT_SENSE_H_
#define INC_CURRENT_SENSE_H_

#include <stdint.h>
#include "stm32g4xx_hal.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
  ADC_HandleTypeDef *hadc1;   /* injected rank1 = VOPAMP1 (phase order TBD -- not decided today) */
  ADC_HandleTypeDef *hadc2;   /* injected rank1 = VOPAMP2, rank2 = VOPAMP3 */

  int32_t adc_reading_raw[3];
  int32_t adc_reading_offset[3];   /* set by CurrentSense_calibrateOffset() */

  float i_a_measured;
  float i_b_measured;
  float i_c_measured;
} CurrentSense;

void CurrentSense_init(CurrentSense *cs, ADC_HandleTypeDef *hadc1, ADC_HandleTypeDef *hadc2);

/* Blocking, ~100ms (10 samples x HAL_Delay(10), matching BHL's own calibration routine exactly
 * in structure). Call this ONCE during a calibration sequence, with the motor confirmed
 * de-energized (no current flowing) -- the PWM/enable state during calibration is part of the
 * not-yet-designed calibration sequence and mode state machine, out of scope for this draft.
 * Requires the ADC injected conversions to already be running (TIM1 PWM active, even at zero
 * duty, so the injected trigger fires) -- verify this holds for whatever calibration-sequence
 * design gets built; not verified here. */
void CurrentSense_calibrateOffset(CurrentSense *cs);

/* Call every 10kHz tick, inside the same ISR that will run the FOC loop, AFTER the calibration
 * above has run at least once (otherwise adc_reading_offset is all-zero and the measured
 * currents will carry the full ~2050-count zero-current bias baked in -- see the coefficient
 * derivation in current_sense.c). Polls the injected ADC registers directly (HAL_ADCEx_
 * InjectedGetValue), no interrupt needed -- see file header. */
void CurrentSense_update(CurrentSense *cs);

#ifdef __cplusplus
}
#endif

#endif /* INC_CURRENT_SENSE_H_ */
