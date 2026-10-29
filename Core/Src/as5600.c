/*
 * as5600.c
 *
 * See as5600.h for full context/citations.
 */

#include "as5600.h"
#include <math.h>

#define AS5600_I2C_TIMEOUT_MS   10U
#define AS5600_TWO_PI           6.28318530717958647692f

/* STATUS (magnet-detect) is read only every Nth poll; the RAW_ANGLE read alone is ~half the
 * transaction time, which roughly doubles the achievable angle update rate (D-FW-2026-10-01-01:
 * ~1.1 kHz with both reads was too slow for >45 rad/s closed-loop). A RAW_ANGLE failure forces a
 * STATUS read on the next successful poll, so a fault is never cleared without re-reading MD. */
/* Intervals averaged for the extrapolation slope (1..4). More intervals cut the 1-count quantisation
 * noise but react more slowly; with the encoder lead enabled (motor_hal.c) a slow slope overshoots the
 * angle after the rotor's stick-slip jerks and the loop lost synchronism at about 10 rad/s with 4
 * (D-FW-2026-10-01-01). */
#ifndef AS5600_SLOPE_INTERVALS
#define AS5600_SLOPE_INTERVALS        4U
#endif
/* Alpha-beta tracking of the sampled angle (D-FW-2026-10-28-06): position gain and velocity gain per sample; beta = alpha^2 / (2 - alpha) is the
 * critically damped pair. Larger = closer to the raw samples. Chosen by bench sweep (D-FW-2026-10-28-06): 0.65/0.25 about the raw behaviour, 0.45/0.13 and 0.30/0.06 better,
 * 0.12/0.008 and 0.07/0.003 best and equal at 70 rad/s. */
#ifndef AS5600_FILT_ALPHA
#define AS5600_FILT_ALPHA             0.12f
#endif
#ifndef AS5600_FILT_BETA
#define AS5600_FILT_BETA              0.008f
#endif
#define AS5600_STATUS_EVERY_N_POLLS   8U
/* Bus recovery: after this many consecutive failed polls, and at most once per
 * AS5600_RECOVERY_MIN_INTERVAL_MS, run AS5600_recoverBus(). */
#define AS5600_RECOVERY_FAIL_THRESHOLD    3U
/* Consecutive failed angle reads before `fault` is raised (D-FW-2026-10-09-36). One NAK or bus glitch used to
 * set `fault` at once, and the control tick trips to IDLE 0.3 ms later; now a short gap is ridden through
 * (the tick coasts on a sample older than 3 ms and trips after 10 ms) and only a persistent failure faults. */
#define AS5600_FAULT_FAIL_THRESHOLD       8U
#define AS5600_RECOVERY_MIN_INTERVAL_MS   100U
#define AS5600_RECOVERY_CLOCKS            9U
#define AS5600_RECOVERY_PASSES            3U   /* clock-then-STOP passes before giving up */
#define AS5600_SCL_PORT   GPIOB
#define AS5600_SCL_PIN    GPIO_PIN_8
#define AS5600_SDA_PORT   GPIOB
#define AS5600_SDA_PIN    GPIO_PIN_7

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

static void delayCycles(uint32_t cycles) {
  uint32_t start = DWT->CYCCNT;
  while ((uint32_t)(DWT->CYCCNT - start) < cycles) {
  }
}

