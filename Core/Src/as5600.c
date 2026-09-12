/*
 * as5600.c
 *
 * See as5600.h for full context/citations.
 */

#include "as5600.h"

#define AS5600_I2C_TIMEOUT_MS   10U
#define AS5600_TWO_PI           6.28318530717958647692f

HAL_StatusTypeDef AS5600_init(volatile AS5600_HandleTypeDef *dev, I2C_HandleTypeDef *hi2c) {
  dev->hi2c = hi2c;
  dev->raw_angle = 0;
  dev->status = 0;
  dev->fault = 1;   /* fault until the first successful AS5600_update() */
  dev->raw_angle_tick_ms = 0;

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
  dev->raw_angle = (uint16_t)(((uint16_t)buf[0] << 8) | buf[1]) & 0x0FFFU;
  /* *** FIX (2026-09-11, code-review finding, see docs/decisions.md and this field's own doc
   * comment in as5600.h) ***: stamped HERE, immediately after raw_angle above, not left to the
   * caller to stamp after this whole function returns -- the STATUS read below adds ~400-500us
   * before that would happen, during which raw_angle is already fresh but a return-time-only
   * timestamp would still read stale. */
  dev->raw_angle_tick_ms = HAL_GetTick();

  /* See this function's doc comment in as5600.h for the HAL_OK return contract this depends on --
   * a STATUS-read failure below does NOT make this function return non-HAL_OK (angle already
   * fresh from the RAW_ANGLE read above); only dev->fault/dev->status go stale this call. */
  status = HAL_I2C_Mem_Read(dev->hi2c, AS5600_I2C_ADDR, AS5600_REG_STATUS,
                             I2C_MEMADD_SIZE_8BIT, buf, 1, AS5600_I2C_TIMEOUT_MS);
  if (status != HAL_OK) {
    dev->fault = 1;
    return HAL_OK;
  }
  dev->status = buf[0];
  dev->fault = (dev->status & AS5600_STATUS_MD_BIT) ? 0U : 1U;

  return HAL_OK;
}

float AS5600_getAngleRad(const volatile AS5600_HandleTypeDef *dev) {
  return ((float)dev->raw_angle / 4096.f) * AS5600_TWO_PI;
}

uint8_t AS5600_isMagnetDetected(const volatile AS5600_HandleTypeDef *dev) {
  return (dev->status & AS5600_STATUS_MD_BIT) ? 1U : 0U;
}
