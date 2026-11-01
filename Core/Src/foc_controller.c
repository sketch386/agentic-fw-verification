/*
 * foc_controller.c
 *
 * See foc_controller.h for full context/citations.
 */

#include "foc_controller.h"
#include "foc_math.h"
#include "current_controller.h"
#include "position_controller.h"
#include "motor_hal.h"
#include "mode_state_machine.h"
#include "config_store.h"
#include "can_dispatch.h"
#include "host_units.h"
#include <math.h>

/* --------------------------------------------------------------------------------------------
 * Timing constants
 * -------------------------------------------------------------------------------------------- */
#define FOC_COMMUTATION_FREQ_HZ    10000.f
#define FOC_DT_S                   (1.f / FOC_COMMUTATION_FREQ_HZ)
#define FOC_POSITION_LOOP_DECIM    5U       /* nominal 2kHz label -- see foc_controller.h caveat */

/* *** MOVED (2026-09-13, independent verification finding "controller voltage limit does not
 * account for the final duty clamp"/SW-047, see docs/decisions.md) ***: FOC_DUTY_MIN_F/
 * FOC_DUTY_MAX_F (the bootstrap/low-side-sampling duty clamp) now live in foc_math.h, alongside
 * the new FOC_REALIZABLE_VOLTAGE_FRACTION_F this fix introduces -- current_controller.c needs the
 * same duty-range values to keep its own v_limit consistent with the clamp applyPhaseVoltages()
 * below actually enforces. See foc_math.h for the full rationale. */

/* Phase-order placeholder, mirrors reference/BHL_Recoil's MOTOR_PHASE_ORDER concept. Default +1
 * (identity -- no A/C swap), matching current_sense.c's and motor_hal.c's own already-identity,
 * NOT-VERIFIED-AGAINST-HARDWARE phase mapping (current_sense.c's own doc comment). This is a real,
 * usable knob (not just a comment) if bench bring-up shows the motor spins backward relative to a
 * commanded direction, or the current loop is unstable in a way consistent with a sign mismatch
 * between the encoder's mechanical direction convention (this board's AS5600L DIR pin: R4
 * populated/R5 DNP, per docs/decisions.md D-2026-08-30-02 -- counterclockwise-increasing) and the
 * drive's electrical phase sequence -- flip to -1 if so. NOT bench-validated either way. */
#define FOC_PHASE_ORDER            (+1)

/* --------------------------------------------------------------------------------------------
 * Calibration sequence constants (see runCalibrationSequence() below for the full adapted-from-
 * BHL design walkthrough). All conservative, first-cut, NOT bench-validated.
 * -------------------------------------------------------------------------------------------- */
#define FOC_CAL_MIN_BUS_V              10.0f    /* calibration-entry sanity gate ONLY -- NOT the
                                                    system over/undervoltage threshold decision,
                                                    which stays OPEN per D-2026-09-10-03. Just
                                                    "is a pack plausibly connected." */
#define FOC_CAL_BUS_WAIT_TIMEOUT_MS    2000U
#define FOC_CAL_START_VOLTAGE_V        0.2f
#define FOC_CAL_VOLTAGE_STEP_V         0.1f
#define FOC_CAL_STEP_DELAY_MS          100U
/* Target open-loop calibration current: conservative, well under config_store.h's
 * current_limit_placeholder_mA (5A) and the low end of the ~10-15A continuous EXPERIMENTAL
 * estimate (docs/decisions.md D-2026-09-07-04). Calibration only needs enough current to reliably
 * align the rotor, not full-scale current. */
#define FOC_CAL_TARGET_CURRENT_A       1.5f
/* Bail-out ceiling: a FRACTION of the actually-measured bus voltage, not BHL's fixed
 * "NOMINAL_BUS_VOLTAGE + 10V" absolute offset (their 12V-nominal-system value does not scale to
 * this board's ~19.2-25.2V confirmed pack, D-2026-08-30-02 / D-2026-09-07-08 -- a fixed +10V bail
 * would be far too permissive here). Self-scaling to whatever pack voltage is actually present. */
#define FOC_CAL_MAX_VOLTAGE_FRACTION_OF_VBUS   0.5f
#define FOC_CAL_SETTLE_DELAY_MS        500U
/* Total steps for ONE mechanical revolution sweep (forward, then repeated backward). Simplified
 * vs. BHL's ENCODER_LUT_ENTRIES*pole_pairs (128*14=1792) -- this implementation deliberately does
 * NOT build a per-electrical-cycle cogging-compensation lookup table (see file header), only a
 * single scalar flux_offset, so a coarser, fixed point count is sufficient and keeps calibration
 * duration and RAM use bounded regardless of pole_pairs. */
#define FOC_CAL_SWEEP_STEPS            128U
#define FOC_CAL_SWEEP_STEP_DELAY_MS    5U

static CurrentController s_cc;
static PositionController s_pc;
static uint32_t s_position_decim_counter = 0U;
static MSM_Mode s_prev_mode = MODE_DISABLED;
static volatile uint8_t s_calibration_requested = 0U;

/* *** NEW (2026-09-12, independent verification finding G, see docs/decisions.md) ***: explicit
 * calibration-quality metrics from the most recent successful runCalibrationSequence() run -- see
 * that function's own comment at the point these are computed. Diagnostic only, not gated on. */
static float s_last_calibration_resultant_magnitude = 0.f;
static float s_last_calibration_excursion_rad = 0.f;

/* Calibration quality checks (Owner decision 2026-10-21, HW-003, D-FW-2026-10-21-01). A calibration whose resultant
 * magnitude is below this is rejected (nothing stored, ERROR_CALIBRATION_ERROR | ERROR_CALIBRATION_QUALITY). Bench data
 * on board 2 (22 V, no load, 15:1 gearbox): good mounting 0.78 to 0.81; intermediate gap 0.77 to 0.78; weak field
 * (AS5600 ML set) 0.72 to 0.77; a magnet that was not following the rotor 0.004 to 0.26. 0.5 sits between the last two
 * groups. Overridable for bench builds. */
#ifndef FOC_CAL_MIN_RESULTANT_MAGNITUDE
#define FOC_CAL_MIN_RESULTANT_MAGNITUDE  0.5f
#endif
/* Set by pollEncoderAndCheckFresh() when the AS5600 STATUS byte shows ML ("magnet too weak") during a calibration; a
 * calibration that saw it is rejected (ERROR_CALIBRATION_ERROR | ERROR_ENCODER_MAGNET_WEAK). */
static volatile uint8_t s_cal_magnet_weak_seen = 0U;

/* *** FIX (2026-09-11, code-review finding #3/5, see docs/decisions.md) *** -- real-elapsed-time
 * tracking for the decimated position/velocity loop below, replacing a fixed nominal dt. Raw DWT
 * cycle count, not a pre-divided time unit -- see motor_hal.h's MotorHAL_getCycleCount() doc
 * comment (independent verification finding B/SW-017 fixed a wraparound regression here). */
static uint32_t s_position_loop_prev_sample_tick_cycles = 0U;
static uint8_t s_position_loop_time_initialized = 0U;

/* *** FIX (2026-09-12, independent verification finding "encoder recovery still computes elapsed
 * time across an arbitrarily long dropout"/SW-035, see docs/decisions.md) ***: set (every tick,
 * unconditionally) whenever `encoder_ready` is false; consumed (cleared) the next time the
 * decimated position-loop block below actually runs. Forces that next update to reseed
 * (dt=0, matching s_position_loop_time_initialized's own first-ever-sample handling) instead of
 * subtracting `sample_tick_cycles - s_position_loop_prev_sample_tick_cycles` across the gap --
 * that raw-cycle subtraction is only correct modulo 2^32 (~26.8s at this MCU's 160MHz core clock);
 * a dropout longer than that wraps into a plausible-looking but WRONG (falsely small) dt, and
 * dividing a real (possibly large) position change by that false dt in
 * PositionController_update() produces a large, spurious velocity_measured. Tracking "was there
 * ANY tick since the last position-loop update where the encoder wasn't ready" (rather than only
 * checking at the moment dt is computed) correctly catches a dropout regardless of exactly which
 * tick it starts or ends on relative to the position loop's own FOC_POSITION_LOOP_DECIM
 * boundaries. */
static uint8_t s_encoder_gap_since_last_position_update = 0U;

/* Voltage-override targets for MODE_VQD_OVERRIDE / MODE_VALPHABETA_OVERRIDE / MODE_VABC_OVERRIDE.
 * Not yet wired to any CAN parameter -- see foc_controller.h. */
static float s_vq_override = 0.f, s_vd_override = 0.f;
static float s_valpha_override = 0.f, s_vbeta_override = 0.f;
static float s_va_override = 0.f, s_vb_override = 0.f, s_vc_override = 0.f;

/* --------------------------------------------------------------------------------------------
 * Voltage -> duty conversion. Adapted (not copied) from reference/BHL_Recoil/powerstage.c's
 * PowerStage_setOutputVoltage -- same normalize-then-clamp structure, applied here because
 * motor_hal.h explicitly documents this as the Motor Controls Engineer's responsibility
 * ("voltage->duty conversion, including bus-voltage normalization and bootstrap clamping... is
 * the Motor Controls Engineer's responsibility -- this function only owns the duty->CCR register
 * write", MotorHAL_setPhaseDuty()'s doc comment).
 * -------------------------------------------------------------------------------------------- */
/* *** FIX (2026-09-12, independent verification finding #6/SW-028, see docs/decisions.md) ***: the
 * duty formula below was `0.5f * ((v / v_bus) + 1.f)`, a byte-for-byte port of BHL's own
 * PowerStage_setOutputVoltage (reference/BHL_Recoil/powerstage.c:79-81, verified directly). For a
 * half-bridge pole voltage v_pole = duty * v_bus, with v (this function's argument) defined as the
 * deviation from the midpoint (v_pole = v_bus/2 + v), solving for duty gives
 * `duty = 0.5 + v/v_bus` -- the OLD formula instead computes `0.5 + 0.5*v/v_bus`, exactly HALF the
 * intended deviation from the 0.5 (zero-differential) midpoint. Confirmed algebraically and by
 * derivation: with the old formula, v_bus*(duty_a-duty_b) == 0.5*(v_a-v_b), not (v_a-v_b) --
 * verified against this codebase's OWN foc_math.c FOC_invClarkSVPWM() (a unity-gain inverse Clarke,
 * no extra scale factor) and CurrentController's v_limit = v_bus/sqrt(3) linear-SVPWM ceiling
 * (which assumes unity gain end-to-end) -- so regardless of whatever convention BHL's own
 * unavailable-in-this-repo invClarkSVPWM body used, THIS codebase's chain is internally consistent
 * only with the corrected formula below. Net effect of the old formula: every voltage command
 * (closed-loop current control, open-loop calibration ramp/sweep, all three override modes)
 * produced only half its intended terminal voltage, halving available voltage headroom/ceiling and
 * silently doubling the effective loop gain relationship assumed elsewhere. */
/* *** NEW (2026-09-13, independent verification finding "an obsolete calibration can still write
 * non-neutral duty into its replacement session"/SW-053, see docs/decisions.md) ***: pure
 * voltage->duty conversion, split out of applyPhaseVoltages() below so
 * applyCalibrationPhaseVoltagesIfCurrent() can share the exact same conversion/clamp math without
 * duplicating it, while routing the actual MotorHAL_setPhaseDuty() write through a
 * generation-checked atomic function instead of calling it directly. No MotorHAL call in here --
 * pure arithmetic only. */
static void computePhaseDuty(float *duty_a, float *duty_b, float *duty_c, float v_a, float v_b,
                              float v_c, float v_bus) {
  if (v_bus < 1.0f) {
    v_bus = 1.0f;   /* avoid divide-by-near-zero / absurd duty swing if bus is unpowered */
  }

  *duty_a = 0.5f + (v_a / v_bus);
  *duty_b = 0.5f + (v_b / v_bus);
  *duty_c = 0.5f + (v_c / v_bus);

  *duty_a = FOC_clampf(*duty_a, FOC_DUTY_MIN_F, FOC_DUTY_MAX_F);
  *duty_b = FOC_clampf(*duty_b, FOC_DUTY_MIN_F, FOC_DUTY_MAX_F);
  *duty_c = FOC_clampf(*duty_c, FOC_DUTY_MIN_F, FOC_DUTY_MAX_F);

  if (FOC_PHASE_ORDER < 0) {
    float t = *duty_a;
    *duty_a = *duty_c;
    *duty_c = t;
  }
}

static void applyPhaseVoltages(float v_a, float v_b, float v_c, float v_bus) {
  float duty_a, duty_b, duty_c;
  computePhaseDuty(&duty_a, &duty_b, &duty_c, v_a, v_b, v_c, v_bus);
  MotorHAL_setPhaseDuty(duty_a, duty_b, duty_c);
}

/* *** NEW (2026-09-13, independent verification finding "an obsolete calibration can still write
 * non-neutral duty into its replacement session"/SW-053, see docs/decisions.md) ***: calibration's
 * own equivalent of applyPhaseVoltages(), but the final duty write goes through
 * ModeStateMachine_setCalibrationDutyIfCurrent() (mode_state_machine.c) instead of calling
 * MotorHAL_setPhaseDuty() directly -- see that function's own doc comment for the full race this
 * closes. Used ONLY by runCalibrationSequence()'s open-loop drive (via openLoopSetAngleVoltage()
 * below); FocController_tick()'s real-time closed-loop/override paths have no "session" concept to
 * protect and keep calling applyPhaseVoltages() directly. Returns 1 if the write was applied
 * (still the caller's attempt), or 0 if a different attempt/mode now owns MODE_CALIBRATION (duty
 * left completely untouched -- the caller must treat this exactly like calibrationAborted()
 * returning true). */
static uint8_t applyCalibrationPhaseVoltagesIfCurrent(float v_a, float v_b, float v_c, float v_bus,
                                                       uint32_t my_generation) {
  float duty_a, duty_b, duty_c;
  computePhaseDuty(&duty_a, &duty_b, &duty_c, v_a, v_b, v_c, v_bus);
  return ModeStateMachine_setCalibrationDutyIfCurrent(my_generation, duty_a, duty_b, duty_c);
}

/* *** FIX (2026-09-11, code-review finding #5/5, see docs/decisions.md) ***: the voltage-override
 * debug modes below clamp their host-settable targets to the SAME v_bus/sqrt(3) linear
 * (non-overmodulated) SVPWM ceiling current_controller.c's closed-loop path already enforces
 * (CurrentController_update()'s v_limit), via foc_math.h's shared FOC_clampVectorMagnitude() --
 * previously these debug targets had no magnitude clamp at all, so an out-of-range target would
 * silently distort the output waveform past the final duty clamp in applyPhaseVoltages() instead
 * of being bounded predictably at the voltage-vector stage. (A follow-up code review found this
 * clamp had first been added here as its own local copy, `clampVoltageVector2()`, duplicating
 * current_controller.c's identical inline mag/scale math -- both now share the one
 * foc_math.h implementation instead.) */

/* *** FIX (2026-09-13, independent verification finding "an obsolete calibration can still write
 * non-neutral duty into its replacement session"/SW-053, see docs/decisions.md) ***: now takes
 * `my_generation` and returns whether the resulting duty write was actually applied. Every call
 * site must treat a 0 return exactly like calibrationAborted() returning true: a different
 * attempt/mode already owns MODE_CALIBRATION, so unwind (cal_aborted=1 inside a loop, or an
 * immediate return at a non-loop call site) without assuming this command ever reached the motor. */
static uint8_t openLoopSetAngleVoltage(float angle_rad, float voltage_v, float v_bus,
                                        uint32_t my_generation) {
  float theta = FOC_wrapTo2Pi(angle_rad);
  float sin_theta = sinf(theta);
  float cos_theta = cosf(theta);
  float v_alpha, v_beta;
  /* v_q=0, v_d=voltage_v -- aligns the applied voltage vector with the commanded angle, standard
   * open-loop "set flux angle" primitive for calibration (adapted concept from
   * reference/BHL_Recoil/motor_controller.c's MotorController_setFluxAngle, reimplemented here
   * since that .c file's body is out of scope to port per this session's clean-sheet mandate --
   * only the underlying inverse-Park identity is reused, which is standard FOC math, not
   * BHL-specific). */
  FOC_invParkTransform(&v_alpha, &v_beta, 0.f, voltage_v, sin_theta, cos_theta);
  float v_a, v_b, v_c;
  FOC_invClarkSVPWM(&v_a, &v_b, &v_c, v_alpha, v_beta);
  return applyCalibrationPhaseVoltagesIfCurrent(v_a, v_b, v_c, v_bus, my_generation);
}

