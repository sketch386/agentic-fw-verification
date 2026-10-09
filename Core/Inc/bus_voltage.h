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
 * whatever context called it -- including the 10kHz TIM1 ISR (via MotorHAL_getFeedback()). The
 * transaction itself now lives in BusVoltage_service() (below), called ONLY from the main loop;
 * this function is now a fast, ISR-safe cached read of whatever BusVoltage_service() last latched
 * -- a single aligned `float` load, no HAL calls, safe to call from anywhere including the TIM1
 * ISR. Returns 0.0f if BusVoltage_service() has never successfully run (matches the old "not a
 * valid reading yet" behavior), or the last successfully-latched value if a more recent
 * BusVoltage_service() call failed (see BusVoltage_Result below) -- a stale-but-valid reading, not
 * a fabricated one. */
float BusVoltage_read(void);

/* Per-board gain applied to every latched reading (see config_store.h bus_voltage_gain). Takes effect from the
 * next BusVoltage_service() sample. */
void BusVoltage_setGain(float gain);
float BusVoltage_getGain(void);

/* *** NEW (2026-09-12, independent verification finding SW-015/SW-016, see docs/decisions.md) ***:
 * BusVoltage_service()'s outcome. Callers that care whether v_bus is fresh (vs. a retained stale
 * value from a prior failure) should check this instead of assuming every call refreshes
 * BusVoltage_read()'s value. */
typedef enum {
  BUSVOLTAGE_RESULT_OK = 0,          /* fresh measurement latched */
  BUSVOLTAGE_RESULT_NOT_INITIALIZED, /* BusVoltage_init() never called (or hadc1 null) */
  BUSVOLTAGE_RESULT_START_FAILED,    /* HAL_ADC_Start() failed */
  BUSVOLTAGE_RESULT_TIMEOUT,         /* HAL_ADC_PollForConversion() timed out, regular-group
                                         recovery (ADC_ConversionStop()) succeeded */
  /* *** NEW (2026-09-12, independent verification finding #8/SW-030, see docs/decisions.md) ***:
   * distinct from BUSVOLTAGE_RESULT_TIMEOUT above -- this means the poll timed out AND the
   * regular-group recovery attempted afterward also failed (ADSTART likely still set), so a future
   * BusVoltage_service() call may itself return BUSVOLTAGE_RESULT_START_FAILED indefinitely.
   * Previously this outcome was silently folded into BUSVOLTAGE_RESULT_TIMEOUT with no way to tell
   * "ordinary timeout, cleanly recovered" apart from "recovery itself failed too" from a log/
   * diagnostic. Both values are still failures from MotorHAL_serviceBusVoltage()'s point of view
   * (`result != BUSVOLTAGE_RESULT_OK`) -- no caller-visible control-flow change, and no escalated
   * recovery (e.g. ADC peripheral re-init) invented here; see docs/hardware_validation_issues.md
   * for the residual indefinite-failure case this doesn't (and isn't meant to) solve. */
  BUSVOLTAGE_RESULT_RECOVERY_FAILED,
} BusVoltage_Result;

/* *** FIX (2026-09-12, independent verification finding SW-015/SW-016, see docs/decisions.md) ***:
 * the actual blocking ADC transaction -- call ONLY from the main loop or a main-loop-context
 * blocking routine (foc_controller.c's calibration sequence), NEVER from the TIM1 10kHz ISR.
 * Latches its result for BusVoltage_read() to return on success.
 *
 * Two independent defects from the prior pass are fixed here, found while re-verifying this exact
 * function against the STM32G4 HAL source (independent verification findings A/SW-015 and the new
 * SW-016):
 *
 * (1) SW-015: the previous version wrapped the whole Start/Poll/GetValue/Stop transaction in a
 * PRIMASK critical section. That section masks SysTick, so HAL_ADC_PollForConversion's
 * HAL_GetTick()-based 10ms timeout could never actually elapse if a conversion never completed --
 * a fault-only worst case, but one that would hang the whole system with interrupts globally
 * masked. The critical section is now removed entirely: this function is the sole owner of ADC1's
 * regular group (confirmed -- no other caller, no DMA path), so there is no register race left to
 * protect against; if a future regular-group consumer or DMA path is introduced, add explicit
 * serialization at that time rather than restoring a blanket critical section pre-emptively.
 *
 * (2) SW-016 (new defect, found verifying (1)'s precondition against the exact HAL source): the
 * previous version called plain HAL_ADC_Stop() on every successful read. HAL_ADC_Stop()'s actual
 * implementation (stm32g4xx_hal_adc.c) calls ADC_ConversionStop(hadc, ADC_REGULAR_INJECTED_GROUP)
 * -- NOT regular-group-only despite the function pairing with HAL_ADC_Start() suggesting otherwise
 * -- which aborts the injected group's conversion (LL_ADC_INJ_StopConversion(), i.e. current_sense.c's
 * phase-current channel on this same ADC1 instance) if one happens to be in flight, then calls
 * ADC_Disable() to fully clear ADEN if both groups read idle at that moment. Since ADC1's injected
 * group is continuously TRGO-retriggered every PWM period independent of this function, every past
 * call to this function carried a real risk of aborting an in-flight phase-current conversion, and
 * a nonzero chance of disabling ADC1 outright -- with nothing anywhere in this codebase ever
 * calling HAL_ADCEx_InjectedStart() again afterward, which would have permanently killed that
 * phase's current sensing. Fixed: the success path no longer calls any stop function at all --
 * ADC1's regular group is configured single-conversion/software-triggered
 * (ContinuousConvMode=DISABLE, confirmed in main.c), so ADSTART self-clears in hardware once the
 * conversion completes (the same property HAL_ADC_Start()'s own start-guard already relies on).
 * The failure path (Start fails, or PollForConversion times out) calls
 * ADC_ConversionStop(hadc, ADC_REGULAR_GROUP) instead of HAL_ADC_Stop() -- verified by reading its
 * full body that this touches ONLY ADSTART (never JADSTART/ADEN), waits with its own bounded
 * HAL_GetTick() timeout, and safely no-ops if the regular group isn't actually active (so it's
 * safe to call unconditionally on any failure path without first checking whether a stop is
 * actually needed). ADC_ConversionStop() has external linkage (stm32g4xx_hal_adc.h) despite its
 * ADC_-prefixed (not HAL_ADC_-prefixed) naming convention -- verified, not assumed. */
BusVoltage_Result BusVoltage_service(void);

/* *** NEW (2026-09-12, independent verification finding #4/SW-026, see docs/decisions.md) ***: raw
 * DWT cycle count captured at the moment of the most recent BUSVOLTAGE_RESULT_OK measurement --
 * mirrors motor_hal.h's MotorHAL_getEncoderSnapshot() tick_cycles field/subtract-before-convert
 * contract exactly. 0 (DWT's own reset value) if BusVoltage_service() has never yet succeeded --
 * see BusVoltage_hasEverSucceeded() below to distinguish that case from a genuine (if
 * astronomically unlikely) sample landing exactly on cycle 0. Used by motor_hal.c's
 * MotorHAL_getBusVoltageSampleTickCycles(), feeding foc_controller.c's freshness tracker. */
uint32_t BusVoltage_getLastSampleTickCycles(void);

/* *** NEW (2026-09-12, independent verification finding "bus-voltage freshness reaccepts a frozen
 * reading after counter wrap"/SW-033, see docs/decisions.md) ***: true once BusVoltage_service()
 * has returned BUSVOLTAGE_RESULT_OK at least once since BusVoltage_init(). A freshness TRACKER's
 * own "first call is always fresh" rule (MotorHAL_checkFreshnessTracked(), motor_hal.c) would
 * otherwise report v_bus as "fresh" the very first time it's evaluated, even if that happens before
 * any real measurement has ever succeeded -- this closes that gap; a caller ANDs this in alongside
 * the tracker result, same pattern as encoder_healthy gating the encoder's own tracker call. */
uint8_t BusVoltage_hasEverSucceeded(void);

/* *** NEW (2026-09-12, independent verification finding "ADC recovery failure is distinguished
 * internally but still has no persistent recovery state"/SW-036, see docs/decisions.md) ***: the
 * detailed outcome of the most recent BusVoltage_service() call, retained past that single call --
 * previously, MotorHAL_serviceBusVoltage() (motor_hal.c) collapsed this into a plain
 * success/failure boolean with nothing keeping the detail (e.g. BUSVOLTAGE_RESULT_RECOVERY_FAILED,
 * meaning the regular-group recovery itself just failed and ADSTART may still be stuck) around for
 * a caller/log/debugger to inspect after the fact -- every subsequent failure looked identical
 * (just "not OK") regardless of its actual cause. Deliberately NOT re-exposed through
 * motor_hal.h's public API (matching SW-015/SW-016's existing layering choice to keep
 * BusVoltage_Result's detail out of that layer) -- this accessor is for whoever needs the deeper
 * diagnostic (a future logging/debug path, or bus_voltage.c's own future recovery logic), not for
 * ordinary FocController-level consumers, which only ever needed success/failure. */
BusVoltage_Result BusVoltage_getLastResult(void);

/* *** NEW (2026-09-12, independent verification finding "ADC recovery-failure history is
 * overwritten by the next start failure"/SW-041, see docs/decisions.md) ***:
 * BusVoltage_getLastResult() above retains only the SINGLE most recent call's outcome -- if a
 * regular-group recovery fails (BUSVOLTAGE_RESULT_RECOVERY_FAILED, meaning ADSTART likely stayed
 * stuck), the very next BusVoltage_service() call's HAL_ADC_Start() then predictably ALSO fails
 * (HAL_BUSY, since the peripheral genuinely never recovered), overwriting the recorded result with
 * the indistinguishable-looking BUSVOLTAGE_RESULT_START_FAILED -- silently losing the fact that
 * this is a persistent, already-failed-recovery condition rather than a fresh, ordinary start
 * failure, unless something happened to observe BusVoltage_getLastResult() in the single call's
 * window before it was overwritten.
 *
 * This is a separate, LATCHED fact from BusVoltage_getLastResult()'s per-call detail: true once a
 * regular-group recovery has EVER failed, and stays true regardless of what any later call's own
 * result is -- BusVoltage_getLastResult() keeps reporting the latest call's outcome exactly as
 * before (still useful for "what just happened"), this reports "has THIS specific, more serious
 * condition ever occurred" (useful for "should I still be worried, even if the last call looked
 * like an ordinary failure or even succeeded").
 *
 * Deliberately does NOT auto-clear on a later successful BusVoltage_service() call, and this module
 * provides no explicit acknowledge/clear function -- per the reviewer's own recommendation ("clear
 * the recovery fault only through a documented successful recovery or acknowledgement... the choice
 * between automatic recovery and a persistent inhibit remains an owner decision"), which is
 * unimplemented fault-response POLICY, not a mechanical fix -- same open question already logged
 * under SW-036 (docs/software_issues.md), not re-decided here. This accessor only makes the fact
 * durably OBSERVABLE; it does not act on it. Deliberately NOT re-exposed through motor_hal.h's
 * public API, matching SW-015/SW-016/SW-036's existing layering choice. */
uint8_t BusVoltage_hasRecoveryEverFailed(void);

/* Raw DWT cycle count of the most recent regular-group recovery failure (0 if
 * BusVoltage_hasRecoveryEverFailed() is still false) -- same "0 = never happened, check the
 * boolean to distinguish from an astronomically-unlikely genuine cycle-0 event" convention as
 * BusVoltage_getLastSampleTickCycles()/BusVoltage_hasEverSucceeded(). */
uint32_t BusVoltage_getRecoveryFailureTickCycles(void);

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
