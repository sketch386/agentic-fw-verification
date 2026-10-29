/*
 * config_store.c
 *
 * See config_store.h for full context/citations. Also overrides (strong symbols)
 * CANDispatch_onFlashStoreRequested()/onFlashLoadRequested(), declared weak in can_dispatch.c.
 */

#include "config_store.h"
#include "host_units.h"
#include "config_ext.h"
#include "can_dispatch.h"
#include "mode_state_machine.h"
#include "motor_hal.h"
#include <string.h>
#include <stddef.h>
#include <math.h>

static ConfigStore_Data s_config;

/* *** NEW (2026-09-11, independent verification finding #11, see docs/decisions.md and
 * config_store.h's doc comment on ConfigStore_Data.crc32) ***: standard IEEE 802.3 CRC32,
 * bit-by-bit (no lookup table -- this struct's covered payload is only 36 bytes, and this runs at
 * most once per ConfigStore_save()/load, not a hot path, so a table isn't worth the extra static
 * RAM/flash). */
static uint32_t crc32_compute(const void *data, size_t len) {
  const uint8_t *bytes = (const uint8_t *)data;
  uint32_t crc = 0xFFFFFFFFUL;
  for (size_t i = 0; i < len; i++) {
    crc ^= bytes[i];
    for (int bit = 0; bit < 8; bit++) {
      crc = (crc & 1U) ? ((crc >> 1) ^ 0xEDB88320UL) : (crc >> 1);
    }
  }
  return ~crc;
}

/* CRC covers device_id through current_limit_placeholder_mA -- everything after
 * magic/struct_version (already a separate first-line check in isConfigDataValid()) and before
 * crc32 itself (the field being computed). */
static uint32_t computeConfigCrc(const ConfigStore_Data *cfg) {
  const uint8_t *start = (const uint8_t *)&cfg->device_id;
  const uint8_t *end = (const uint8_t *)&cfg->crc32;
  return crc32_compute(start, (size_t)(end - start));
}

/* *** NEW (2026-09-11, independent verification finding #11, see docs/decisions.md) ***: replaces
 * loadOrDefault()'s old magic-and-version-only check. The CRC catches a torn write (see
 * config_store.h's doc comment for the exact failure mode this closes); the semantic/range checks
 * below are defense-in-depth beyond the CRC, for a record that was written intact (CRC matches)
 * but would still be physically nonsensical to apply -- ranges chosen from each field's own
 * documented convention (device_id: DEVICE_CAN_ID [1,63], config_store.h's own comment;
 * watchdog_timeout_ms: see the matching clamp in mode_state_machine.c's configureWatchdogTimer(),
 * same range, independent verification finding #12; pole_pairs: no real motor needs anywhere near
 * 100 pole pairs, generous upper bound; flux_offset_rad: must be finite, NaN/Inf would propagate
 * through all downstream FOC math). bus_under/overvoltage_threshold_v are NOT range-checked here --
 * neither is read/enforced anywhere in this codebase yet (see their own field comments), so there
 * is no unsafe consequence to validate against yet; adding a check here would just be inventing a
 * threshold with nothing behind it. current_limit_placeholder_mA now DOES get a structural
 * (non-physical) sanity bound below -- independent verification finding SW-011, see
 * docs/decisions.md -- since FocController_init() does read/enforce it (unlike the two voltage
 * thresholds above). */
