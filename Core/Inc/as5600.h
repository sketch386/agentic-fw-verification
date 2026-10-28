/*
 * as5600.h
 *
 * AS5600L I2C magnetic rotary encoder driver, I2C1 (D-2026-09-07-13 kickoff doc Section 2: U3,
 * AS5600L-ASOM, I2C1 SDA/SCL -> U8 pins 45/46, already configured by CubeMX as hi2c1 in main.c).
 *
 * *** FIX (2026-09-12, independent verification finding #1, see docs/decisions.md) ***: I2C
 * address was 0x36 (<<1), inherited from reference/BHL_Recoil/encoder.h -- BHL's reference board
 * uses the plain AS5600 (non-L), whose default 7-bit address IS 0x36. This board uses the AS5600L
 * variant (per this file's own header and docs/decisions.md D-2026-08-30-02's AS5600L-ASOM
 * citation), and a direct read of the primary AS5600L datasheet (ams DS, [v1-12] 2020-May-14,
 * "AS5600L - Register Description" / "AS5600L - Detailed Description", pages 19-21: "The 7-bit
 * slave address of the slave is 0x40 (1000000 in binary)... The default slave address is 0x40")
 * confirms 0x40 is the correct default for THIS part, not 0x36. With the old 0x36 address, every
 * I2C transaction in this driver would NAK against real AS5600L silicon (HAL_I2C_IsDeviceReady()/
 * HAL_I2C_Mem_Read() would all fail) -- the encoder path would never have worked on real hardware.
 * Register map (ZMCO/ZPOS/MPOS/MANG/CONF/RAW_ANGLE=0x0C/ANGLE=0x0E/STATUS=0x0B/AGC/MAGNITUDE/BURN)
 * and the STATUS MD(bit5)/ML(bit4)/MH(bit3) bit positions below ARE independently confirmed
 * correct against that same primary AS5600L datasheet (its own Register Map figure and STATUS
 * Register figure, pages 20-22) -- only the address was wrong; the rest of BHL's AS5600 register
 * map matches AS5600L's exactly, consistent with ams's product-family convention. RAW_ANGLE byte
 * order (0x0C = bits[11:8] high byte, 0x0D = bits[7:0] low byte) and this driver's 12-bit masking
 * are likewise confirmed correct against that datasheet's Output Registers table.
 *
 * This board's DIR pin (R4 populated / R5 DNP per D-2026-08-30-02) sets the mechanical
 * rotation-to-count direction in hardware -- no software direction inversion is applied here.
 */

#ifndef INC_AS5600_H_
#define INC_AS5600_H_

#include <stdint.h>
#include "stm32g4xx_hal.h"

