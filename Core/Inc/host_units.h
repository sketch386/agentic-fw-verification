/*
 * host_units.h
 *
 * Host-interface unit scaling (library D-KB-2026-10-10-08 item 1, fw D-FW-2026-10-10-05): the host
 * talks OUTPUT-shaft units (position rad, velocity rad/s, torque Nm at the output), the control loops
 * stay in ROTOR units exactly as tuned. `gear_ratio` is rotor turns per output turn, signed: a negative
 * value makes the output turn the opposite way to the rotor. 1.0 (the default) leaves every host value
 * equal to its rotor value, i.e. the behavior before this module existed.
 *
 *   rotor_position = gear x host_position      host_position = rotor_position / gear
 *   rotor_velocity = gear x host_velocity      host_velocity = rotor_velocity / gear
 *   rotor_torque   = host_torque / gear        host_torque   = rotor_torque x gear   (ideal gearbox, no efficiency)
 *
 * Header-only and HAL-free so the same code is compiled into the firmware and into tests/test_pure_logic.c.
 */
#ifndef INC_HOST_UNITS_H_
#define INC_HOST_UNITS_H_

#include <math.h>
#include <stdint.h>
#include "config_ext.h"

#define HOST_GEAR_RATIO_MIN_ABS  0.1f
#define HOST_GEAR_RATIO_MAX_ABS  1000.0f

/* The stored ratio is trusted only when the config record's `ext_flags` word carries the marker (config_ext.h):
 * records written before the field existed hold the unused 0.0f placeholder there. */
#define HOST_UNITS_EXT_MARKER_MASK  CONFIG_EXT_MARKER_MASK
#define HOST_UNITS_EXT_MARKER       CONFIG_EXT_MARKER
#define HOST_UNITS_EXT_FLAG_CAN_TERM CONFIG_EXT_FLAG_CAN_TERM

static inline uint8_t HostUnits_isValidGearRatio(float g) {
  return (isfinite(g) && fabsf(g) >= HOST_GEAR_RATIO_MIN_ABS && fabsf(g) <= HOST_GEAR_RATIO_MAX_ABS) ? 1U : 0U;
}

/* Gear ratio to use for a stored (value, ext_flags) pair: 1.0 unless the marker is present and the value valid. */
static inline float HostUnits_gearFromStored(float stored, uint32_t ext_flags) {
  if ((ext_flags & HOST_UNITS_EXT_MARKER_MASK) != HOST_UNITS_EXT_MARKER) {
    return 1.0f;
  }
  return HostUnits_isValidGearRatio(stored) ? stored : 1.0f;
}

static inline float HostUnits_positionToRotor(float gear, float host)   { return host * gear; }
static inline float HostUnits_positionToHost(float gear, float rotor)   { return rotor / gear; }
static inline float HostUnits_velocityToRotor(float gear, float host)   { return host * gear; }
static inline float HostUnits_velocityToHost(float gear, float rotor)   { return rotor / gear; }
static inline float HostUnits_torqueToRotor(float gear, float host)     { return host / gear; }
static inline float HostUnits_torqueToHost(float gear, float rotor)     { return rotor * gear; }

#endif /* INC_HOST_UNITS_H_ */
