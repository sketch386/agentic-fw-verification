/*
 * config_store.c
 *
 * See config_store.h for full context/citations. Also overrides (strong symbols)
 * CANDispatch_onFlashStoreRequested()/onFlashLoadRequested(), declared weak in can_dispatch.c.
 */

#include "config_store.h"
#include "can_dispatch.h"
#include "mode_state_machine.h"
#include "motor_hal.h"
#include <string.h>

static ConfigStore_Data s_config;

static void applyDefaults(ConfigStore_Data *cfg) {
  memset(cfg, 0, sizeof(*cfg));
  cfg->magic = CONFIG_STORE_MAGIC;
  cfg->struct_version = CONFIG_STORE_VERSION;
  cfg->device_id = 1U;                          /* DEVICE_CAN_ID convention default, BHL conf.h */
  cfg->watchdog_timeout_ms = 1000U;              /* BHL app.c default */
  cfg->bus_undervoltage_threshold_v = 0.f;       /* TODO D-2026-09-10-03 OPEN -- unused */
  cfg->bus_overvoltage_threshold_v = 0.f;        /* TODO D-2026-09-10-03 OPEN -- unused */
  /* *** FIX (2026-09-11, code-review finding, see docs/decisions.md) ***: was 1U (a purely
   * arbitrary placeholder, wrong for any real PMSM), despite decisions.md D-2026-09-10-09 already
   * claiming this exact field had been changed to 14 alongside motor_hal.c's s_pole_pairs default
   * -- it never actually was. On any boot with blank/unformatted flash, ConfigStore_init()'s
   * applyToSubsystems() calls MotorHAL_setPolePairs(cfg->pole_pairs), silently overwriting
   * motor_hal.c's correct compile-time default of 14 with this file's stale 1, breaking theta_e's
   * pole-pair scaling for the whole session (and persisting the same wrong value back to flash if
   * runCalibrationSequence() is later run, since it reads the already-corrupted value via
   * MotorHAL_getPolePairs()). 14 = MOTOR_POLE_PAIRS for MOTORPROFILE_MAD_M6C12_150KV,
   * reference/BHL_Recoil/motor_profiles.h -- same sourced-but-UNCONFIRMED default as
   * motor_hal.c's s_pole_pairs, see that file's own doc comment and docs/decisions.md
   * D-2026-09-10-09/D-2026-09-07-04. */
  cfg->pole_pairs = 14U;
  cfg->flux_offset_rad = 0.f;                    /* uncalibrated */
  cfg->current_limit_placeholder_mA = 5000U;     /* CONSERVATIVE PLACEHOLDER, KGR-20260830-01 OPEN.
                                                     ~5A -- well under even the low end of the
                                                     ~10-15A continuous EXPERIMENTAL estimate
                                                     (decisions.md D-2026-09-07-04), intentionally
                                                     conservative pending real bench data. NOT a
                                                     final current-loop limit; nothing in this
                                                     codebase currently reads/enforces this field --
                                                     it exists so the field is named and flagged
                                                     before any control loop needs it. */
  cfg->reserved0 = 0U;
}

static void applyToSubsystems(const ConfigStore_Data *cfg) {
  ModeStateMachine_setWatchdogTimeoutMs(cfg->watchdog_timeout_ms);
  MotorHAL_setPolePairs(cfg->pole_pairs);
  MotorHAL_setFluxOffsetRad(cfg->flux_offset_rad);
  /* device_id is intentionally NOT re-applied to CANDispatch here -- CANDispatch_init() takes
   * device_id as an init-time parameter (main.c reads it from here before calling
   * CANDispatch_init()); changing a device's own CAN address live, after FDCAN filters/dispatch
   * are already running, is a bigger design question (re-init the FDCAN filter? notify the host?)
   * than this pass covers -- flagged, not solved. */
}

static void loadOrDefault(ConfigStore_Data *cfg) {
  const ConfigStore_Data *flash_ptr = (const ConfigStore_Data *)CONFIG_STORE_FLASH_ADDRESS;
  if (flash_ptr->magic == CONFIG_STORE_MAGIC && flash_ptr->struct_version == CONFIG_STORE_VERSION) {
    *cfg = *flash_ptr;
  } else {
    applyDefaults(cfg);
  }
}

void ConfigStore_init(void) {
  loadOrDefault(&s_config);
  applyToSubsystems(&s_config);
}

const ConfigStore_Data *ConfigStore_getData(void) {
  return &s_config;
}

void ConfigStore_setDeviceId(uint32_t device_id) {
  s_config.device_id = device_id;
}

void ConfigStore_setWatchdogTimeoutMs(uint32_t timeout_ms) {
  s_config.watchdog_timeout_ms = timeout_ms;
}

void ConfigStore_setPolePairs(uint32_t pole_pairs) {
  s_config.pole_pairs = pole_pairs;
}

void ConfigStore_setFluxOffsetRad(float flux_offset_rad) {
  s_config.flux_offset_rad = flux_offset_rad;
}

HAL_StatusTypeDef ConfigStore_save(void) {
  s_config.magic = CONFIG_STORE_MAGIC;
  s_config.struct_version = CONFIG_STORE_VERSION;

  HAL_StatusTypeDef status = HAL_FLASH_Unlock();
  if (status != HAL_OK) {
    return status;
  }

  FLASH_EraseInitTypeDef erase_init;
  erase_init.TypeErase = FLASH_TYPEERASE_PAGES;
  erase_init.Banks = FLASH_BANK_1;
  erase_init.Page = CONFIG_STORE_FLASH_PAGE;
  erase_init.NbPages = 1U;

  uint32_t page_error = 0U;
  status = HAL_FLASHEx_Erase(&erase_init, &page_error);
  if (status != HAL_OK) {
    HAL_FLASH_Lock();
    return status;
  }

  /* Program in 64-bit double-words, matching this MCU's minimum flash-program granularity. */
  const uint64_t *src = (const uint64_t *)&s_config;
  uint32_t n_doublewords = sizeof(s_config) / sizeof(uint64_t);
  for (uint32_t i = 0; i < n_doublewords; i++) {
    status = HAL_FLASH_Program(FLASH_TYPEPROGRAM_DOUBLEWORD,
                                CONFIG_STORE_FLASH_ADDRESS + (i * sizeof(uint64_t)),
                                src[i]);
    if (status != HAL_OK) {
      break;
    }
  }

  HAL_FLASH_Lock();
  return status;
}

void ConfigStore_load(void) {
  loadOrDefault(&s_config);
  applyToSubsystems(&s_config);
}

/* --- CANDispatch hooks (strong overrides of the weak stubs in can_dispatch.c). Both are called
 * only from CANDispatch_serviceFlashRequest(), which is itself only ever called from the main
 * loop (per can_dispatch.h's documented contract) -- never from the FDCAN ISR. --- */

void CANDispatch_onFlashStoreRequested(void) {
  ConfigStore_save();
}

void CANDispatch_onFlashLoadRequested(void) {
  ConfigStore_load();
}
