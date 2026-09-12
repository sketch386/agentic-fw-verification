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

/* *** NEW (2026-09-10, Motor Controls Engineer) ***: raw mechanical angle, [0, 2*pi), from the
 * last MotorHAL_pollEncoder() sample -- NOT pole-pair-scaled or flux-offset-adjusted. Needed by
 * the position/velocity control loop for multi-turn unwrap, which cannot be recovered from
 * theta_e once pole_pairs > 1 (theta_e is a many-to-one function of theta_m in that case). Also
 * used internally by the flux-angle calibration sequence (foc_controller.c), which temporarily
 * sets pole_pairs=1/flux_offset=0 via the setters below so MotorHAL_getFeedback()'s theta_e
 * equals this same raw mechanical angle during the calibration sweep -- see foc_controller.c. */
float MotorHAL_getMechanicalAngleRad(void);

/* *** FIX (2026-09-12, independent verification finding SW-005, see docs/decisions.md) ***: was
 * millisecond-resolution (HAL_GetTick()); now microsecond-resolution (DWT cycle counter, see
 * as5600.c) captured at the moment (inside AS5600_update()) the mechanical-angle sample now
 * returned by MotorHAL_getMechanicalAngleRad() was actually read off the bus. Needed by
 * foc_controller.c's decimated position/velocity loop to divide its finite-difference position
 * delta by the REAL elapsed time between encoder samples, instead of assuming a fixed nominal
 * decimation-period dt that does not match this board's actual ~1-1.1kHz main-loop-bound encoder
 * refresh rate (see FOC_POSITION_LOOP_DECIM's own caveat in foc_controller.h). Millisecond
 * resolution was found to be too coarse relative to that real ~800-900us-1ms sample interval:
 * consecutive samples routinely landed on the same millisecond tick, producing a spurious dt=0
 * more often than the underlying sample rate alone would suggest (the existing dt_s>1e-6f guard in
 * PositionController_update() tolerated this by holding the last velocity estimate, but the root
 * cause -- timestamp quantization coarser than the sample interval -- is now fixed directly). */
uint32_t MotorHAL_getEncoderSampleTimestampUs(void);

/* *** NEW (2026-09-12, independent verification finding #3/#4, see docs/decisions.md) ***: true
 * unless the most recent AS5600_update() either failed its I2C transaction or read the
 * magnet-detected (MD) status bit clear (as5600.c's dev->fault -- see that file's own doc
 * comment). Used by mode_state_machine.c's readiness gate to refuse entry into a closed-loop/
 * override mode while the encoder isn't known-good, and by foc_controller.c's calibration
 * sequence to fail out early/mid-sweep instead of silently accepting a sweep run against a
 * missing/undetected magnet. Not a new threshold -- reuses the existing, already-computed fault
 * signal (see MotorHAL_pollEncoder(), which already reports the same condition via
 * ERROR_ENCODER_FAULT). */
uint8_t MotorHAL_isEncoderHealthy(void);

/* *** NEW (2026-09-12, independent verification finding SW-004, see docs/decisions.md) ***: reads
 * mechanical angle, health, and sample timestamp together, from one snapshot of the underlying
 * encoder sample, inside one short critical section -- for any caller (FocController_tick(),
 * runCalibrationSequence()) that needs more than one of these fields and must not risk observing
 * them from two different polls if a fresh MotorHAL_pollEncoder() sample lands between two
 * separate accessor calls. Prefer this over calling MotorHAL_getMechanicalAngleRad()/
 * MotorHAL_isEncoderHealthy()/MotorHAL_getEncoderSampleTimestampUs() individually when more than
 * one of the three is needed together. */
void MotorHAL_getEncoderSnapshot(float *mech_angle_rad, uint8_t *healthy, uint32_t *tick_us);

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

/* *** NEW (2026-09-12, independent verification finding SW-003, see docs/decisions.md) ***: runs
 * the actual bus-voltage ADC Start/PollForConversion/GetValue/Stop transaction (bus_voltage.c's
 * BusVoltage_service()) and latches the result for MotorHAL_getFeedback()'s v_bus field to read.
 * Blocking, bounded by a single 12-bit regular-group conversion (a few ADC clock cycles, not
 * PollForConversion's 10ms timeout ceiling) -- call ONLY from the main loop or a main-loop-context
 * blocking routine (runCalibrationSequence()), matching MotorHAL_pollEncoder()'s own contract.
 * NEVER call from the TIM1 10kHz ISR -- see MotorHAL_getFeedback()'s doc comment for why
 * BusVoltage_read() itself no longer performs this transaction directly. */
void MotorHAL_serviceBusVoltage(void);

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
 * calls' return values are checked. Unlike enablePWM(), a Stop failure has no further fallback
 * action to take here (this IS the fallback path); it is still surfaced to the caller so a stuck
 * channel isn't silently reported as successfully disabled. */
HAL_StatusTypeDef MotorHAL_disablePWM(void);

/* Runs CurrentSense_calibrateOffset() (blocking, ~100ms). Caller MUST ensure the motor is
 * de-energized (PWM disabled or duty held at the zero-current point) before calling -- not
 * enforced here, matches current_sense.h's own documented precondition.
 *
 * *** FIX (2026-09-12, independent verification finding SW-001, see docs/decisions.md) ***: also
 * marks MotorHAL_areCurrentOffsetsValid() true on completion -- see that function's doc comment. */
void MotorHAL_calibrateCurrentOffsets(void);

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

#ifdef __cplusplus
}
#endif

#endif /* INC_MOTOR_HAL_H_ */