/* --------------------------------------------------------------------------------------------
 * Calibration sequence -- main-loop context ONLY (see foc_controller.h / mode_state_machine.c for
 * why: ModeStateMachine_setMode() can be invoked directly from the FDCAN ISR when a host NMT frame
 * requests MODE_CALIBRATION, per can_dispatch.h's documented "dispatch runs directly in the FDCAN
 * ISR" contract -- a multi-second blocking routine must never run there). Adapted structurally
 * from reference/BHL_Recoil/motor_controller.c's MotorController_runCalibrationSequence
 * (open-loop voltage ramp to a target current, then a forward+backward angle sweep averaged to
 * cancel friction/hysteresis) -- deliberately simplified (see FOC_CAL_SWEEP_STEPS comment above):
 * this implementation computes a single scalar flux_offset, not BHL's additional per-LUT-entry
 * cogging-compensation table (encoder->flux_offset_table[128]), which is an optimization beyond
 * basic correct commutation, not implemented here to keep calibration duration, RAM use, and risk
 * bounded without any bench data to justify the added complexity yet.
 * -------------------------------------------------------------------------------------------- */
/* *** FIX (2026-09-11, code-review finding #2/5, see docs/decisions.md) ***: returns non-zero
 * once the mode has changed away from MODE_CALIBRATION out from under this blocking sequence (e.g.
 * a host NMT frame handled directly in the FDCAN ISR, per can_dispatch.h's dispatch-in-ISR
 * contract, or a TIM2 watchdog timeout forcing MODE_DAMPING). Polled at the top of every loop
 * iteration in the routine below so a mid-sequence mode change is noticed within one loop-delay
 * step instead of only after the whole multi-second sequence finishes. Pure local logic-correctness
 * fix -- no BHL precedent checked/needed (this is this board's own calibration-sequence structure,
 * not a ported routine). */
/* *** FIX (2026-09-12, independent verification finding "calibration can reserve flash after a
 * different calibration session re-enables PWM"/SW-037, see docs/decisions.md) ***: `s_mode ==
 * MODE_CALIBRATION` alone cannot distinguish THIS call's own calibration attempt from a different,
 * later attempt that also happens to be sitting in MODE_CALIBRATION (see
 * ModeStateMachine_getCalibrationGeneration()'s doc comment, mode_state_machine.h, for the full
 * race). `my_generation` is the value FocController_service() captured at the exact moment it
 * dispatched THIS runCalibrationSequence() call -- a mismatch here means a different attempt now
 * owns MODE_CALIBRATION, which must be treated exactly like "mode changed out from under us." */
static uint8_t calibrationAborted(uint32_t my_generation) {
  return ModeStateMachine_getMode() != MODE_CALIBRATION
      || ModeStateMachine_getCalibrationGeneration() != my_generation;
}

/* *** NEW (2026-09-12, independent verification finding C/SW-018, see docs/decisions.md) ***:
 * polls the encoder and proves THIS poll produced a genuinely fresh sample, rather than checking
 * MotorHAL_isEncoderHealthy() alone (which only reflects the last transaction/magnet-detect result
 * -- it says nothing about whether THIS specific poll actually advanced the sample). A fixed
 * age-based freshness budget (as used elsewhere -- FocController_tick(), the mode-entry readiness
 * gate) is less meaningful during this function's own fast, tight per-sample cadence than directly
 * demonstrating the poll just performed changed the timestamp. Captures the sample timestamp
 * before and after MotorHAL_pollEncoder() and requires them to differ, in addition to the usual
 * health check. */
static uint8_t pollEncoderAndCheckFresh(void) {
  float unused_angle;
  uint8_t unused_healthy;
  uint32_t tick_before;
  MotorHAL_getEncoderSnapshot(&unused_angle, &unused_healthy, &tick_before);

  MotorHAL_pollEncoder();

  uint8_t healthy_after;
  uint32_t tick_after;
  MotorHAL_getEncoderSnapshot(&unused_angle, &healthy_after, &tick_after);

  if (MotorHAL_getEncoderStatus() & (1U << 4)) {   /* AS5600_STATUS_ML_BIT: magnet too weak */
    s_cal_magnet_weak_seen = 1U;
  }

  return healthy_after && (tick_after != tick_before);
}

/* *** FIX (2026-09-12, independent verification finding "calibration still has energized,
 * unmonitored 500 ms settling intervals"/SW-039, see docs/decisions.md) ***: replaces a single
 * blocking `HAL_Delay(total_ms)` call -- during which an open-loop voltage stays applied to the
 * motor with NOTHING re-checking bus-voltage acquisition, encoder health, or a mid-hold
 * abort/supersession request -- with a loop that re-checks all of those every
 * FOC_CAL_WAIT_CHUNK_MS instead, without changing the total held duration on the healthy path.
 * `check_encoder` is 0 for holds that precede a stage which doesn't consume an encoder sample (the
 * initial post-ramp-start settle, the ramp's own per-step delay -- neither reads
 * MotorHAL_getMechanicalAngleRad()/pollEncoderAndCheckFresh() anywhere in this function) and 1 for
 * the two sweep-boundary settles, which immediately precede sweep sampling that DOES need a fresh,
 * healthy encoder reading.
 *
 * On the first failing check, sets *cal_aborted or *cal_failed (mirroring every other check in this
 * function) and returns immediately -- "the applied voltage is removed within the chosen software
 * response budget (FOC_CAL_WAIT_CHUNK_MS), rather than after the full delay," the reviewer's own
 * verification framing. Does not itself remove the applied voltage or touch PWM -- exactly like
 * every other cal_aborted/cal_failed detection point in this function, that happens once control
 * flow reaches the shared "release the motor" tail. Returns 0 if the full duration elapsed with
 * every check passing, nonzero if it stopped early (caller does not need to inspect this return
 * value beyond that -- *cal_aborted / *cal_failed already record which). */
#define FOC_CAL_WAIT_CHUNK_MS   10U

static volatile uint32_t s_tick_count;

uint32_t FocController_getTickCount(void) {
  return s_tick_count;
}

void FocController_kickWatchdog(void) {
  static uint32_t last_tick;
  uint32_t now = s_tick_count;
  if (now != last_tick) {
    last_tick = now;
    IWDG->KR = 0xAAAAU;
  }
}

/* HAL_Delay() that keeps the independent watchdog fed: the calibration sweeps block the main loop for
 * seconds, longer than the 1 s watchdog period (D-FW-2026-10-09-26). */
static void calDelay(uint32_t ms) {
  HAL_Delay(ms);
  FocController_kickWatchdog();
}

static uint8_t calibrationServiceWait(uint32_t total_ms, uint32_t my_generation,
                                       uint8_t check_encoder, uint8_t *cal_aborted,
                                       uint8_t *cal_failed) {
  uint32_t remaining_ms = total_ms;
  while (remaining_ms > 0U) {
    uint32_t chunk_ms = (remaining_ms < FOC_CAL_WAIT_CHUNK_MS) ? remaining_ms : FOC_CAL_WAIT_CHUNK_MS;
    calDelay(chunk_ms);
    remaining_ms -= chunk_ms;

    if (calibrationAborted(my_generation)) {
      *cal_aborted = 1U;
      return 1U;
    }
    if (!MotorHAL_serviceBusVoltage()) {
      *cal_failed = 1U;
      return 1U;
    }
    if (check_encoder && !pollEncoderAndCheckFresh()) {
      *cal_failed = 1U;
      return 1U;
    }
  }
  return 0U;
}