HAL_StatusTypeDef AS5600_recoverBus(volatile AS5600_HandleTypeDef *dev) {
  I2C_HandleTypeDef *hi2c = dev->hi2c;
  const uint32_t half_period = SystemCoreClock / 200000U;   /* 5 us -> ~100 kHz bit-bang */

  HAL_I2C_DeInit(hi2c);

  __HAL_RCC_GPIOB_CLK_ENABLE();
  GPIO_InitTypeDef gpio = {0};
  gpio.Pin = AS5600_SCL_PIN | AS5600_SDA_PIN;
  gpio.Mode = GPIO_MODE_OUTPUT_OD;
  gpio.Pull = GPIO_NOPULL;
  gpio.Speed = GPIO_SPEED_FREQ_LOW;
  HAL_GPIO_Init(AS5600_SCL_PORT, &gpio);
  HAL_GPIO_WritePin(AS5600_SCL_PORT, AS5600_SCL_PIN, GPIO_PIN_SET);
  HAL_GPIO_WritePin(AS5600_SDA_PORT, AS5600_SDA_PIN, GPIO_PIN_SET);
  delayCycles(half_period);

  /* A slave that was cut off mid-read (the MCU was reset during a transfer) is still transmitting: it holds SDA low on every 0 bit and only lets go
   * after the rest of the byte and the master's NACK. The previous loop stopped at the first SDA-high sample, which is just a 1 bit in the middle of the
   * byte; the STOP below then lowered SCL, the slave put out its next bit, and when that bit was 0 it held SDA low through the whole STOP sequence, so no
   * rising edge ever came and the bus stayed hung (D-FW-2026-10-21-06, found on board 2: 111 recoveries, all "not released", the encoder stuck faulted).
   * Whatever SDA reads, clock a full byte plus the acknowledge slot (AS5600_RECOVERY_CLOCKS = 9) with SDA released: that is a NACK for the slave
   * wherever in the byte it was, so it releases the line; then generate the STOP and check SDA. Retry the whole pass a few times. */
  uint8_t released = 0U;
  for (uint32_t pass = 0U; pass < AS5600_RECOVERY_PASSES && !released; pass++) {
    HAL_GPIO_WritePin(AS5600_SDA_PORT, AS5600_SDA_PIN, GPIO_PIN_SET);
    for (uint32_t i = 0U; i < AS5600_RECOVERY_CLOCKS; i++) {
      HAL_GPIO_WritePin(AS5600_SCL_PORT, AS5600_SCL_PIN, GPIO_PIN_RESET);
      delayCycles(half_period);
      HAL_GPIO_WritePin(AS5600_SCL_PORT, AS5600_SCL_PIN, GPIO_PIN_SET);
      delayCycles(half_period);
    }

    /* STOP condition: SDA low -> high while SCL high. */
    HAL_GPIO_WritePin(AS5600_SCL_PORT, AS5600_SCL_PIN, GPIO_PIN_RESET);
    delayCycles(half_period);
    HAL_GPIO_WritePin(AS5600_SDA_PORT, AS5600_SDA_PIN, GPIO_PIN_RESET);
    delayCycles(half_period);
    HAL_GPIO_WritePin(AS5600_SCL_PORT, AS5600_SCL_PIN, GPIO_PIN_SET);
    delayCycles(half_period);
    HAL_GPIO_WritePin(AS5600_SDA_PORT, AS5600_SDA_PIN, GPIO_PIN_SET);
    delayCycles(half_period);

    released = (HAL_GPIO_ReadPin(AS5600_SDA_PORT, AS5600_SDA_PIN) == GPIO_PIN_SET) ? 1U : 0U;
  }

  /* Hand the pins back to the peripheral: HAL_I2C_Init() -> HAL_I2C_MspInit() reconfigures them as
   * I2C1 AF, and the filters are re-applied as MX_I2C1_Init() does (DeInit cleared them). */
  HAL_GPIO_DeInit(AS5600_SCL_PORT, AS5600_SCL_PIN | AS5600_SDA_PIN);
  if (HAL_I2C_Init(hi2c) != HAL_OK) {
    return HAL_ERROR;
  }
  (void)HAL_I2CEx_ConfigAnalogFilter(hi2c, I2C_ANALOGFILTER_ENABLE);
  (void)HAL_I2CEx_ConfigDigitalFilter(hi2c, 0U);

  dev->last_recovery_cycles = DWT->CYCCNT;
  return released ? HAL_OK : HAL_ERROR;
}

