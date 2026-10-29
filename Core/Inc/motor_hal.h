/*
 * motor_hal.h
 *
 * The driver/peripheral-layer interface the Motor Controls Engineer's FOC/control-loop code runs
 * on top of, per this session's task brief item 7. MotorHAL_Feedback and the two functions below
 * (MotorHAL_getFeedback, MotorHAL_setPhaseDuty) match the required signature exactly, unchanged.
 * Everything else in this header (init/enable/disable/calibrate/pole-pairs/flux-offset) is an
 * addition beyond the minimum required interface, needed to actually wire the driver layer up --
 * documented here rather than silently added.
 *
 * Explicitly OUT OF SCOPE, per this role's charter and the task brief: FOC math, current/
 * velocity/position control loops, and true commutation-angle calibration (determining the
 * flux-angle offset that makes theta_e agree with the rotor's actual electrical d-axis). This
 * file only does a driver-layer mechanical-to-electrical angle SCALING (pole_pairs * theta_m,
 * wrapped to [0, 2*pi)) with a zero default flux offset -- see MotorHAL_getFeedback()'s doc
 * comment below for exactly where that line is drawn.
 *
 * *** MOTOR CONTROLS ENGINEER EDIT (2026-09-10), see docs/decisions.md ***: MotorHAL_getFeedback()
 * no longer calls AS5600_update() (i.e. no longer issues I2C traffic) -- see
 * MotorHAL_pollEncoder() below for why, and why this was a genuinely necessary interface change
 * rather than a stylistic one. Also added: MotorHAL_getMechanicalAngleRad() (raw, unscaled
 * mechanical angle -- needed for position-loop multi-turn unwrap, which cannot be recovered from
 * theta_e once pole_pairs > 1). MotorHAL_Feedback's fields and MotorHAL_getFeedback()/
 * MotorHAL_setPhaseDuty()'s signatures themselves are UNCHANGED from the original spec.
 */

#ifndef INC_MOTOR_HAL_H_
#define INC_MOTOR_HAL_H_

#include <stdint.h>
#include "stm32g4xx_hal.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Required interface (task brief item 7) -- unchanged from spec. */
typedef struct {
  float i_a, i_b, i_c;   /* measured phase currents, amps, zero-offset calibrated */
  float v_bus;           /* measured bus voltage, volts */
  float theta_e;         /* measured electrical angle, radians, [0, 2*pi) */
} MotorHAL_Feedback;