static void runCalibrationSequence(uint32_t my_generation) {
  uint32_t pole_pairs = MotorHAL_getPolePairs();
  s_cal_magnet_weak_seen = 0U;
  uint32_t cal_fail_reason = 0U;   /* ERROR_CALIBRATION_QUALITY / ERROR_ENCODER_MAGNET_WEAK bits for a rejection */
  float prior_flux_offset = MotorHAL_getFluxOffsetRad();
  uint8_t cal_aborted = 0U;

  MotorHAL_Feedback fb;
  uint32_t waited_ms = 0U;
  /* *** NEW (2026-09-12, independent verification finding SW-003, see docs/decisions.md) ***:
   * MotorHAL_getFeedback()'s v_bus is now a cached read (see motor_hal.h) -- this main-loop-context
   * blocking sequence must service the bus-voltage ADC transaction itself before each read, since
   * main.c's own outer while(1) (which now owns the ordinary per-iteration service call) does not
   * run again until this whole multi-second sequence returns. Same pattern as the existing
   * MotorHAL_pollEncoder() calls in this function.
   *
   * *** FIX (2026-09-12, independent verification finding "calibration still uses unchecked bus
   * voltage at startup and throughout its sweep"/SW-034, see docs/decisions.md) ***: every
   * MotorHAL_serviceBusVoltage() call in this initial section previously discarded its return.
   * BusVoltage_read()'s zero-order-hold behavior means fb.v_bus could be an OLD value from a
   * genuinely successful measurement much earlier in the session (or a prior session's boot) --
   * if that stale cached value happened to already read above FOC_CAL_MIN_BUS_V, the `while` below
   * never executed even once, and this function proceeded on a reading it never actually confirmed
   * THIS attempt. `bus_voltage_ok` now tracks whether the MOST RECENT acquisition specifically
   * succeeded, and gates the loop the same way `fb.v_bus < FOC_CAL_MIN_BUS_V` already does -- a
   * persistently-failing acquisition now correctly keeps retrying up to the same
   * FOC_CAL_BUS_WAIT_TIMEOUT_MS bound (a "genuinely too low" pack and a "genuinely failing ADC"
   * both time out into the same existing ERROR_CALIBRATION_ERROR/MODE_IDLE response below --
   * bounded, no new fault-response philosophy invented). */
  uint8_t bus_voltage_ok = MotorHAL_serviceBusVoltage();
  MotorHAL_getFeedback(&fb);
  while ((!bus_voltage_ok || fb.v_bus < FOC_CAL_MIN_BUS_V)
         && waited_ms < FOC_CAL_BUS_WAIT_TIMEOUT_MS) {
    if (calibrationAborted(my_generation)) {
      /* Mode already changed out from under us before any voltage was ever applied -- nothing to
       * release/restore, and whoever changed the mode owns that transition; don't fight it with
       * our own setMode()/error bits. */
      return;
    }
    calDelay(10);
    waited_ms += 10U;
    bus_voltage_ok = MotorHAL_serviceBusVoltage();
    MotorHAL_getFeedback(&fb);
  }
  if (!bus_voltage_ok || fb.v_bus < FOC_CAL_MIN_BUS_V) {
    /* *** FIX (2026-09-13, independent verification finding "failed calibration can still force a
     * replacement session into IDLE"/SW-050, see docs/decisions.md) ***: was a separate
     * ModeStateMachine_setErrorBits()/ModeStateMachine_setMode(MODE_IDLE) pair with no ownership
     * check covering the gap between them -- see ModeStateMachine_failCalibrationIfCurrent()'s own
     * doc comment (mode_state_machine.h) for the full race. Return value not branched on: whether
     * this was still our attempt or not, the correct action here is simply to return. */
    (void)ModeStateMachine_failCalibrationIfCurrent(my_generation);
    return;
  }
  if (calibrationAborted(my_generation)) {
    return;
  }

  /* *** NEW (2026-09-12, independent verification finding #5, see docs/decisions.md) ***: the
   * sweep below computes flux_offset from MotorHAL_getMechanicalAngleRad(), which is only
   * meaningful if the AS5600L is actually present and reporting a real angle (magnet detected).
   * Without this check, a disconnected/undetected encoder would let the sweep run to "successful"
   * completion against garbage/stale raw_angle data, computing and then PERSISTING a bogus
   * flux_offset as if it were valid -- exactly the "does not persist invalid results" requirement
   * finding #5 asks for, applied to the encoder input the same way the existing bus-voltage check
   * above already applies to the power input. Uses the existing MotorHAL_pollEncoder()/as5600.c
   * fault signal (see MotorHAL_isEncoderHealthy()'s doc comment) -- no new threshold invented.
   * Now also proves the poll produced a fresh sample (independent verification finding
   * C/SW-018) -- see pollEncoderAndCheckFresh()'s own doc comment. */
  if (!pollEncoderAndCheckFresh()) {
    /* *** FIX (2026-09-13, independent verification finding "failed calibration can still force a
     * replacement session into IDLE"/SW-050, see docs/decisions.md) ***: see the matching fix on
     * the bus-voltage-wait-timeout exit just above. */
    (void)ModeStateMachine_failCalibrationIfCurrent(my_generation);
    return;
  }

  /* *** NEW (2026-09-13, independent verification finding "closed-loop operation can begin before
   * cancelled calibration restores parameters"/SW-049, see docs/decisions.md) ***: must be called
   * BEFORE the temporary pole_pairs/flux_offset override -- see its own doc comment
   * (mode_state_machine.h) for the full race this closes. Every subsequent exit path from this
   * function reaches ModeStateMachine_releaseCalibrationOutputsIfCurrent() (already required by
   * SW-045/046/048), which is the only place the pending-cleanup flag this sets is ever cleared.
   *
   * *** HARDENED (2026-09-13, independent verification finding "a cancelled calibration can begin
   * overriding parameters after another mode has started"/SW-052, see docs/decisions.md) ***: now
   * atomically re-verifies ownership AND applies the raw-mechanical-angle substitute
   * (pole_pairs=1, flux_offset=0 -- motor_hal.c's theta_e = wrapTo2Pi(1*theta_m - 0) = theta_m
   * exactly, per its own documented formula) together, inside mode_state_machine.c's own critical
   * section, instead of this function calling MotorHAL_setPolePairs()/setFluxOffsetRad() directly
   * afterward with no ownership check of its own. The blocking encoder poll
   * (pollEncoderAndCheckFresh()) just above gives a racing CAN request real time to move a
   * previously-calibrated unit into a closed-loop mode before this exact point -- treat a 0 return
   * exactly like calibrationAborted() returning true: a different mode/attempt already owns the
   * controller, so nothing here was ever applied and there is nothing to undo. */
  if (!ModeStateMachine_beginCalibrationParamOverride(my_generation)) {
    return;
  }

  /* Current-sense zero-offset calibration: main.c's boot sequence deliberately does NOT call this
   * unconditionally (motor_hal.h's original design intent, preserved) -- it belongs here, as part
   * of the explicit MODE_CALIBRATION sequence, with the motor confirmed de-energized. At this
   * point mode_state_machine.c's MODE_CALIBRATION entry has already commanded duty=(0.5,0.5,0.5)
   * (zero differential voltage, i.e. zero commanded current) and enabled PWM, satisfying
   * MotorHAL_calibrateCurrentOffsets()'s documented precondition. Blocking, ~100ms.
   *
   * *** FIX (2026-09-11, code-review finding, see docs/decisions.md) ***: bracketed with abort
   * checks before and after, matching every other stage of this function -- previously had
   * neither. A mode change landing during this ~100ms call would previously let the offset
   * averaging run to completion and silently persist into current_sense.c's
   * adc_reading_offset[] regardless, then this function would carry on into the voltage-ramp
   * stage below using a MODE_CALIBRATION state that no longer applied. (The original finding's
   * "reads frozen ADC values" framing no longer applies on its own -- MotorHAL_disablePWM() no
   * longer stops TIM1's counter/TRGO/ADC-injected-conversion refresh during a mode change, per the
   * earlier D-FW-2026-09-11-10 fix -- but running/applying a ~100ms calibration step after an
   * abort was requested is still wrong regardless of whether the ADC data itself stays live.) No
   * abort check is possible INSIDE MotorHAL_calibrateCurrentOffsets() itself without threading
   * mode-state-machine knowledge into current_sense.c's driver-layer code, which would break this
   * codebase's existing layering -- bracketing before/after is the appropriately-scoped fix here. */
  uint8_t cal_failed = 0U;
  if (calibrationAborted(my_generation)) {
    cal_aborted = 1U;
  } else {
    /* *** NEW (2026-09-12, independent verification finding F/SW-021, see docs/decisions.md) ***:
     * check the result -- previously discarded. A structurally-detected bad current-offset
     * calibration (ADC rail-pinned sample, or an injected sequence that never demonstrably
     * completed -- see current_sense.c) must not silently proceed into the voltage-ramp/sweep
     * stages below with zero-offsets that don't actually represent the true zero-current bias. */
    if (!MotorHAL_calibrateCurrentOffsets()) {
      cal_failed = 1U;
    }
    if (calibrationAborted(my_generation)) {
      cal_aborted = 1U;
    }
  }

  /* *** FIX (2026-09-12, independent verification finding #1/SW-023, see docs/decisions.md) ***:
   * both this guard and the voltage-ramp `while` below previously checked only `!cal_aborted`, not
   * `!cal_failed` -- a current-offset-calibration failure detected just above (cal_failed=1U) did
   * NOT stop this function from immediately applying a real open-loop voltage and running the
   * entire ramp on top of a zero-offset it already knows is wrong. cal_failed was only actually
   * consulted ~100 lines later, after all of this energizing had already happened. */
  float voltage = FOC_CAL_START_VOLTAGE_V;
  if (!cal_aborted && !cal_failed) {
    /* *** FIX (2026-09-12, independent verification finding "calibration still uses unchecked bus
     * voltage at startup and throughout its sweep"/SW-034, see docs/decisions.md) ***: refresh
     * fb.v_bus immediately before it's used to normalize the very first commanded voltage --
     * up to ~100ms has elapsed since the bus-voltage wait loop's own last reading above (the
     * intervening encoder-freshness check and ~100ms current-offset calibration), and the
     * recommendation explicitly asks for a checked acquisition immediately before initial
     * energization, not merely somewhere earlier in the sequence. */
    if (!MotorHAL_serviceBusVoltage()) {
      cal_failed = 1U;
    } else {
      MotorHAL_getFeedback(&fb);
      /* *** FIX (2026-09-13, independent verification finding "an obsolete calibration can still
       * write non-neutral duty into its replacement session"/SW-053, see docs/decisions.md) ***:
       * openLoopSetAngleVoltage() now routes its duty write through a generation-checked atomic
       * function and reports whether it was actually applied -- treat a 0 return exactly like
       * calibrationAborted() returning true. */
      if (!openLoopSetAngleVoltage(0.f, voltage, fb.v_bus, my_generation)) {
        cal_aborted = 1U;
      } else {
        /* *** FIX (2026-09-12, independent verification finding "calibration still has energized,
         * unmonitored 500 ms settling intervals"/SW-039, see docs/decisions.md) ***: was a plain
         * HAL_Delay(FOC_CAL_SETTLE_DELAY_MS) -- the motor stayed energized at this open-loop voltage
         * for the full 500ms with nothing checking bus-voltage acquisition or a mid-hold abort
         * request. See calibrationServiceWait()'s own doc comment. No encoder check here -- the ramp
         * stage that follows doesn't consume an encoder sample. */
        (void)calibrationServiceWait(FOC_CAL_SETTLE_DELAY_MS, my_generation, 0U, &cal_aborted,
                                      &cal_failed);
      }
    }
  }

  float phase_current = 0.f;
  /* *** NEW (2026-09-12, independent verification finding SW-012, see docs/decisions.md) ***:
   * min/max mechanical angle observed during the sweep below, used to detect a stuck/unresponsive
   * encoder (constant reading despite a changing commanded angle) -- an exact-equality liveness
   * check, not a physical/numeric threshold. Initialized from the current angle so an
   * all-abort/all-fail sweep (0 samples collected) can't spuriously report "stuck" with
   * uninitialized bounds. */
  float sweep_theta_min = MotorHAL_getMechanicalAngleRad();
  float sweep_theta_max = sweep_theta_min;
  /* *** FIX (2026-09-11, code-review finding, "calibration voltage-ramp lag") ***: reordered so
   * each iteration applies its new voltage, THEN delays/measures, THEN computes phase_current from
   * that fresh post-application reading -- previously phase_current was computed from `fb` fetched
   * BEFORE this iteration's voltage increment/apply (the old order was delay -> getFeedback ->
   * increment voltage -> apply voltage -> compute phase_current from the STALE pre-apply `fb`), so
   * the loop's exit condition always checked a one-step-behind measurement (the current produced
   * by the PREVIOUS iteration's voltage, not the one just applied). Net effect of the old ordering:
   * the loop always applied one extra voltage step beyond what was strictly needed to reach
   * FOC_CAL_TARGET_CURRENT_A, since it could only detect "target reached" one iteration late.
   * `fb.v_bus` used for the overshoot check below is still whatever was last fetched (this
   * iteration's own feedback isn't read until after that check) -- acceptable staleness, since bus
   * voltage sag is a much slower phenomenon than these ~ms-scale ramp steps; this only affects a
   * coarse safety ceiling, not the current measurement the loop's real exit condition depends on. */
  /* *** FIX (2026-09-12, independent verification finding #1/SW-023, see docs/decisions.md) ***:
   * added `&& !cal_failed` -- see the matching fix/comment on the initial-voltage-apply guard
   * above. Without it, a current-offset-calibration failure detected before this loop started
   * (phase_current==0 < target) let the ramp run to completion anyway. */
  while (!cal_aborted && !cal_failed && phase_current < FOC_CAL_TARGET_CURRENT_A) {
    if (calibrationAborted(my_generation)) {
      cal_aborted = 1U;
      break;
    }
    voltage += FOC_CAL_VOLTAGE_STEP_V;
    if (voltage > FOC_CAL_MAX_VOLTAGE_FRACTION_OF_VBUS * fb.v_bus) {
      cal_failed = 1U;
      break;
    }
    /* *** FIX (2026-09-13, independent verification finding "an obsolete calibration can still
     * write non-neutral duty into its replacement session"/SW-053, see docs/decisions.md) ***: see
     * the matching fix on the initial-voltage-apply guard above. */
    if (!openLoopSetAngleVoltage(0.f, voltage, fb.v_bus, my_generation)) {
      cal_aborted = 1U;
      break;
    }
    /* *** FIX (2026-09-12, independent verification finding "calibration still has energized,
     * unmonitored 500 ms settling intervals"/SW-039, see docs/decisions.md) ***: was a plain
     * HAL_Delay(FOC_CAL_STEP_DELAY_MS) followed by a single post-delay bus-voltage check (the
     * finding's "100 ms ramp delays have the same structural limitation, although their duration is
     * shorter") -- replaced with the same chunked, monitored wait as the other calibration settle
     * delays, which subsumes that post-delay check (calibrationServiceWait() ends every chunk,
     * including the last, with a MotorHAL_serviceBusVoltage() call). No encoder check -- the ramp
     * doesn't consume an encoder sample. */
    if (calibrationServiceWait(FOC_CAL_STEP_DELAY_MS, my_generation, 0U, &cal_aborted,
                                &cal_failed)) {
      break;
    }
    MotorHAL_getFeedback(&fb);
    phase_current = (1.f / 3.f) * (fabsf(fb.i_a) + fabsf(fb.i_b) + fabsf(fb.i_c));
  }

  float flux_offset = prior_flux_offset;

  if (!cal_failed && !cal_aborted) {
    /* *** FIX (2026-09-12, independent verification finding "calibration still has energized,
     * unmonitored 500 ms settling intervals"/SW-039, see docs/decisions.md) ***: was a plain
     * HAL_Delay(FOC_CAL_SETTLE_DELAY_MS) -- see calibrationServiceWait()'s own doc comment. Encoder
     * checked here (unlike the two ramp-stage sites above) because the forward sweep immediately
     * following this settle DOES consume an encoder sample on its very first iteration. */
    (void)calibrationServiceWait(FOC_CAL_SETTLE_DELAY_MS, my_generation, 1U, &cal_aborted,
                                  &cal_failed);

    /* *** FIX (2026-09-11, independent verification finding #7, see docs/decisions.md) ***:
     * replaced a plain scalar `sum`/`n` arithmetic average of FOC_wrapToPi()-wrapped per-sample
     * errors with a proper circular mean (sum of cos/sin components, combined via atan2f at the
     * end). Arithmetic-averaging wrapped angles is mathematically unsound whenever the true mean is
     * near the +-pi wrap boundary: per-sample measurement noise straddling that boundary alternates
     * between values near +pi and values near -pi, and their arithmetic mean collapses toward 0 --
     * nowhere near the correct answer -- even though each individual sample was itself valid. This
     * is not a rare edge case: nothing about this board's motor/encoder mounting guarantees the
     * true flux offset stays away from that boundary. cos()/sin() are themselves already
     * periodic in 2*pi, so the per-sample error no longer needs FOC_wrapToPi() at all before being
     * fed into them -- wrapping first vs. not makes no difference to cosf()/sinf()'s result. */
    float sum_cos = 0.f;
    float sum_sin = 0.f;

    /* *** FIX (2026-09-11, code-review finding, see docs/decisions.md) ***: forward loop bound
     * changed from `i <= FOC_CAL_SWEEP_STEPS` to `i < FOC_CAL_SWEEP_STEPS`. i=FOC_CAL_SWEEP_STEPS
     * (angle = 2*pi*pole_pairs) is the SAME physical rotor position as i=0 (angle = 0) -- exactly
     * one full mechanical revolution later, electrically equivalent (a whole multiple of 2*pi).
     * Previously this endpoint was sampled by BOTH this forward loop (at i=FOC_CAL_SWEEP_STEPS) AND
     * the backward loop below (at its own first iteration, idx=FOC_CAL_SWEEP_STEPS), while every
     * interior position was sampled once per direction -- so the absolute-zero position was
     * counted twice as heavily as any other position in the equal-weighted average below (now a
     * circular mean, see sum_cos/sum_sin above, but the equal-weighting concern is the same
     * regardless of averaging method), a small systematic skew in the calibrated flux_offset
     * unrelated to actual motor physics.
     * Dropping the redundant i=FOC_CAL_SWEEP_STEPS sample here (see the matching backward-loop
     * bound change below) makes every physical position get exactly 2 samples (one per direction),
     * uniformly.
     *
     * *** FIX (2026-09-12, independent verification finding "a failed settling check can still
     * start the forward calibration sweep"/SW-044, see docs/decisions.md) ***: added `&&
     * !cal_failed` -- this loop's condition previously checked only `!cal_aborted`, so a failure
     * the pre-sweep calibrationServiceWait() call just above had already detected (its return value
     * discarded via `(void)`, but `cal_failed` itself correctly set through the `&cal_failed`
     * output parameter) did not stop this loop from starting anyway. If the underlying condition
     * was merely transient (e.g. one bad bus-voltage acquisition that had already cleared by the
     * time this loop's own first-iteration checks ran), the sweep would proceed to command real
     * open-loop voltage for its full duration -- persistence was still correctly blocked by the
     * existing `if (!cal_aborted && !cal_failed)` gates further down, but continued commanded
     * motion after an already-detected failure is a defect independent of whether the result is
     * ever persisted. Matches the backward loop's own pre-existing `!cal_aborted && !cal_failed`
     * condition just below -- this forward loop was the one inconsistent site. */
    for (uint32_t i = 0U; i < FOC_CAL_SWEEP_STEPS && !cal_aborted && !cal_failed; i++) {
      if (calibrationAborted(my_generation)) {
        cal_aborted = 1U;
        break;
      }
      /* *** NEW (2026-09-12, independent verification finding "calibration still uses unchecked
       * bus voltage at startup and throughout its sweep"/SW-034, see docs/decisions.md) ***:
       * refresh fb.v_bus every sample, not just once before the ramp -- previously both sweeps ran
       * their entire ~640ms (128 steps x 5ms) duration on whatever fb.v_bus the ramp loop last
       * fetched, with no re-acquisition or freshness check the whole time. Same per-sample
       * "don't proceed on data you know is bad" treatment as the encoder freshness re-check just
       * below (cal_failed, not cal_aborted -- this function's own detected failure). Refreshed
       * BEFORE this iteration's own openLoopSetAngleVoltage() call, not after, so THIS sample's
       * voltage normalization uses the just-refreshed value rather than benefiting only the next
       * iteration. */
      if (!MotorHAL_serviceBusVoltage()) {
        cal_failed = 1U;
        break;
      }
      MotorHAL_getFeedback(&fb);
      float angle = ((float)i / (float)FOC_CAL_SWEEP_STEPS) * FOC_TWO_PI_F * (float)pole_pairs;
      /* *** FIX (2026-09-13, independent verification finding "an obsolete calibration can still
       * write non-neutral duty into its replacement session"/SW-053, see docs/decisions.md) ***:
       * see the matching fix on the ramp loop above. */
      if (!openLoopSetAngleVoltage(angle, voltage, fb.v_bus, my_generation)) {
        cal_aborted = 1U;
        break;
      }
      calDelay(FOC_CAL_SWEEP_STEP_DELAY_MS);
      /* *** NEW (2026-09-12, independent verification finding #5, see docs/decisions.md) ***:
       * re-checked every sample, not just once before the sweep -- a magnet dropout mid-sweep
       * (connector wiggle, airgap fault) must not let the remaining samples silently blend garbage
       * angles into the circular-mean accumulators below. Treated as cal_failed (same handling as
       * the voltage-ceiling bailout), not cal_aborted -- this is this function's own detected
       * failure, not an external mode change, so it must set ERROR_CALIBRATION_ERROR itself. Now
       * also proves the poll produced a fresh sample (independent verification finding C/SW-018)
       * -- see pollEncoderAndCheckFresh()'s own doc comment. */
      if (!pollEncoderAndCheckFresh()) {
        cal_failed = 1U;
        break;
      }
      float theta_m = MotorHAL_getMechanicalAngleRad();
      if (theta_m < sweep_theta_min) { sweep_theta_min = theta_m; }
      if (theta_m > sweep_theta_max) { sweep_theta_max = theta_m; }
      float error = (float)pole_pairs * theta_m - angle;
      sum_cos += cosf(error);
      sum_sin += sinf(error);
    }
    if (!cal_aborted && !cal_failed) {
      /* *** FIX (2026-09-12, independent verification finding "calibration still has energized,
       * unmonitored 500 ms settling intervals"/SW-039, see docs/decisions.md) ***: was a plain
       * HAL_Delay(FOC_CAL_SETTLE_DELAY_MS) -- see calibrationServiceWait()'s own doc comment.
       * Encoder checked here for the same reason as the pre-forward-sweep settle above: the
       * backward sweep immediately following consumes an encoder sample on its first iteration. */
      (void)calibrationServiceWait(FOC_CAL_SETTLE_DELAY_MS, my_generation, 1U, &cal_aborted,
                                    &cal_failed);
      /* *** FIX (2026-09-11, code-review finding, see docs/decisions.md) *** -- matching bound
       * change to the forward loop's above: starts at i=FOC_CAL_SWEEP_STEPS (idx=FOC_CAL_SWEEP_STEPS-1)
       * instead of i=FOC_CAL_SWEEP_STEPS+1 (idx=FOC_CAL_SWEEP_STEPS), dropping this loop's own
       * redundant sample of the same absolute-zero position the forward loop no longer double-counts
       * either. Now covers idx=FOC_CAL_SWEEP_STEPS-1 down to idx=0 -- the same FOC_CAL_SWEEP_STEPS
       * distinct positions the forward loop covers, each sampled exactly once per direction. */
      for (uint32_t i = FOC_CAL_SWEEP_STEPS; i > 0U && !cal_aborted && !cal_failed; i--) {
        if (calibrationAborted(my_generation)) {
          cal_aborted = 1U;
          break;
        }
        /* Same per-sample bus-voltage refresh-and-check as the forward loop above -- independent
         * verification finding "calibration still uses unchecked bus voltage at startup and
         * throughout its sweep"/SW-034. */
        if (!MotorHAL_serviceBusVoltage()) {
          cal_failed = 1U;
          break;
        }
        MotorHAL_getFeedback(&fb);
        uint32_t idx = i - 1U;
        float angle = ((float)idx / (float)FOC_CAL_SWEEP_STEPS) * FOC_TWO_PI_F * (float)pole_pairs;
        /* Same generation-checked duty write as the forward loop above -- independent verification
         * finding "an obsolete calibration can still write non-neutral duty into its replacement
         * session"/SW-053. */
        if (!openLoopSetAngleVoltage(angle, voltage, fb.v_bus, my_generation)) {
          cal_aborted = 1U;
          break;
        }
        calDelay(FOC_CAL_SWEEP_STEP_DELAY_MS);
        /* Same per-sample encoder-health-and-freshness re-check as the forward loop above. */
        if (!pollEncoderAndCheckFresh()) {
          cal_failed = 1U;
          break;
        }
        float theta_m = MotorHAL_getMechanicalAngleRad();
        if (theta_m < sweep_theta_min) { sweep_theta_min = theta_m; }
        if (theta_m > sweep_theta_max) { sweep_theta_max = theta_m; }
        float error = (float)pole_pairs * theta_m - angle;
        sum_cos += cosf(error);
        sum_sin += sinf(error);
      }
    }

    if (!cal_aborted && !cal_failed) {
      /* *** NEW (2026-09-12, independent verification finding SW-012, see docs/decisions.md) ***:
       * two structural/exact-equality result checks, neither a physical threshold invented for
       * this pass (a real numeric coherence/quality threshold -- e.g. a minimum resultant-vector
       * magnitude -- would need bench noise data and is logged in
       * docs/hardware_validation_issues.md instead, not guessed at here):
       * (1) sum_cos/sum_sin both exactly 0.0 is the one mathematically degenerate input to atan2f
       * (undefined angle -- every direction cancels exactly), most plausibly produced by a stuck
       * sensor whose per-sample `error` values happen to distribute in exact opposition; treated as
       * cal_failed rather than silently accepting atan2f(0,0)'s implementation-defined result.
       * (2) sweep_theta_min == sweep_theta_max (bit-identical across every sample of both sweep
       * directions, tracked above) means the encoder reported a perfectly constant angle despite a
       * commanded angle that swept a full revolution twice -- a stuck/disconnected/frozen sensor
       * that still happens to report MotorHAL_isEncoderHealthy()==healthy (fault only reflects I2C
       * success + magnet-detected, not that the reading actually changes). Both are exact-equality
       * liveness/degeneracy checks, not fuzzy numeric bands. */
      if ((sum_cos == 0.f && sum_sin == 0.f) || (sweep_theta_min == sweep_theta_max)) {
        cal_failed = 1U;
      } else {
        /* Circular mean via atan2f -- see the fix comment above sum_cos/sum_sin's declaration. No
         * sample-count division needed: only the sum vector's ANGLE matters, not its magnitude, and
         * dividing both components by the same positive scalar wouldn't change that angle. */
        float candidate_flux_offset = FOC_wrapTo2Pi(atan2f(sum_sin, sum_cos));
        /* *** NEW (2026-09-12, independent verification finding SW-012, see docs/decisions.md) ***:
         * defensive NaN/Inf guard on the computed result before it's used/persisted -- matches this
         * codebase's existing isfinite() convention (config_store.c's isConfigDataValid()). Not
         * expected to trigger given the degeneracy check just above already excludes atan2f(0,0),
         * but costs nothing and guards against any other unforeseen NaN propagation path (e.g. a
         * NaN theta_m reading feeding into cosf/sinf upstream). */
        if (!isfinite(candidate_flux_offset)) {
          cal_failed = 1U;
        } else {
          flux_offset = candidate_flux_offset;
          /* *** NEW (2026-09-12, independent verification finding G, see docs/decisions.md) ***:
           * explicit calibration-quality metrics, retained (not just computed-and-discarded) for
           * future diagnostic use -- NOT a new pass/fail gate and NOT a physical threshold. The
           * exact-equality checks above (sum_cos==0&&sum_sin==0, theta_min==theta_max) only catch
           * the fully-degenerate boundary cases; a NEARLY-degenerate result (e.g. a resultant
           * vector magnitude close to zero, or a barely-noticeable excursion) can still pass them.
           * Distinguishing "barely acceptable" from "clearly good" requires a numeric acceptance
           * band that would need real bench noise/motion data to justify (see
           * docs/hardware_validation_issues.md HW-003) -- not guessed at here. These two named
           * values are what that future bench pass should threshold. */
          s_last_calibration_resultant_magnitude =
              sqrtf(sum_cos * sum_cos + sum_sin * sum_sin) / (2.f * (float)FOC_CAL_SWEEP_STEPS);
          /* Observed raw-angle excursion (max-min across both sweep directions). Not
           * wraparound-corrected: if pole_pairs > 1, the sweep spans multiple mechanical
           * revolutions and theta_m (a [0, 2*pi) value) wraps each revolution, so this can
           * under-report true total rotation -- acceptable for a diagnostic metric, not used as a
           * gate. */
          s_last_calibration_excursion_rad = sweep_theta_max - sweep_theta_min;
          /* Quality rejections (Owner decision 2026-10-21): both checks run, so the host sees every reason. The metrics
           * above stay readable (SDO 0x234/0x238) after a rejection. */
          if (s_last_calibration_resultant_magnitude < FOC_CAL_MIN_RESULTANT_MAGNITUDE) {
            cal_fail_reason |= ERROR_CALIBRATION_QUALITY;
          }
          if (s_cal_magnet_weak_seen) {
            cal_fail_reason |= ERROR_ENCODER_MAGNET_WEAK;
          }
          if (cal_fail_reason != 0U) {
            cal_failed = 1U;
          }
        }
      }
    }
  }

  /* *** FIX (2026-09-12, independent verification finding "superseded calibration still changes
   * the replacement session's outputs"/SW-045, see docs/decisions.md) ***: this used to be
   * `MotorHAL_setPhaseDuty(0.5f, 0.5f, 0.5f); MotorHAL_setPolePairs(pole_pairs);` run
   * UNCONDITIONALLY here ("release the motor regardless of outcome"), with the cal_aborted/
   * cal_failed branches below EACH separately, ALSO unconditionally, restoring
   * `prior_flux_offset` -- none of these gated on whether this attempt still owns
   * MODE_CALIBRATION. A racing CAN request handing MODE_CALIBRATION to a brand-new attempt B
   * (generation advances, PWM re-enabled for B's own sweep) at any point before this line would
   * let THIS unconditional cleanup silently clobber B's live duty/pole_pairs/flux_offset, even
   * though the flash-persistence race (SW-037/038) was already closed. A plain ownership check
   * followed by these same writes, done separately, would still leave a race window for exactly
   * that same kind of interleaving to land in between -- so the check and every write are now ONE
   * atomic step (ModeStateMachine_releaseCalibrationOutputsIfCurrent(), mode_state_machine.c),
   * called FIRST, before anything else in this tail touches PWM/duty/pole_pairs/flux_offset.
   * `prior_flux_offset` is passed as the restore value unconditionally here -- correct as-is for
   * the cal_aborted/cal_failed paths below, and a safe placeholder for the success path (which, on
   * confirmed ownership via ModeStateMachine_completeCalibrationAndReserveFlash() further down,
   * explicitly overwrites it with the real computed `flux_offset` -- never before that
   * confirmation, matching finding #5/SW-037's "stage results locally until ownership is
   * confirmed" precedent). */
  if (!ModeStateMachine_releaseCalibrationOutputsIfCurrent(my_generation, pole_pairs,
                                                            prior_flux_offset)) {
    /* Not our attempt anymore -- whoever changed the mode away (or took over MODE_CALIBRATION
     * under a later generation) already owns the motor now. No duty, no error bits, no forced
     * mode, no persistence attempt from here -- matches this function's own long-standing
     * cal_aborted principle ("whoever changed the mode away already owns that transition"), now
     * enforced uniformly for every exit path instead of only the ones that happened to already
     * check it.
     *
     * *** NOTE (2026-09-13, independent verification findings "rejected completion can leave the
     * temporary zero flux offset active"/SW-046 and "replacement calibration inherits temporary
     * parameters from the cancelled attempt"/SW-048, see docs/decisions.md) ***: pole_pairs/
     * flux_offset have ALREADY been restored to `prior_flux_offset`/the original pole_pairs by the
     * call above, INSIDE its own atomic step, even though it returned 0 here (unconditionally on
     * any ownership loss, per SW-048 -- see that function's own doc comment in
     * mode_state_machine.c) -- this is what lets a DIFFERENT calibration attempt that has taken
     * over MODE_CALIBRATION capture the TRUE prior values at its own upcoming startup, rather than
     * this cancelled attempt's temporary (1, 0.0) raw-angle substitute. Nothing further is needed
     * from this function either way. */
    return;
  }

  if (cal_aborted) {
    /* Mode changed out from under us mid-sweep -- discard whatever partial sweep data was
     * collected (it was measured against a rotor that may already be coasting/uncontrolled once
     * the mode changed) and bail out WITHOUT persisting anything to flash. The motor was already
     * released (neutral duty, pole_pairs/flux_offset restored) atomically, gated on ownership,
     * above. Deliberately do not call ModeStateMachine_setMode()/setErrorBits() here: whoever
     * changed the mode away from MODE_CALIBRATION already owns that transition. */
    return;
  }

  if (cal_failed) {
    /* *** FIX (2026-09-13, independent verification finding "failed calibration can still force a
     * replacement session into IDLE"/SW-050, see docs/decisions.md) ***: was a separate
     * ModeStateMachine_setErrorBits()/ModeStateMachine_setMode(MODE_IDLE) pair -- ownership was
     * last confirmed by ModeStateMachine_releaseCalibrationOutputsIfCurrent() above, but a
     * brand-new calibration attempt could take over MODE_CALIBRATION in the instructions between
     * that confirmation and this separate, unprotected setMode() call, which would then terminate
     * that new attempt's session. ModeStateMachine_failCalibrationIfCurrent() re-verifies ownership
     * FRESH and applies the failure transition atomically -- see its own doc comment
     * (mode_state_machine.h) for the full race this closes. */
    (void)ModeStateMachine_failCalibrationWithReasonIfCurrent(my_generation, cal_fail_reason);
    return;
  }

  /* *** FIX (2026-09-12, independent verification finding "calibration can reserve flash after a
   * different calibration session re-enables PWM"/SW-037, see docs/decisions.md) ***: `flux_offset`
   * is this attempt's newly COMPUTED, not-yet-ownership-confirmed result -- it stays a plain local
   * float here. Previously MotorHAL_setFluxOffsetRad()/ConfigStore_setPolePairs()/
   * ConfigStore_setFluxOffsetRad() ran unconditionally at this exact point, BEFORE either the
   * disable-PWM confirmation or the ModeStateMachine_completeCalibrationAndReserveFlash() ownership
   * check below -- so an attempt that was about to be told "not your session anymore, discard and
   * return" (the `!ModeStateMachine_completeCalibrationAndReserveFlash(...)` branch below) had
   * ALREADY overwritten live MotorHAL state and staged ConfigStore fields with its own
   * possibly-invalid result before that check ever ran. Moved below the ownership confirmation --
   * see the reviewer's own "stage calibration results locally until ownership is confirmed" point.
   *
   * *** FIX (2026-09-12, independent verification finding "superseded calibration still changes
   * the replacement session's outputs"/SW-045, see docs/decisions.md) ***: the standalone, EARLY
   * `MotorHAL_disablePWM()` call that used to run here -- BEFORE
   * ModeStateMachine_completeCalibrationAndReserveFlash()'s own atomic ownership check just below
   * -- is REMOVED entirely, not fenced: it was always redundant with that function's own internal,
   * atomic, ownership-gated disablePWM() (added by SW-037's hardening), and being itself
   * unprotected, it was the exact mechanism the reviewer's "still disables PWM before the
   * generation-aware ownership check" finding describes -- a stale attempt A disabling PWM that a
   * new attempt B had only just re-enabled for its own sweep, before A's ownership check ever ran
   * to refuse the persist. ModeStateMachine_completeCalibrationAndReserveFlash() below already
   * performs the disable-and-check as one atomic step and already handles a disablePWM failure
   * (emergency output-off, ERROR_POWERSTAGE_ERROR, forced MODE_IDLE) -- nothing here needs to
   * duplicate that. */
  /* *** FIX (2026-09-12, independent verification finding "calibration's flash save does not
   * acquire the new reservation"/SW-032, see docs/decisions.md) ***: this tail previously called
   * ConfigStore_save() below with NO reservation held at all -- ModeStateMachine_beginFlashOp()
   * (SW-024) can't be used directly here, since it requires !ModeStateMachine_isEnergized(), and
   * s_mode is still MODE_CALIBRATION (energized) at this exact point. Nothing between the sweep's
   * last calibrationAborted() check and here re-verifies the mode hasn't changed, and nothing
   * prevented a racing CAN mode-change request from re-enabling PWM in this window (or, since
   * MODE_CALIBRATION isn't an allowed source for MODE_DAMPING/the closed-loop group, two racing
   * requests landing back-to-back) before or during the flash write that follows.
   * ModeStateMachine_completeCalibrationAndReserveFlash() closes this atomically: verifies the mode
   * is still MODE_CALIBRATION, transitions to MODE_IDLE, and reserves the SAME flash-op inhibit
   * SW-024/SW-031 already use to block every PWM-enable site, all as one uninterruptible step. On
   * failure (mode already changed), treat this exactly like the cal_aborted path above: discard the
   * computed flux offset and return without touching mode/PWM further -- whoever already changed
   * the mode owns that transition. ModeStateMachine_endFlashOp() (below) MUST run on every path past
   * this point.
   *
   * *** HARDENED (2026-09-12, independent verification finding "calibration can reserve flash after
   * a different calibration session re-enables PWM"/SW-037, see docs/decisions.md) ***: now passes
   * `my_generation` (captured by FocController_service() at the moment it dispatched THIS call) so
   * this check can tell "still my attempt" apart from "a different attempt that also happens to be
   * sitting in MODE_CALIBRATION" -- plain mode equality alone could not. Also disables PWM as part
   * of this SAME atomic step (SW-045 removed the separate, unprotected early disablePWM() call
   * that used to precede this function -- see the doc comment above and this function's own doc
   * comment in mode_state_machine.c for the full race trace). */
  if (!ModeStateMachine_completeCalibrationAndReserveFlash(my_generation)) {
    /* Not our attempt anymore (or PWM couldn't be re-confirmed disabled, in which case this
     * function has already forced MODE_IDLE and reported ERROR_POWERSTAGE_ERROR itself) --
     * `flux_offset` was never applied to any live MotorHAL/ConfigStore state (staged as a local
     * only, see above), so there is nothing here left to roll back. */
    return;
  }

  MotorHAL_setFluxOffsetRad(flux_offset);
  ConfigStore_setPolePairs(pole_pairs);
  ConfigStore_setFluxOffsetRad(flux_offset);
  /* *** NEW (2026-09-12, independent verification finding #3, see docs/decisions.md) ***: marks
   * this persisted record as a real, complete calibration -- mode_state_machine.c's readiness gate
   * refuses closed-loop/override mode entry until this is set. Set only on this success path (not
   * on the cal_aborted/cal_failed early-returns above), matching finding #5's "does not mark
   * calibration valid after an incomplete sequence."
   *
   * *** FIX (2026-09-12, independent verification finding E/SW-020, see docs/decisions.md;
   * REVERSES this session's earlier "no change needed" disposition on this exact question, see
   * docs/software_issues.md SW-020 for why) ***: calibration_valid's own documented contract
   * (config_store.h) is "completed successfully AND PERSISTED" -- previously this flag was set
   * true here unconditionally and left true even if the ConfigStore_save() below failed,
   * contradicting that contract (the value WAS correct for continued use this session, but the
   * flag itself no longer meant what its own name/doc claims once persistence demonstrably
   * failed). Fixed: capture the prior value, set true before the save (so the byte actually
   * written to flash is correct if the save succeeds), and restore the prior value if it fails --
   * so a flash hiccup right after a good calibration correctly blocks closed-loop entry again
   * until calibration succeeds (persistence is part of success), rather than silently keeping the
   * gate open on an unpersisted result. */
  ConfigStore_setCalibrationValid(1U);
  /* *** FIX (2026-09-11, code-review finding, see docs/decisions.md) ***: previously discarded
   * ConfigStore_save()'s HAL_StatusTypeDef return -- a flash erase/program failure (page-erase
   * timeout, ECC/write-protect fault, brown-out during the ~22-24.5ms stall, D-2026-09-07-20) after
   * an otherwise-successful calibration went completely unreported: no error bit, and
   * ModeStateMachine_setMode(MODE_IDLE) below ran exactly as if persistence had succeeded. The
   * live-applied flux_offset (MotorHAL_setFluxOffsetRad() above) is correct for THIS session
   * regardless of whether the flash write succeeded -- deliberately not reverted here (only
   * calibration_valid's readiness-gate-visible flag is affected, see below) -- but a host has no
   * way to know the value won't survive a power cycle unless this is reported. Reuses
   * ERROR_CALIBRATION_ERROR (no dedicated "persistence failed" bit exists in this project's error
   * enum, and inventing a new CAN-exposed error bit is out of scope for this fix) -- semantically
   * defensible: the calibration sequence as a whole did not fully complete/persist.
   *
   * *** FIX (2026-09-12, independent verification finding #5/SW-027, see docs/decisions.md;
   * SUPERSEDES this session's earlier SW-020 fix's "restore prior_calibration_valid" approach for
   * the re-calibration case -- see docs/software_issues.md SW-027 for the full reasoning) ***: on
   * save failure, calibration_valid is now set to 0 UNCONDITIONALLY -- never restored to whatever
   * value it held before this attempt. SW-020's original "restore prior value" is correct for a
   * FIRST calibration (prior value was already false, so restoring is a no-op), but wrong for a
   * RE-calibration of an already-valid unit: MotorHAL_setFluxOffsetRad()/ConfigStore_setPolePairs()/
   * setFluxOffsetRad() above already applied the NEW (unpersisted) values unconditionally, so
   * restoring calibration_valid to its prior `true` would vouch for a persisted record that no
   * longer matches what's actually live -- and if ConfigStore_save()'s erase already ran before the
   * program loop failed, the OLD flash record may itself be gone, so "restore" cannot even honestly
   * mean "fall back to the previous good record." Unconditionally invaliding is the safe
   * simplification: it can never falsely claim a persisted calibration, at the cost of requiring a
   * successful recalibration (or an explicit flash reload of a still-good record, if one exists)
   * to re-establish readiness -- strictly tightens, never loosens, the previous disposition. */
  if (ConfigStore_save() != HAL_OK) {
    ConfigStore_setCalibrationValid(0U);
    ModeStateMachine_setErrorBits(ERROR_CALIBRATION_ERROR);
  }
  /* *** NEW (2026-09-12, independent verification finding "calibration's flash save does not
   * acquire the new reservation"/SW-032, see docs/decisions.md) ***: release the reservation
   * acquired above -- on every exit past that point, success or failure, matching the "release on
   * every exit" requirement. Mode is already MODE_IDLE (set atomically by
   * ModeStateMachine_completeCalibrationAndReserveFlash() above) -- the trailing
   * ModeStateMachine_setMode(MODE_IDLE) call this tail used to end with is no longer needed. */
  ModeStateMachine_endFlashOp();

  /* *** FIX (2026-09-12, independent verification finding "controller resets occur after the flash
   * inhibit is released"/SW-038, see docs/decisions.md) ***: this used to call
   * CurrentController_reset(&s_cc)/PositionController_reset(&s_pc) directly from here (main-loop
   * context) -- AFTER the line above releases the flash-op inhibit that was the only thing blocking
   * a CAN-requested energized-mode transition. A host command processed by the FDCAN ISR in that
   * window can enable PWM and start actively driving the new mode (FocController_tick(), the 10kHz
   * TIM1 ISR, computing CurrentController_update()/PositionController_update() output every tick)
   * WHILE this main-loop call is still in the middle of zeroing the same s_cc/s_pc structures --
   * both reset functions perform multiple sequential field writes with no atomicity of their own.
   * The ISR could observe (or write into) a partially-reset struct mid-tick, or have this call
   * clobber state the ISR's own reset+first-update for the new mode had only just established --
   * exactly the "resets occur after the flash inhibit is released" race the reviewer traced.
   *
   * Fixed by DELETING this call rather than fencing it: it was always redundant.
   * FocController_tick() (below) already resets s_cc/s_pc itself, from inside its own single ISR
   * context (no cross-context race possible), the instant it observes `mode != s_prev_mode` -- and
   * ModeStateMachine_completeCalibrationAndReserveFlash() (above) already transitioned s_mode to
   * MODE_IDLE atomically, well before this point, so that ISR-owned reset has already run (on the
   * very next 10kHz tick after the transition, long before this ~22-24.5ms flash write even
   * finishes) by the time this function reaches here. This is the SAME general-purpose mechanism
   * every other mode transition in this codebase already relies on for a clean controller-state
   * reset -- calibration's own tail duplicating it via a second, unsynchronized, main-loop-context
   * call was never necessary and is what created this race. No critical section is needed: removing
   * the redundant write eliminates the race entirely rather than narrowing its window, and avoids
   * adding a multi-field-struct-copy critical section that would otherwise briefly block the 10kHz
   * ISR this same tick, which the reviewer's "short, bounded critical section" alternative would
   * have required trading off. */
}

