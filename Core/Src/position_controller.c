/*
 * position_controller.c
 *
 * See position_controller.h for full context/citations.
 *
 * Mode values duplicated here (not #include "mode_state_machine.h") to avoid a header dependency
 * loop between this math-layer module and the mode-state-machine module -- values match
 * mode_state_machine.h's MSM_Mode exactly (itself adopted verbatim from
 * reference/BHL_Recoil/motor_controller_conf.h per docs/decisions.md D-2026-09-10-06, since those
 * values travel over the wire in NMT frames).
 */

#include "position_controller.h"
#include "foc_math.h"

#define PC_MODE_TORQUE     0x11U
#define PC_MODE_VELOCITY   0x12U
#define PC_MODE_POSITION   0x13U

/* --------------------------------------------------------------------------------------------
 * Gains and physical constants -- conservative first-cut placeholders, see position_controller.h.
 *
 * torque_constant (Nm/A): reference/BHL_Recoil/motor_profiles.h, MOTORPROFILE_MAD_M6C12_150KV,
 *   MOTOR_TORQUE_CONSTANT = 0.08958. Same "sourced but unconfirmed motor identity" caveat as
 *   current_controller.c's R/L values and this session's pole-pairs decision (docs/decisions.md).
 *
 * gear_ratio = 1.0: deliberately NOT BHL's gitbook-cited 15:1 for the MAD M6C12 gearbox variant.
 *   Unlike pole-pairs/torque-constant/R/L (which only depend on "which motor," a question with at
 *   least CKE-sourced evidence per docs/decisions.md), whether THIS board's assembly has a
 *   gearbox between the encoder and the output shaft at all is not discussed anywhere in this
 *   project's docs/ -- could be a bare motor with a directly-coupled encoder, or a geared
 *   actuator. Defaulting to 1.0 (encoder reads the motor shaft 1:1) is the responsible choice
 *   given zero board-level evidence either way; do not change to 15 without an actual mechanical
 *   confirmation for this specific assembly (a gearbox selection is explicitly out of this role's
 *   mandate per CLAUDE.md, but reflecting a wrong ratio in software would silently corrupt every
 *   position/velocity/torque unit conversion, so the safe default matters here).
 *
 * position_kp, velocity_kp/ki, torque_limit, velocity_limit: no rotor+load inertia data exists
 * anywhere in this project to derive real bandwidth-based gains (the method used for
 * current_controller.c). These are deliberately slow/non-aggressive starting values intended to
 * be stable-but-sluggish on first bench power-up, NOT tuned for performance. Bench tuning
 * required before any real use.
 * -------------------------------------------------------------------------------------------- */
/* Torque constant: MEASURED on this motor (MAD 5010 110KV in the BHL gearbox), D-FW-2026-10-01-01:
 * q-axis voltage vs speed at id = 0 with the encoder lead trimmed so vd = 0 gave flux linkage 3.895 mWb
 * (14 pole pairs), Kt = 1.5 x 14 x 3.895 mWb = 0.0818 Nm/A per ampere of q-axis (amplitude-invariant)
 * current, which is this firmware's iq convention. Agrees with 60/(2 pi x 99.4 RPM/V) x sqrt(3)/2 = 0.083.
 * BHL's published 0.1176 for this motor is a different current convention and is not used. */
#define POSITION_CONTROLLER_TORQUE_CONSTANT_NM_PER_A   0.082f
#define POSITION_CONTROLLER_GEAR_RATIO_DEFAULT          1.0f
#define POSITION_CONTROLLER_POSITION_KP_DEFAULT         10.0f    /* (rad/s)/rad; 0.5 rad step: kp 5 about 1 s and stuck 0.1 rad short, 10 gives 295 ms with no overshoot, 20 overshoots 8%, 40 overshoots 62% (D-FW-2026-10-01-01) */
/* Velocity PI (Nm per rad/s, Nm per rad/s*s), D-FW-2026-10-01-01: rotor inertia identified at about 6e-5
 * kg m^2 (constant-current acceleration runs), Coulomb friction about 0.012 Nm. Step 0 -> 30 rad/s: 0.006 /
 * 0.03 gives 90% in 31 ms, 5% overshoot and no steady-state error; the earlier 0.008 / 0.0008 never settled
 * (7.5% low), 0.004 / 0.02 is slower (63 ms) and 0.012 is unstable (crossover too high for the loop delay). */
