/*
 * current_sense.c
 *
 * Integrated into Core/Src 2026-09-10 by the Embedded Firmware Engineer, adapted from the
 * CKE-authored draft at drafts/2026-09-07_can_dispatch/current_sense.c. Functional logic
 * unchanged -- see current_sense.h for full context/status/citations.
 */

#include "current_sense.h"

/* ---------------------------------------------------------------------------------------------
 * Coefficient derivation (all terms cited to a decisions.md entry, none invented here):
 *
 *   ADC_READING_COEFFICIENT   = 3.3V / 4096 counts                          (12-bit ADC, Vref=3.3V)
 *
 *   Resistor network transfer function (D-2026-09-07-02, Millman's theorem on R64=22k/R67=1.5k/
 *   R80=2.2k per phase, this board's own BOM-confirmed values, shunt R54/55/56=0.003 ohm):
 *     V_VINP(I) = 0.1286 V  +  0.0017143 (V/A) x I           [pre-gain, per phase]
 *
 *   OPAMP1/2/3 PGA gain = 16, non-inverting, IO0_BIAS mode (D-2026-09-07-02/03/05/06/07, applied
 *   and code-generation-confirmed in CubeMX):
 *     V_ADC(I) = 16 x V_VINP(I) = 2.0576 V + 0.0274288 (V/A) x I
 *
 *   Converting the SLOPE only (the 2.0576V bias term is why a per-channel zero-current offset
 *   calibration is required -- see CurrentSense_calibrateOffset -- rather than computing a fixed
 *   offset from nominal resistor values, matching BHL's own calibrate-don't-compute approach,
 *   D-2026-09-07-19):
 *     counts per amp = 0.0274288 (V/A) x (4096 counts / 3.3V) ~= 34.045 counts/A
 *     amps per count = 1 / 34.045 ~= 0.029375 A/count
 *
 * PROVISIONAL, NOT BENCH-VALIDATED: the PGA gain of 16 itself was chosen (D-2026-09-07-05)
 * against a ~30A full-scale design target derived from KGR-20260830-01, which remains an
 * EXPERIMENTAL, Owner-directed ESTIMATE (~10-15A continuous / ~25-35A peak per phase), not a
 * bench-measured spec. If real testing later shows peak current is materially different from
 * ~30A, BOTH the gain (a CubeMX setting, not code) and this coefficient need revisiting together.
 * ------------------------------------------------------------------------------------------- */
#define ADC_READING_COEFFICIENT          (3.3f / 4096.f)
#define CURRENT_SENSE_PGA_GAIN            16.f
#define CURRENT_SENSE_SLOPE_V_PER_A       0.0017143f
#define ADC_OPAMP_CURRENT_COEFFICIENT \
  (ADC_READING_COEFFICIENT / (CURRENT_SENSE_PGA_GAIN * CURRENT_SENSE_SLOPE_V_PER_A))

/* Sign convention (does raw-minus-offset need a leading minus, as in BHL's
 * `-(adc_reading_raw - adc_reading_offset) * COEFFICIENT`, or not?) depends on this board's
 * shunt orientation and OPAMP input polarity, which was not re-derived from first principles in
 * today's design walkthrough -- NOT ASSUMED here. Flip CURRENT_SENSE_SIGN to -1.f if bench
 * testing shows positive commanded torque reads as negative measured current, or vice versa. */
#define CURRENT_SENSE_SIGN                1.f

void CurrentSense_init(CurrentSense *cs, ADC_HandleTypeDef *hadc1, ADC_HandleTypeDef *hadc2) {
  cs->hadc1 = hadc1;
  cs->hadc2 = hadc2;
  for (int i = 0; i < 3; i++) {
    cs->adc_reading_raw[i] = 0;
    cs->adc_reading_offset[i] = 0;
  }
  cs->i_a_measured = 0.f;
  cs->i_b_measured = 0.f;
  cs->i_c_measured = 0.f;
}

void CurrentSense_calibrateOffset(CurrentSense *cs) {
  int32_t sum0 = 0, sum1 = 0, sum2 = 0;

  /* 10 samples over ~100ms, matching BHL's PowerStage_calibratePhaseCurrentOffset structure
   * exactly (D-2026-09-07-19). Blocking -- call only during an explicit calibration sequence,
   * never from an ISR or a timing-critical path. */
  for (uint16_t i = 0; i < 10; i++) {
    sum0 += HAL_ADCEx_InjectedGetValue(cs->hadc1, ADC_INJECTED_RANK_1);   /* VOPAMP1 */
    sum1 += HAL_ADCEx_InjectedGetValue(cs->hadc2, ADC_INJECTED_RANK_1);   /* VOPAMP2 */
    sum2 += HAL_ADCEx_InjectedGetValue(cs->hadc2, ADC_INJECTED_RANK_2);   /* VOPAMP3 */
    HAL_Delay(10);
  }

  cs->adc_reading_offset[0] = sum0 / 10;
  cs->adc_reading_offset[1] = sum1 / 10;
  cs->adc_reading_offset[2] = sum2 / 10;
}

void CurrentSense_update(CurrentSense *cs) {
  cs->adc_reading_raw[0] = HAL_ADCEx_InjectedGetValue(cs->hadc1, ADC_INJECTED_RANK_1);
  cs->adc_reading_raw[1] = HAL_ADCEx_InjectedGetValue(cs->hadc2, ADC_INJECTED_RANK_1);
  cs->adc_reading_raw[2] = HAL_ADCEx_InjectedGetValue(cs->hadc2, ADC_INJECTED_RANK_2);

  /* Phase-to-channel assignment (which of i_a/i_b/i_c corresponds to VOPAMP1/2/3, and whether
   * phase_order needs a +1/-1 swap the way BHL's PowerStage_updatePhaseCurrent handles) was NOT
   * re-derived against this board's actual phase wiring in today's walkthrough -- assumed
   * identity mapping (1<->A, 2<->B, 3<->C) below as a placeholder. Verify against the schematic/
   * motor phase wiring before trusting FOC math built on this. */
  cs->i_a_measured = CURRENT_SENSE_SIGN
      * (float)(cs->adc_reading_raw[0] - cs->adc_reading_offset[0]) * ADC_OPAMP_CURRENT_COEFFICIENT;
  cs->i_b_measured = CURRENT_SENSE_SIGN
      * (float)(cs->adc_reading_raw[1] - cs->adc_reading_offset[1]) * ADC_OPAMP_CURRENT_COEFFICIENT;
  cs->i_c_measured = CURRENT_SENSE_SIGN
      * (float)(cs->adc_reading_raw[2] - cs->adc_reading_offset[2]) * ADC_OPAMP_CURRENT_COEFFICIENT;
}