/* --------------------------------------------------------------------------------------------
 * Public API
 * -------------------------------------------------------------------------------------------- */

/* ---------------------------------------------------------------------------------------------
 * Protection trips (D-FW-2026-10-01-01, 2026-10-09). The board has no hardware overcurrent or
 * desaturation protection (STDRIVE101TR comparator inputs grounded, nFAULT unconnected), so these
 * run in the 10 kHz tick. A trip disables the PWM outputs (coast) and forces MODE_IDLE through the
 * mode state machine, exactly like the watchdog does; the host must re-enter the mode.
 * ------------------------------------------------------------------------------------------- */
#define FOC_OVERCURRENT_FACTOR      1.5f   /* trip at this multiple of the controller current limit */
#define FOC_OVERCURRENT_TRIP_TICKS  3U     /* consecutive ticks (300 us) above the trip current */
/* The trip follows the active limit (D-FW-2026-11-01-10, library OB-02): in the closed-loop and voltage-override modes it is FOC_OVERCURRENT_FACTOR times the lesser of the live current limit and the torque
 * limit (the same effective limit the stall check uses), never below FOC_OVERCURRENT_FLOOR_A and never above the ceiling set at init (1.5 x the configured limit, 7.5 A on 5 A). The floor is the engineer's choice:
 * the 3-tick phase peak with a 0.49 A command was 0.70 A at 80 rad/s (D-FW-2026-10-28-05), 1.43 x, so a trip at exactly 1.5 x a 0.5 A limit (0.75 A) would have no margin against the current-loop ripple. MODE_CALIBRATION
 * keeps the ceiling (its alignment current is fixed at 1.5 A, independent of the limit). */