#define POSITION_CONTROLLER_VELOCITY_KP_DEFAULT         0.006f
#define POSITION_CONTROLLER_VELOCITY_KI_DEFAULT         0.03f
#define POSITION_CONTROLLER_TORQUE_LIMIT_DEFAULT_NM     0.4f     /* conservative; ~i_limit*Kt */
#define POSITION_CONTROLLER_VELOCITY_LIMIT_DEFAULT      100.0f   /* rad/s rotor side; Owner 2026-10-09, D-FW-2026-10-09-33 */
#define POSITION_CONTROLLER_FRICTION_FF_DEFAULT_NM     0.02f  /* Nm: measured steady torque at constant speed, about 0.021 Nm (D-FW-2026-10-01-01) */
#define POSITION_CONTROLLER_VELOCITY_ACCEL_LIMIT_DEFAULT 100.0f  /* rad/s^2 at the rotor (gear ratio 1): 0 to 60 rad/s in 0.6 s */
#define POSITION_CONTROLLER_BRAKE_MARGIN                0.8f     /* fraction of the accel limit used for the stopping profile */
#define POSITION_CONTROLLER_TORQUE_FILTER_ALPHA_DEFAULT 0.2f
#define POSITION_CONTROLLER_VELOCITY_WINDOW             4U       /* samples; must match the array size in position_controller.h */

void PositionController_init(PositionController *pc) {
  pc->gear_ratio = POSITION_CONTROLLER_GEAR_RATIO_DEFAULT;
  pc->position_kp = POSITION_CONTROLLER_POSITION_KP_DEFAULT;
  pc->velocity_kp = POSITION_CONTROLLER_VELOCITY_KP_DEFAULT;
  pc->velocity_ki = POSITION_CONTROLLER_VELOCITY_KI_DEFAULT;
  pc->torque_limit = POSITION_CONTROLLER_TORQUE_LIMIT_DEFAULT_NM;
  pc->velocity_limit = POSITION_CONTROLLER_VELOCITY_LIMIT_DEFAULT;
  pc->velocity_accel_limit = POSITION_CONTROLLER_VELOCITY_ACCEL_LIMIT_DEFAULT;
  pc->friction_ff_nm = POSITION_CONTROLLER_FRICTION_FF_DEFAULT_NM;
  pc->position_limit_lower = 0.f;
  pc->position_limit_upper = 0.f;   /* lower==upper -> limiting disabled, matches BHL's convention */
  pc->position_offset = 0.f;
  pc->torque_constant = POSITION_CONTROLLER_TORQUE_CONSTANT_NM_PER_A;
  pc->torque_filter_alpha = POSITION_CONTROLLER_TORQUE_FILTER_ALPHA_DEFAULT;

  pc->torque_target = 0.f;
  pc->velocity_target = 0.f;
  pc->position_target = 0.f;

  pc->torque_measured = 0.f;
  pc->velocity_measured = 0.f;
  pc->position_measured = 0.f;
  pc->position_measured_reported = 0.f;

  pc->torque_setpoint = 0.f;
  pc->velocity_setpoint = 0.f;
  pc->position_setpoint = 0.f;

  pc->velocity_integrator = 0.f;
  pc->torque_limiting = 0;
  pc->vel_win_n = 0U;
  pc->vel_win_idx = 0U;
  for (uint8_t i = 0U; i < POSITION_CONTROLLER_VELOCITY_WINDOW; i++) {
    pc->vel_win_dpos[i] = 0.f;
    pc->vel_win_dt[i] = 0.f;
  }
  pc->n_rotations = 0;
  pc->prev_mech_angle_rad = 0.f;
  pc->initialized = 0U;
  pc->velocity_valid = 0U;
}