static uint8_t isConfigDataValid(const ConfigStore_Data *cfg) {
  if (cfg->magic != CONFIG_STORE_MAGIC || cfg->struct_version != CONFIG_STORE_VERSION) {
    return 0U;
  }
  if (cfg->crc32 != computeConfigCrc(cfg)) {
    return 0U;
  }
  if (cfg->device_id < 1U || cfg->device_id > 63U) {
    return 0U;
  }
  if (cfg->pole_pairs < 1U || cfg->pole_pairs > 100U) {
    return 0U;
  }
  if (!isfinite(cfg->flux_offset_rad)) {
    return 0U;
  }
  if (cfg->watchdog_timeout_ms < 10U || cfg->watchdog_timeout_ms > 60000U) {
    return 0U;
  }
  if (cfg->calibration_valid > 1U) {
    return 0U;
  }
  /* *** NEW (2026-09-12, independent verification finding SW-011, see docs/decisions.md) ***:
   * current_limit_placeholder_mA IS live (FocController_init() reads it into s_cc.i_limit, the
   * current controller's actual enforced limit -- see that function), unlike
   * bus_under/overvoltage_threshold_v above, so unlike those two it does need a structural
   * validity check: a corrupted/torn value here would silently become the real current-loop limit.
   * This is NOT a proposed physical current rating (KGR-20260830-01 is still open -- see
   * docs/hardware_validation_issues.md) -- 0 would silently zero the current loop's limit for the
   * whole session (a safe-direction failure, but still corruption, not an intentional "no torque"
   * state), and 100000 (100A) is an order of magnitude past this board's ~10-15A EXPERIMENTAL
   * estimate (decisions.md D-2026-09-07-04), chosen purely as a sanity ceiling no plausible
   * corruption-free value would ever reach, not a real rating. */
  if (cfg->current_limit_placeholder_mA == 0U || cfg->current_limit_placeholder_mA > 100000U) {
    return 0U;
  }
  return 1U;
}

static void applyDefaults(ConfigStore_Data *cfg) {
  memset(cfg, 0, sizeof(*cfg));
  cfg->magic = CONFIG_STORE_MAGIC;
  cfg->struct_version = CONFIG_STORE_VERSION;
  cfg->device_id = 1U;                          /* DEVICE_CAN_ID convention default, BHL conf.h */
  cfg->watchdog_timeout_ms = 1000U;              /* BHL app.c default */
  cfg->host_gear_ratio = 1.0f;                   /* D-FW-2026-10-10-05, see config_store.h */
  cfg->ext_flags = CONFIG_EXT_MARKER;           /* all flags clear: CAN termination off */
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
  /* *** NEW (2026-09-12, independent verification finding #3, see docs/decisions.md) ***: 0 --
   * defaults mean "never calibrated," which is exactly what mode_state_machine.c's readiness gate
   * needs to refuse closed-loop/override mode entry until a real calibration has run. */
  cfg->calibration_valid = 0U;
  cfg->bus_voltage_gain = 1.0f;   /* uncalibrated */
  /* crc32 deliberately left at 0 here -- applyDefaults() populates the in-RAM config directly,
   * never through the flash-validity path isConfigDataValid() gates, so no CRC needs to be valid
   * for these defaults to be trusted. ConfigStore_save() computes and fills in the real CRC before
   * ever writing this struct to flash. */
  cfg->crc32 = 0U;
}

static float sanitizeBusGain(float g) {
  return (isfinite(g) && g >= 0.9f && g <= 1.1f) ? g : 1.0f;   /* 0.0f (old records) -> 1.0 */
}

static void applyToSubsystems(const ConfigStore_Data *cfg) {
  ModeStateMachine_setWatchdogTimeoutMs(cfg->watchdog_timeout_ms);
  MotorHAL_setPolePairs(cfg->pole_pairs);
  MotorHAL_setFluxOffsetRad(cfg->flux_offset_rad);
  MotorHAL_setBusVoltageGain(sanitizeBusGain(cfg->bus_voltage_gain));
  /* device_id is intentionally NOT re-applied to CANDispatch here -- CANDispatch_init() takes
   * device_id as an init-time parameter (main.c reads it from here before calling
   * CANDispatch_init()); changing a device's own CAN address live, after FDCAN filters/dispatch
   * are already running, is a bigger design question (re-init the FDCAN filter? notify the host?)
   * than this pass covers -- flagged, not solved. */
}

static uint8_t s_defaulted = 0U;   /* 1 = the last load found no valid flash record and used the defaults (D-FW-2026-10-28-12) */
static volatile uint8_t s_ecc_seen = 0U;   /* set by NMI_Handler when the page raised an uncorrectable ECC error (D-FW-2026-10-29-01) */

#define CONFIG_STORE_PAGE_BYTES  2048UL