/* Populates *out with the latest current-sense, bus-voltage, and encoder-derived readings.
 * Polling-based, no ISR ownership assumed here -- safe to call from wherever the Motor Controls
 * Engineer's own control-loop tick lives (e.g. a TIM1 period-elapsed callback they add, not
 * defined in this file/module -- see mode_state_machine.c's own HAL_TIM_PeriodElapsedCallback
 * comment for the duplicate-weak-symbol trap that creates). This function itself performs NO I2C
 * traffic (see *** ISR-SAFETY EDIT *** below) and is safe to call from a 10kHz ISR context.
 *
 * theta_e is computed as wrapTo2Pi(pole_pairs * theta_mechanical - flux_offset) -- a generic
 * mechanical/unit-conversion formula, not FOC-specific. pole_pairs defaults to 14 (a documented,
 * SOURCED-BUT-UNCONFIRMED default -- see MotorHAL_setPolePairs below and docs/decisions.md for
 * the full citation/caveat; this is NOT a bench-confirmed spec for this board's actual motor) and
 * flux_offset defaults to 0.0 rad (uncalibrated). NEITHER the flux-angle zero-calibration ROUTINE
 * (sweeping the rotor with a known voltage vector and recording the resulting encoder reading)
 * NOR the pole-pair count itself is determined by this file -- both are the Motor Controls
 * Engineer's inputs, fed in via the setters below (e.g. from their own calibration sequence, or a
 * motor-profile constant). Until a real calibration has run, theta_e is NOT a correct commutation
 * angle -- it is a scaled mechanical angle only.
 *
 * *** ISR-SAFETY EDIT (2026-09-10, Motor Controls Engineer) ***: theta_m used above is read from
 * whatever raw encoder angle was last captured by MotorHAL_pollEncoder() (below), NOT freshly
 * read here. Originally this function called AS5600_update() (I2C) directly, every call -- as5600.h
 * itself already flagged this as unsafe for a 10kHz caller ("NOT designed to be called from the
 * 10kHz current-loop ISR... call from a slower position-loop-rate context", as5600.h's own
 * AS5600_update() doc comment). Concretely: I2C1's configured Timing register (0x30D29DE4, decoded
 * PRESC=3 -> 40MHz I2C kernel clock off 160MHz PCLK1, SCLH=0x9D/SCLL=0xE4 -> ~103kHz SCL, i.e.
 * Standard Mode, NOT Fast Mode) means AS5600_update()'s two back-to-back HAL_I2C_Mem_Read calls
 * (RAW_ANGLE, 2 bytes; STATUS, 1 byte), each with full START/address/repeated-start overhead,
 * block for roughly 400-500us apiece -- ~800-900us total, i.e. 8-9x this board's entire 100us
 * (10kHz) ISR budget, in a SINGLE call. Calling that from inside the TIM1 ISR would not just miss
 * one tick, it would stall the whole system (including CAN, since TIM1 is configured at a higher
 * NVIC priority than FDCAN1) for the better part of a millisecond, every time it fired. See
 * MotorHAL_pollEncoder() below for the fix. This numeric derivation is this role's own read of
 * main.c's real I2C1 Timing value, not copied from anywhere -- flagged compiled-but-unverified on
 * real hardware, same as everything else in this pass.
 *
 * *** FIX (2026-09-12, independent verification finding SW-003, see docs/decisions.md) ***: v_bus
 * is likewise now a zero-order hold on the last value MotorHAL_serviceBusVoltage() latched (see
 * that function and bus_voltage.c's BusVoltage_read()/BusVoltage_service() split), not a value
 * freshly read here. BusVoltage_read() previously performed the ADC Start/PollForConversion/
 * GetValue/Stop transaction inline: safe from a data-race standpoint (PRIMASK-protected), but that
 * same critical section masks SysTick, so HAL_GetTick() could not advance while inside it --
 * meaning HAL_ADC_PollForConversion's 10ms timeout ceiling could never actually resolve if a
 * conversion never completed. A fault-only worst case, but one that would have hung the whole
 * system with interrupts globally masked at 10kHz. Splitting the transaction out to a
 * main-loop-only service call (mirroring MotorHAL_pollEncoder()'s own existing pattern) removes
 * this ISR-context timeout entirely. */
void MotorHAL_getFeedback(MotorHAL_Feedback *out);

/* *** NEW (2026-09-10, Motor Controls Engineer) ***: performs the actual AS5600 I2C transaction
 * (AS5600_update()) that MotorHAL_getFeedback() used to do inline. Blocking, ~800-900us worst
 * case at this board's ~103kHz I2C1 timing (see MotorHAL_getFeedback()'s doc comment above for the
 * derivation) -- call ONLY from the main loop (see main.c), NEVER from the TIM1 10kHz ISR. Once
 * called, the NEXT MotorHAL_getFeedback() call (from either context) picks up the freshly-read
 * angle. Between calls to this function, theta_e is a zero-order hold on the last successfully
 * read encoder sample -- a known, documented limitation (see position_controller.h) of running
 * this board's currently fully-blocking/polling AS5600L I2C driver (as5600.c, owned by the
 * Embedded Firmware Engineer) underneath a 10kHz control loop; a DMA- or interrupt-driven I2C
 * driver would remove this constraint entirely and is flagged as a good follow-up for that role,
 * not attempted here (out of this role's mandate -- driver/peripheral layer). */
void MotorHAL_pollEncoder(void);
/* Marks ERROR_ENCODER_FAULT as evidence (energized trip to IDLE for a lost encoder): call BEFORE setting the bit; the
 * idle auto-clear in MotorHAL_pollEncoder() then leaves it until the next closed-loop session (D-FW-2026-10-24-08). */
