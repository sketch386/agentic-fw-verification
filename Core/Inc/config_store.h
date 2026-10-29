/*
 * config_store.h
 *
 * Persistent configuration storage backing CANDispatch_onFlashStoreRequested/
 * onFlashLoadRequested (can_dispatch.h), per this session's task brief item 6.
 *
 * Storage location: the last 2KB page (page 63, 0x0801F800-0x0801FFFF) of this MCU's 128KB
 * single-bank flash, address/page choice adopted from reference/BHL_Recoil/motor_controller.h's
 * FLASH_CONFIG_ADDRESS/FLASH_CONFIG_PAGE -- reused as-is because it's a flash-geometry fact (last
 * page of a 128K/64-page single-bank part), not a board-specific computed constant; this board's
 * MCU (STM32G431CBU6) is confirmed to have the identical 128KB/64-page/single-bank geometry BHL's
 * target used (decisions.md D-2026-09-07-20, RM0440 + datasheet Table 46). STM32G431xx_FLASH.ld
 * has been updated to carve this page out of the linker's FLASH region (a separate CONFIG memory
 * region) so ordinary code/rodata/data can never be placed there by the linker.
 *
 * Flash-stall safety: ConfigStore_save() erases + programs flash, which per decisions.md
 * D-2026-09-07-20 (RM0440 Category-2 single-bank behavior, confirmed with real timing numbers)
 * stalls ALL code execution on this MCU for ~22-24.5ms during the page erase -- this function
 * must ONLY ever be called from the main loop (via CANDispatch_serviceFlashRequest(), per
 * can_dispatch.h's documented FUNC_FLASH deferral contract, D-2026-09-07-18), never from an ISR.
 *
 * Field list is a first cut, not exhaustive -- extend ConfigStore_Data as the rest of the
 * controller's persistent state is designed. Notably: bus over/undervoltage thresholds are stored
 * as fields here for future use, but are NOT read/compared/acted on anywhere yet (D-2026-09-10-03
 * is still OPEN -- see bus_voltage.h) -- do not treat their presence in this struct as an implicit
 * threshold decision. The current-limit field is an explicitly-marked conservative PLACEHOLDER
 * per KGR-20260830-01 (motor current rating still unconfirmed org-wide) -- never a final number.
 */

#ifndef INC_CONFIG_STORE_H_
#define INC_CONFIG_STORE_H_

#include <stdint.h>
#include "stm32g4xx_hal.h"

