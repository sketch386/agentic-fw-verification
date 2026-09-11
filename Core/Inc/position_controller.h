/*
 * position_controller.h
 *
 * Cascaded position -> velocity -> torque(current) controller, clean-sheet implementation. Struct
 * shape mirrors reference/BHL_Recoil/position_controller.h (adopted per the standing rule -- a
 * proven FOC software-structure pattern, logged in docs/decisions.md), but the control math,
 * multi-turn unwrap, and velocity estimation below are written independently -- BHL's own
 * position_controller.c (the body implementation) was never supplied to this repo, only the
 * header.
 *
 * Runs at a decimated rate relative to the 10kHz current loop (foc_controller.c divides by
 * FOC_POSITION_LOOP_DECIM). firmware_design_kickoff.md Section 4 cites BHL's reference 2kHz
 * position-loop rate as a starting point only, explicitly not guaranteed for this board -- see
 * foc_controller.c's header comment for why the REAL achievable rate here is bounded by this
 * board's AS5600L I2C driver timing (~100kHz I2C1, polling/blocking, not the 2kHz assumption's
 * implicit "encoder data is always fresh" premise), a finding from this pass, not copied from BHL.
 *
 * Multi-turn unwrap: this board's as5600.c driver (unlike BHL's own encoder.c, not supplied to
 * this repo) does not track rotation count -- PositionController_update() does that itself here
 * from the raw [0, 2*pi) mechanical angle MotorHAL_getMechanicalAngleRad() provides (see
 * motor_hal.h for why that accessor was added).
 *
 * Gains: conservative, deliberately non-aggressive placeholders (see position_controller.c) --
 * there is no rotor+load inertia data available for this actuator/application anywhere in this
 * project's docs/, so a real bandwidth-based derivation (the same method used for
 * current_controller.c's gains) is not possible yet. These MUST be bench-tuned; treat as a safe
 * starting point only, not a calibrated result.
 */

#ifndef INC_POSITION_CONTROLLER_H_
#define INC_POSITION_CONTROLLER_H_

#include "stm32g4xx_hal.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
  /* parameters */
  float gear_ratio;              /* output-shaft-to-motor-shaft ratio; see .c for why this
                                     defaults to 1.0 (no gearbox assumed) rather than BHL's
                                     gitbook-cited 15:1 for the MAD M6C12 -- weaker evidence than
                                     the pole-pairs/motor-identity question, not board-confirmed
                                     at all */
  float position_kp;             /* (rad/s) per rad of position error -> velocity_setpoint */
  float velocity_kp;             /* A per (rad/s) of velocity error -> torque(current) setpoint */
  float velocity_ki;             /* A per (rad/s * s) */
  float torque_limit;            /* Nm, clamps torque_setpoint */
  float velocity_limit;          /* rad/s, clamps velocity_setpoint */
  float position_limit_lower;    /* rad, clamps position_target; 0 range (lower==upper) disables */
  float position_limit_upper;
  float position_offset;         /* rad, host-visible zero offset (matches BHL's concept) */
  float torque_constant;         /* Nm/A, see .c for sourcing/caveat */
  float torque_filter_alpha;     /* [0,1] low-pass coefficient on torque_measured */

  /* targets (host/mode inputs) */
  float torque_target;
  float velocity_target;
  float position_target;

  /* measured (updated every decimated tick from the raw mechanical angle) */
  float torque_measured;
  float velocity_measured;
  float position_measured;       /* unwrapped, continuous, motor-shaft-referenced (rad) */

  /* setpoints (cascade outputs) */
  float torque_setpoint;
  float velocity_setpoint;
  float position_setpoint;

  /* internal state */
  float velocity_integrator;
  int32_t n_rotations;
  float prev_mech_angle_rad;     /* [0, 2*pi), for unwrap edge detection */
  uint8_t initialized;           /* guards the first-sample unwrap edge case */
} PositionController;

void PositionController_init(PositionController *pc);

/* Re-syncs setpoints to current measurements and clears integrators -- call on every mode
 * transition into a position/velocity/torque-controlling mode (matches BHL's
 * PositionController_reset() concept: prevents a setpoint jump/torque spike on entry). */
void PositionController_reset(PositionController *pc);

static inline void PositionController_setTorqueTarget(PositionController *pc, float target) {
  pc->torque_target = target;
}
static inline void PositionController_setVelocityTarget(PositionController *pc, float target) {
  pc->velocity_target = target;
}
static inline void PositionController_setPositionTarget(PositionController *pc, float target) {
  pc->position_target = target + pc->position_offset;
}
static inline float PositionController_getPositionMeasured(const PositionController *pc) {
  return pc->position_measured - pc->position_offset;
}

/* mode: one of MSM_Mode's MODE_POSITION/MODE_VELOCITY/MODE_TORQUE (mode_state_machine.h) --
 * passed as a plain uint8_t here to avoid a header dependency loop between this math-layer module
 * and the mode-state-machine module; foc_controller.c does the cast.
 *
 * mech_angle_rad: raw [0, 2*pi) mechanical angle, e.g. MotorHAL_getMechanicalAngleRad().
 * dt_s: actual elapsed time since the previous call (foc_controller.c computes this from its
 * decimation counter and the fixed 10kHz tick period).
 *
 * Unwraps position, estimates velocity, then runs the position->velocity->torque cascade for
 * MODE_POSITION/MODE_VELOCITY, or passes torque_target straight through to torque_setpoint for
 * MODE_TORQUE (matching BHL's documented behavior for that mode). Does NOT compute
 * torque_measured -- foc_controller.c sets that from CurrentController's i_q_measured (needs
 * torque_constant and gear_ratio, which live here; see foc_controller.c for the call order).
 */
void PositionController_update(PositionController *pc, uint8_t mode, float mech_angle_rad,
                                float dt_s);

#ifdef __cplusplus
}
#endif

#endif /* INC_POSITION_CONTROLLER_H_ */