void PositionController_reset(PositionController *pc) {
  pc->position_setpoint = pc->position_measured;
  pc->velocity_setpoint = pc->velocity_measured;
  pc->velocity_integrator = 0.f;
  pc->torque_limiting = 0;
  pc->torque_setpoint = 0.f;
  pc->torque_target = 0.f;
  pc->velocity_target = 0.f;
  pc->position_target = pc->position_measured;
  /* *** NOTE (2026-09-12, independent verification finding SW-040, see docs/decisions.md) ***:
   * deliberately does NOT touch velocity_valid -- this function resyncs SETPOINTS to current
   * MEASUREMENTS (preventing a setpoint-jump/torque-spike on mode entry), it does not assert
   * anything new about whether velocity_measured itself is currently trustworthy. That is
   * PositionController_update()'s own concern (see velocity_valid's doc comment,
   * position_controller.h): if a real second post-gap sample already made it true, an ordinary mode
   * switch should not need to re-earn that; if it's still false (e.g. right at boot, before any
   * decimated update has ever run), leaving it false correctly keeps output suppressed until one
   * does, rather than this function silently vouching for a measurement it never actually took. */
}

static float clampRange(float value, float lo, float hi) {
  /* lo==hi is this module's "limiting disabled" convention (matches BHL's position-limit
   * semantics: a zero-width range means no clamp, not a zero-width allowed range). */
  if (lo == hi) {
    return value;
  }
  return FOC_clampf(value, lo, hi);
}

/* Moves velocity_setpoint toward `wanted` by at most velocity_accel_limit * dt_s (0 = no limit). On a
 * reseed/gap call (dt_s <= 1e-6) the setpoint is held, matching the rest of this function's
 * zero-order-hold convention; the cascade below is skipped for that call anyway. */
static void slewVelocitySetpoint(PositionController *pc, float wanted, float dt_s) {
  if (pc->velocity_accel_limit <= 0.f) {
    pc->velocity_setpoint = wanted;
    return;
  }
  if (dt_s <= 1e-6f) {
    return;
  }
  float max_step = pc->velocity_accel_limit * dt_s;
  pc->velocity_setpoint += FOC_clampf(wanted - pc->velocity_setpoint, -max_step, max_step);
}