void MotorHAL_latchEncoderFaultTrip(void);

/* *** NEW (2026-09-10, Motor Controls Engineer) ***: raw mechanical angle, [0, 2*pi), from the
 * last MotorHAL_pollEncoder() sample -- NOT pole-pair-scaled or flux-offset-adjusted. Needed by
 * the position/velocity control loop for multi-turn unwrap, which cannot be recovered from
 * theta_e once pole_pairs > 1 (theta_e is a many-to-one function of theta_m in that case). Also
 * used internally by the flux-angle calibration sequence (foc_controller.c), which temporarily
 * sets pole_pairs=1/flux_offset=0 via the setters below so MotorHAL_getFeedback()'s theta_e
 * equals this same raw mechanical angle during the calibration sweep -- see foc_controller.c. */
float MotorHAL_getMechanicalAngleRad(void);

/* *** NEW (2026-09-12, independent verification finding #3/#4, see docs/decisions.md) ***: true
 * unless the most recent AS5600_update() either failed its I2C transaction or read the
 * magnet-detected (MD) status bit clear (as5600.c's dev->fault -- see that file's own doc
 * comment). Used by mode_state_machine.c's readiness gate to refuse entry into a closed-loop/
 * override mode while the encoder isn't known-good, and by foc_controller.c's calibration
 * sequence to fail out early/mid-sweep instead of silently accepting a sweep run against a
 * missing/undetected magnet. Not a new threshold -- reuses the existing, already-computed fault
 * signal (see MotorHAL_pollEncoder(), which already reports the same condition via
 * ERROR_ENCODER_FAULT).
 *
 * *** NOTE (2026-09-12, independent verification finding C/SW-018, see docs/decisions.md) ***:
 * deliberately reflects ONLY the last transaction/magnet-detect result, not sample AGE -- kept
 * this way on purpose rather than silently folding staleness in here, so "is the last read
 * trustworthy" and "is the last read recent enough" stay two explicit, independently testable
 * questions. See MotorHAL_isSampleFresh() below for the age half of readiness. */
uint8_t MotorHAL_isEncoderHealthy(void);
/* Raw AS5600 STATUS byte of the last committed sample (MD bit 5, ML bit 4 "magnet too weak", MH bit 3 "too strong").
 * Refreshed every AS5600_STATUS_EVERY_N_POLLS polls. Diagnostic; used by the calibration quality check and SDO 0x23C. */
uint8_t MotorHAL_getEncoderStatus(void);

/* *** NEW (2026-09-12, independent verification finding SW-004, see docs/decisions.md) ***: reads
 * mechanical angle, health, and sample timestamp together, from one snapshot of the underlying
 * encoder sample, inside one short critical section -- for any caller (FocController_tick(),
 * runCalibrationSequence()) that needs more than one of these fields and must not risk observing
 * them from two different polls if a fresh MotorHAL_pollEncoder() sample lands between two
 * separate accessor calls. `tick_cycles` is a RAW DWT cycle count (see MotorHAL_getCycleCount()'s
 * doc comment for the required subtract-before-convert usage pattern -- independent verification
 * finding B/SW-017). */
void MotorHAL_getEncoderSnapshot(float *mech_angle_rad, uint8_t *healthy, uint32_t *tick_cycles);

/* *** NEW (2026-09-12, independent verification finding B/SW-017, see docs/decisions.md) ***:
 * current raw DWT cycle count ("now"), for comparing against a sample's own captured cycle count
 * (e.g. MotorHAL_getEncoderSnapshot()'s tick_cycles) to compute an elapsed-time delta. Wraps at
 * exactly 2^32 (the hardware counter's own width, ~26.8s at this MCU's 160MHz core clock) --
 * ALWAYS subtract two raw cycle counts first (wrap-safe, unsigned) and convert only the resulting
 * DELTA to a time unit via `/ (float)SystemCoreClock`; never convert an absolute cycle count to a
 * time unit before subtracting (that was the exact SW-017 regression this finding fixed). DWT is
 * enabled once by AS5600_init(), called early in MotorHAL_init() -- safe to call this from
 * anywhere afterward, including the TIM1 ISR (a single register read, no side effects). */
