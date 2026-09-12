/*
 * bus_voltage.h
 *
 * Bus-voltage measurement path: ADC1's regular channel 1 (PA0), a plain software-triggered
 * single conversion per main.c's MX_ADC1_Init() (ADC_SOFTWARE_START, ContinuousConvMode=DISABLE),
 * separate from ADC1/ADC2's TIM1-TRGO-triggered injected groups used by current_sense.c.
 *
 * Divider ratio fully characterized and Tier-1 netlist-verified, decisions.md D-2026-09-07-21:
 * R68 (169k) ties bus voltage to the PA0/BUSV node, R76 (18k) ties that node to GND.
 * V_PA0 = V_BUS x 18/187. Full-scale ADC (3.3V) corresponds to V_BUS ~= 34.3V.
 *
 * Battery pack confirmed 6S1P LiPo, 19.2V min / 25.2V max, decisions.md D-2026-09-07-08 -- safe
 * to use those numbers per CLAUDE.md's constraints. They are exposed below as named constants
 * ONLY for reference by whatever code eventually implements the over/undervoltage check; this
 * file does NOT implement that check or any response action -- see the TODO at the bottom.
 */

#ifndef INC_BUS_VOLTAGE_H_
#define INC_BUS_VOLTAGE_H_

#include "stm32g4xx_hal.h"

#ifdef __cplusplus
extern "C" {
#endif

/* V_BUS (volts) = adc_counts * (3.3/4096) * (187/18), D-2026-09-07-21. */
#define BUS_VOLTAGE_ADC_COEFFICIENT     ((3.3f / 4096.f) * (187.f / 18.f))

/* Confirmed battery spec, D-2026-09-07-08 -- reference constants only, not used to gate anything
 * in this file. */
#define BATTERY_VOLTAGE_MIN_V           19.2f
#define BATTERY_VOLTAGE_MAX_V           25.2f

void BusVoltage_init(ADC_HandleTypeDef *hadc1);

/* *** FIX (2026-09-12, independent verification finding SW-003, see docs/decisions.md) ***: this
 * function used to perform the ADC Start/PollForConversion/GetValue/Stop transaction itself, on
 * whatever context called it -- including the 10kHz TIM1 ISR (via MotorHAL_getFeedback()). That
 * transaction was already PRIMASK-protected (safe from a data-race standpoint), but the same
 * critical section masks SysTick, so HAL_ADC_PollForConversion's HAL_GetTick()-based 10ms timeout
 * could never actually elapse if a conversion never completed -- a fault-only worst case, but one
 * that would hang the whole system with interrupts globally masked at 10kHz. The transaction itself
 * now lives in BusVoltage_service() (below), called ONLY from the main loop; this function is now a
 * fast, ISR-safe cached read of whatever BusVoltage_service() last latched -- a single aligned
 * `float` load, no HAL calls, safe to call from anywhere including the TIM1 ISR. Returns 0.0f if
 * BusVoltage_service() has never successfully run (matches the old "not a valid reading yet"
 * behavior). */
float BusVoltage_read(void);

/* *** NEW (2026-09-12, independent verification finding SW-003, see docs/decisions.md) ***: the
 * actual blocking ADC Start/PollForConversion/GetValue/Stop transaction (same internals as the old
 * BusVoltage_read(), including its existing PRIMASK critical section) -- call ONLY from the main
 * loop or a main-loop-context blocking routine (foc_controller.c's calibration sequence), NEVER
 * from the TIM1 10kHz ISR. Latches its result for BusVoltage_read() to return. Mirrors
 * MotorHAL_pollEncoder()'s existing main-loop-only convention. */
void BusVoltage_service(void);

/* TODO (OPEN, decisions.md D-2026-09-10-03 / docs/open_gaps.md): no over/undervoltage threshold
 * check or fault response is implemented anywhere in this module. Do NOT invent threshold values
 * or a response action here -- BHL defines the PARAM_POWERSTAGE_UNDERVOLTAGE_THRESHOLD/
 * OVERVOLTAGE_THRESHOLD parameters and an ERROR_OVER_VOLTAGE bit but never actually wires up a
 * comparison/response anywhere in its own source (confirmed by direct grep, D-2026-09-10-03), so
 * there is no BHL pattern to adopt either. Needs the Owner's actual threshold voltages and
 * response-action decision (hard PWM disable? MODE_DAMPING, matching the watchdog response for
 * consistency? flag-only?) before this can be implemented. Once decided, the natural place for it
 * is a new function here, e.g. BusVoltage_checkThresholds(float v_bus), called from wherever
 * MotorHAL_getFeedback() (or its caller) already reads v_bus every cycle. */

#ifdef __cplusplus
}
#endif

#endif /* INC_BUS_VOLTAGE_H_ */
