/*
 * can_dispatch.h
 *
 * Integrated into Core/Inc 2026-09-10 by the Embedded Firmware Engineer, adapted from the
 * CKE-authored draft at drafts/2026-09-07_can_dispatch/can_dispatch.h (syntax-checked only against
 * a hand-written HAL stub, not this project's real headers -- see that folder's README.md).
 * Verified here to compile against this project's real STM32G4 HAL/CMSIS headers and real
 * generated handle names (hfdcan1). No functional logic changed from the draft; only this header
 * comment and the file location changed.
 *
 * Implements Section 5 Item 5 of firmware_design_kickoff.md as decided in decisions.md
 * D-2026-09-07-15 through -20 (design walkthrough), plus the Item 4 sub-decisions 1 and 3 pieces
 * that touch this module (D-2026-09-10-01/02). This module owns CAN frame routing and SDO/PDO/NMT
 * dispatch ONLY. It does not implement FOC, position/velocity/torque control, encoder handling,
 * calibration sequences, or the mode state machine (see mode_state_machine.h for that) or the
 * watchdog timer itself (see mode_state_machine.c, which owns TIM2).
 *
 * Protocol content (FrameFunction codes, Parameter IDs, ID packing) is fixed and sourced from
 * reference/BHL_Recoil/{motor_controller_conf.h, can.c, app.c} per Owner decision
 * (decisions.md D-2026-09-03-01/02/03/05) -- "keep BHL's CAN protocol." Implementation choices
 * below deliberately diverge from BHL's own code where a decision log entry says so; each
 * divergence is cited. FUNC_FAULT_REPORT (added 2026-09-10, D-2026-09-10-02) is the one exception
 * to "protocol content is fixed" -- it's a new reservation, not something BHL defines.
 */

#ifndef INC_CAN_DISPATCH_H_
#define INC_CAN_DISPATCH_H_

#include <stdint.h>
#include "stm32g4xx_hal.h"