uint32_t MotorHAL_getCycleCount(void);

/* *** NEW (2026-09-12, independent verification finding C/SW-018, see docs/decisions.md) ***: pure
 * function (no globals touched) -- true if `now_cycles - sample_cycles` (wrap-safe unsigned
 * subtraction) is within `max_age_cycles`. Deliberately takes explicit inputs rather than reading
 * `s_encoder` internally, so it's independently host-testable (see tests/test_pure_logic.c) without
 * needing to fake hardware state. See ENCODER_MAX_SAMPLE_AGE_MS's doc comment (motor_hal.c) for
 * where the default age budget comes from and why it's a software liveness budget, not a physical
 * sensor threshold. */
uint8_t MotorHAL_isSampleFresh(uint32_t sample_cycles, uint32_t now_cycles, uint32_t max_age_cycles);

/* *** NEW (2026-09-12, independent verification finding #3/SW-025, see docs/decisions.md) ***: a
 * plain age check (MotorHAL_isSampleFresh() above) over a fixed-width cycle counter is inherently
 * PERIODIC -- if a sample stops advancing entirely for longer than one full DWT wrap (~26.8s at
 * this MCU's 160MHz core clock), `now - sample` wraps back into the "fresh" range even though the
 * sample never actually changed. No arithmetic trick removes this (a signed compare only moves the
 * flip point, it doesn't remove the periodicity) -- fixing it requires either an extended (>32-bit)
 * timebase or change-detection. This tracker uses change-detection: bit-exact equality on the
 * sample timestamp (immune to wraparound -- the same technique foc_controller.c's own
 * pollEncoderAndCheckFresh() already uses for the calibration sweep) combined with a SATURATING
 * (never-wrapping) call counter, so it is safe to re-evaluate every call indefinitely, including
 * across an arbitrarily long stall. Intentionally scoped to FocController_tick()'s per-tick output
 * gate only (a reliable, known-cadence caller) -- see docs/software_issues.md SW-025 for why
 * mode_state_machine.c's one-shot mode-entry gate keeps the plain MotorHAL_isSampleFresh() check. */
typedef struct {
  uint32_t last_seen_tick_cycles;
  uint32_t stale_ticks;
  uint8_t initialized;
} MotorHAL_FreshnessTracker;

/* Pure function (no globals touched, only `*tracker`) -- host-testable (see tests/test_pure_logic.c).
 * `max_stale_ticks` is expressed in CALLS to this function, not a time unit -- meaningful only for
 * a caller with a known, reliable calling cadence (e.g. FocController_tick(), driven by TIM1's
 * 10kHz ISR). Fresh whenever `sample_cycles` differs from the last-observed value (resets
 * stale_ticks to 0); otherwise increments stale_ticks (saturating at UINT32_MAX, never wraps) and
 * reports fresh only while stale_ticks <= max_stale_ticks. */
uint8_t MotorHAL_checkFreshnessTracked(MotorHAL_FreshnessTracker *tracker, uint32_t sample_cycles,
                                        uint32_t max_stale_ticks);

/* Default max-staleness budget for MotorHAL_checkFreshnessTracked() when used at
 * FocController_tick()'s nominal 10kHz TIM1-ISR cadence: 100 calls ~= 10ms, matching
 * ENCODER_MAX_SAMPLE_AGE_MS's existing budget (same provisional-software-liveness-budget category,
 * not a physical sensor threshold -- see that macro's own doc comment). Revisable if
 * FocController_tick()'s actual driving rate ever changes. */
#define MOTOR_HAL_ENCODER_MAX_STALE_TICKS   100U