void PositionController_update(PositionController *pc, uint8_t mode, float mech_angle_rad,
                                float dt_s) {
  /* --- Multi-turn unwrap --- */
  if (!pc->initialized) {
    pc->prev_mech_angle_rad = mech_angle_rad;
    pc->initialized = 1U;
  }
  float delta = mech_angle_rad - pc->prev_mech_angle_rad;
  /* Per-sample angle step with the wrap removed. The velocity window below is fed with THIS, not with the
   * difference of two unwrapped positions: the unwrapped position grows without bound and a float loses
   * its resolution (0.0078 rad above 65,536 rad, 0.125 rad above about 1e6 rad), which broke velocity
   * control after roughly 100 h of one-way rotation in a bench test (D-FW-2026-10-01-01). */
  float step = delta;
  if (delta > FOC_PI_F) {
    pc->n_rotations -= 1;
    step -= FOC_TWO_PI_F;
  } else if (delta < -FOC_PI_F) {
    pc->n_rotations += 1;
    step += FOC_TWO_PI_F;
  }
  pc->prev_mech_angle_rad = mech_angle_rad;

  float unwrapped = (float)pc->n_rotations * FOC_TWO_PI_F + mech_angle_rad;
  float new_position_measured = unwrapped / pc->gear_ratio;

  /* --- Velocity estimate: simple finite difference over the actual elapsed dt, no additional
   * filtering here (foc_controller.c's decimation period is itself already a form of
   * low-pass-by-subsampling). Flagged in position_controller.h: real freshness is bounded by
   * this board's AS5600L I2C polling rate, not the nominal decimation label -- a known,
   * documented limitation, not silently hidden. --- */
  /* *** FIX (2026-09-12, independent verification finding "encoder recovery avoids the false delta
   * but resumes control using stale velocity and integrators"/SW-040, see docs/decisions.md) ***:
   * dt_s <= 1e-6f (the very first sample ever, or a post-encoder-gap reseed -- see
   * foc_controller.c) already correctly skipped computing a new velocity_measured (SW-035), but
   * left the OLD value in place with nothing marking it stale -- the cascade below then used it
   * immediately as though it were current. velocity_valid now tracks exactly that: true only right
   * after a REAL finite-difference computation, false on every dt_s<=1e-6f call. */
  if (dt_s > 1e-6f) {
    /* Windowed estimate: total position change over total elapsed time across the last
     * POSITION_CONTROLLER_VELOCITY_WINDOW samples (fewer right after a reseed). */
    pc->vel_win_dpos[pc->vel_win_idx] = step / pc->gear_ratio;
    pc->vel_win_dt[pc->vel_win_idx] = dt_s;
    pc->vel_win_idx = (uint8_t)((pc->vel_win_idx + 1U) % POSITION_CONTROLLER_VELOCITY_WINDOW);
    if (pc->vel_win_n < POSITION_CONTROLLER_VELOCITY_WINDOW) {
      pc->vel_win_n++;
    }
    float sum_dpos = 0.f, sum_dt = 0.f;
    for (uint8_t i = 0U; i < pc->vel_win_n; i++) {
      sum_dpos += pc->vel_win_dpos[i];
      sum_dt += pc->vel_win_dt[i];
    }
    pc->velocity_measured = sum_dpos / sum_dt;
    pc->velocity_valid = 1U;
  } else {
    pc->velocity_valid = 0U;
    pc->vel_win_n = 0U;   /* a reseed/gap breaks adjacency: restart the window */
    pc->vel_win_idx = 0U;
  }
  pc->position_measured = new_position_measured;
  /* See position_controller.h's doc comment on position_measured_reported: kept in sync here so
   * FocController_getPositionMeasuredPtr()'s raw-pointer CAN telemetry read reflects the same
   * host-facing (offset-subtracted) unit frame PositionController_setPositionTarget() converts
   * into on the way in. */
  pc->position_measured_reported = new_position_measured - pc->position_offset;

  if (mode == PC_MODE_POSITION) {
    pc->position_setpoint = clampRange(pc->position_target,
                                        pc->position_limit_lower, pc->position_limit_upper);
    float position_error = pc->position_setpoint - pc->position_measured;
    float wanted = pc->position_kp * position_error;
    /* Braking-aware demand (D-FW-2026-10-09-34): the linear law alone asks for a deceleration of
     * kp x speed, and with velocity_accel_limit slewing the setpoint a large move overshot (15 rad
     * step: 6.3 rad, one rotor revolution). Cap the demand at the speed from which the accel limit
     * can still stop inside the remaining error, with 20% margin for the velocity loop lag. */
    if (pc->velocity_accel_limit > 0.f) {
      float v_brake = sqrtf(2.f * POSITION_CONTROLLER_BRAKE_MARGIN * pc->velocity_accel_limit
                            * fabsf(position_error));
      wanted = FOC_clampf(wanted, -v_brake, v_brake);
    }
    slewVelocitySetpoint(pc, FOC_clampf(wanted, -pc->velocity_limit, pc->velocity_limit), dt_s);
  } else if (mode == PC_MODE_VELOCITY) {
    slewVelocitySetpoint(pc, FOC_clampf(pc->velocity_target,
                                         -pc->velocity_limit, pc->velocity_limit), dt_s);
  }

  /* *** FIX (2026-09-12, independent verification finding "encoder recovery avoids the false delta
   * but resumes control using stale velocity and integrators"/SW-040, see docs/decisions.md) ***:
   * added `&& pc->velocity_valid`. Previously this ran unconditionally for these two modes even on
   * a dt_s==0 call, computing velocity_error/torque_setpoint (and accumulating into
   * velocity_integrator) from whatever velocity_measured happened to be left over from before a
   * gap -- e.g. a genuine 20 rad/s right before an encoder dropout, still 20 rad/s (not zero, not
   * garbage -- just STALE) the instant the encoder recovers, immediately fed into a torque
   * computation as if it were a fresh measurement. Skipping this entire block while velocity_valid
   * is false freezes torque_setpoint (and velocity_integrator, since its own update is inside this
   * same block) at their last values instead -- the same zero-order-hold convention already used
   * for every other kind of stale feedback in this codebase, not a synthetic "assume zero velocity"
   * substitution the reviewer's recommendation specifically warned against. */
  if ((mode == PC_MODE_POSITION || mode == PC_MODE_VELOCITY) && pc->velocity_valid) {
    float velocity_error = pc->velocity_setpoint - pc->velocity_measured;
    /* Coulomb friction feedforward, linear through zero over +/-1 rad/s of setpoint so it cannot chatter. */
    float friction_ff = pc->friction_ff_nm * FOC_clampf(pc->velocity_setpoint, -1.f, 1.f);
    float torque_unclamped = pc->velocity_kp * velocity_error + pc->velocity_integrator + friction_ff;
    uint8_t saturated = (torque_unclamped > pc->torque_limit) || (torque_unclamped < -pc->torque_limit);
    /* *** FIX (2026-09-11, code-review finding #4/5, see docs/decisions.md) *** -- same
     * duplicated-pattern bug as current_controller.c's CurrentController_update(): gate on whether
     * the error would push the UNCLAMPED output further into saturation (velocity_error *
     * torque_unclamped > 0), not on the error's sign vs. the integrator's own stored sign. See
     * current_controller.c for the full failure-mode explanation; identical fix applied here. */
    uint8_t pushes_further_into_saturation = saturated && (velocity_error * torque_unclamped > 0.f);
    if (!pushes_further_into_saturation) {
      pc->velocity_integrator += pc->velocity_ki * velocity_error * dt_s;
    }
    float torque = pc->velocity_kp * velocity_error + pc->velocity_integrator + friction_ff;
    pc->torque_setpoint = FOC_clampf(torque, -pc->torque_limit, pc->torque_limit);
  } else if (mode == PC_MODE_TORQUE) {
    /* User sets torque_target directly; no cascade. Matches BHL's documented behavior for
     * MODE_TORQUE (position_controller.h's own doc comment). */
    float tq = FOC_clampf(pc->torque_target, -pc->torque_limit, pc->torque_limit);
    /* Speed limiter (D-FW-2026-10-09-34): with the load gone a torque command accelerates the rotor
     * until the overspeed trip (bench: 40 to 80 ms at 0.1 to 0.2 Nm) and the joint goes limp. Once the
     * speed is at the velocity limit and the torque still pushes further, hold the limit with the same
     * velocity PI as the velocity mode, started from the friction torque. The torque never
     * exceeds the command in the direction of motion, so a lighter command or a reversal ends it. */
    float v = pc->velocity_measured;
    float vlim = pc->velocity_limit;
    /* torque_limiting holds the direction (+1/-1) being limited, 0 = off. It latches: encoder velocity
     * noise (+-10 rad/s) around the limit must not end it and re-enter at the commanded torque. */
    if (pc->velocity_valid && vlim > 0.f) {
      if (pc->torque_limiting == 0 && fabsf(v) >= vlim && tq * v > 0.f) {
        pc->torque_limiting = (v > 0.f) ? 1 : -1;
        /* Start from the friction torque, not the command: entering at the commanded torque keeps
         * accelerating while the integrator unwinds (bench: 146 rad/s peak at 0.2 Nm, 150 trips). */
        pc->velocity_integrator = (float)pc->torque_limiting * pc->friction_ff_nm;
      } else if (pc->torque_limiting != 0) {
        float s = (float)pc->torque_limiting;
        if (tq * s <= 0.f || s * v < 0.5f * vlim) {
          pc->torque_limiting = 0;
        } else {
          pc->velocity_integrator = FOC_clampf(
              pc->velocity_integrator + pc->velocity_ki * (s * vlim - v) * dt_s,
              -pc->torque_limit, pc->torque_limit);
        }
      }
      if (pc->torque_limiting != 0) {
        float s = (float)pc->torque_limiting;
        float pi = FOC_clampf(pc->velocity_kp * (s * vlim - v) + pc->velocity_integrator,
                              -pc->torque_limit, pc->torque_limit);
        if (s * pi >= s * tq) {
          pc->torque_limiting = 0;     /* the PI no longer binds: back to the plain command */
        } else {
          tq = pi;
        }
      }
    } else {
      pc->torque_limiting = 0;
    }
    pc->torque_setpoint = tq;
  }
}
