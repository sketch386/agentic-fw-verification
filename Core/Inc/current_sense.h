/*
 * current_sense.h
 *
 * Integrated into Core/Inc 2026-09-10 by the Embedded Firmware Engineer, adapted from the
 * CKE-authored draft at drafts/2026-09-07_can_dispatch/current_sense.h (syntax-checked only,
 * not compiled against this project's real headers). Functional logic unchanged -- verified here
 * to compile against this project's real hadc1/hadc2 handles. Implements Section 5 Item 5 part 5
 * (decisions.md D-2026-09-07-19) plus the already-decided Item 2 gain chain
 * (D-2026-09-07-02/05/06) and this board's own resistor network.
 *
 * Structure mirrors BHL's reference/BHL_Recoil/powerstage.c PowerStage_updatePhaseCurrent /
 * PowerStage_calibratePhaseCurrentOffset (read directly, D-2026-09-07-19), adapted for THIS
 * board's own gain-chain math -- NOT BHL's numeric coefficient, which is specific to their
 * untraced resistor network (D-2026-09-07-03 explicitly flags BHL's gain=16 as a coincidental
 * match, not evidence our coefficient should equal theirs).
 *
 * Call CurrentSense_update() whenever fresh phase-current data is needed (e.g. from
 * MotorHAL_getFeedback(), see motor_hal.c) -- NOT from a separate ADC injected-conversion-complete
 * interrupt. Sourced confirmation (D-2026-09-07-19): BHL polls HAL_ADCEx_InjectedGetValue()
 * directly at the top of MotorController_update(), which itself runs inside the TIM1
 * period-elapsed callback; no separate NVIC interrupt for ADC injected-conversion-complete exists
 * anywhere in their source. On this board, ADC1/ADC2's injected groups are continuously
 * re-triggered by TIM1's TRGO every PWM period regardless of when/how often this function is
 * polled (see main.c MX_ADC1_Init/MX_ADC2_Init, ExternalTrigInjecConv = ADC_EXTERNALTRIGINJEC_
 * T1_TRGO) -- so there is no ISR-ownership requirement on this module either.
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

  /* Run-time freshness of the injected conversions (D-FW-2026-10-29-05), maintained by CurrentSense_checkFresh() from the control tick only:
   * conv_seen counts ticks in which both ADCs completed an injected sequence since the previous tick, stale_ticks counts the ticks in a row without. */
  volatile uint32_t conv_seen;
  volatile uint8_t stale_ticks;
} CurrentSense;

void CurrentSense_init(CurrentSense *cs, ADC_HandleTypeDef *hadc1, ADC_HandleTypeDef *hadc2);

/* Blocking, ~100ms (10 samples x HAL_Delay(10), matching BHL's own calibration routine exactly
 * in structure). Call this ONCE during a calibration sequence, with the motor confirmed
 * de-energized (no current flowing) -- see MotorHAL_calibrateCurrentOffsets() in motor_hal.h,
 * which the mode state machine's MODE_CALIBRATION entry point is the intended caller of (not yet
 * wired to an automatic calibration sequence -- see mode_state_machine.c comments).
 * Requires the ADC injected conversions to already be running (TIM1 PWM active, even at zero
 * duty, so the injected trigger fires) -- verify this holds for whatever calibration-sequence
 * design gets built; not verified here.
 *
 * *** FIX (2026-09-12, independent verification finding F/SW-021, see docs/decisions.md) ***: now
 * returns 1 on success, 0 on failure -- previously had no way to report a bad result at all.
 * Per-sample structural checks (no invented noise/electrical tolerance): any raw sample pinned at
 * this ADC's own numeric rails (0 or 4095, 12-bit resolution) is rejected; each ADC's injected
 * sequence must demonstrably complete (ADC_FLAG_JEOS observed set) during the sample's delay
 * window, proving the injected pipeline is actually running -- NOT inferred from "are all 10
 * samples identical," which a legitimately stable/noise-free ADC could also produce (a false
 * positive this fix deliberately avoids). No cross-channel similarity check and no
 * noise/variance/repeatability tolerance are applied -- those need real bench data, logged in
 * docs/hardware_validation_issues.md, not guessed at here. */
uint8_t CurrentSense_calibrateOffset(CurrentSense *cs);

/* Call whenever fresh measured phase currents are needed, after the calibration above has run at
 * least once (otherwise adc_reading_offset is all-zero and the measured currents will carry the
 * full ~2050-count zero-current bias baked in -- see the coefficient derivation in
 * current_sense.c). Polls the injected ADC registers directly (HAL_ADCEx_InjectedGetValue), no
 * interrupt needed -- see file header. */
void CurrentSense_update(CurrentSense *cs);

/* Call exactly once per control tick (TIM1 update interrupt), before the samples are used. Reads and clears the JEOS flag of both ADCs: a tick without it means no
 * injected conversion completed in the last tick period (the sampled values are older than one period). The flag is owned by this function; other code (the offset
 * calibration) uses conv_seen instead of the flag. */
void CurrentSense_checkFresh(CurrentSense *cs);

#ifdef __cplusplus
}
#endif

#endif /* INC_CURRENT_SENSE_H_ */
