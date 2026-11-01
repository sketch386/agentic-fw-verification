/*
 * foc_controller.h
 *
 * Top-level FOC orchestration: the 10kHz commutation tick (Clarke/Park, current PI, decimated
 * position/velocity cascade, inverse Park/Clarke+SVPWM, voltage->duty conversion), mode dispatch,
 * and the flux-angle/pole-pair calibration sequence. Clean-sheet implementation per CLAUDE.md /
 * this session's task brief -- ties motor_hal.h, foc_math.h, current_controller.h, and
 * position_controller.h together and is the only new module that talks to mode_state_machine.h
 * and config_store.h.
 *
 * Timing:
 * - Current loop: 10kHz, matching TIM1's already-decided PWM period/rep-counter (docs/decisions.md
 *   D-2026-09-07-14, a real hardware fact for this board now, not the reference-only placeholder
 *   firmware_design_kickoff.md Section 4 originally flagged). FocController_tick() must be called
 *   from that 10kHz source -- see mode_state_machine.c's HAL_TIM_PeriodElapsedCallback TIM1 branch
 *   (added by this role, see docs/decisions.md).
 * - Position/velocity loop: decimated by FOC_POSITION_LOOP_DECIM (5, i.e. a nominal 2kHz label,
 *   matching BHL's reference POSITION_UPDATE_FREQ as a starting point). IMPORTANT CAVEAT, found
 *   during this pass (not copied from BHL): the actual achievable encoder refresh rate is bounded
 *   by this board's AS5600L I2C driver, which is fully blocking/polling at this board's real
 *   ~103kHz I2C1 timing (~800-900us per full RAW_ANGLE+STATUS read pair, see motor_hal.h). Since
 *   MotorHAL_pollEncoder() can only safely run from the main loop (never the 10kHz ISR -- see
 *   motor_hal.h), the REAL achievable encoder sample rate is bounded by how often main.c's while(1)
 *   loop calls MotorHAL_pollEncoder(), not by this decimation constant -- roughly ~1-1.1kHz given
 *   that ~900us blocking call dominates the loop, not the full 2kHz this constant nominally labels.
 *   The position loop will sometimes reuse a stale mechanical-angle sample as a result. Flagged
 *   here explicitly rather than silently assumed away; a DMA/interrupt-driven I2C driver (Embedded
 *   Firmware Engineer's domain, not implemented here) would remove this constraint.
 *
 * Current limit: read from config_store.h's current_limit_placeholder_mA at FocController_init()
 * time (see foc_controller.c) -- an explicitly-marked conservative placeholder pending
 * KGR-20260830-01 (motor current rating, still unconfirmed org-wide), never a final number.
 *
 * Dead time: *** UPDATED (2026-09-11, code-review finding, see docs/decisions.md) -- this
 * paragraph previously said DeadTime=0/unfixed; that is now stale. *** main.c's MX_TIM1_Init()'s
 * `sBreakDeadTimeConfig.DeadTime` was changed from 0 to 32 (~200ns at this board's 160MHz TIM1
 * clock) in D-FW-2026-09-11-06, applying the computed recommendation from D-2026-09-11-01
 * (STDRIVE101TR/STL220N6F7 datasheet propagation-delay/switching-time figures -- a real answer WAS
 * eventually found in design/incoming/'s manufacturer PDFs, superseding the "no BHL/datasheet
 * answer to adopt" conclusion this paragraph originally recorded). **Still open, NOT fully closed:**
 * (a) the 200ns value's derivation assumed `CR1.CKD` is at its reset value (no deadtime-generator
 * clock division) -- independently read and confirmed true as of the D-FW-2026-09-11-06 edit, but
 * per that entry's own framing this still needs a second, INDEPENDENT Embedded Firmware Engineer
 * confirmation before being treated as fully closed, not just this role's own self-check; (b) the
 * value itself is Moderate-High confidence (~70%), NOT bench-validated -- an oscilloscope check
 * across each half-bridge's GHS/GLS nodes is still required before trusting this at real bus
 * voltage/current; (c) `BreakState = TIM_BREAK_DISABLE` remains untouched, a separate, still-open
 * fault-philosophy question (whether an external break/fault input should hard-disable PWM), not
 * decided by the dead-time fix. DO NOT energize the gate driver (MotorHAL_enablePWM(), called by
 * mode_state_machine.c on entry to MODE_CALIBRATION and the closed-loop/override mode group) on
 * real hardware until (a) and (b) above are satisfied.
 */