#define FOC_OVERCURRENT_FLOOR_A     1.0f
#define FOC_DAMPING_COAST_ABOVE_RAD_S  15.0f   /* rotor rad/s: coast (outputs off) above this */
#define FOC_DAMPING_BRAKE_BELOW_RAD_S  10.0f   /* rotor rad/s: short-circuit brake only below this */
static uint8_t s_damping_coasting = 0U;

/* Dead-time voltage compensation (D-FW-2026-10-01-01). With 1 us of dead time at 20 kHz the bridge loses about
 * v_bus x t_dead x f_sw of pole voltage whenever the phase current is non-zero (it follows the diode of the
 * opposite device during the gap). Measured with a static d-axis current: vd = 0.245, 0.440, 0.580, 0.687 V at 0.5,
 * 1.0, 1.5, 2.0 A against R x id = 0.114, 0.229, 0.343, 0.457 V (R = 0.2285 ohm phase), i.e. a roughly constant
 * 0.23 V error that fades at small current. Each phase command is raised by comp x sign(i) (linear through
 * zero over +/-FOC_DEADTIME_COMP_I_A), with comp = fraction x v_bus. */
#define FOC_DEADTIME_COMP_I_A        0.3f
static float s_deadtime_comp_fraction = 0.0065f;   /* bench: 0.004 under-compensates at 2 A, 0.008 over-compensates at 0.5 A */
void FocController_setDeadTimeCompFraction(float fraction) {
  s_deadtime_comp_fraction = (fraction >= 0.f && isfinite(fraction)) ? fraction : 0.f;
}
static float deadTimeSign(float i) {
  float x = i / FOC_DEADTIME_COMP_I_A;
  return (x > 1.f) ? 1.f : ((x < -1.f) ? -1.f : x);
}
#define FOC_ENCODER_TRIP_TICKS      3U     /* consecutive stale-encoder ticks (0.3 ms) before coasting */
/* A sample older than this (3 ms) is no longer trusted for commutation: outputs coast until a fresh sample
 * arrives, without a mode change (D-FW-2026-10-09-36). Bench: a 2 ms sample gap at 90 rad/s drew 11 A. */
#define FOC_ENCODER_COAST_TICKS     30U
static uint8_t s_feedback_coasting = 0U;
#define FOC_BUS_STALE_TRIP_TICKS    100U   /* consecutive stale bus-reading ticks (10 ms) before coasting */
#define FOC_OVERSPEED_DEFAULT_RAD_S  150.0f
#define FOC_OVERSPEED_TRIP_TICKS     20U    /* consecutive ticks (2 ms) above the limit */
static float s_overspeed_trip_rad_s = FOC_OVERSPEED_DEFAULT_RAD_S;
static uint32_t s_overspeed_ticks = 0U;
static uint32_t s_encoder_stale_ticks = 0U;
static uint32_t s_bus_stale_ticks = 0U;
static float s_overcurrent_trip_a = 0.f;   /* 0 = disabled */
static uint32_t s_overcurrent_ticks = 0U;
static volatile float s_overcurrent_trip_active_a = 0.f;   /* the threshold used by the last tick's check (SDO 0x254), 0 until a commutated tick has run */

/* Stall detection (D-FW-2026-10-30-03): demanded vector current >= 90 % of the lesser of the live current limit and the torque limit with the rotor slower than 2 rad/s for 1 s (10600 ticks of 94.1 us). The thresholds are
 * the engineer's choice, no motor rating exists (KGR-20260830-01); a normal start from rest leaves the window in a few ms. */
#define FOC_STALL_CURRENT_FRACTION_DEFAULT  0.9f
#define FOC_STALL_SPEED_RAD_S_DEFAULT       2.0f
#define FOC_STALL_TRIP_MS_DEFAULT           1000U
#define FOC_STALL_TICKS_PER_10_MS           106U    /* 10.6 ticks per ms: 94.1 us ticks, rounded so that 1000 ms = 10600 ticks as before */
/* Runtime parameters (D-FW-2026-11-01-14, library OB-04): SDO 0x258 / 0x25C / 0x260, RAM only, defaults at every boot (a bad stored value must not be able to disable the trip). Accepted range is
 * FRACTION 0.5 to 1.0, SPEED 0.5 to 20 rad/s rotor side (the same unit as the check), TIME 100 to 10000 ms; anything else is refused whole. */
static volatile float s_stall_fraction = FOC_STALL_CURRENT_FRACTION_DEFAULT;
static volatile float s_stall_speed_rad_s = FOC_STALL_SPEED_RAD_S_DEFAULT;
static volatile uint32_t s_stall_trip_ticks = (FOC_STALL_TRIP_MS_DEFAULT * FOC_STALL_TICKS_PER_10_MS) / 10U;
uint8_t FocController_setStallParams(float fraction, float speed_rad_s, uint32_t trip_ms) {
  if (!(fraction >= 0.5f && fraction <= 1.0f) || !(speed_rad_s >= 0.5f && speed_rad_s <= 20.0f) || trip_ms < 100U || trip_ms > 10000U) {
    return 0U;
  }
  s_stall_fraction = fraction;
  s_stall_speed_rad_s = speed_rad_s;
  s_stall_trip_ticks = (trip_ms * FOC_STALL_TICKS_PER_10_MS) / 10U;
  return 1U;
}
static uint32_t s_stall_ticks = 0U;
/* After a closed-loop to closed-loop request the current target restarts from 0 and the outer loop needs a few ms to refill it: those ticks must not drain the stall counter, or a host that alternates modes every 100 ms keeps a blocked rotor from ever tripping (D-FW-2026-10-30-17). Qualifying ticks still count. */
#define FOC_STALL_GRACE_TICKS          1000U   /* about 94 ms */
static uint32_t s_stall_grace_ticks = 0U;

#define FOC_CURRENT_SENSE_COAST_TICKS  2U   /* ticks in a row without a completed injected sequence: stop driving */
#define FOC_CURRENT_SENSE_TRIP_TICKS   4U   /* ... and trip to IDLE with ERROR_CURRENT_SENSE_FAULT */

static void feedbackCoast(void) {
  if (!s_feedback_coasting) {
    (void)MotorHAL_disablePWM();
    s_feedback_coasting = 1U;
  }
}

static void tripToIdle(uint32_t error_bits) {
  ModeStateMachine_setErrorBits(error_bits);
  ModeStateMachine_setMode(MODE_IDLE);
}

void FocController_setOvercurrentTripA(float trip_a) {
  s_overcurrent_trip_a = (trip_a > 0.f && isfinite(trip_a)) ? trip_a : 0.f;
}

float FocController_getActiveOvercurrentTripA(void) {
  return s_overcurrent_trip_active_a;
}

void FocController_setOverspeedTripRadS(float rad_s) {
  s_overspeed_trip_rad_s = (rad_s > 0.f && isfinite(rad_s)) ? rad_s : 0.f;
}

/* ---- Bus-voltage policy, library D-KB-2026-10-02-02 (see foc_controller.h) ---- */
#define FOC_BUS_OV_TRIP_V               25.6f
#define FOC_BUS_OV_CLEAR_V              25.4f
#define FOC_BUS_UV_WARN_V               21.0f
#define FOC_BUS_UV_WARN_HYST_V          0.2f    /* engineer's choice, not in the decision */
#define FOC_BUS_UV_FAULT_V              20.0f
#define FOC_BUS_UV_FAULT_DEBOUNCE_MS    300U    /* decision: 200 to 500 ms starting point, tune on bench */
#define FOC_BUS_UV_RAMP_MS              500U    /* engineer's choice: current limit to zero over this time */
#define FOC_BUS_UV_WARN_LIMIT_SCALE     0.5f    /* engineer's choice: warning = half the current limit */
#define FOC_BUS_OV_SAMPLES              2U
static float s_ov_trip_v = FOC_BUS_OV_TRIP_V, s_ov_clear_v = FOC_BUS_OV_CLEAR_V;
static float s_uv_warn_v = FOC_BUS_UV_WARN_V, s_uv_fault_v = FOC_BUS_UV_FAULT_V;
static volatile uint8_t s_bus_ov_active = 0U, s_bus_uv_warn = 0U, s_bus_uv_latched = 0U;
static float s_i_limit_base = 0.f;

static void applyCurrentLimitScale(float scale) {
  s_cc.i_limit = s_i_limit_base * scale;
}

void FocController_setBusPolicy(float ov_trip_v, float ov_clear_v, float uv_warn_v, float uv_fault_v) {
  s_ov_trip_v = ov_trip_v; s_ov_clear_v = ov_clear_v; s_uv_warn_v = uv_warn_v; s_uv_fault_v = uv_fault_v;
}

uint32_t FocController_getBusStatus(void) {
  return (uint32_t)s_bus_ov_active | ((uint32_t)s_bus_uv_warn << 1) | ((uint32_t)s_bus_uv_latched << 2);
}

uint8_t FocController_busEntryAllowed(void) {
  if (!MotorHAL_hasBusVoltageEverBeenMeasured()) {
    return 0U;
  }
  MotorHAL_Feedback fb;
  MotorHAL_getFeedback(&fb);
  if (fb.v_bus < s_uv_fault_v) {
    return 0U;
  }
  if (s_bus_uv_latched) {
    if (fb.v_bus <= s_uv_warn_v) {
      return 0U;
    }
    s_bus_uv_latched = 0U;                       /* bus recovered above the release level and the host is re-entering */
    applyCurrentLimitScale(s_bus_uv_warn ? FOC_BUS_UV_WARN_LIMIT_SCALE : 1.0f);
  }
  return 1U;
}