/* *** NEW (2026-09-12, independent verification finding C/SW-018, see docs/decisions.md) ***: the
 * default max-age budget for MotorHAL_isSampleFresh(), in cycles. 10ms is a PROVISIONAL SOFTWARE
 * SCHEDULING/LIVENESS budget, not a validated physical sensor threshold -- chosen as ~10-12x this
 * codebase's own already-documented ~800-900us real main-loop-bound encoder poll interval (see
 * MotorHAL_pollEncoder()'s doc comment). Verified against every current main-loop blocking
 * operation: ordinary closed-loop per-iteration duration (encoder poll + bus-voltage read) is far
 * under this; the one operation that can exceed it (ConfigStore_save()'s ~22-24ms flash erase/
 * program) is already refused by ModeStateMachine_isEnergized()'s existing gate for any
 * CAN-triggered request while energized -- the internal calibration-sequence save runs only in
 * MODE_CALIBRATION, which this readiness check does not gate. Deliberately NOT tied to the
 * watchdog timeout (a different failure mode, different timescale, per Owner-reviewer guidance).
 * Named, documented, and trivially revisable once real main-loop jitter (CAN traffic bursts,
 * flash-service latency) is measured on hardware -- see docs/hardware_validation_issues.md. */
#define ENCODER_MAX_SAMPLE_AGE_MS   10U

/* Converts ENCODER_MAX_SAMPLE_AGE_MS to cycles at this MCU's actual running core clock -- a
 * function (not a compile-time macro) since SystemCoreClock is a runtime variable. */
uint32_t MotorHAL_getEncoderMaxSampleAgeCycles(void);

/* *** NEW (2026-09-12, independent verification finding SW-001, see docs/decisions.md) ***: true
 * only once MotorHAL_calibrateCurrentOffsets() has actually run THIS boot session -- distinct from
 * ConfigStore_isCalibrationValid() (config_store.h), which reflects a PERSISTED rotor/flux
 * calibration from any prior session. current_sense.c's adc_reading_offset[] is RAM-only and reset
 * to zero by CurrentSense_init() every boot (see current_sense.c) -- a persisted
 * calibration_valid=1 from a previous session says nothing about whether THIS boot's current-sense
 * zero-offset has been established, so mode_state_machine.c's readiness gate checks both signals,
 * not just one. Reset to false in MotorHAL_init(); set true at the end of
 * MotorHAL_calibrateCurrentOffsets(). */
uint8_t MotorHAL_areCurrentOffsetsValid(void);

/* Run-time freshness of the phase-current ADC samples (D-FW-2026-10-29-05). MotorHAL_serviceCurrentSenseFreshness() must be called once per control tick, from the TIM1
 * update interrupt only (it clears the ADC JEOS flags); MotorHAL_getCurrentSenseStaleTicks() is the number of ticks in a row in which no injected conversion sequence
 * completed on both ADCs (0 = the samples are current, in normal operation it is always 0). */
void MotorHAL_serviceCurrentSenseFreshness(void);
uint8_t MotorHAL_getCurrentSenseStaleTicks(void);

/* *** NEW (2026-09-12, independent verification finding SW-003, see docs/decisions.md) ***: runs
 * the actual bus-voltage ADC transaction (bus_voltage.c's BusVoltage_service()) and latches the
 * result for MotorHAL_getFeedback()'s v_bus field to read. Blocking, bounded by a single 12-bit
 * regular-group conversion (a few ADC clock cycles in the fault-free case) -- call ONLY from the
 * main loop or a main-loop-context blocking routine (runCalibrationSequence()), matching
 * MotorHAL_pollEncoder()'s own contract. NEVER call from the TIM1 10kHz ISR -- see
 * MotorHAL_getFeedback()'s doc comment for why BusVoltage_read() itself no longer performs this
 * transaction directly.
 *
 * *** FIX (2026-09-12, independent verification findings SW-015/SW-016, see docs/decisions.md)
 * ***: now returns 1 on a fresh successful measurement, 0 otherwise (start failure or a polling
 * timeout -- see bus_voltage.h's BusVoltage_Result for the specific reason, not surfaced at this
 * layer to avoid leaking bus_voltage.h's type through motor_hal.h's public API). On 0,
 * MotorHAL_getFeedback()'s v_bus continues to report the last successfully-latched value (a
 * stale-but-real reading), not a fabricated one -- callers that need to distinguish "fresh" from
 * "stale" should check this return value rather than assume every tick refreshes v_bus. */