#ifndef INC_FOC_CONTROLLER_H_
#define INC_FOC_CONTROLLER_H_

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Call once at startup, after MotorHAL_init(), ModeStateMachine_init(), and ConfigStore_init()
 * (needs the current-limit placeholder and pole_pairs/flux_offset already loaded/applied). */
void FocController_init(void);

/* Call from the 10kHz TIM1 period-elapsed ISR (mode_state_machine.c). Reads MotorHAL_getFeedback()
 * (ISR-safe, no I2C), runs Clarke/Park + the current PI loop, the decimated position/velocity
 * cascade, and mode-dispatched duty output. Does NOT block. */
void FocController_tick(void);

/* Call from the main loop every iteration (main.c, alongside CANDispatch_serviceFlashRequest()).
 * Services a pending calibration request (see FocController_notifyCalibrationRequested()) with a
 * blocking, multi-hundred-ms-to-several-second routine -- safe here (main loop, NOT an ISR; CAN
 * RX handling runs in its own ISR and is unaffected by this blocking). No-op if no calibration is
 * pending. */
void FocController_service(void);

/* Call from mode_state_machine.c's MODE_CALIBRATION case (non-blocking -- just sets a flag; safe
 * to call from FDCAN ISR context, since ModeStateMachine_setMode() can be invoked from there --
 * see can_dispatch.h). The actual blocking calibration sequence runs later, from
 * FocController_service() in the main loop, once FocController_service() observes both this flag
 * and MODE_CALIBRATION still being the active mode. */
void FocController_notifyCalibrationRequested(void);

/* --- Target setters (host/CAN-facing, not yet wired to any CAN parameter -- see final report for
 * why PDO_2/PDO_3 target-setting wasn't wired into the CAN parameter table this pass). --- */
void FocController_setTorqueTarget(float torque_nm);
void FocController_setVelocityTarget(float velocity_rad_s);
void FocController_setPositionTarget(float position_rad);
/* Max rate of change of the velocity setpoint (rad/s^2) in velocity/position modes; 0 disables. */
void FocController_setVelocityAccelLimit(float accel_rad_s2);
/* Phase overcurrent trip (A, any phase, 3 consecutive 10 kHz ticks): disables PWM, MODE_IDLE,
 * ERROR_OVER_CURRENT. Default 1.5 x the controller current limit; 0 disables. */
void FocController_setOvercurrentTripA(float trip_a);
/* The threshold the last commutated tick compared against, A (SDO 0x254): 1.5 x the effective limit within [1.0 A, ceiling]; the ceiling in MODE_CALIBRATION; 0 before any such tick. */
float FocController_getActiveOvercurrentTripA(void);
/* Stall detection thresholds (D-FW-2026-11-01-14): fraction of the effective current limit (0.5 to 1.0, default 0.9), rotor speed below which the rotor counts as stopped (0.5 to 20 rad/s, default 2.0), time (100 to 10000 ms,
 * default 1000). Returns 1 and applies all three, or 0 and changes nothing. RAM only. */
uint8_t FocController_setStallParams(float fraction, float speed_rad_s, uint32_t trip_ms);
/* Bus-voltage policy, Owner decision library D-KB-2026-10-02-02 (values are compiled parameters here):
 *  - OV: above 25.6 V (2 samples) the regen cut engages until the bus falls below 25.4 V: a torque command that would
 *    brake the rotor (iq opposite to the speed) is forced to zero, so no power returns to the bus. Bridge-off alone is
 *    not enough (body diodes rectify back-EMF); there is no trip. Sets ERROR_OVER_VOLTAGE.
 *  - UV warning: below 21.0 V (clears above 21.2 V): current limit scaled to 50% and ERROR_UNDER_VOLTAGE_WARN.
 *  - UV fault: below 20.0 V continuously for 300 ms while energized: latched, ERROR_UNDER_VOLTAGE_FAULT, current limit
 *    ramped to zero over 500 ms, then outputs off (MODE_IDLE). Closed-loop mode entry is refused while the bus is below
 *    20.0 V or the fault is latched with the bus at or below 21.0 V; once the bus is above 21.0 V the next successful
 *    entry releases the latch.
 * FocController_serviceBusPolicy() runs from the main loop after MotorHAL_serviceBusVoltage(); it acts on new bus samples
 * only. */