HAL_StatusTypeDef AS5600_init(volatile AS5600_HandleTypeDef *dev, I2C_HandleTypeDef *hi2c) {
  startDwtCycleCounter();

  dev->hi2c = hi2c;
  dev->raw_angle = 0;
  dev->status = 0;
  dev->fault = 1;   /* fault until the first successful AS5600_update() */
  dev->raw_angle_tick_cycles = 0;
  dev->delta_counts = 0;
  dev->delta_cycles = 0U;
  dev->delta_intervals = 0U;
  dev->hist_n = 0U;
  dev->hist_idx = 0U;
  dev->filt_valid = 0U;
  dev->status_countdown = 0U;   /* first successful poll reads STATUS */
  dev->fail_count = 0U;
  dev->last_recovery_cycles = 0U;

  /* Quick address-only transaction -- confirms the device ACKs on the bus before relying on it.
   * Not a substitute for AS5600_update()'s magnet-detected (MD) check. If it fails (e.g. the
   * encoder is holding SDA low after a reset mid-transfer), try one bus recovery and retry. */
  HAL_StatusTypeDef st = HAL_I2C_IsDeviceReady(hi2c, AS5600_I2C_ADDR, 2, AS5600_I2C_TIMEOUT_MS);
  if (st != HAL_OK && AS5600_recoverBus(dev) == HAL_OK) {
    st = HAL_I2C_IsDeviceReady(hi2c, AS5600_I2C_ADDR, 2, AS5600_I2C_TIMEOUT_MS);
  }
  return st;
}