uint8_t MotorHAL_serviceBusVoltage(void);

/* Per-board bus-voltage gain (one-point DMM-vs-ADC calibration, library D-KB-2026-10-02-02). */
void MotorHAL_setBusVoltageGain(float gain);
float MotorHAL_getBusVoltageGain(void);

/* *** FIX (2026-09-12, independent verification finding "bus-voltage freshness reaccepts a frozen
 * reading after counter wrap"/SW-033, see docs/decisions.md) ***: this used to be a plain
 * `BUS_VOLTAGE_MAX_SAMPLE_AGE_MS` + `MotorHAL_getBusVoltageMaxSampleAgeCycles()` +
 * `MotorHAL_isBusVoltageFresh()` age-check trio (SW-026), on the theory that a 26.8s-continuous
 * bus-voltage acquisition stall would already be accompanied by more visible symptoms -- WRONG:
 * unlike a full main-loop stall, an ADC regular-group-specific failure can persist indefinitely
 * while the encoder poll, CAN dispatch, and everything else keep running completely normally
 * (`ERROR_GENERAL` is set every failed call, but nothing treats that bit as output-inhibiting).
 * That means the exact SW-025 periodicity failure mode -- a frozen sample reading "fresh" again
 * every ~26.8s DWT wrap -- is fully reachable here, not just a theoretical residual. Replaced with
 * the same SW-025 saturating tracker design (`MotorHAL_checkFreshnessTracked()`) used for the
 * encoder: `MOTOR_HAL_BUS_VOLTAGE_MAX_STALE_TICKS` (500 calls at `FocController_tick()`'s nominal
 * 10kHz cadence ~= 50ms, matching the old MS-based budget) is compared against a tracker the
 * caller (`FocController_tick()`) owns and calls UNCONDITIONALLY every tick -- critically, NOT
 * short-circuited behind `is_commutated_mode` or any other condition the way the removed
 * `MotorHAL_isBusVoltageFresh()` was (called only when `is_commutated_mode &&` short-circuit
 * evaluation reached it), since a conditionally-invoked tracker would report a false "first sample
 * is fresh" the moment a commutated mode is entered after an extended stale-and-uninvoked period,
 * defeating the whole point. See `MotorHAL_getBusVoltageSampleTickCycles()` below for the plain
 * accessor `FocController_tick()` feeds into its own tracker (mirrors
 * `MotorHAL_getEncoderSnapshot()`'s `tick_cycles` output for the encoder). */
#define MOTOR_HAL_BUS_VOLTAGE_MAX_STALE_TICKS   500U

/* *** NEW (2026-09-12, independent verification finding SW-033, see docs/decisions.md) ***: raw DWT
 * cycle count of the most recent successful `MotorHAL_serviceBusVoltage()` measurement -- a plain
 * accessor (`bus_voltage.c`'s `BusVoltage_getLastSampleTickCycles()`, wrapped here to keep
 * `foc_controller.c` going through `MotorHAL_*` rather than reaching into `bus_voltage.h` directly,
 * matching this header's existing layering). Feed this into `MotorHAL_checkFreshnessTracked()`
 * against `MOTOR_HAL_BUS_VOLTAGE_MAX_STALE_TICKS`, called unconditionally every tick -- see that
 * macro's own doc comment for why. */
uint32_t MotorHAL_getBusVoltageSampleTickCycles(void);

/* *** NEW (2026-09-12, independent verification finding SW-033, see docs/decisions.md) ***: wraps
 * bus_voltage.h's BusVoltage_hasEverSucceeded() -- see that function's doc comment for why a
 * freshness tracker alone isn't sufficient at boot, before any measurement has ever succeeded. */
uint8_t MotorHAL_hasBusVoltageEverBeenMeasured(void);