uint8_t ConfigStore_isConfigFlashAddress(uint32_t address) {
  return (address >= CONFIG_STORE_FLASH_ADDRESS && address < (CONFIG_STORE_FLASH_ADDRESS + CONFIG_STORE_PAGE_BYTES)) ? 1U : 0U;
}

void ConfigStore_noteEccError(void) {
  s_ecc_seen = 1U;
}

static void loadOrDefault(ConfigStore_Data *cfg) {
  const ConfigStore_Data *flash_ptr = (const ConfigStore_Data *)CONFIG_STORE_FLASH_ADDRESS;
  /* *** FIX (2026-09-11, independent verification finding #11, see docs/decisions.md) ***: was
   * `flash_ptr->magic == CONFIG_STORE_MAGIC && flash_ptr->struct_version == CONFIG_STORE_VERSION`
   * -- see isConfigDataValid()'s own doc comment for why magic+version alone cannot detect a torn
   * write, and what the CRC32 + semantic-range checks add. */
  s_ecc_seen = 0U;
  uint8_t valid = isConfigDataValid(flash_ptr);
  if (s_ecc_seen) {
    valid = 0U;   /* an uncorrectable ECC error was taken while reading the page: whatever the words said, do not trust them */
  }
  if (valid) {
    s_defaulted = 0U;
    *cfg = *flash_ptr;
  } else {
    applyDefaults(cfg);
    s_defaulted = 1U;
  }
}

