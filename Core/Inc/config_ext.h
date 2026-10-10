/*
 * config_ext.h
 *
 * The config record's `ext_flags` word (D-FW-2026-10-10-05/-06): high half = marker 0x4745 ('GE'), low half =
 * flags. The word reused one of the old unused bus-threshold placeholders, which every record written before
 * 2026-10-10 holds as 0.0f (or, in principle, any float), so the flags are trusted ONLY when the marker is
 * present. A record without the marker reads as all flags clear. Header-only and HAL-free so tests can include it.
 */
#ifndef INC_CONFIG_EXT_H_
#define INC_CONFIG_EXT_H_

#include <stdint.h>

#define CONFIG_EXT_MARKER_MASK     0xFFFF0000UL
#define CONFIG_EXT_MARKER          0x47450000UL   /* 'GE' */
#define CONFIG_EXT_FLAG_CAN_TERM   0x0001UL       /* CAN termination switch on (PC14 high); default off */
#define CONFIG_EXT_FLAGS_MASK      0x0000FFFFUL

static inline uint8_t ConfigExt_hasMarker(uint32_t ext) {
  return ((ext & CONFIG_EXT_MARKER_MASK) == CONFIG_EXT_MARKER) ? 1U : 0U;
}

/* Flag value: 0 unless the marker is present and the bit set. */
static inline uint8_t ConfigExt_getFlag(uint32_t ext, uint32_t flag) {
  return (ConfigExt_hasMarker(ext) && (ext & flag) != 0U) ? 1U : 0U;
}

/* Returns the word with the marker present and `flag` set or cleared. A word without the marker has its low
 * half cleared first (it is not flag data), so a stale placeholder can never turn a flag on. */
static inline uint32_t ConfigExt_setFlag(uint32_t ext, uint32_t flag, uint8_t on) {
  uint32_t flags = ConfigExt_hasMarker(ext) ? (ext & CONFIG_EXT_FLAGS_MASK) : 0UL;
  flags = on ? (flags | flag) : (flags & ~flag);
  return CONFIG_EXT_MARKER | (flags & CONFIG_EXT_FLAGS_MASK);
}

/* Normalizes the word (marker present, flags kept only if they were valid) without changing any flag: used when
 * another field stored next to it is written. */
static inline uint32_t ConfigExt_withMarker(uint32_t ext) {
  return CONFIG_EXT_MARKER | (ConfigExt_hasMarker(ext) ? (ext & CONFIG_EXT_FLAGS_MASK) : 0UL);
}

#endif /* INC_CONFIG_EXT_H_ */