/* Each duty in [0,1], mapped directly to TIM1 CH1/CH2/CH3 CCR (identity phase order A->CH1,
 * B->CH2, C->CH3 -- NOT verified against this board's actual motor phase wiring, matching the
 * same caveat already flagged in current_sense.c). Values are clamped to [0,1] internally. Does
 * NOT itself enable PWM output -- call MotorHAL_enablePWM() first (see below); writing CCR values
 * while PWM/MOE is disabled is harmless (takes effect once enabled) but produces no switching. */
void MotorHAL_setPhaseDuty(float duty_a, float duty_b, float duty_c);

/* --- Lifecycle / wiring (additions beyond the required interface) --- */

/* Wires this module to the real CubeMX-generated handles and initializes the sub-driver modules
 * it owns (CurrentSense, AS5600 encoder, BusVoltage). Call once, before any other MotorHAL_*
 * call. Does NOT start PWM output -- see MotorHAL_enablePWM(). */
void MotorHAL_init(ADC_HandleTypeDef *hadc1, ADC_HandleTypeDef *hadc2,
                    TIM_HandleTypeDef *htim1, I2C_HandleTypeDef *hi2c1);

/* Starts TIM1's PWM channels (HAL_TIM_PWM_Start + HAL_TIMEx_PWMN_Start for CH1/2/3),
 * matching BHL's PowerStage_start() pattern (reference/BHL_Recoil/powerstage.c), adapted since
 * this project has no PowerStage struct.
 *
 * *** UPDATED (2026-09-11, code-review finding, see docs/decisions.md) -- this comment previously
 * said DeadTime=0/unreviewed; that is now stale. *** main.c's MX_TIM1_Init()'s
 * `sBreakDeadTimeConfig.DeadTime` was changed from 0 to 32 (~200ns at this board's 160MHz TIM1
 * clock) in D-FW-2026-09-11-06, applying a computed recommendation derived from real
 * STDRIVE101TR/STL220N6F7 datasheet timing figures (D-2026-09-11-01) -- see foc_controller.h's own
 * dead-time paragraph for the full status, including what's STILL open (independent Embedded
 * Firmware Engineer confirmation of the CKD-at-reset assumption; a bench oscilloscope check, since
 * the value is Moderate-High confidence, not bench-validated; and `BreakState = TIM_BREAK_DISABLE`,
 * a separate still-open fault-philosophy question, untouched by the dead-time fix). DO NOT
 * energize the gate driver with this code until those items are satisfied.
 *
 * *** FIX (2026-09-12, independent verification finding SW-009, see docs/decisions.md) ***: now
 * returns HAL_StatusTypeDef -- previously void, with none of its 6 HAL_TIM_PWM_Start/
 * HAL_TIMEx_PWMN_Start return values checked, so a partial failure (one channel starts, another
 * doesn't) was indistinguishable from full success to every caller. On any failure, this function
 * calls MotorHAL_disablePWM() internally before returning, so a partial-start never survives as
 * the live state -- callers see either "fully enabled" (HAL_OK) or "fully disabled" (error),
 * never a partially-energized in-between. mode_state_machine.c's callers check this return and
 * force MODE_IDLE + ERROR_POWERSTAGE_ERROR on failure rather than committing to the just-requested
 * energized mode. */
HAL_StatusTypeDef MotorHAL_enablePWM(void);

/* Stops TIM1's PWM channels (HAL_TIM_PWM_Stop + HAL_TIMEx_PWMN_Stop for CH1/2/3). Safe state:
 * gate driver inputs return to their Stop-state (OCIdleState/OCNIdleState = RESET, per main.c's
 * MX_TIM1_Init sConfigOC), i.e. all 6 lines low.
 *
 * *** FIX (2026-09-12, independent verification finding SW-009, see docs/decisions.md) ***: now
 * returns HAL_StatusTypeDef for the same reason as MotorHAL_enablePWM() above -- all 6 HAL Stop
 * calls' return values are checked, surfaced to the caller so a stuck channel isn't silently
 * reported as successfully disabled. On failure, a caller that must not proceed without confirmed-
 * off outputs (e.g. before a blocking flash write) should call MotorHAL_emergencyDisableOutputs()
 * below rather than treat a second HAL_TIM_PWM_Stop() retry as sufficient proof -- independent
 * verification finding D/SW-019. */