void FocController_serviceBusPolicy(void);

/* Number of control ticks executed since boot; the main loop kicks the independent watchdog only while this
 * advances (D-FW-2026-10-09-26). */
uint32_t FocController_getTickCount(void);

/* Feeds the independent watchdog if the control tick advanced since the last call. Main loop and the
 * blocking calibration waits call it. */
void FocController_kickWatchdog(void);
/* 1 if a closed-loop mode may be entered with the present bus voltage (also releases a latched UV fault when allowed). */
uint8_t FocController_busEntryAllowed(void);
/* Bit0 = OV regen cut active, bit1 = UV warning active, bit2 = UV fault latched. */
uint32_t FocController_getBusStatus(void);
/* Test hook: override the four thresholds (V). Warning clear = warn + 0.2 V, fault release = warn. */
void FocController_setBusPolicy(float ov_trip_v, float ov_clear_v, float uv_warn_v, float uv_fault_v);
/* Rotor overspeed trip (rad/s at the rotor, |gear_ratio x velocity|, 2 ms above it): coast, MODE_IDLE,
 * ERROR_OVER_SPEED. Default 150 rad/s (about 1430 rpm; no-load speed at 22 V is about 220 rad/s, and torque
 * mode otherwise has no speed limit); 0 disables. */
void FocController_setOverspeedTripRadS(float rad_s);
/* Dead-time voltage compensation as a fraction of v_bus added per phase in the direction of the phase current
 * (smooth through zero over +/-0.3 A); 0 disables. See foc_controller.c. */
void FocController_setDeadTimeCompFraction(float fraction);
void FocController_setCurrentTargetQD(float i_q_a, float i_d_a);
void FocController_setVoltageOverrideQD(float v_q, float v_d);
void FocController_setVoltageOverrideAlphaBeta(float v_alpha, float v_beta);
void FocController_setVoltageOverrideABC(float v_a, float v_b, float v_c);

/* Host interface units (D-KB-2026-10-10-08, D-FW-2026-10-10-05, host_units.h): position/velocity/torque targets
 * received from the host and the measured values returned to it (PDO replies, SDO telemetry below) are in OUTPUT
 * shaft units; the control loops and every limit stay in rotor units. Default 1.0 = host values equal rotor values.
 * Set at boot from the config record and from the SDO write; the caller must not change it while energized. */
void FocController_setHostGearRatio(float gear_ratio);
float FocController_getHostGearRatio(void);
/* Refresh the host-unit telemetry mirrors the three pointers below return. Main loop, every iteration. */
void FocController_refreshHostTelemetry(void);

/* --- Read-only telemetry pointers, for binding directly into a CANDispatch_ParamEntry table
 * (matches how main.c already binds &s_feedback.i_a etc. -- see main.c). Position/velocity/torque point at
 * host-unit mirrors (output shaft). --- */
const float *FocController_getPositionMeasuredPtr(void);
const float *FocController_getVelocityMeasuredPtr(void);
const float *FocController_getTorqueMeasuredPtr(void);
const float *FocController_getIqMeasuredPtr(void);
const float *FocController_getIdMeasuredPtr(void);

/* *** NEW (2026-09-12, independent verification finding G, see docs/decisions.md) ***: the most
 * recent successful calibration's circular-mean resultant magnitude (normalized to [0,1], 1.0 =
 * every sample perfectly aligned) and observed raw-angle excursion (radians, NOT wraparound-
 * corrected for pole_pairs > 1 -- diagnostic only). Explicit quality metrics, not gated on -- no
 * numeric acceptance threshold is applied to these values anywhere in this codebase; see
 * docs/hardware_validation_issues.md HW-003 for why a real one needs bench data. Both read 0.0
 * until the first successful calibration this boot. */
float FocController_getLastCalibrationResultantMagnitude(void);
float FocController_getLastCalibrationExcursionRad(void);

#ifdef __cplusplus
}
#endif

#endif /* INC_FOC_CONTROLLER_H_ */