void FocController_serviceBusPolicy(void) {
  static uint32_t last_sample_tick = 0U, ov_samples = 0U, uv_start_ms = 0U, ramp_start_ms = 0U;
  static uint8_t uv_timing = 0U, ramping = 0U;
  uint32_t tick = MotorHAL_getBusVoltageSampleTickCycles();
  if (tick == last_sample_tick || !MotorHAL_hasBusVoltageEverBeenMeasured()) {
    return;
  }
  last_sample_tick = tick;
  MotorHAL_Feedback fb;
  MotorHAL_getFeedback(&fb);
  float v = fb.v_bus;
  uint32_t now = HAL_GetTick();
  uint8_t energized = ModeStateMachine_isEnergized();

  if (!s_bus_ov_active) {
    if (v > s_ov_trip_v) {
      if (++ov_samples >= FOC_BUS_OV_SAMPLES) {
        s_bus_ov_active = 1U;
        if (energized) { ModeStateMachine_setErrorBits(ERROR_OVER_VOLTAGE); }
      }
    } else {
      ov_samples = 0U;
    }
  } else if (v < s_ov_clear_v) {
    s_bus_ov_active = 0U;
    ov_samples = 0U;
  }
  if (s_bus_ov_active && energized) {
    /* Also while energized with the bus already above the trip (entry at 25.8 V raised nothing before, D-FW-2026-10-30-06). */
    ModeStateMachine_setErrorBits(ERROR_OVER_VOLTAGE);
  }

  if (!s_bus_uv_warn) {
    if (v < s_uv_warn_v) {
      s_bus_uv_warn = 1U;
      if (energized) { ModeStateMachine_setErrorBits(ERROR_UNDER_VOLTAGE_WARN); }
    }
  } else if (v > s_uv_warn_v + FOC_BUS_UV_WARN_HYST_V) {
    s_bus_uv_warn = 0U;
  }

  float scale = s_bus_uv_warn ? FOC_BUS_UV_WARN_LIMIT_SCALE : 1.0f;
  if (!s_bus_uv_latched) {
    if (v < s_uv_fault_v && energized) {
      if (!uv_timing) {
        uv_timing = 1U;
        uv_start_ms = now;
      } else if ((now - uv_start_ms) >= FOC_BUS_UV_FAULT_DEBOUNCE_MS) {
        s_bus_uv_latched = 1U;
        ramping = 1U;
        ramp_start_ms = now;
        ModeStateMachine_setErrorBits(ERROR_UNDER_VOLTAGE_FAULT);
      }
    } else {
      uv_timing = 0U;
    }
  }
  if (s_bus_uv_latched) {
    uv_timing = 0U;
    if (ramping) {
      uint32_t elapsed = now - ramp_start_ms;
      if (elapsed >= FOC_BUS_UV_RAMP_MS) {
        ramping = 0U;
        ModeStateMachine_setMode(MODE_IDLE);     /* ramp finished: outputs off, fault stays latched */
        scale = 0.f;
      } else {
        scale = FOC_BUS_UV_WARN_LIMIT_SCALE * (1.0f - (float)elapsed / (float)FOC_BUS_UV_RAMP_MS);
      }
    } else {
      scale = 0.f;
    }
  }
  applyCurrentLimitScale(scale);
}

void FocController_init(void) {
  CurrentController_init(&s_cc);
  PositionController_init(&s_pc);
  s_position_decim_counter = 0U;
  s_prev_mode = ModeStateMachine_getMode();
  s_calibration_requested = 0U;
  s_position_loop_prev_sample_tick_cycles = 0U;
  s_position_loop_time_initialized = 0U;
  s_encoder_gap_since_last_position_update = 0U;

  /* Wire the current-loop limit to config_store.h's placeholder, per this session's task brief --
   * "wire your current controller's limit to read through that placeholder... rather than
   * inventing a separate unlinked constant." Converted mA -> A. Still a conservative placeholder
   * (KGR-20260830-01 open), just no longer unenforced. */
  const ConfigStore_Data *cfg = ConfigStore_getData();
  s_cc.i_limit = (float)cfg->current_limit_placeholder_mA / 1000.f;
  FocController_setOvercurrentTripA(s_cc.i_limit * FOC_OVERCURRENT_FACTOR);
  /* Bus-voltage thresholds are compiled parameters (library D-KB-2026-10-02-02); the config placeholders stay unused. */
  s_i_limit_base = s_cc.i_limit;
}