HAL_StatusTypeDef MotorHAL_disablePWM(void);

/* *** NEW (2026-09-12, independent verification finding D/SW-019, see docs/decisions.md) ***: a
 * narrowly-scoped, unconditional emergency output disable -- directly clears TIM1's BDTR.MOE
 * (Main Output Enable) via __HAL_TIM_MOE_DISABLE_UNCONDITIONALLY() (stm32g4xx_hal_tim.h), a single
 * register write independent of any HAL_TIM_PWM_Stop()/channel-enable-state bookkeeping that may
 * already be inconsistent if MotorHAL_disablePWM() itself just reported failure. Per RM0440, MOE=0
 * forces all TIM1 outputs to their inactive/idle state in hardware immediately, regardless of
 * CCx/CCxN channel state. Intended ONLY as the last-resort fallback when MotorHAL_disablePWM()
 * fails and the caller cannot proceed without confirmed-off outputs (e.g. before a blocking flash
 * write) -- NOT a replacement for MotorHAL_disablePWM() in the ordinary case, since it does not
 * stop the channels themselves (they could still be internally "started" from the timer's
 * perspective, just not reaching the gate driver while MOE=0). No return value: this is an
 * unconditional register write that cannot itself fail in the HAL-status sense. */
void MotorHAL_emergencyDisableOutputs(void);

/* Runs CurrentSense_calibrateOffset() (blocking, ~100ms). Caller MUST ensure the motor is
 * de-energized (PWM disabled or duty held at the zero-current point) before calling -- not
 * enforced here, matches current_sense.h's own documented precondition.
 *
 * *** FIX (2026-09-12, independent verification finding SW-001, see docs/decisions.md; hardened
 * 2026-09-12, independent verification finding F/SW-021) ***: returns 1 on success, 0 on failure
 * (propagated from CurrentSense_calibrateOffset() -- see current_sense.h). Clears
 * MotorHAL_areCurrentOffsetsValid() to false BEFORE attempting, so a failed re-calibration cannot
 * retain an earlier successful attempt's readiness; only sets it true on confirmed success. */
uint8_t MotorHAL_calibrateCurrentOffsets(void);

/* Motor-profile / calibration inputs the Motor Controls Engineer's code should set once known --
 * see MotorHAL_getFeedback()'s doc comment above for exactly how these feed into theta_e. Default
 * pole_pairs = 14 (sourced-but-unconfirmed -- reference/BHL_Recoil/motor_profiles.h's
 * MOTOR_POLE_PAIRS for MOTORPROFILE_MAD_M6C12_150KV, the only motor profile that repo has
 * un-commented; per docs/decisions.md D-2026-09-07-04 this is CKE's best available evidence for
 * "which motor," NOT a confirmation this board drives that specific actuator -- treat as a
 * documented placeholder, not a verified spec), flux_offset = 0.0 rad (uncalibrated until
 * foc_controller.c's calibration sequence runs). */
void MotorHAL_setPolePairs(uint32_t pole_pairs);
void MotorHAL_setFluxOffsetRad(float flux_offset_rad);
uint32_t MotorHAL_getPolePairs(void);
float MotorHAL_getFluxOffsetRad(void);

/* Fault-handler output kill (D-FW-2026-10-09-26): one unconditional write that clears TIM1 BDTR.MOE.
 * Register-only (no HAL state, no calls), so it is safe from HardFault/NMI/Error_Handler even with
 * interrupts disabled. Without it a trapped CPU leaves TIM1 running on its last compare values, i.e. a
 * constant voltage vector on the motor. */
static inline void MotorHAL_faultKillOutputs(void) {
  TIM1->BDTR &= ~TIM_BDTR_MOE;
}

#ifdef __cplusplus
}
#endif

#endif /* INC_MOTOR_HAL_H_ */