#ifdef __cplusplus
extern "C" {
#endif

#define CONFIG_STORE_FLASH_ADDRESS   0x0801F800UL
#define CONFIG_STORE_FLASH_PAGE      63U
#define CONFIG_STORE_MAGIC           0x4D435347UL   /* ASCII 'MCSG', marks a valid saved config */
/* *** FIX (2026-09-12, independent verification finding #3, see docs/decisions.md) ***: bumped
 * 1 -> 2 for the new calibration_valid/reserved1 fields below. A v1 record on flash (from before
 * this fix) will now fail isConfigDataValid()'s version check and fall back to safe defaults --
 * intentional and safe: this firmware version cannot tell a v1 record's persisted flux_offset/
 * pole_pairs apart from "never calibrated" without the new field, so it must NOT trust it for the
 * readiness gate's purposes. Net effect: any unit that had already calibrated-and-saved under the
 * old firmware needs to run calibration once more after this update before a closed-loop mode
 * will be accepted again -- a one-time, expected consequence, not a bug. */
#define CONFIG_STORE_VERSION         2U

/* Struct size MUST stay a multiple of 8 bytes (STM32G4 flash is programmed in 64-bit
 * double-words) -- currently 40 bytes (5 double-words). Add to `reserved` (or grow it) to keep
 * this true if new fields are added; a static_assert-style check isn't used here to avoid
 * depending on a newer C standard feature than this project's C11 setting guarantees, but the
 * comment above should not be treated as optional.
 *
 * *** FIX (2026-09-11, independent verification finding #11, see docs/decisions.md) ***: the
 * former `reserved0` padding field is now `crc32`, a CRC32 (IEEE 802.3 polynomial) computed over
 * every field below it (device_id through current_limit_placeholder_mA), checked alongside
 * magic/struct_version on load (see config_store.c's isConfigDataValid()). Previously the only
 * validity check was magic+struct_version, which cannot detect a TORN WRITE: ConfigStore_save()
 * erases the page (all bits -> 1) then programs 5 double-words sequentially in declaration order;
 * a power loss after the first double-word (magic+struct_version) completes but before a later one
 * (e.g. pole_pairs+flux_offset_rad) leaves magic/version reading as valid while pole_pairs reads
 * back as 0xFFFFFFFF (4294967295) and flux_offset_rad as a NaN bit pattern -- both of which
 * applyToSubsystems() applied directly with no check, corrupting theta_e's pole-pair scaling and
 * propagating NaN through all downstream FOC math. A CRC over the whole payload catches this: a
 * partially-programmed record (leftover 0xFFFFFFFF words) fails the CRC and falls back to
 * defaults instead of being trusted. Struct size unchanged (still 40 bytes / 5 double-words) --
 * this repurposes existing padding rather than growing the struct. */
typedef struct {
  uint32_t magic;                          /* CONFIG_STORE_MAGIC if this is a valid saved config */
  uint32_t struct_version;                 /* CONFIG_STORE_VERSION */
  uint32_t device_id;                      /* PARAM_DEVICE_ID, DEVICE_CAN_ID convention [1,63] */
  uint32_t watchdog_timeout_ms;            /* PARAM_WATCHDOG_TIMEOUT-equivalent */
  /* These two words were the unused bus_under/overvoltage_threshold_v placeholders (always written as 0.0f; the
   * policy that replaced them uses compiled constants, D-FW-2026-10-09-21). Reused 2026-10-10 (D-FW-2026-10-10-05)
   * without changing the record size or version, so a stored calibration is not lost:
   *   host_gear_ratio: signed rotor-turns per output-turn for the host interface, see host_units.h.
   *   ext_flags: high half 0x4745 marker + low-half flags. A record from before this change holds 0.0f here (no
   *   marker), which reads as gear ratio 1.0, so old records behave exactly as before. */
  float    host_gear_ratio;
  uint32_t ext_flags;
  uint32_t pole_pairs;                     /* motor-profile value, Motor Controls Engineer's to set */
  float    flux_offset_rad;                /* calibration output, Motor Controls Engineer's to set */
  uint32_t current_limit_placeholder_mA;   /* CONSERVATIVE PLACEHOLDER ONLY, KGR-20260830-01 OPEN.
                                               NOT a final current-loop limit -- see motor_hal.h. */
  /* *** NEW (2026-09-12, independent verification finding #3, see docs/decisions.md) ***: 0 or 1,
   * true only once a full calibration sequence has completed successfully and persisted a real
   * flux_offset/pole_pairs pair here (set by foc_controller.c's runCalibrationSequence(), just
   * before ConfigStore_save()) -- see ConfigStore_isCalibrationValid()/setCalibrationValid() and
   * mode_state_machine.c's readiness gate, which refuses entry into a closed-loop/override mode
   * while this is 0. Distinct from "pole_pairs/flux_offset_rad happen to hold non-default values":
   * flux_offset_rad's uncalibrated default is 0.0, which a real calibration could also coincidentally
   * produce, so the value alone can't distinguish "calibrated" from "never calibrated" -- this flag
   * is the explicit signal. */
  uint32_t calibration_valid;
  /* Per-board bus-voltage gain (one-point calibration: DMM volts / raw ADC volts), library
   * D-KB-2026-10-02-02. This was `uint32_t reserved1` (always written as 0), so records saved before this
   * change read back as 0.0f, which ConfigStore_getBusVoltageGain() treats as "uncalibrated" = 1.0. Stored
   * values outside [0.9, 1.1] or non-finite are ignored the same way. Struct size and version unchanged. */
  float    bus_voltage_gain;
  uint32_t crc32;                          /* IEEE 802.3 CRC32 over device_id..bus_voltage_gain -- see
                                               config_store.c's isConfigDataValid(). Was `reserved0`
                                               pre-2026-09-11; struct grew by 8 bytes on 2026-09-12
                                               (CONFIG_STORE_VERSION 1 -> 2) to add calibration_valid. */
} ConfigStore_Data;

/* Loads from flash if a valid (magic+version match) record is found, else fills in conservative
 * defaults (see config_store.c). Applies the loaded/default values to the other modules that own
 * them (ModeStateMachine's watchdog timeout, MotorHAL's pole_pairs/flux_offset). Call once at
 * startup, after ModeStateMachine_init() and MotorHAL_init(). */
void ConfigStore_init(void);

/* 0 = a valid flash record is in use. 1 = the last ConfigStore_init()/ConfigStore_load() found no valid flash record (erased page, torn store, bad CRC) and the defaults are in use: gear ratio 1.0,
 * bus gain 1.0, calibration invalid (closed-loop modes refuse entry). 2 = as 1, and reading the page raised an uncorrectable flash ECC error (a store interrupted while a double word was
 * being programmed, D-FW-2026-10-29-01). Cleared by a successful load of a valid record or a successful save (the erase removes the ECC fault). SDO 0x24C. */
uint8_t ConfigStore_wasDefaulted(void);

/* Uncorrectable flash ECC error handling (D-FW-2026-10-29-01). An interrupted store can leave a half-programmed double word in the config page; reading it raises an NMI (FLASH_ECCR.ECCD).
 * NMI_Handler asks whether the failing address (0x08000000 | ECCR.ADDR_ECC) is inside the config page and, if so, records the event and returns instead of halting, so the boot
 * continues with the defaults. Any other NMI keeps the old behavior (outputs off, halt). */
uint8_t ConfigStore_isConfigFlashAddress(uint32_t address);   /* either config page */
void ConfigStore_noteEccError(uint32_t address);

/* Two-page record (D-FW-2026-10-30-04), SDO 0x250: bits 0..23 sequence of the record in use (0 = legacy single-page record), bit 24 = slot 1 (page 62) in use, bit 25 = no valid record,
 * bits 28 and 29 = an ECC error was read in slot 0 / slot 1 during the last load. */
uint32_t ConfigStore_getSlotInfo(void);

/* Read-only access to the live in-RAM config (already loaded/defaulted by ConfigStore_init()).
 * Safe to read from anywhere; not safe to write through this pointer without going through
 * ConfigStore_save() afterward if persistence is desired. */
const ConfigStore_Data *ConfigStore_getData(void);

/* Direct field setters -- update the in-RAM copy only, do NOT touch flash. Call ConfigStore_save()
 * afterward to persist. */
void ConfigStore_setDeviceId(uint32_t device_id);
void ConfigStore_setWatchdogTimeoutMs(uint32_t timeout_ms);
void ConfigStore_setPolePairs(uint32_t pole_pairs);
void ConfigStore_setFluxOffsetRad(float flux_offset_rad);
/* Bus-voltage gain: accepted only in [0.9, 1.1] (returns 0 and changes nothing otherwise). The getter returns
 * 1.0 for an unset or invalid stored value. RAM only until ConfigStore_save(). */
uint8_t ConfigStore_setBusVoltageGain(float gain);
float ConfigStore_getBusVoltageGain(void);
/* Host gear ratio (signed, 0.1 <= |g| <= 1000; returns 0 and changes nothing otherwise). The getter returns 1.0
 * when no valid value is stored (old record, bad value). RAM only until ConfigStore_save(). */
uint8_t ConfigStore_setHostGearRatio(float gear_ratio);
float ConfigStore_getHostGearRatio(void);
/* CAN termination switch (PC14) flag, D-KB-2026-10-10-08 item 2: 0 = off (unterminated, the default and the
 * fallback for an old, unmarked or corrupt record), 1 = on. RAM only until ConfigStore_save(). */
void ConfigStore_setCanTermination(uint8_t on);
uint8_t ConfigStore_getCanTermination(void);

/* *** NEW (2026-09-12, independent verification finding #3, see docs/decisions.md) ***: read/write
 * the in-RAM calibration_valid flag. Set by foc_controller.c's runCalibrationSequence() on a
 * successful sequence, just before ConfigStore_save(); read by mode_state_machine.c's readiness
 * gate. */
uint8_t ConfigStore_isCalibrationValid(void);
void ConfigStore_setCalibrationValid(uint8_t valid);

/* Erases CONFIG_STORE_FLASH_PAGE and programs the current in-RAM config to it. Blocking,
 * ~22-24.5ms (page erase) + ~84us x 5 double-words (program) -- MAIN LOOP ONLY, see file header. */
HAL_StatusTypeDef ConfigStore_save(void);

/* Re-reads from flash into the in-RAM config (same load-or-default logic as ConfigStore_init())
 * and re-applies to the other modules. Main loop only (matches CANDispatch's FUNC_FLASH-load
 * contract, though a plain flash read itself doesn't stall the bus the way an erase does). */
void ConfigStore_load(void);

#ifdef __cplusplus
}
#endif

#endif /* INC_CONFIG_STORE_H_ */