void FocController_tick(void) {
  s_tick_count++;
  MotorHAL_Feedback fb;
  MotorHAL_getFeedback(&fb);   /* fast path, ISR-safe -- see motor_hal.h */
  MotorHAL_serviceCurrentSenseFreshness();   /* D-FW-2026-10-29-05: once per tick, here only */
  uint8_t current_sense_stale_ticks = MotorHAL_getCurrentSenseStaleTicks();

  /* *** NEW (2026-09-12, independent verification finding SW-002/SW-004, see docs/decisions.md)
   * ***: a coherent snapshot of the encoder's mechanical angle, health, and sample timestamp,
   * read together (MotorHAL_getEncoderSnapshot(), motor_hal.c) instead of via three separate
   * accessor calls that could observe fields from two different MotorHAL_pollEncoder() polls.
   * `encoder_healthy` is used below to suppress closed-loop/commutated output when the encoder is
   * known-bad -- previously encoder health was checked only at mode-ENTRY time
   * (mode_state_machine.c's readiness gate); a magnet dropout or I2C fault occurring AFTER a
   * closed-loop mode was already entered was never re-checked here, so this tick would keep
   * computing and applying real phase voltages from a stale/garbage commutation angle
   * indefinitely. This does not change or gate the operating MODE itself (no new fault-response
   * philosophy, no mode transition from ISR context) -- it only refuses to act on feedback this
   * tick already knows is unhealthy, the same "don't compute output from data you know is bad"
   * correctness property MODE_CALIBRATION's own per-sample checks already apply in
   * runCalibrationSequence(). */
  float mech_angle;
  uint8_t encoder_healthy;
  uint32_t sample_tick_cycles;
  MotorHAL_getEncoderSnapshot(&mech_angle, &encoder_healthy, &sample_tick_cycles);
  /* *** NEW (2026-09-12, independent verification finding C/SW-018, see docs/decisions.md) ***:
   * health (transaction/magnet-detect result) and freshness (sample age) are deliberately separate
   * checks -- see MotorHAL_isEncoderHealthy()'s doc comment. A commutated mode must not act on a
   * sample that is technically "healthy" (last I2C transaction succeeded) but old enough that the
   * main loop has stopped refreshing it (e.g. stalled somewhere other than MotorHAL_pollEncoder()
   * itself) -- MotorHAL_isEncoderHealthy() alone cannot detect that.
   *
   * *** FIX (2026-09-12, independent verification finding #3/SW-025, see docs/decisions.md) ***:
   * a plain `now - sample` age check over a fixed-width cycle counter is periodic by construction
   * -- if the sample stops advancing entirely for longer than one full DWT wrap (~26.8s at this
   * MCU's 160MHz core clock), the computed age wraps back into the "fresh" range even though the
   * sample never actually changed. Replaced with a saturating, wrap-immune tracker
   * (MotorHAL_checkFreshnessTracked(), motor_hal.c) that detects staleness via bit-exact equality
   * on the sample timestamp (immune to wraparound -- same technique
   * runCalibrationSequence()'s own pollEncoderAndCheckFresh() already uses) and latches "not fresh"
   * with a saturating call counter (driven by this function's own reliable 10kHz TIM1-ISR cadence)
   * until a genuinely new sample lands. Scoped to this call site only -- see
   * docs/software_issues.md SW-025 for why mode_state_machine.c's one-shot mode-entry gate keeps
   * the plain age check. */
  static MotorHAL_FreshnessTracker s_encoder_freshness_tracker = {0U, 0U, 0U};
  uint8_t encoder_ready = encoder_healthy
      && MotorHAL_checkFreshnessTracked(&s_encoder_freshness_tracker, sample_tick_cycles,
                                         MOTOR_HAL_ENCODER_MAX_STALE_TICKS);
  static MotorHAL_FreshnessTracker s_encoder_coast_tracker = {0U, 0U, 0U};
  uint8_t encoder_fresh_short = encoder_healthy
      && MotorHAL_checkFreshnessTracked(&s_encoder_coast_tracker, sample_tick_cycles,
                                         FOC_ENCODER_COAST_TICKS);
  /* *** FIX (2026-09-12, independent verification finding "encoder recovery still computes
   * elapsed time across an arbitrarily long dropout"/SW-035, see docs/decisions.md) ***: latch,
   * every tick, that a gap happened -- consumed at the next decimated position-loop update (see
   * s_encoder_gap_since_last_position_update's own doc comment above). Set unconditionally here
   * (not just inside the decimated block) so a gap occurring entirely between two decimated
   * updates is still caught regardless of exact FOC_POSITION_LOOP_DECIM alignment. */
  if (!encoder_ready) {
    s_encoder_gap_since_last_position_update = 1U;
    /* *** FIX (2026-09-12, independent verification finding "encoder loss does not immediately
     * invalidate the velocity-ready flag"/SW-043, see docs/decisions.md) ***: previously
     * s_pc.velocity_valid was left untouched here -- it is only ever written inside
     * PositionController_update(), which only runs on a decimated tick, and only when
     * encoder_ready is true (the outer `if (encoder_ready)` gate around the decimated block,
     * below). That meant a loss shorter than one decimation period (up to
     * FOC_POSITION_LOOP_DECIM-1 = 4 ticks, ~400us) could recover -- encoder_ready flipping false
     * then true again -- entirely BETWEEN two decimated updates, with velocity_valid never once
     * getting a chance to be cleared: output was correctly suppressed by `!encoder_ready` for the
     * duration of the loss itself, but the instant encoder_ready flipped back true,
     * SW-040's `velocity_feedback_ready` output-gate check found velocity_valid still true (stale
     * from before the loss) and let MODE_POSITION/MODE_VELOCITY output resume immediately, using
     * the previous torque/current target, up to 4 ticks before the position loop's own recovery
     * reseed would have genuinely invalidated it. Fixed by invalidating velocity_valid HERE,
     * immediately, in the same tick the loss is detected -- every tick this fires, not just on
     * decimated ticks, matching s_encoder_gap_since_last_position_update's own unconditional
     * per-tick latch immediately above. This does not touch or conflict with SW-042's
     * new_sample_since_last_update fix: that fix's "no new sample yet" case never sets
     * encoder_ready false in the first place (the freshness tracker tolerates a repeated-but-fresh
     * sample within its own stale-tick budget), so this line never fires for an ordinary
     * duplicate sample -- only for a genuine, tracked loss. Combined with SW-042's requirement
     * that the decimated block's reseed tick (dt=0) still leaves velocity_valid false, and only a
     * SUBSEQUENT genuinely-new sample sets it true again, this closes the window completely:
     * output stays suppressed for the entire loss AND the recovery reseed, resuming only once a
     * real second post-recovery sample re-establishes velocity, not merely once encoder_ready
     * flips back true. */
    s_pc.velocity_valid = 0U;
  }

  /* *** FIX (2026-09-12, independent verification finding "bus-voltage freshness reaccepts a
   * frozen reading after counter wrap"/SW-033, see docs/decisions.md) ***: same wrap-immune
   * saturating-tracker design as encoder_ready above, replacing SW-026's plain age check (which
   * reintroduced the exact SW-025 periodicity bug -- a v_bus acquisition frozen at the ADC level
   * can persist indefinitely while everything else, including this tick, keeps running normally,
   * unlike a full main-loop stall). Computed here, UNCONDITIONALLY every tick -- not inline inside
   * the output gate's short-circuited boolean expression below -- specifically so the tracker's own
   * call cadence is never gated on `is_commutated_mode` or anything else: a conditionally-invoked
   * tracker would report a false "first sample is fresh" the instant a commutated mode is entered
   * after an extended stale-and-uninvoked period, which would defeat the fix.
   *
   * `MotorHAL_hasBusVoltageEverBeenMeasured()` is ANDed in first (short-circuiting the tracker call
   * while false) to close a separate gap: the tracker's own "first call is always fresh" rule would
   * otherwise report v_bus fresh the very first time this runs, even before BusVoltage_service()
   * has ever actually succeeded. Safe to short-circuit on THIS condition specifically (unlike
   * `is_commutated_mode`): it starts false and, once true, never becomes false again, so skipping
   * the tracker call while it's false never hides a real staleness transition -- exactly the same
   * reasoning `encoder_healthy` gating the encoder's own tracker call above already relies on. */
  static MotorHAL_FreshnessTracker s_bus_voltage_freshness_tracker = {0U, 0U, 0U};
  uint8_t bus_voltage_fresh = MotorHAL_hasBusVoltageEverBeenMeasured()
      && MotorHAL_checkFreshnessTracked(&s_bus_voltage_freshness_tracker,
                                         MotorHAL_getBusVoltageSampleTickCycles(),
                                         MOTOR_HAL_BUS_VOLTAGE_MAX_STALE_TICKS);

  MSM_Mode mode = ModeStateMachine_getMode();
  if (mode != s_prev_mode) {
    /* Closed-loop to closed-loop request (CURRENT, TORQUE, VELOCITY, POSITION) while the loop was driving normally: keep the current PI integrators, which hold the back-EMF
     * voltage the rotor needs at its present speed, and only zero the targets. A full reset restarts the PI from zero volts, a short circuit of the windings until the
     * integrator has rebuilt: 6.5 A 3-tick peak on a VELOCITY to POSITION request at 72 rad/s, 1.7 to 2.0 A at 20 rad/s (T-2026-10-29-04, D-FW-2026-10-29-03). */
    uint8_t keep_pi = (s_prev_mode == MODE_CURRENT || s_prev_mode == MODE_TORQUE || s_prev_mode == MODE_VELOCITY || s_prev_mode == MODE_POSITION)
        && (mode == MODE_CURRENT || mode == MODE_TORQUE || mode == MODE_VELOCITY || mode == MODE_POSITION)
        && !s_damping_coasting && !s_feedback_coasting;
    s_damping_coasting = 0U;   /* entering any mode: ModeStateMachine_setMode() has just (re)enabled the outputs */
    s_feedback_coasting = 0U;
    if (keep_pi) {
      /* closed-loop to closed-loop request: the stall timer keeps running, a host that alternates modes must not defeat it (reviewer 2, D-FW-2026-10-30-15) */
      s_cc.i_q_target = 0.f;
      s_cc.i_d_target = 0.f;
      s_stall_grace_ticks = FOC_STALL_GRACE_TICKS;
    } else {
      s_stall_ticks = 0U;
      s_stall_grace_ticks = 0U;   /* new session (from IDLE/DAMPING/DISABLED/override): start the stall timer from zero, the counter is only updated inside the commutated block (reviewer F3, D-FW-2026-10-30-09) */
      CurrentController_reset(&s_cc);
    }
    PositionController_reset(&s_pc);
    s_prev_mode = mode;
  }

  float i_a = fb.i_a, i_b = fb.i_b, i_c = fb.i_c;
  if (FOC_PHASE_ORDER < 0) {
    float t = i_a;
    i_a = i_c;
    i_c = t;
  }

  float i_alpha, i_beta;
  FOC_clarkTransform(&i_alpha, &i_beta, i_a, i_b, i_c);
  float sin_theta = sinf(fb.theta_e);
  float cos_theta = cosf(fb.theta_e);
  float i_q, i_d;
  FOC_parkTransform(&i_q, &i_d, i_alpha, i_beta, sin_theta, cos_theta);

  s_cc.i_a_measured = i_a;
  s_cc.i_b_measured = i_b;
  s_cc.i_c_measured = i_c;
  s_cc.i_alpha_measured = i_alpha;
  s_cc.i_beta_measured = i_beta;
  /* *** FIX (2026-09-11, code-review finding, see docs/decisions.md) ***: i_q_measured/i_d_measured
   * are the Park transform of the phase currents into the theta_e-referenced rotating frame.
   * During MODE_CALIBRATION, runCalibrationSequence() (main-loop context) deliberately hijacks
   * theta_e's inputs -- MotorHAL_setPolePairs(1)/setFluxOffsetRad(0) -- to get a raw
   * mechanical-angle substitute for its own open-loop sweep math (see that function's own comment).
   * theta_e during that window is NOT the real electrical angle, so Park-transforming through it
   * produces meaningless i_q/i_d. i_a/i_b/i_c/i_alpha/i_beta above are unaffected (Clark transform
   * doesn't depend on theta_e) and stay live throughout. Freezing i_q_measured/i_d_measured at
   * their pre-calibration values instead of publishing garbage keeps
   * PARAM_CURRENT_CONTROLLER_I_Q/D_MEASURED meaningful to a host polling during calibration --
   * matches MODE_CALIBRATION's own switch case below, which likewise doesn't touch the current
   * controller. */
  if (mode != MODE_CALIBRATION) {
    s_cc.i_q_measured = i_q;
    s_cc.i_d_measured = i_d;
  }

  /* Decimated position/velocity cascade -- see foc_controller.h for the real-achievable-rate
   * caveat vs. this nominal 2kHz label.
   *
   * *** FIX (2026-09-11, code-review finding #3/5; corrected 2026-09-12, independent verification
   * finding B/SW-017) ***: dt is the REAL elapsed time between the two encoder samples actually
   * used (via the snapshot's sample_tick_cycles, captured in MotorHAL_pollEncoder(), which only
   * runs at the main loop's real ~1-1.1kHz rate -- see motor_hal.h), not this decimation period's
   * fixed nominal value. If MotorHAL_pollEncoder() has not produced a new sample since the last
   * time this ran, sample_tick_cycles is unchanged -- see the new_sample_since_last_update gate
   * below (SW-042) for how that case is now handled; it no longer reaches
   * PositionController_update() as a dt=0 call at all. Subtraction happens in the RAW CYCLE domain (wraps
   * cleanly at exactly 2^32, ~26.8s at this MCU's 160MHz core clock) and is converted to seconds
   * only AFTER subtracting -- SW-017 fixed a real regression where the previous version divided a
   * cycle count into microseconds BEFORE storing it, which wrapped at ~26,843,545 (not 2^32),
   * breaking this exact wraparound-safe-subtraction assumption once every ~26.8s of runtime. */
  s_position_decim_counter++;
  if (s_position_decim_counter >= FOC_POSITION_LOOP_DECIM) {
    s_position_decim_counter = 0U;

    /* *** FIX (2026-09-12, independent verification finding #7/SW-029, see docs/decisions.md) ***:
     * the whole block below (position/velocity update, prev-sample-tick bookkeeping, torque filter)
     * is now gated on `encoder_ready`, computed at the top of this tick -- previously
     * PositionController_update() ran UNCONDITIONALLY here, well before the is_commutated_mode
     * output gate further down, so an unhealthy or stale encoder sample could still corrupt
     * PositionController's internal state (multi-turn n_rotations, velocity finite-difference,
     * velocity_integrator) even though the final PWM output was correctly suppressed. Confirmed via
     * as5600.c that a fresh-but-unhealthy sample is a real case (RAW_ANGLE I2C read succeeds,
     * updating raw_angle/raw_angle_tick_cycles, while the separate STATUS read fails, setting
     * fault=1) -- not a merely theoretical concern. Skipping (rather than still calling with a
     * "safe" substitute angle) holds all of PositionController's state at its last-known-good
     * value, the same zero-order-hold convention already used for v_bus/theta_e elsewhere in this
     * codebase. Residual, inherent limitation (not introduced by this fix): a dropout spanning more
     * than roughly half a mechanical revolution can still mis-resolve the multi-turn unwrap
     * direction at recovery -- logged in docs/hardware_validation_issues.md, not solved here (would
     * need an absolute multi-turn source this board doesn't have).
     *
     * *** FIX (2026-09-12, independent verification finding "encoder recovery still computes
     * elapsed time across an arbitrarily long dropout"/SW-035, see docs/decisions.md) ***: this
     * comment previously claimed "dt at the next good sample is still the real elapsed time across
     * the whole gap (correct, not synthetically shortened)" -- WRONG. `s_position_loop_prev_sample_
     * tick_cycles` being only advanced on this branch does NOT make the subsequent raw-cycle
     * subtraction correct across an arbitrary gap: that subtraction is only valid modulo 2^32
     * (~26.8s at this MCU's 160MHz core clock), exactly the same class of bug SW-025/SW-033 already
     * fixed elsewhere. A dropout longer than that wraps into a plausible-looking but WRONG (falsely
     * SMALL) dt on recovery, and PositionController_update() then divides the real (possibly large)
     * accumulated position change by that false dt, producing a large, spurious
     * velocity_measured -- exactly the failure mode a velocity-error-driven torque loop must not
     * act on. Fixed: `s_encoder_gap_since_last_position_update` (set on every tick where
     * encoder_ready is false, see its own doc comment) forces this update to RESEED instead of
     * differentiate whenever a gap of ANY length was detected since the last update -- matching
     * `s_position_loop_time_initialized`'s existing very-first-sample handling exactly, rather than
     * attempting to reconstruct how long an unbounded gap actually was.
     *
     * *** FIX (2026-09-12, independent verification finding "normal repeated encoder samples now
     * interrupt position/velocity output"/SW-042, see docs/decisions.md) ***: this board's AS5600L
     * I2C poll cadence (~800-900us, main-loop-bound) is SLOWER than this decimated position loop's
     * own nominal period (~500us at 10kHz/FOC_POSITION_LOOP_DECIM=5) -- so it is entirely ordinary,
     * not a fault, for `sample_tick_cycles` to be UNCHANGED from the last time this block ran: no
     * gap ever occurred (`encoder_ready` stayed continuously true the whole time), simply no new
     * sample had arrived yet. Before this fix, that case still fell into the `else` branch below,
     * where `elapsed_cycles` computes to exactly 0 (same timestamp subtracted from itself), giving
     * `dt=0.0f` -- numerically IDENTICAL to a genuine post-gap reseed's explicit `dt=0.f`, with
     * nothing to tell the two apart once dt reaches PositionController_update(). Since SW-040 added
     * `velocity_valid = (dt_s > 1e-6f)`, this ordinary sample-and-hold case started incorrectly
     * clearing `velocity_valid` on every occurrence -- given the timing relationship above, that
     * meant roughly every OTHER decimated tick, turning routine slower-encoder-than-control-loop
     * operation into near-continuous MODE_POSITION/MODE_VELOCITY output suppression.
     * `new_sample_since_last_update` distinguishes this ordinary case explicitly (bit-exact equality
     * on `sample_tick_cycles`, immune to the same wraparound concern the rest of this design already
     * accounts for) from the two cases that DO need to run this block: a genuine gap/reseed
     * (`s_encoder_gap_since_last_position_update`) or an ordinary genuinely-new sample. When NONE of
     * the three conditions below hold, this decimated tick simply does nothing: position_measured,
     * velocity_measured, velocity_valid, torque_setpoint, and i_q_target all stay exactly at their
     * last values -- "retain the last valid velocity and held command without recomputing the
     * derivative or accumulating the velocity integrator," the reviewer's own recommendation,
     * satisfied by not calling PositionController_update() at all rather than by adding yet another
     * flag into it. */
    if (encoder_ready) {
      uint8_t new_sample_since_last_update =
          (sample_tick_cycles != s_position_loop_prev_sample_tick_cycles);
      if (new_sample_since_last_update || s_encoder_gap_since_last_position_update
          || !s_position_loop_time_initialized) {
        float dt;
        if (!s_position_loop_time_initialized || s_encoder_gap_since_last_position_update) {
          dt = 0.f;
          s_position_loop_time_initialized = 1U;
        } else {
          uint32_t elapsed_cycles = sample_tick_cycles - s_position_loop_prev_sample_tick_cycles;
          dt = (float)elapsed_cycles / (float)SystemCoreClock;
        }
        s_position_loop_prev_sample_tick_cycles = sample_tick_cycles;
        s_encoder_gap_since_last_position_update = 0U;

        PositionController_update(&s_pc, (uint8_t)mode, mech_angle, dt);

        /* *** FIX (2026-09-11, code-review finding, see docs/decisions.md) ***: skip during
         * MODE_CALIBRATION, same reasoning as the i_q_measured/i_d_measured freeze above --
         * torque_instant is derived from i_q_measured, which is itself frozen (not garbage) during
         * calibration now, but explicitly skipping this update too keeps the low-pass filter state
         * from ever seeing even a single freeze-input tick and makes the "frozen during calibration"
         * behavior unambiguous rather than relying on the upstream freeze alone. */
        if (mode != MODE_CALIBRATION) {
          float torque_instant = s_pc.torque_constant * s_cc.i_q_measured * s_pc.gear_ratio;
          s_pc.torque_measured += s_pc.torque_filter_alpha * (torque_instant - s_pc.torque_measured);
        }

        if (mode == MODE_POSITION || mode == MODE_VELOCITY || mode == MODE_TORQUE) {
          float kt_gr = s_pc.torque_constant * s_pc.gear_ratio;
          if (kt_gr > 1e-6f) {
            s_cc.i_q_target = s_pc.torque_setpoint / kt_gr;
          }
          s_cc.i_d_target = 0.f;
        }
      }
    }
  }

  /* *** NEW (2026-09-12, independent verification findings SW-002/C/SW-018, see
   * docs/decisions.md) ***: every mode below this point computes and applies a commutated phase
   * voltage derived from fb.theta_e (itself derived from the encoder). If the encoder snapshot
   * taken at the top of this tick is unhealthy OR stale, skip that computation entirely and
   * command neutral duty instead -- the same zero-differential-voltage output already used during
   * every mode TRANSITION (mode_state_machine.c) and during MODE_DAMPING's own case below, not a
   * new output convention. This does not change `mode` itself or set any new error bit
   * (MotorHAL_pollEncoder() already reports ERROR_ENCODER_FAULT via the existing passive-reporting
   * convention) -- it only prevents this tick from acting on feedback it already knows is bad or
   * too old to trust.
   *
   * *** FIX (2026-09-12, independent verification finding #4/SW-026, hardened 2026-09-12,
   * independent verification finding SW-033, see docs/decisions.md) ***: also refuse to act if the
   * latest bus-voltage acquisition is stale (`bus_voltage_fresh`, computed unconditionally above
   * via the same wrap-immune tracker design as `encoder_ready` -- see that computation's own doc
   * comment for why SW-026's original plain age check was insufficient) -- every commutated-mode
   * branch below normalizes its commanded voltage by fb.v_bus (applyPhaseVoltages()'s duty
   * conversion, and the v_bus/sqrt(3) override-mode ceilings), so a BusVoltage_service() acquisition
   * failure silently retaining a stale v_bus (bus_voltage.c's documented zero-order-hold behavior)
   * must not let this tick keep normalizing/clamping against a value it can no longer prove is
   * current. Same neutral-duty fallback, no new output convention. */
  uint8_t is_commutated_mode = (mode == MODE_CURRENT || mode == MODE_TORQUE
      || mode == MODE_VELOCITY || mode == MODE_POSITION || mode == MODE_VQD_OVERRIDE
      || mode == MODE_VALPHABETA_OVERRIDE || mode == MODE_VABC_OVERRIDE);
  /* *** FIX (2026-09-12, independent verification finding "encoder recovery avoids the false delta
   * but resumes control using stale velocity and integrators"/SW-040, see docs/decisions.md) ***:
   * `encoder_ready` alone proves a fresh ANGLE sample exists -- it says nothing about whether
   * PositionController's velocity_measured is itself trustworthy yet, since a velocity estimate
   * needs two samples spanning a real dt, not one (see PositionController.velocity_valid's own doc
   * comment, position_controller.h). Without this, MODE_POSITION/MODE_VELOCITY could resume
   * commutated output the instant encoder_ready flips true after a dropout -- up to
   * FOC_POSITION_LOOP_DECIM-1 ticks before the decimated position loop even runs its own
   * dt-reseed/revalidation logic below -- using whatever i_q_target the LAST (pre-dropout)
   * decimated update had computed from a torque_setpoint PositionController_update() itself now
   * refuses to recompute from stale velocity. Only meaningful for MODE_POSITION/MODE_VELOCITY:
   * MODE_TORQUE passes torque_target straight through without touching velocity_measured, and
   * MODE_CURRENT/the override modes don't go through PositionController's cascade at all. */
  uint8_t velocity_feedback_ready = (mode != MODE_POSITION && mode != MODE_VELOCITY)
      || s_pc.velocity_valid;
  /* Frozen current samples (D-FW-2026-10-29-05): the injected ADC sequences stopped completing. The current PI and the overcurrent trip below would work on the
   * last values: with the ADC stopped for 23 ms at standstill the phase current ran up to 6.1 A (3-tick peak seen when the samples came back) with no trip and no error.
   * Coast after FOC_CURRENT_SENSE_COAST_TICKS ticks without a fresh sample, trip to IDLE after FOC_CURRENT_SENSE_TRIP_TICKS. In normal operation the count is 0
   * (two injected sequences complete per tick period). */
  if (is_commutated_mode && current_sense_stale_ticks >= FOC_CURRENT_SENSE_COAST_TICKS) {
    if (current_sense_stale_ticks >= FOC_CURRENT_SENSE_TRIP_TICKS) {
      tripToIdle(ERROR_CURRENT_SENSE_FAULT);
      return;
    }
    feedbackCoast();
    return;
  }
  if (is_commutated_mode || mode == MODE_CALIBRATION) {
    /* Overcurrent: any phase above the trip for FOC_OVERCURRENT_TRIP_TICKS in a row. Skipped until the
     * current offsets are valid this boot (before that the readings are meaningless, e.g. 75 A). */
    if (s_overcurrent_trip_a > 0.f && MotorHAL_areCurrentOffsetsValid()) {
      float trip_a = s_overcurrent_trip_a;
      if (mode != MODE_CALIBRATION) {
        float lim = s_cc.i_limit;
        float kt_gr = s_pc.torque_constant * s_pc.gear_ratio;
        if (kt_gr > 1e-6f && s_pc.torque_limit / kt_gr < lim) {
          lim = s_pc.torque_limit / kt_gr;
        }
        float scaled = FOC_OVERCURRENT_FACTOR * ((lim > 0.f) ? lim : 0.f);
        if (scaled < FOC_OVERCURRENT_FLOOR_A) {
          scaled = FOC_OVERCURRENT_FLOOR_A;
        }
        if (scaled < trip_a) {
          trip_a = scaled;
        }
      }
      s_overcurrent_trip_active_a = trip_a;
      float ia = (fb.i_a < 0.f) ? -fb.i_a : fb.i_a;
      float ib = (fb.i_b < 0.f) ? -fb.i_b : fb.i_b;
      float ic = (fb.i_c < 0.f) ? -fb.i_c : fb.i_c;
      float imax = (ia > ib) ? ia : ib;
      imax = (imax > ic) ? imax : ic;
      if (imax > trip_a) {
        if (++s_overcurrent_ticks >= FOC_OVERCURRENT_TRIP_TICKS) {
          s_overcurrent_ticks = 0U;
          tripToIdle(ERROR_OVER_CURRENT);
          return;
        }
      } else {
        s_overcurrent_ticks = 0U;
      }
    }
    /* Stall: the current demand is pinned at its limit (the clamped target, not the noisy measurement) with no rotation. Leaky counter: a tick that does not meet the
     * condition takes 8 back, so encoder-noise on the speed does not restart the timer but a normal start from rest (a few ms at the limit) drains at once. */
    if ((mode == MODE_CURRENT || mode == MODE_TORQUE || mode == MODE_VELOCITY || mode == MODE_POSITION) && s_pc.velocity_valid && s_cc.i_limit > 0.f) {
      float lim = s_cc.i_limit;
      float kt_gr = s_pc.torque_constant * s_pc.gear_ratio;
      if (kt_gr > 1e-6f && s_pc.torque_limit / kt_gr < lim) {
        lim = s_pc.torque_limit / kt_gr;
      }
      float demand = sqrtf(s_cc.i_q_target * s_cc.i_q_target + s_cc.i_d_target * s_cc.i_d_target);
      if (demand >= s_stall_fraction * lim && fabsf(s_pc.velocity_measured) * s_pc.gear_ratio < s_stall_speed_rad_s) {
        if (++s_stall_ticks >= s_stall_trip_ticks) {
          s_stall_ticks = 0U;
          tripToIdle(ERROR_STALL);
          return;
        }
      } else if (s_stall_grace_ticks == 0U) {
        s_stall_ticks = (s_stall_ticks > 8U) ? (s_stall_ticks - 8U) : 0U;
      }
      if (s_stall_grace_ticks > 0U) {
        s_stall_grace_ticks--;
      }
    } else {
      s_stall_ticks = 0U;
    }
    /* Overspeed (rotor-side speed, from the windowed velocity estimate). */
    if (s_overspeed_trip_rad_s > 0.f && s_pc.velocity_valid
        && fabsf(s_pc.velocity_measured) * s_pc.gear_ratio > s_overspeed_trip_rad_s) {
      if (++s_overspeed_ticks >= FOC_OVERSPEED_TRIP_TICKS) {
        s_overspeed_ticks = 0U;
        tripToIdle(ERROR_OVER_SPEED);
        return;
      }
    } else {
      s_overspeed_ticks = 0U;
    }
  }
  /* Lost encoder or bus-voltage feedback in a commutated mode: COAST, do not drive. The previous
   * response (50% duty on all phases with the bridge still switching) shorts the windings through
   * the bridge, and a 100 ms encoder dropout at about 50 rad/s measured a 4 A phase current burst
   * (worse at higher speed). Same mode transition as the watchdog; the host re-enters the mode. */
  if (is_commutated_mode && (!encoder_ready || !bus_voltage_fresh)) {
    /* Debounced: the bus-voltage freshness flag is not yet true for the first ticks after a mode
     * entry (neutral duty covers that, the rotor is at rest then), and the encoder flag already
     * includes its own staleness budget. */
    if (!encoder_ready) {
      if (++s_encoder_stale_ticks >= FOC_ENCODER_TRIP_TICKS) {
        s_encoder_stale_ticks = 0U;
        MotorHAL_latchEncoderFaultTrip();   /* trip evidence: not auto-cleared while idle (D-FW-2026-10-24-08) */
        tripToIdle(ERROR_ENCODER_FAULT);
        return;
      }
    } else {
      s_encoder_stale_ticks = 0U;
    }
    if (!bus_voltage_fresh) {
      if (++s_bus_stale_ticks >= FOC_BUS_STALE_TRIP_TICKS) {
        s_bus_stale_ticks = 0U;
        tripToIdle(ERROR_POWERSTAGE_ERROR);
        return;
      }
    } else {
      s_bus_stale_ticks = 0U;
    }
    feedbackCoast();
    return;
  }
  s_encoder_stale_ticks = 0U;
  s_bus_stale_ticks = 0U;
  /* Sample older than 3 ms, or the velocity estimate re-seeding after a mode entry or a gap: coast, do not
   * commutate from an old angle and do not short the windings with neutral duty (at speed that is a brake
   * of several amps per 10 rad/s). No mode change and no error; control resumes on the next fresh sample. */
  if (is_commutated_mode && (!encoder_fresh_short || !velocity_feedback_ready)) {
    feedbackCoast();
    return;
  }

  switch (mode) {
    case MODE_CURRENT:
    case MODE_TORQUE:
    case MODE_VELOCITY:
    case MODE_POSITION:
      /* OV regen cut (library D-KB-2026-10-02-02): no braking torque while the bus is high. */
      if (s_bus_ov_active && s_pc.velocity_valid && s_cc.i_q_target * s_pc.velocity_measured * s_pc.gear_ratio < 0.f) {
        s_cc.i_q_target = 0.f;
      }
      CurrentController_update(&s_cc, sin_theta, cos_theta, fb.v_bus, FOC_DT_S);
      {
        float comp = s_deadtime_comp_fraction * fb.v_bus;
        applyPhaseVoltages(s_cc.v_a_setpoint + comp * deadTimeSign(i_a),
                           s_cc.v_b_setpoint + comp * deadTimeSign(i_b),
                           s_cc.v_c_setpoint + comp * deadTimeSign(i_c), fb.v_bus);
      }
      break;

    case MODE_VQD_OVERRIDE: {
      /* Same realizable-voltage magnitude ceiling as the closed-loop current controller -- see the
       * FOC_clampVectorMagnitude() doc comment above (finding #5/5 fix) and
       * FOC_REALIZABLE_VOLTAGE_FRACTION_F's own doc comment (foc_math.h, SW-047) for why this is
       * v_bus/sqrt(3) scaled by the duty-clamp margin, not the raw v_bus/sqrt(3) ceiling alone. */
      float v_limit = fb.v_bus * FOC_REALIZABLE_VOLTAGE_FRACTION_F;
      float vq = s_vq_override, vd = s_vd_override;
      FOC_clampVectorMagnitude(&vq, &vd, v_limit);
      float v_alpha, v_beta, v_a, v_b, v_c;
      FOC_invParkTransform(&v_alpha, &v_beta, vq, vd, sin_theta, cos_theta);
      FOC_invClarkSVPWM(&v_a, &v_b, &v_c, v_alpha, v_beta);
      applyPhaseVoltages(v_a, v_b, v_c, fb.v_bus);
      break;
    }

    case MODE_VALPHABETA_OVERRIDE: {
      /* See MODE_VQD_OVERRIDE's own comment just above / FOC_REALIZABLE_VOLTAGE_FRACTION_F's doc
       * comment (foc_math.h, SW-047). */
      float v_limit = fb.v_bus * FOC_REALIZABLE_VOLTAGE_FRACTION_F;
      float valpha = s_valpha_override, vbeta = s_vbeta_override;
      FOC_clampVectorMagnitude(&valpha, &vbeta, v_limit);
      float v_a, v_b, v_c;
      FOC_invClarkSVPWM(&v_a, &v_b, &v_c, valpha, vbeta);
      applyPhaseVoltages(v_a, v_b, v_c, fb.v_bus);
      break;
    }

    case MODE_VABC_OVERRIDE: {
      /* *** FIX (2026-09-11, code-review finding, see docs/decisions.md) ***: this case used to
       * clamp each phase independently via FOC_clampf(), which does NOT bound the combined
       * alpha-beta vector magnitude the way MODE_VQD_OVERRIDE/MODE_VALPHABETA_OVERRIDE's joint
       * FOC_clampVectorMagnitude() does above -- e.g. va=+v_limit, vb=vc=-v_limit each pass an
       * independent per-phase clamp, but the equivalent Clarke-transformed magnitude works out to
       * (4/3)*v_limit, ~33% over the linear-SVPWM ceiling the other two override modes strictly
       * enforce, causing waveform clipping/overmodulation for a combination that looks
       * individually safe.
       *
       * *** FIX (2026-09-13, independent verification finding "the corrected voltage limit still
       * does not protect raw ABC override from clipping"/SW-051, see docs/decisions.md) ***: the
       * Clarke-transform-equivalent-magnitude approach adopted for the finding above (and later
       * re-scaled by FOC_REALIZABLE_VOLTAGE_FRACTION_F for SW-047) does not actually bound this
       * mode's realized per-phase duty, for two compounding reasons the reviewer identified: (1)
       * FOC_REALIZABLE_VOLTAGE_FRACTION_F's 0.96 margin was derived against CENTERED SVPWM's own
       * worst-case magnitude-to-peak-phase ratio (FOC_invClarkSVPWM()'s min-max centering injection
       * REDUCES peak phase deviation below what the same alpha-beta vector would have raw) --
       * MODE_VABC_OVERRIDE deliberately does NOT route through that centering (by design, to
       * preserve raw phase semantics), so the SAME nominal magnitude has a WORSE (uncentered) peak-
       * to-magnitude ratio here, and can still exceed the duty clamp even while reading as
       * "within v_limit". Confirmed via the reviewer's own reproduction: v_bus=24V,
       * (va,vb,vc)=(12,-6,-6)V has Clarke-equivalent magnitude exactly 12V (under the 13.302V
       * limit, unscaled) yet duty_a=0.5+12/24=1.00 clips to 0.98, realizing 17.52V of the intended
       * 18V A-B difference. (2) more fundamentally, the Clarke transform is MATHEMATICALLY BLIND
       * to any common-mode/zero-sequence component added equally to all three phases (verified
       * algebraically: v_alpha's and v_beta's formulas each subtract equal contributions from all
       * three inputs, canceling any shared offset exactly) -- a caller could add an arbitrary
       * common-mode value to (va,vb,vc) that drives one phase's absolute voltage (and therefore
       * duty) far out of range while the "magnitude" this check computes never moves at all. Per
       * the recommendation ("give raw ABC mode its own realizability check against each phase's
       * available voltage range... do not silently introduce centering"), this case now checks and
       * scales against the actual PEAK PER-PHASE voltage directly -- the quantity that genuinely
       * determines duty realizability -- instead of any alpha-beta-space proxy for it. This closes
       * both points: it reacts to whatever the true worst phase is, common-mode included, and does
       * not rely on any centering-specific ratio that does not apply to this uncentered mode. */
      float v_phase_limit = fb.v_bus * (FOC_DUTY_MARGIN_FACTOR_F * 0.5f);
      float va = s_va_override, vb = s_vb_override, vc = s_vc_override;
      /* *** FIX (2026-09-11, code-review finding, "missing sign-guard on v_limit", see
       * docs/decisions.md and FOC_clampVectorMagnitude()'s matching fix in foc_math.h) ***: guard
       * against v_phase_limit <= 0 -- same rationale as that shared helper (defensive, not
       * currently reachable given BusVoltage_read()'s implementation): without it, a negative
       * limit would make `scale = v_phase_limit / peak` negative too, flipping va/vb/vc's sign
       * instead of safely zeroing them. */
      if (v_phase_limit <= 0.f) {
        va = 0.f;
        vb = 0.f;
        vc = 0.f;
      } else {
        float peak = fabsf(va);
        if (fabsf(vb) > peak) { peak = fabsf(vb); }
        if (fabsf(vc) > peak) { peak = fabsf(vc); }
        if (peak > v_phase_limit && peak > 1e-6f) {
          float scale = v_phase_limit / peak;
          va *= scale;
          vb *= scale;
          vc *= scale;
        }
      }
      applyPhaseVoltages(va, vb, vc, fb.v_bus);
      break;
    }

    case MODE_DAMPING: {
      /* Zero duty on all three phases (all low-side FETs on = short-circuit brake), matching
       * reference/BHL_Recoil/powerstage.c's PowerStage_setOutputPWM(0,0,0,...). CHANGED 2026-10-09
       * (D-FW-2026-10-01-01): that brake current is proportional to speed (bench: 3.6 A at 25 rad/s,
       * 6.0 to 6.7 A at 40 rad/s on this motor, about 0.165 A per rad/s, so tens of amps at the motor's
       * no-load speed) and nothing limits it. Back-EMF stays below the bus up to about 230 rad/s at 22 V,
       * so coasting (outputs off) is safe at speed. Now: coast while the rotor is faster than
       * FOC_DAMPING_COAST_ABOVE_RAD_S or its speed is unknown, brake only below
       * FOC_DAMPING_BRAKE_BELOW_RAD_S (hysteresis), which bounds the brake current to about 1.7 A. */
      float w_rotor = fabsf(s_pc.velocity_measured) * s_pc.gear_ratio;
      uint8_t speed_known = encoder_ready && s_pc.velocity_valid;
      if (!speed_known || w_rotor > FOC_DAMPING_COAST_ABOVE_RAD_S) {
        if (!s_damping_coasting) {
          (void)MotorHAL_disablePWM();
          s_damping_coasting = 1U;
        }
      } else if (w_rotor < FOC_DAMPING_BRAKE_BELOW_RAD_S) {
        if (s_damping_coasting) {
          MotorHAL_setPhaseDuty(0.f, 0.f, 0.f);
          if (MotorHAL_enablePWM() == HAL_OK) {
            s_damping_coasting = 0U;
          }
        } else {
          MotorHAL_setPhaseDuty(0.f, 0.f, 0.f);
        }
      }
      break;
    }

    case MODE_CALIBRATION:
      /* Owned by runCalibrationSequence() (main-loop context, via FocController_service()) --
       * this tick must not fight it for duty output. Measured/feedback state above is still
       * updated harmlessly. */
      break;

    case MODE_DISABLED:
    case MODE_IDLE:
    case MODE_DEBUG:
    default:
      break;
  }

  if (s_feedback_coasting && is_commutated_mode) {
    /* Two steps: this tick wrote the new duty, but the compare registers are preloaded and only take it at the
     * next update event (repetition counter 3, up to 100 us). Enabling now would drive the stale duty from before
     * the gap at an angle the rotor has left: bench capture showed i_d to -4.7 A and 6.5 A peaks at 95 rad/s. */
    if (s_feedback_coasting == 1U) {
      s_feedback_coasting = 2U;
    } else if (MotorHAL_enablePWM() == HAL_OK) {
      s_feedback_coasting = 0U;
    }
  }
}

