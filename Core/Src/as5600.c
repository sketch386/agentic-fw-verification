/*
 * as5600.c
 *
 * See as5600.h for full context/citations.
 */

#include "as5600.h"

#define AS5600_I2C_TIMEOUT_MS   10U
#define AS5600_TWO_PI           6.28318530717958647692f

/* *** NEW (2026-09-12, independent verification finding SW-005, see docs/decisions.md) ***: DWT
 * cycle-counter timebase, replacing HAL_GetTick() (1ms) for raw_angle_tick_cycles -- see that
 * field's doc comment in as5600.h for why. DWT (Data Watchpoint and Trace) is a standard Cortex-M4
 * debug/profiling block present on every STM32G431, enabled purely in software
 * (CoreDebug->DEMCR / DWT->CTRL registers) -- no CubeMX, pin, or peripheral configuration
 * involved. Kept local to this file (its only consumer of the ENABLE step) rather than exposed as
 * a general MotorHAL API, to avoid a motor_hal.c <-> as5600.c circular dependency (motor_hal.c
 * already calls into as5600.c) -- motor_hal.c's own MotorHAL_getCycleCount() reads the same
 * hardware register independently (safe: DWT is already enabled by the time anything could call
 * it, since AS5600_init() runs early in MotorHAL_init()). Enabled once, lazily, on the first
 * AS5600_init() call -- this driver's own init entry point, called once at boot from
 * MotorHAL_init().
 *
 * *** FIX (2026-09-12, independent verification finding B/SW-017, see docs/decisions.md) ***: the
 * PRIOR version of this file divided DWT->CYCCNT by (SystemCoreClock/1000000) BEFORE storing the
 * result, to get a "microsecond" timestamp. This was a real regression: DWT->CYCCNT itself wraps
 * cleanly at exactly 2^32 (the hardware counter's own width), but the PRE-DIVIDED value does NOT
 * wrap at 2^32 -- at 160MHz, floor(2^32 / 160) = 26,843,545, so the stored "microsecond" value
 * wrapped back to 0 every ~26.8s at a value far short of UINT32_MAX. Two independently-computed
 * pre-divided timestamps subtracted with ordinary unsigned arithmetic (`sample_us - prev_us`)
 * assume wraparound at exactly 2^32 -- when the TRUE wrap (at ~26.8M, not ~4.29B) fell between two
 * samples, the unsigned subtraction produced an enormous false delta (many minutes) instead of the
 * true few-hundred-microsecond gap, corrupting the position-loop's velocity estimate once every
 * ~26.8 seconds of runtime. Fixed by storing the RAW, undivided cycle count instead -- see
 * as5600.h's field doc comment and MotorHAL_getCycleCount()'s doc comment in motor_hal.h for the
 * corrected subtract-then-convert pattern this requires of every caller. */
static uint8_t s_dwt_started = 0U;

static void startDwtCycleCounter(void) {
  if (s_dwt_started) {
    return;
  }
  CoreDebug->DEMCR |= CoreDebug_DEMCR_TRCENA_Msk;
  DWT->CYCCNT = 0U;
  DWT->CTRL |= DWT_CTRL_CYCCNTENA_Msk;
  s_dwt_started = 1U;
}

HAL_StatusTypeDef AS5600_init(volatile AS5600_HandleTypeDef *dev, I2C_HandleTypeDef *hi2c) {
  startDwtCycleCounter();

  dev->hi2c = hi2c;
  dev->raw_angle = 0;
  dev->status = 0;
  dev->fault = 1;   /* fault until the first successful AS5600_update() */
  dev->raw_angle_tick_cycles = 0;

  /* Quick address-only transaction -- confirms the device ACKs on the bus before relying on it.
   * Not a substitute for AS5600_update()'s magnet-detected (MD) check. */
  return HAL_I2C_IsDeviceReady(hi2c, AS5600_I2C_ADDR, 2, AS5600_I2C_TIMEOUT_MS);
}

HAL_StatusTypeDef AS5600_update(volatile AS5600_HandleTypeDef *dev) {
  uint8_t buf[2];
  HAL_StatusTypeDef status;

  status = HAL_I2C_Mem_Read(dev->hi2c, AS5600_I2C_ADDR, AS5600_REG_RAW_ANGLE,
                             I2C_MEMADD_SIZE_8BIT, buf, 2, AS5600_I2C_TIMEOUT_MS);
  if (status != HAL_OK) {
    dev->fault = 1;
    return status;
  }
  uint16_t raw_angle = (uint16_t)(((uint16_t)buf[0] << 8) | buf[1]) & 0x0FFFU;
  /* *** FIX (2026-09-11, code-review finding; see docs/decisions.md) ***: captured immediately
   * after the RAW_ANGLE read succeeds, not left to the caller to stamp after this whole function
   * returns -- the STATUS read below adds ~400-500us before that would happen, during which the
   * angle is already fresh but a return-time-only timestamp would still read stale. Now stored in
   * a local, not written to `dev` yet -- see the atomic-commit block at the end of this function
   * (independent verification finding SW-004). Raw cycle count, not a pre-divided time unit -- see
   * this file's SW-017 fix comment above DWT init. */
  uint32_t raw_angle_tick_cycles = DWT->CYCCNT;

  /* See this function's doc comment in as5600.h for the HAL_OK return contract this depends on --
   * a STATUS-read failure below does NOT make this function return non-HAL_OK (angle already
   * fresh from the RAW_ANGLE read above); only fault goes stale this call, and status keeps its
   * previous value (kept local below, not read back from `dev` under a race -- see the commit
   * block). */
  uint8_t status_byte = dev->status;
  uint8_t fault;
  status = HAL_I2C_Mem_Read(dev->hi2c, AS5600_I2C_ADDR, AS5600_REG_STATUS,
                             I2C_MEMADD_SIZE_8BIT, buf, 1, AS5600_I2C_TIMEOUT_MS);
  if (status != HAL_OK) {
    fault = 1U;
  } else {
    status_byte = buf[0];
    fault = (status_byte & AS5600_STATUS_MD_BIT) ? 0U : 1U;
  }

  /* *** NEW (2026-09-12, independent verification finding SW-004, see docs/decisions.md) ***:
   * commit the whole sample (angle, timestamp, status, fault) together, inside one short PRIMASK
   * critical section -- see as5600.h's struct-level doc comment for the coherence problem this
   * closes. Bounded: 4 plain register/RAM writes, no I2C or loop inside the section. */
  uint32_t primask = __get_PRIMASK();
  __disable_irq();
  dev->raw_angle = raw_angle;
  dev->raw_angle_tick_cycles = raw_angle_tick_cycles;
  dev->status = status_byte;
  dev->fault = fault;
  __set_PRIMASK(primask);

  return HAL_OK;
}

float AS5600_getAngleRad(const volatile AS5600_HandleTypeDef *dev) {
  return ((float)dev->raw_angle / 4096.f) * AS5600_TWO_PI;
}

uint8_t AS5600_isMagnetDetected(const volatile AS5600_HandleTypeDef *dev) {
  return (dev->status & AS5600_STATUS_MD_BIT) ? 1U : 0U;
}