HAL_StatusTypeDef AS5600_update(volatile AS5600_HandleTypeDef *dev) {
  uint8_t buf[2];
  HAL_StatusTypeDef status;

  status = HAL_I2C_Mem_Read(dev->hi2c, AS5600_I2C_ADDR, AS5600_REG_RAW_ANGLE,
                             I2C_MEMADD_SIZE_8BIT, buf, 2, AS5600_I2C_TIMEOUT_MS);
  if (status != HAL_OK) {
    dev->delta_cycles = 0U;      /* the previous sample is no longer adjacent: no extrapolation */
    /* filt_valid stays: the tracked state keeps projecting (capped at 3 ms in motor_hal.c, after which foc_controller.c coasts), so one failed poll does not drop the lead (D-FW-2026-10-28-08) */
    dev->delta_intervals = 0U;
    dev->hist_n = 0U;
    dev->status_countdown = 0U;  /* re-read STATUS on the next good poll */
    if (dev->fail_count < 255U) {
      dev->fail_count++;
    }
    if (dev->fail_count >= AS5600_FAULT_FAIL_THRESHOLD) {
      dev->fault = 1;
    }
    if (dev->fail_count >= AS5600_RECOVERY_FAIL_THRESHOLD &&
        (uint32_t)(DWT->CYCCNT - dev->last_recovery_cycles) >=
            (SystemCoreClock / 1000U) * AS5600_RECOVERY_MIN_INTERVAL_MS) {
      (void)AS5600_recoverBus(dev);
    }
    return status;
  }
  uint8_t had_prev = (dev->fail_count == 0U && dev->raw_angle_tick_cycles != 0U) ? 1U : 0U;
  dev->fail_count = 0U;
  uint16_t raw_angle = (uint16_t)(((uint16_t)buf[0] << 8) | buf[1]) & 0x0FFFU;
  /* Captured immediately after the RAW_ANGLE read succeeds (not after the STATUS read) and
   * committed together with the rest of the sample below (SW-004). Raw cycle count, not a
   * pre-divided time unit (SW-017). */
  uint32_t raw_angle_tick_cycles = DWT->CYCCNT;

  /* Rate data: wrapped signed change and cycle span between this sample and the oldest of the last
   * up to 4 intervals of adjacent good samples. Ignored (delta_cycles = 0) if the average interval is
   * implausibly long, so a stalled main loop never produces a slope from stale data. */
  if (!had_prev) {
    dev->hist_n = 0U;
  }
  uint8_t slot = dev->hist_idx;
  dev->hist_raw[slot] = raw_angle;
  dev->hist_tick[slot] = raw_angle_tick_cycles;
  dev->hist_idx = (uint8_t)((slot + 1U) % 5U);
  if (dev->hist_n < 5U) {
    dev->hist_n++;
  }
  int16_t delta_counts = 0;
  uint32_t delta_cycles = 0U;
  uint8_t delta_intervals = 0U;
  if (dev->hist_n >= 2U) {
    uint8_t use_n = (dev->hist_n > AS5600_SLOPE_INTERVALS + 1U) ? (uint8_t)(AS5600_SLOPE_INTERVALS + 1U) : dev->hist_n;
    uint8_t oldest = (uint8_t)((dev->hist_idx + 5U - use_n) % 5U);
    int32_t d = (int32_t)raw_angle - (int32_t)dev->hist_raw[oldest];
    if (d > 2047) {
      d -= 4096;
    } else if (d < -2048) {
      d += 4096;
    }
    uint32_t span = raw_angle_tick_cycles - dev->hist_tick[oldest];
    uint8_t intervals = (uint8_t)(use_n - 1U);
    if (span != 0U && span <= (SystemCoreClock / 1000U) * 3U * intervals) {
      delta_counts = (int16_t)d;
      delta_cycles = span;
      delta_intervals = intervals;
    }
  }

  /* Alpha-beta tracker on the adjacent good samples (counts, wrapped): predict from the previous state, correct by a fraction of the innovation. Restarted from the
   * raw sample and the slope above when there is no adjacent previous sample. */
  float f_pos = dev->filt_pos;
  float f_vel = dev->filt_vel;
  uint8_t f_valid = dev->filt_valid ? 1U : 0U;
  uint32_t dt = raw_angle_tick_cycles - dev->filt_tick;
  if (f_valid) {
    if (dt == 0U || dt > (SystemCoreClock / 1000U) * 3U) {
      f_valid = 0U;
    } else {
      float pred = f_pos + f_vel * (float)dt;
      float r = (float)raw_angle - pred;
      r -= 4096.f * floorf(r / 4096.f + 0.5f);
      f_pos = pred + AS5600_FILT_ALPHA * r;
      f_pos -= 4096.f * floorf(f_pos / 4096.f);
      f_vel += AS5600_FILT_BETA * r / (float)dt;
    }
  }
  if (!f_valid) {
    f_pos = (float)raw_angle;
    if (delta_cycles != 0U) {
      f_vel = (float)delta_counts / (float)delta_cycles;
    } else if (dev->filt_valid && dt <= (SystemCoreClock / 1000U) * 20U) {
      f_vel = dev->filt_vel;   /* no slope after failed polls: keep the tracked velocity over an outage up to 20 ms */
    } else {
      f_vel = 0.f;
    }
  }

  /* STATUS (magnet detect) only every AS5600_STATUS_EVERY_N_POLLS-th poll, or immediately while a
   * fault is set. See the define's comment. A failed STATUS read does NOT make this function return
   * non-HAL_OK (angle already fresh); only fault goes stale (see as5600.h contract). */
  uint8_t status_byte = dev->status;
  uint8_t fault = dev->fault;
  uint8_t countdown = dev->status_countdown;
  if (countdown == 0U || fault) {
    status = HAL_I2C_Mem_Read(dev->hi2c, AS5600_I2C_ADDR, AS5600_REG_STATUS,
                               I2C_MEMADD_SIZE_8BIT, buf, 1, AS5600_I2C_TIMEOUT_MS);
    if (status != HAL_OK) {
      countdown = 0U;   /* retry next poll; the angle read just worked, so keep the previous fault state */
    } else {
      status_byte = buf[0];
      fault = (status_byte & AS5600_STATUS_MD_BIT) ? 0U : 1U;
      countdown = fault ? 0U : (uint8_t)(AS5600_STATUS_EVERY_N_POLLS - 1U);
    }
  } else {
    countdown--;
  }

  /* Commit the whole sample together inside one short PRIMASK critical section (SW-004). */
  uint32_t primask = __get_PRIMASK();
  __disable_irq();
  dev->raw_angle = raw_angle;
  dev->raw_angle_tick_cycles = raw_angle_tick_cycles;
  dev->delta_counts = delta_counts;
  dev->delta_cycles = delta_cycles;
  dev->delta_intervals = delta_intervals;
  dev->filt_pos = f_pos;
  dev->filt_vel = f_vel;
  dev->filt_tick = raw_angle_tick_cycles;
  dev->filt_valid = 1U;
  dev->status = status_byte;
  dev->fault = fault;
  __set_PRIMASK(primask);
  dev->status_countdown = countdown;

  return HAL_OK;
}

float AS5600_getAngleRad(const volatile AS5600_HandleTypeDef *dev) {
  return ((float)dev->raw_angle / 4096.f) * AS5600_TWO_PI;
}

uint8_t AS5600_isMagnetDetected(const volatile AS5600_HandleTypeDef *dev) {
  return (dev->status & AS5600_STATUS_MD_BIT) ? 1U : 0U;
}