#ifdef __cplusplus
extern "C" {
#endif

/* 7-bit I2C address 0x40 (AS5600L default -- see this file's header fix note; AS5600 non-L would
 * be 0x36, which this was wrongly set to before), pre-shifted for STM32 HAL's 8-bit DevAddress
 * convention. */
#define AS5600_I2C_ADDR         (0x40U << 1)

#define AS5600_REG_ZMCO         0x00U
#define AS5600_REG_ZPOS         0x01U
#define AS5600_REG_MPOS         0x03U
#define AS5600_REG_MANG         0x05U
#define AS5600_REG_CONF         0x07U
#define AS5600_REG_RAW_ANGLE    0x0CU
#define AS5600_REG_ANGLE        0x0EU
#define AS5600_REG_STATUS       0x0BU
#define AS5600_REG_AGC          0x1AU
#define AS5600_REG_MAGNITUDE    0x1BU
#define AS5600_REG_BURN         0xFFU

#define AS5600_STATUS_MH_BIT    (1U << 3)   /* AGC minimum overflow, magnet too strong */
#define AS5600_STATUS_ML_BIT    (1U << 4)   /* AGC maximum overflow, magnet too weak */
#define AS5600_STATUS_MD_BIT    (1U << 5)   /* magnet detected */

typedef struct {
  I2C_HandleTypeDef *hi2c;
  uint16_t raw_angle;   /* [0, 4095], 12-bit RAW_ANGLE register */
  uint8_t  status;      /* raw STATUS register byte (MD/ML/MH in bits [5:3]) */
  uint8_t  fault;       /* nonzero if magnet not detected OR 8 consecutive angle reads failed (isolated failures only stale the sample) */
  /* *** FIX (2026-09-12, independent verification finding SW-005, see docs/decisions.md) ***: was
   * HAL_GetTick() (1ms resolution) -- this board's real achievable poll interval (~800-900us,
   * I2C1-transaction-bound, see motor_hal.h) is close enough to that resolution that consecutive
   * samples routinely land on the same millisecond tick, producing a spurious dt=0 on the
   * position/velocity loop more often than the sample rate alone would suggest. Now the RAW DWT
   * cycle count (DWT->CYCCNT at the moment raw_angle was read) -- a standard, always-present
   * Cortex-M4 debug-block counter, no CubeMX/pin/peripheral change.
   *
   * *** FIX (2026-09-12, independent verification finding B/SW-017, see docs/decisions.md) ***:
   * this field previously stored a PRE-DIVIDED microsecond value (DWT->CYCCNT /
   * (SystemCoreClock/1000000)). That was a real regression: the raw hardware counter wraps cleanly
   * at exactly 2^32, but the pre-divided value wrapped at ~26,843,545 (160MHz/1MHz truncated) --
   * subtracting two such values with ordinary unsigned arithmetic assumes a 2^32 wrap and produced
   * an enormous false delta every ~26.8 seconds of runtime when the true (undivided) wrap fell
   * between two samples. Fixed by storing the RAW, undivided cycle count here instead. CALLERS
   * MUST subtract two raw cycle-count samples FIRST (wrap-safe, unsigned, wraps at exactly 2^32)
   * and only THEN convert the resulting delta to a time unit via `/ (float)SystemCoreClock` --
   * never convert an absolute timestamp to a time unit before subtracting; see
   * MotorHAL_getCycleCount()'s doc comment (motor_hal.h) and foc_controller.c's dt computation for
   * the corrected pattern. No consumer needs an absolute time value (this field is never exposed
   * via the CAN parameter table), only deltas -- so this is a pure internal representation change,
   * not a new external contract. */
  uint32_t raw_angle_tick_cycles;
  /* *** FIX (2026-09-12, independent verification finding SW-004, see docs/decisions.md) ***: was
   * captured immediately after raw_angle was written, with status/fault written afterward by a
   * SEPARATE ~400-500us-later I2C transaction -- a reader (the 10kHz ISR, or the readiness gate)
   * calling raw_angle/timestamp accessors and dev->fault as two separate reads could see fields
   * from two different polls. AS5600_update() now computes all four fields into locals and commits
   * them to this struct together, inside one short PRIMASK critical section -- see AS5600_update()'s
   * own doc comment below. Use MotorHAL_getEncoderSnapshot() (motor_hal.h) for a coherent read of
   * all of angle/health/timestamp together from the caller's side too. */
  /* Rate data for short angle extrapolation (motor_hal.c theta_e): signed wrapped raw-count change
   * and DWT cycle span across the last up to 4 consecutive good RAW_ANGLE sample intervals (averaging
   * cuts the 1-count quantisation noise of a single interval by up to 4x). delta_cycles == 0
   * means "no valid previous sample" (first sample, or the previous poll failed) -> consumers must
   * not extrapolate. Committed together with raw_angle inside the same critical section. */
  int16_t  delta_counts;      /* wrapped count change over the last delta_intervals sample intervals */
  uint32_t delta_cycles;      /* cycles spanned by those intervals */
  uint8_t  delta_intervals;   /* number of intervals averaged (1..4) */
  /* Alpha-beta tracked angle (D-FW-2026-10-28-06, branch fix-commutation-angle-smoothing): the raw sample is not trusted on its own, its timing varies by
   * about +-0.1 rad electrical at 80 rad/s (read phase against the sensor's own update, interrupts inside the transfer). filt_pos is the tracked
   * angle in counts (0..4096) at DWT stamp filt_tick, filt_vel counts per DWT cycle; filt_valid == 0 means no tracked state (first sample, or a poll
   * failed): consumers fall back to raw_angle + the delta_* slope. Committed together with raw_angle. */
  float    filt_pos;
  float    filt_vel;
  uint32_t filt_tick;
  uint8_t  filt_valid;
  uint16_t hist_raw[5];       /* ring of the last 5 adjacent good samples (main loop only) */
  uint32_t hist_tick[5];
  uint8_t  hist_n;
  uint8_t  hist_idx;
  /* Driver-internal bookkeeping (main loop only): polls until the next STATUS read, consecutive
   * RAW_ANGLE failures, and the DWT stamp of the last bus-recovery attempt. */
  uint8_t  status_countdown;
  uint8_t  fail_count;
  uint32_t last_recovery_cycles;
} AS5600_HandleTypeDef;

/* *** FIX (2026-09-11, code-review finding, "s_encoder not volatile", see docs/decisions.md) ***:
 * all 4 functions below now take a `volatile AS5600_HandleTypeDef *` (or `const volatile` for the
 * read-only accessors), not a plain pointer. motor_hal.c's `s_encoder` -- the only instance of this
 * struct in the codebase -- is written from the main loop (MotorHAL_pollEncoder()) and read every
 * 10kHz tick from the TIM1 ISR (MotorHAL_getFeedback()'s theta_e computation), the same
 * ISR/main-loop sharing pattern that motivated marking motor_hal.c's s_pole_pairs/s_flux_offset_rad
 * `volatile` (D-FW-2026-09-11-12 finding 13) -- `s_encoder` itself was flagged there as a known
 * remaining gap specifically because closing it requires this signature change across every
 * function that touches the struct, not just the variable declaration. Passing a `volatile`
 * object's address to a function expecting a plain (non-volatile) pointer discards the qualifier --
 * accepted silently by some toolchains but not a defined-safe operation, and defeats the entire
 * purpose of marking the object volatile in the first place, since the compiler is then free to
 * assume it doesn't change out from under a call through that non-volatile-typed pointer. */

/* Sanity-checks the device responds (HAL_I2C_IsDeviceReady) and zeroes the handle. Does NOT read
 * STATUS/RAW_ANGLE yet -- call AS5600_update() at least once before trusting the handle's data. */
HAL_StatusTypeDef AS5600_init(volatile AS5600_HandleTypeDef *dev, I2C_HandleTypeDef *hi2c);

/* Reads RAW_ANGLE (2 bytes) and STATUS (1 byte) over I2C1. Blocking, HAL_MAX_DELAY-bounded by a
 * short local timeout -- NOT designed to be called from the 10kHz current-loop ISR (I2C at
 * whatever hi2c1.Init.Timing yields is far slower than that loop period); call from a slower
 * position-loop-rate context or on-demand from MotorHAL_getFeedback(), matching how this project
 * currently uses it (see motor_hal.c). Sets dev->fault if either I2C transaction fails OR the
 * magnet-detected status bit (MD) is clear.
 *
 * *** RETURN VALUE CONTRACT (2026-09-11, code-review fix, see docs/decisions.md) ***: reflects
 * ONLY whether dev->raw_angle was refreshed this call, i.e. whether the RAW_ANGLE read succeeded
 * -- NOT whether the subsequent STATUS read also succeeded. A caller (motor_hal.c) that only cares
 * about "is raw_angle/the derived mechanical angle fresh" can trust HAL_OK for that purpose alone.
 * If RAW_ANGLE succeeds but the STATUS read fails, this still returns HAL_OK (the angle IS fresh)
 * but dev->fault is set and dev->status is NOT updated this call -- a caller that also needs
 * fault/MD freshness must check dev->fault separately, not infer it from the return value. Prior
 * behavior returned non-HAL_OK on either read failing, which caused motor_hal.c's
 * MotorHAL_pollEncoder() to skip stamping its sample timestamp even on calls where the angle had
 * actually been refreshed by the first (RAW_ANGLE) transaction -- silently reintroducing the same
 * class of dt-corruption bug D-FW-2026-09-11-07 finding 1 fixed, just via the second I2C
 * transaction instead of no transaction at all.
 *
 * *** FIX (2026-09-12, independent verification finding SW-004, see docs/decisions.md) ***: on the
 * success path (RAW_ANGLE read OK), raw_angle/raw_angle_tick_cycles/status/fault are all computed into
 * local variables first and committed to `dev` together inside one short PRIMASK critical section,
 * so a preempting reader (the TIM1 ISR, or main-loop code) never observes a mix of this poll's
 * angle/timestamp with a PREVIOUS poll's status/fault (or vice versa). The RAW_ANGLE-read-fails
 * early-return path is unchanged (only dev->fault is set; angle/timestamp/status are left at
 * whatever they were, matching this function's existing contract above). */
HAL_StatusTypeDef AS5600_update(volatile AS5600_HandleTypeDef *dev);

/* I2C bus recovery (D-FW-2026-10-01-01 finding: after an MCU reset/flash mid-transfer the AS5600
 * can hold SDA low and every transaction then fails until power cycle). De-initialises I2C1,
 * clocks SCL up to 9 times as a GPIO until SDA releases, issues a STOP, and re-initialises the
 * peripheral. Main loop only (blocking ~100-200 us). Returns HAL_OK if SDA was released and the
 * peripheral re-initialised. AS5600_init() and AS5600_update() call this automatically (see
 * as5600.c for the trigger policy); it is exposed for tests. */
HAL_StatusTypeDef AS5600_recoverBus(volatile AS5600_HandleTypeDef *dev);

/* Mechanical angle in radians, [0, 2*pi), derived from the last AS5600_update() raw_angle. Does
 * NOT apply any pole-pair scaling or flux-angle offset -- that conversion to an electrical
 * (commutation) angle is explicitly out of scope for this driver, see motor_hal.h/.c. */
float AS5600_getAngleRad(const volatile AS5600_HandleTypeDef *dev);

uint8_t AS5600_isMagnetDetected(const volatile AS5600_HandleTypeDef *dev);

#ifdef __cplusplus
}
#endif

#endif /* INC_AS5600_H_ */