void FocController_service(void) {
  if (s_calibration_requested && ModeStateMachine_getMode() == MODE_CALIBRATION) {
    s_calibration_requested = 0U;
    /* *** NEW (2026-09-12, independent verification finding "calibration can reserve flash after a
     * different calibration session re-enables PWM"/SW-037, see docs/decisions.md) ***: captured
     * here, at the exact moment this request's flag is consumed and its sequence is launched, so
     * runCalibrationSequence() can tell its own attempt apart from any later one that also lands in
     * MODE_CALIBRATION while this call is still running -- see
     * ModeStateMachine_getCalibrationGeneration()'s doc comment (mode_state_machine.h). */
    uint32_t my_generation = ModeStateMachine_getCalibrationGeneration();
    runCalibrationSequence(my_generation);
  }
}

void FocController_notifyCalibrationRequested(void) {
  s_calibration_requested = 1U;
}

void FocController_setTorqueTarget(float torque_nm) {
  PositionController_setTorqueTarget(&s_pc, torque_nm);
}

void FocController_setVelocityTarget(float velocity_rad_s) {
  PositionController_setVelocityTarget(&s_pc, velocity_rad_s);
}

void FocController_setVelocityAccelLimit(float accel_rad_s2) {
  s_pc.velocity_accel_limit = (accel_rad_s2 > 0.f && isfinite(accel_rad_s2)) ? accel_rad_s2 : 0.f;
}

void FocController_setPositionTarget(float position_rad) {
  PositionController_setPositionTarget(&s_pc, position_rad);
}

void FocController_setCurrentTargetQD(float i_q_a, float i_d_a) {
  s_cc.i_q_target = i_q_a;
  s_cc.i_d_target = i_d_a;
}

void FocController_setVoltageOverrideQD(float v_q, float v_d) {
  s_vq_override = v_q;
  s_vd_override = v_d;
}

void FocController_setVoltageOverrideAlphaBeta(float v_alpha, float v_beta) {
  s_valpha_override = v_alpha;
  s_vbeta_override = v_beta;
}

void FocController_setVoltageOverrideABC(float v_a, float v_b, float v_c) {
  s_va_override = v_a;
  s_vb_override = v_b;
  s_vc_override = v_c;
}

/* Host-unit mirrors (output shaft), refreshed from the rotor-side controller state by
 * FocController_refreshHostTelemetry() in the main loop. */
static volatile float s_host_gear_ratio = 1.0f;
static float s_host_position = 0.f, s_host_velocity = 0.f, s_host_torque = 0.f;

void FocController_setHostGearRatio(float gear_ratio) {
  if (HostUnits_isValidGearRatio(gear_ratio)) {
    s_host_gear_ratio = gear_ratio;
  }
}

float FocController_getHostGearRatio(void) {
  return s_host_gear_ratio;
}

void FocController_refreshHostTelemetry(void) {
  float g = s_host_gear_ratio;
  s_host_position = HostUnits_positionToHost(g, s_pc.position_measured_reported);
  s_host_velocity = HostUnits_velocityToHost(g, s_pc.velocity_measured);
  s_host_torque = HostUnits_torqueToHost(g, s_pc.torque_measured);
}

const float *FocController_getPositionMeasuredPtr(void) {
  /* *** FIX (2026-09-11, code-review finding, "dormant position_offset read/write asymmetry", see
   * docs/decisions.md and position_controller.h's doc comment on position_measured_reported) ***:
   * now points at the offset-subtracted mirror, not the raw internal-control-math value, so this
   * CAN-exposed telemetry stays consistent with FocController's own position-target setter (below),
   * which DOES apply position_offset on the way in. Now the host-unit mirror (D-FW-2026-10-10-05). */
  return &s_host_position;
}

const float *FocController_getVelocityMeasuredPtr(void) {
  return &s_host_velocity;
}

const float *FocController_getTorqueMeasuredPtr(void) {
  return &s_host_torque;
}

const float *FocController_getIqMeasuredPtr(void) {
  return &s_cc.i_q_measured;
}

const float *FocController_getIdMeasuredPtr(void) {
  return &s_cc.i_d_measured;
}

/* *** NEW (2026-09-12, independent verification finding G, see docs/decisions.md) ***: see
 * s_last_calibration_resultant_magnitude/s_last_calibration_excursion_rad's own comment. Not yet
 * wired to any CAN parameter -- exposed here so a future pass can add one, or a debugger/unit test
 * can read the most recent calibration's quality metrics, without needing new module-level state. */
float FocController_getLastCalibrationResultantMagnitude(void) {
  return s_last_calibration_resultant_magnitude;
}

float FocController_getLastCalibrationExcursionRad(void) {
  return s_last_calibration_excursion_rad;
}

/* PDO_2 / PDO_3 target hook (see can_dispatch.h). Targets are only acted on by the matching mode,
 * and PositionController_reset() clears them on every mode entry, so a stale target cannot jump the
 * motor when a mode is entered. */
void CANDispatch_onTargetsReceived(uint8_t is_pdo2, float position_target, float second_target,
                                   float *position_measured, float *second_measured) {
  /* Host values are output-shaft units; the controller works in rotor units (host_units.h). */
  float g = s_host_gear_ratio;
  PositionController_setPositionTarget(&s_pc, HostUnits_positionToRotor(g, position_target));
  if (is_pdo2) {
    PositionController_setVelocityTarget(&s_pc, HostUnits_velocityToRotor(g, second_target));
    *second_measured = HostUnits_velocityToHost(g, s_pc.velocity_measured);
  } else {
    PositionController_setTorqueTarget(&s_pc, HostUnits_torqueToRotor(g, second_target));
    *second_measured = HostUnits_torqueToHost(g, s_pc.torque_measured);
  }
  *position_measured = HostUnits_positionToHost(g, PositionController_getPositionMeasured(&s_pc));
}