uint8_t ConfigStore_wasDefaulted(void) {
  return s_defaulted ? (s_ecc_seen ? 2U : 1U) : 0U;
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

uint8_t ConfigStore_isCalibrationValid(void) {
  return (s_config.calibration_valid != 0U) ? 1U : 0U;
}

uint8_t ConfigStore_setHostGearRatio(float gear_ratio) {
  if (!HostUnits_isValidGearRatio(gear_ratio)) {
    return 0U;
  }
  s_config.host_gear_ratio = gear_ratio;
  s_config.ext_flags = ConfigExt_withMarker(s_config.ext_flags);   /* an unmarked word's low half is not flag data */
  return 1U;
}

void ConfigStore_setCanTermination(uint8_t on) {
  s_config.ext_flags = ConfigExt_setFlag(s_config.ext_flags, CONFIG_EXT_FLAG_CAN_TERM, on ? 1U : 0U);
}

uint8_t ConfigStore_getCanTermination(void) {
  return ConfigExt_getFlag(s_config.ext_flags, CONFIG_EXT_FLAG_CAN_TERM);
}

float ConfigStore_getHostGearRatio(void) {
  return HostUnits_gearFromStored(s_config.host_gear_ratio, s_config.ext_flags);
}

uint8_t ConfigStore_setBusVoltageGain(float gain) {
  if (!(isfinite(gain) && gain >= 0.9f && gain <= 1.1f)) {
    return 0U;
  }
  s_config.bus_voltage_gain = gain;
  return 1U;
}

float ConfigStore_getBusVoltageGain(void) {
  return sanitizeBusGain(s_config.bus_voltage_gain);
}

void ConfigStore_setCalibrationValid(uint8_t valid) {
  s_config.calibration_valid = valid ? 1U : 0U;
}

HAL_StatusTypeDef ConfigStore_save(void) {
  s_config.magic = CONFIG_STORE_MAGIC;
  s_config.struct_version = CONFIG_STORE_VERSION;
  /* *** NEW (2026-09-11, independent verification finding #11, see docs/decisions.md) ***: compute
   * and fill in the CRC over the current in-RAM config BEFORE it gets written to flash below --
   * isConfigDataValid() checks this on every future load. */
  s_config.crc32 = computeConfigCrc(&s_config);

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

  /* *** FIX (2026-09-12, independent verification finding #9, see docs/decisions.md) ***: capture
   * HAL_FLASH_Lock()'s own return value -- previously discarded unconditionally. Only overwrites
   * `status` when the erase/program above already succeeded (HAL_OK), so a real erase/program
   * failure is never masked by a subsequent lock-status check; a lock failure after an otherwise-
   * successful write is rare but worth surfacing (flash left unlocked is itself a fault-adjacent
   * condition) rather than silently discarding it. */
  HAL_StatusTypeDef lock_status = HAL_FLASH_Lock();
  if (status == HAL_OK) {
    status = lock_status;
  }
  if (status == HAL_OK) {
    s_defaulted = 0U;   /* the page now holds a valid record */
    s_ecc_seen = 0U;    /* the erase removed any half-programmed double word */
  }
  return status;
}

void ConfigStore_load(void) {
  loadOrDefault(&s_config);
  applyToSubsystems(&s_config);
}

/* --- CANDispatch hooks (strong overrides of the weak stubs in can_dispatch.c). Both are called
 * only from CANDispatch_serviceFlashRequest(), which is itself only ever called from the main
 * loop (per can_dispatch.h's documented contract) -- never from the FDCAN ISR. --- */

/* *** FIX (2026-09-12, independent verification finding #9, see docs/decisions.md) ***: both hooks
 * below now refuse to touch flash while ModeStateMachine_isEnergized() (PWM live, including
 * MODE_CALIBRATION) and report ERROR_FLASH_FAULT instead. Two independent hazards this closes: (1)
 * ConfigStore_save()'s erase/program stalls ALL code execution for ~22-24.5ms (D-2026-09-07-20,
 * single-bank flash) -- if that happened while a closed-loop mode was actively driving current,
 * the control loop would run open-loop/frozen-output for the entire stall; (2) ConfigStore_load()
 * re-applies pole_pairs/flux_offset_rad/watchdog_timeout_ms LIVE into MotorHAL/ModeStateMachine
 * (applyToSubsystems()) -- doing that while spinning closed-loop would instantaneously change the
 * commutation-angle scaling underneath the running controller, a discontinuity equivalent to an
 * encoder glitch. REJECT (not defer/queue) was chosen as the policy: it's the smallest change (no
 * new pending-state bookkeeping beyond what CANDispatch already does), keeps behavior bounded (no
 * indefinitely-deferred flash request), and is fully discoverable by an existing host mechanism
 * (poll PARAM_ERROR, matches this project's already-adopted passive-fault-reporting model,
 * D-2026-09-10-02) -- the host can simply retry once idle. This does NOT gate ConfigStore_save()/
 * ConfigStore_load() themselves (see ModeStateMachine_isEnergized()'s own doc comment in
 * mode_state_machine.h for why): runCalibrationSequence()'s own end-of-sequence
 * ConfigStore_save() call is unaffected.
 *
 * *** FIX (2026-09-12, independent verification finding #2/SW-024, see docs/decisions.md) ***: the
 * plain `if (ModeStateMachine_isEnergized())` check above was a check-then-act race: both hooks run
 * from the main loop (per this file's own header comment), and nothing prevented a host NMT frame
 * requesting an energized mode from being processed directly in the FDCAN ISR (higher priority,
 * per can_dispatch.h's documented "dispatch runs directly in the FDCAN ISR" contract) in the brief
 * window between this check passing and the flash erase/program actually starting -- letting the
 * controller become energized moments before (or, depending on exact timing, effectively during)
 * an already-committed-to flash operation. Replaced with ModeStateMachine_beginFlashOp()
 * (mode_state_machine.c), which atomically checks-and-reserves under a brief PRIMASK critical
 * section, and closes the race from the other direction too: ModeStateMachine_setMode()'s
 * energizing branches now also refuse entry while a flash op is in progress. */
void CANDispatch_onFlashStoreRequested(void) {
  if (!ModeStateMachine_beginFlashOp()) {
    ModeStateMachine_setErrorBits(ERROR_FLASH_FAULT);
    return;
  }
  if (ConfigStore_save() != HAL_OK) {
    ModeStateMachine_setErrorBits(ERROR_FLASH_FAULT);
  }
  ModeStateMachine_endFlashOp();
}

void CANDispatch_onFlashLoadRequested(void) {
  if (!ModeStateMachine_beginFlashOp()) {
    ModeStateMachine_setErrorBits(ERROR_FLASH_FAULT);
    return;
  }
  ConfigStore_load();
  ModeStateMachine_endFlashOp();
}