#ifdef __cplusplus
extern "C" {
#endif

/* ===================== CAN ID packing (fixed protocol, D-2026-09-03-05) =====================
 * CAN_ID (11-bit Standard ID) = (FrameFunction << 7) | DeviceID
 * FrameFunction: bits [10:7] (4 bits). DeviceID: bits [6:0] (7 bits of room; BHL's own
 * DEVICE_CAN_ID is documented/constrained to [1,63], 6 bits used, 1 bit headroom by design).
 * DeviceID == 0 is a broadcast address (matches every node), sourced from
 * MotorController_handleCANMessage's `if (device_id && device_id != controller->device_id) return;`
 */
#define CAN_DISPATCH_DEVICE_ID_MASK   (0x7FU)   /* 7 bits */
#define CAN_DISPATCH_FUNC_SHIFT       (7U)
#define CAN_DISPATCH_BROADCAST_ID     (0U)

typedef enum {
  FUNC_NMT               = 0b0000U,
  FUNC_SYNC_EMCY         = 0b0001U,
  FUNC_TIME              = 0b0010U,
  FUNC_TRANSMIT_PDO_1    = 0b0011U,
  FUNC_RECEIVE_PDO_1     = 0b0100U,
  FUNC_TRANSMIT_PDO_2    = 0b0101U,
  FUNC_RECEIVE_PDO_2     = 0b0110U,
  FUNC_TRANSMIT_PDO_3    = 0b0111U,
  FUNC_RECEIVE_PDO_3     = 0b1000U,
  FUNC_TRANSMIT_PDO_4    = 0b1001U,
  FUNC_RECEIVE_PDO_4     = 0b1010U,
  FUNC_TRANSMIT_SDO      = 0b1011U,
  FUNC_RECEIVE_SDO       = 0b1100U,
  FUNC_FLASH             = 0b1101U,
  FUNC_HEARTBEAT         = 0b1110U,
  /* RESERVED (D-2026-09-10-02, Owner request): placeholder for a future dedicated active
   * fault-reporting frame. NOT implemented -- no payload format or handler behavior decided.
   * This is the LAST unused 4-bit FrameFunction code; adding it uses up the remaining protocol
   * code space. Worth noting for context (not a reason to have picked differently): BHL's own
   * protocol already has a similarly reserved-but-inert code, FUNC_SYNC_EMCY (0b0001) -- "EMCY"
   * is CANopen's standard term for an emergency/fault broadcast, but BHL's own handler for it
   * just echoes the device ID back and never implements real EMCY semantics either. */
  FUNC_FAULT_REPORT      = 0b1111U,
} CANDispatch_FrameFunction;

/* Representative subset of BHL's Parameter table (motor_controller_conf.h), same numeric IDs so
 * the wire protocol matches. EXTEND this as the rest of this board's own controller-state struct
 * is designed -- not done here, out of scope for today's CAN-dispatch-only walkthrough. */
typedef enum {
  PARAM_DEVICE_ID                            = 0x000U,
  PARAM_FIRMWARE_VERSION                      = 0x004U,
  PARAM_WATCHDOG_TIMEOUT                      = 0x008U,
  PARAM_MODE                                  = 0x010U,
  PARAM_ERROR                                 = 0x014U,
  PARAM_CURRENT_CONTROLLER_I_A_MEASURED       = 0x080U,
  PARAM_CURRENT_CONTROLLER_I_B_MEASURED       = 0x084U,
  PARAM_CURRENT_CONTROLLER_I_C_MEASURED       = 0x088U,
  /* Added by the Motor Controls Engineer (2026-09-10) -- numeric IDs match
   * reference/BHL_Recoil/motor_controller_conf.h exactly (wire-protocol parity, per this file's
   * own "EXTEND this as the rest of this board's own controller-state struct is designed" note).
   * Read-only telemetry only -- see main.c's s_param_table for what backs these. */
  PARAM_CURRENT_CONTROLLER_I_Q_MEASURED       = 0x0C0U,
  PARAM_CURRENT_CONTROLLER_I_D_MEASURED       = 0x0C4U,
  PARAM_POSITION_CONTROLLER_TORQUE_MEASURED   = 0x048U,
  PARAM_POSITION_CONTROLLER_VELOCITY_MEASURED = 0x054U,
  PARAM_POSITION_CONTROLLER_POSITION_MEASURED = 0x060U,
  PARAM_POWERSTAGE_UNDERVOLTAGE_THRESHOLD     = 0x0F4U,
  PARAM_POWERSTAGE_OVERVOLTAGE_THRESHOLD      = 0x0F8U,
  PARAM_POWERSTAGE_BUS_VOLTAGE_MEASURED       = 0x100U,
  PARAM_POSITION_CONTROLLER_GEAR_RATIO        = 0x01CU,   /* BHL's ID; writable float, signed, see below */
  PARAM_MOTOR_POLE_PAIRS                      = 0x104U,
  PARAM_ENCODER_FLUX_OFFSET                   = 0x13CU,
  /* 0x01C gear ratio (D-KB-2026-10-10-08): rotor turns per output turn, signed, 0.1 <= |g| <= 1000, default 1.0.
   * The host interface is in output-shaft units (position, velocity, torque); writes are accepted only while not
   * energized and persisted with the FUNC_FLASH store. */
  /* Board-specific extensions (not in BHL's table; chosen above its highest ID): 0x200 = per-board bus-voltage gain
   * (writable float in [0.9, 1.1], applied only while not energized, persisted with FUNC_FLASH store), 0x204 = bus
   * policy status (read-only: bit0 OV regen cut, bit1 UV warning, bit2 UV fault latched). */
  PARAM_POWERSTAGE_BUS_VOLTAGE_GAIN           = 0x200U,
  PARAM_POWERSTAGE_BUS_POLICY_STATUS          = 0x204U,
  /* Receive-side counters (D-FW-2026-10-10-07, read-only uint32 unless noted; see can_rx_stats.h) */
  PARAM_CAN_RX_FRAMES                         = 0x20CU,   /* frames decoded from Rx FIFO 0 */
  PARAM_CAN_RX_CALLBACKS                      = 0x210U,   /* FIFO callbacks run */
  PARAM_CAN_RX_DRAIN_CAP_HITS                 = 0x214U,   /* callbacks that stopped at the cap of 8 with frames left */
  PARAM_CAN_RX_MAX_DRAINED                    = 0x218U,   /* most frames drained in one callback */
  PARAM_CAN_RX_MAX_FILL_AT_ENTRY              = 0x21CU,   /* highest FIFO fill level seen on callback entry */
  PARAM_CAN_RX_FIFO_LOST                      = 0x220U,   /* FIFO message-lost (overrun) events */
  PARAM_CAN_RX_SEQ_RECEIVED                   = 0x224U,   /* test frames (PDO_4 + magic) received */
  PARAM_CAN_RX_SEQ_GAPS                       = 0x228U,   /* test frames missing in the received sequence */
  PARAM_CAN_RX_SEQ_BURSTS                     = 0x22CU,   /* test-frame sequence restarts */
  PARAM_CAN_RX_STATS_RESET                    = 0x230U,   /* writable: 1 clears all of the above, other values rejected */
  /* Calibration diagnostics (Owner decision 2026-10-21, HW-003): read-only. 0x234 = resultant-vector magnitude of the
   * last calibration that reached its quality check (float, 0 to 1; about 0.8 when the encoder follows the sweep),
   * 0x238 = its encoder excursion in rad (float, about 6.2 for one revolution), 0x23C = the AS5600 STATUS byte (MD
   * bit 5, ML bit 4 magnet too weak, MH bit 3 magnet too strong). A rejected calibration also sets
   * ERROR_CALIBRATION_ERROR plus ERROR_CALIBRATION_QUALITY (0x80000) and/or ERROR_ENCODER_MAGNET_WEAK (0x100000) in
   * PARAM_ERROR. */
  PARAM_CAL_LAST_RESULTANT                    = 0x234U,
  PARAM_CAL_LAST_EXCURSION                    = 0x238U,
  PARAM_ENCODER_STATUS                        = 0x23CU,
  /* RX-fault diagnostics (Owner decision 2026-10-21, D-FW-2026-10-21-03): read-only uint32, cleared by the Rx-stats reset (0x230 = 1).
   * 0x240 = reason of the most recent CAN_ERROR_RX_FAULT (CANDispatch_RxFaultReason, 0 = none since the last clear), 0x244 = how many were
   * reported since the last clear, 0x248 = the frame being handled when the last one was reported ((size << 16) | 11-bit ID, 0 when the
   * fault did not come from a frame: a rejected parameter write, a frame the Rx callback refused, a failed FIFO read). */
  PARAM_CAN_RX_FAULT_REASON                   = 0x240U,
  PARAM_CAN_RX_FAULT_COUNT                    = 0x244U,
  PARAM_CAN_RX_FAULT_FRAME                    = 0x248U,
  /* Config source (D-FW-2026-10-28-12): read-only uint32, 1 = the running configuration is the defaults because the flash page held no valid record at the last boot/load
   * (an interrupted store leaves an erased page), 0 = a valid record is in use or was saved since. */
  PARAM_CONFIG_DEFAULTED                      = 0x24CU,
  PARAM_CONFIG_SLOT                           = 0x250U,   /* read-only: config record in use, see ConfigStore_getSlotInfo() */
  PARAM_STALL_CURRENT_FRACTION                = 0x258U,   /* writable float 0.5..1.0, default 0.9 (D-FW-2026-11-01-14); RAM only, rejected writes revert and set RX-fault reason 21 */
  PARAM_STALL_SPEED_RAD_S                     = 0x25CU,   /* writable float 0.5..20 rad/s rotor side, default 2.0 */
  PARAM_STALL_TRIP_MS                         = 0x260U,   /* writable uint32 100..10000 ms, default 1000 */
  PARAM_OVERCURRENT_TRIP_ACTIVE               = 0x254U,   /* read-only float, A: software overcurrent threshold of the last commutated tick (D-FW-2026-11-01-10) */
  PARAM_CAN_TERMINATION                       = 0x208U,   /* writable uint32: 0 = off (default), 1 = on (PC14 high);
                                                             other values rejected; persisted by FUNC_FLASH store */
} CANDispatch_Parameter;

/* Error bitmask (module-local). main.c's PARAM_ERROR read ORs this word together with
 * mode_state_machine.h's MSM_ErrorCode word into one uint32_t sent to the host, so the two enums
 * share one numeric space even though neither header includes the other.
 *
 * *** FIX (2026-09-12, see docs/decisions.md D-FW-2026-09-12-02) ***: these two bits previously
 * numbered themselves independently from bit 0 (0x0001/0x0002), directly colliding with
 * mode_state_machine.h's ERROR_GENERAL (0x0001) / ERROR_ESTOP (0x0002) once OR'd together in
 * main.c -- a host could not tell a CAN RX framing fault from ERROR_GENERAL, or a dropped TX
 * frame from ERROR_ESTOP. This was NOT dormant: CAN_ERROR_RX_FAULT is set by any malformed or
 * unrecognized frame from the host, so the collision was live on every such frame. Fixed by
 * pointing these at the two bit positions mode_state_machine.h already reserved for exactly this
 * (ERROR_CAN_RX_FAULT/ERROR_CAN_TX_FAULT, 0x0400/0x0800) but never wired up. Both sides must be
 * kept numerically equal -- there is no single shared header unifying them, so this comment pair
 * is the only thing enforcing it. */
#define CAN_ERROR_RX_FAULT   (1U << 10)  /* 0x0400 -- must equal mode_state_machine.h's
                                             ERROR_CAN_RX_FAULT */
/* D-2026-09-07-17: set for BOTH a malformed frame within a recognized FrameFunction (BHL's own
 * behavior) AND an unrecognized FrameFunction value (BHL leaves this second case completely
 * silent -- this is a deliberate improvement over BHL, not parity). */

/* *** NEW (2026-09-11, independent verification finding #14, see docs/decisions.md) ***: set when
 * HAL_FDCAN_AddMessageToTxFifoQ() fails (TX FIFO full, or the peripheral in a bus-off/error state)
 * -- previously that call's return value was discarded entirely, so a dropped response frame had
 * zero diagnostic trace anywhere. */
#define CAN_ERROR_TX_FAULT   (1U << 11)  /* 0x0800 -- must equal mode_state_machine.h's
                                             ERROR_CAN_TX_FAULT */

/* HAL-decoupled frame representation, mirrors BHL's own can.h CAN_Frame abstraction. */
typedef struct {
  uint32_t id;
  uint8_t  size;      /* 0-8 data bytes */
  uint8_t  data[8];
} CANDispatch_Frame;

/* Parameter lookup table entry (D-2026-09-07-16): SDO parameter_id is looked up through this
 * table to an explicit backing address, NOT used as a raw `(uint8_t*)controller + parameter_id`
 * offset the way BHL's motor_controller.c does. `writable` is a deliberate addition BHL's raw-
 * offset approach has no equivalent for -- it gates SDO "download" (write) requests per
 * parameter, rather than allowing any in-range offset to be overwritten. */
typedef struct {
  uint16_t id;
  void    *addr;
  uint8_t  writable;   /* nonzero = SDO write ("download", ccs==1) allowed for this ID */
} CANDispatch_ParamEntry;

/* --- Lifecycle --- */

/* Configures the FDCAN hardware filter as accept-all (FilterID1=0, FilterID2=0, matching BHL's
 * can.c CAN_init(&hfdcan1, 0, 0) exactly -- D-2026-09-07-15), starts FDCAN, and activates the
 * RX FIFO0 new-message notification. Does NOT enable the FDCAN NVIC interrupt line itself --
 * that must be done by the caller (HAL_FDCAN_MspInit or main.c), with a priority set numerically
 * LOWER than TIM1's update-interrupt priority so the 10kHz current loop can preempt CAN handling
 * (D-2026-09-07-18). This project now does that in stm32g4xx_hal_msp.c's HAL_FDCAN_MspInit
 * (preempt priority 5) -- flagged there as a placeholder pending the Motor Controls Engineer's
 * own TIM1 ISR priority choice, not yet cross-checked against it.
 */
HAL_StatusTypeDef CANDispatch_init(FDCAN_HandleTypeDef *hfdcan, uint16_t device_id);

/* Registers the parameter table the SDO handler reads/writes through. Call once, after the
 * backing state (wherever PARAM_* addresses point) exists. `table`/`count` must remain valid for
 * the life of the program (pass a static/global array). Safe to call again later to swap tables
 * if that's ever useful, but not designed around hot-swapping.
 */
void CANDispatch_registerParamTable(const CANDispatch_ParamEntry *table, uint16_t count);

/* --- Runtime --- */

/* Call this directly from HAL_FDCAN_RxFifo0Callback. Runs in ISR context for every
 * FrameFunction EXCEPT FUNC_FLASH (D-2026-09-07-18): FUNC_FLASH only records a pending
 * store/load request here and returns immediately -- it does NOT touch flash from this
 * function. Confirmed via RM0440 + STM32G431 datasheet Table 46 (D-2026-09-07-20): a page erase
 * on this MCU stalls ALL code execution (single-bank flash, no read-while-write) for
 * ~22-24.5ms -- roughly 220-245 missed 10kHz current-loop ticks -- so it must never run
 * synchronously inside this ISR.
 */
void CANDispatch_handleRxFrame(const CANDispatch_Frame *rx_frame);

/* Call from the main loop (NOT an interrupt). Services a pending FUNC_FLASH request set by
 * CANDispatch_handleRxFrame, if any; no-op otherwise. Calls the CANDispatch_onFlashStoreRequested/
 * CANDispatch_onFlashLoadRequested hooks below, implemented in config_store.c.
 */
void CANDispatch_serviceFlashRequest(void);

/* Call from the main loop. Restarts the FDCAN after a bus-off (hardware leaves it stopped) and latches
 * CAN_ERROR_TX_FAULT; no-op otherwise. */
void CANDispatch_serviceBusOff(void);

/* Returns the module's own sticky error bitmask (CAN_ERROR_RX_FAULT etc). Read-only; there is
 * deliberately no way to clear it from outside this file yet -- error-clearing policy is part of
 * Item 4 (safety/fault philosophy), not decided today.
 */
uint32_t CANDispatch_getErrorFlags(void);
/* Clears the latched CAN error flags (RX/TX fault). Called by the mode state machine when the host
 * successfully starts a new energized session, together with its own error word. */
void CANDispatch_clearErrorFlags(void);

/* Why CAN_ERROR_RX_FAULT was set (D-FW-2026-10-21-03). The bit itself is one sticky flag; the reason, count and frame below say which
 * of these happened. Values are stable, they are read over SDO 0x240. */
typedef enum {
  CAN_RXF_NONE                 = 0,
  CAN_RXF_NMT_SHORT            = 1,    /* NMT frame shorter than 2 bytes */
  CAN_RXF_SDO_SHORT            = 2,    /* SDO frame shorter than 3 bytes */
  CAN_RXF_SDO_UNKNOWN_PARAM    = 3,    /* SDO parameter ID not in the table */
  CAN_RXF_SDO_READONLY_WRITE   = 4,    /* SDO write to a read-only parameter */
  CAN_RXF_SDO_WRITE_SHORT      = 5,    /* SDO write shorter than 8 bytes */
  CAN_RXF_SDO_BAD_COMMAND      = 6,    /* SDO command is neither a read nor a write */
  CAN_RXF_PDO1_SIZE            = 7,    /* PDO_1 not 8 bytes */
  CAN_RXF_PDO23_SIZE           = 8,    /* PDO_2/PDO_3 not 8 bytes */
  CAN_RXF_PDO23_NONFINITE      = 9,    /* PDO_2/PDO_3 target is NaN or infinite */
  CAN_RXF_FLASH_BAD_ARG        = 10,   /* FUNC_FLASH argument is neither 1 (store) nor 2 (load) */
  CAN_RXF_FLASH_NO_DATA        = 11,   /* FUNC_FLASH frame without data */
  CAN_RXF_UNKNOWN_FUNCTION     = 12,   /* FrameFunction not handled */
  CAN_RXF_RX_FORMAT            = 13,   /* Rx callback: not a Standard-ID Classic-CAN data frame (reported by main.c) */
  CAN_RXF_RX_READ_FAIL         = 14,   /* Rx callback: HAL_FDCAN_GetRxMessage() failed (reported by main.c) */
  CAN_RXF_BUS_GAIN_REJECTED    = 15,   /* write to the bus-voltage gain refused (out of range or energized) (reported by main.c) */
  CAN_RXF_GEAR_REJECTED        = 16,   /* write to the host gear ratio refused (reported by main.c) */
  CAN_RXF_TERM_REJECTED        = 17,   /* write to the CAN termination refused (not 0 or 1) (reported by main.c) */
  CAN_RXF_STATS_RESET_REJECTED = 18,   /* Rx-stats reset write other than 1 (reported by main.c) */
  CAN_RXF_RX_FIFO_FLUSHED      = 19,   /* a failed Rx FIFO read was followed by discarding the queued frames; frame word = how many (reported by main.c, D-FW-2026-10-24-12) */
  CAN_RXF_STALL_PARAM_REJECTED = 21,   /* write to a stall threshold refused (out of range) (reported by main.c, D-FW-2026-11-01-14) */
  CAN_RXF_RX_FIFO_STUCK        = 20,   /* the main loop found the Rx FIFO non-empty with no Rx callback for 5 ms and drained it; frame word = FIFO fill level (reported by main.c, D-FW-2026-10-24-12) */
} CANDispatch_RxFaultReason;

/* Sets CAN_ERROR_RX_FAULT and records why (replaces the old CANDispatch_reportRxFormatFault(); SW-013, D-FW-2026-10-21-03). For faults this
 * module does not see itself: the Rx callback's header checks and failed FIFO reads, and the main loop's rejected parameter writes. Safe from ISR
 * and main loop. Frame field of the record is 0. */
void CANDispatch_reportRxFault(CANDispatch_RxFaultReason reason);
/* Same with an explicit value in the frame field of the record (reasons 19 and 20 put a count there, not a frame). */
void CANDispatch_reportRxFaultWithInfo(CANDispatch_RxFaultReason reason, uint32_t info);
uint32_t CANDispatch_getRxFaultReason(void);
uint32_t CANDispatch_getRxFaultCount(void);
uint32_t CANDispatch_getRxFaultFrame(void);
/* Clears reason, count and frame (not the sticky flag bit, which clearErrorFlags() owns). Called with the Rx-stats reset. */
void CANDispatch_clearRxFaultStats(void);

/* --- Hooks the rest of the firmware must implement (weak stubs provided in can_dispatch.c so
 * this module links standalone before those subsystems exist). Strong overrides now live in
 * mode_state_machine.c (mode change + watchdog kick) and config_store.c (flash store/load). --- */

/* Called when a valid NMT frame addressed to this device requests a mode change. Overridden in
 * mode_state_machine.c -> ModeStateMachine_setMode(). */
void CANDispatch_onModeChangeRequested(uint8_t requested_mode);

/* D-2026-09-10-01 (Item 4 sub-decision 1, watchdog timeout -- Option A, BHL's own mechanism):
 * called whenever a frame arrives that counts as "host is alive" -- currently FUNC_HEARTBEAT and
 * FUNC_RECEIVE_PDO_1 below. Overridden in mode_state_machine.c to kick TIM2
 * (__HAL_TIM_SET_COUNTER(&htim2, 0)). When FUNC_RECEIVE_PDO_2/_PDO_3 get implemented (currently
 * no-ops below, out of scope), they must call this too -- BHL kicks the same timer from those
 * cases. */
void CANDispatch_onHostTrafficReceived(void);

/* Called for FUNC_RECEIVE_PDO_2 (is_pdo2 = 1: [position_target, velocity_target]) and
 * FUNC_RECEIVE_PDO_3 (is_pdo2 = 0: [position_target, torque_target]) with finite values only.
 * Implementation (foc_controller.c) applies the targets and returns the measured position and
 * velocity (PDO_2) or torque (PDO_3) for the reply. Runs in the FDCAN RX interrupt. */
void CANDispatch_onTargetsReceived(uint8_t is_pdo2, float position_target, float second_target,
                                   float *position_measured, float *second_measured);

/* Called by CANDispatch_serviceFlashRequest(), from the main loop, never from an ISR. Overridden
 * in config_store.c -> ConfigStore_save()/ConfigStore_load(). */
void CANDispatch_onFlashStoreRequested(void);
void CANDispatch_onFlashLoadRequested(void);

#ifdef __cplusplus
}
#endif

#endif /* INC_CAN_DISPATCH_H_ */
