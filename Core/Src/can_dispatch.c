/*
 * can_dispatch.c
 *
 * Integrated into Core/Src 2026-09-10 by the Embedded Firmware Engineer, adapted from the
 * CKE-authored draft at drafts/2026-09-07_can_dispatch/can_dispatch.c. Functional logic is
 * unchanged from that draft (it was already handle-agnostic / HAL-generic) -- see can_dispatch.h
 * for full context/citations. Implements decisions.md D-2026-09-07-15 through -20 and
 * D-2026-09-10-01/02.
 */

#include "can_dispatch.h"
#include <string.h>
#include <math.h>

static FDCAN_HandleTypeDef *s_hfdcan = 0;
static uint16_t s_device_id = 0;
static volatile uint32_t s_error_flags = 0;

/* RX-fault record (D-FW-2026-10-21-03): why CAN_ERROR_RX_FAULT was last set, how often, and the frame being handled. */
static volatile uint32_t s_rx_fault_reason = 0U;
static volatile uint32_t s_rx_fault_count = 0U;
static volatile uint32_t s_rx_fault_frame = 0U;
static uint32_t s_cur_frame_info = 0U;   /* (size << 16) | 11-bit ID of the frame CANDispatch_handleRxFrame() is handling */

static void recordRxFault(uint32_t reason, uint32_t frame_info) {
  uint32_t primask = __get_PRIMASK();
  __disable_irq();
  s_error_flags |= CAN_ERROR_RX_FAULT;
  s_rx_fault_reason = reason;
  s_rx_fault_frame = frame_info;
  if (s_rx_fault_count != 0xFFFFFFFFU) {
    s_rx_fault_count++;
  }
  __set_PRIMASK(primask);
}
#define RXF(reason) recordRxFault((uint32_t)(reason), s_cur_frame_info)

static const CANDispatch_ParamEntry *s_param_table = 0;
static uint16_t s_param_table_count = 0;

/* FUNC_FLASH deferral (D-2026-09-07-18/20): the ISR only sets one of these flags; the actual
 * flash operation happens in CANDispatch_serviceFlashRequest(), called from the main loop. */
static volatile uint8_t s_flash_store_pending = 0;
static volatile uint8_t s_flash_load_pending = 0;

/* Weak default for the target hook; overridden in foc_controller.c. */
__attribute__((weak)) void CANDispatch_onTargetsReceived(uint8_t is_pdo2, float position_target,
                                                          float second_target, float *position_measured,
                                                          float *second_measured) {
  (void)is_pdo2; (void)position_target; (void)second_target;
  *position_measured = 0.f;
  *second_measured = 0.f;
}

/* ---------------------------------------------------------------------------------------------
 * Weak default hooks -- overridden by the rest of the firmware once it exists. Kept here (not
 * left undefined) so this module links standalone. As of this integration pass,
 * CANDispatch_onModeChangeRequested/onHostTrafficReceived are overridden (strong symbols) in
 * mode_state_machine.c, and CANDispatch_onFlashStoreRequested/onFlashLoadRequested are overridden
 * in config_store.c -- the weak stubs below are dead code whenever those modules are linked in
 * (they always are in this project), kept only so this module still links standalone if pulled
 * into a different project.
 * ------------------------------------------------------------------------------------------- */
__attribute__((weak)) void CANDispatch_onModeChangeRequested(uint8_t requested_mode) {
  (void)requested_mode;
}

__attribute__((weak)) void CANDispatch_onFlashStoreRequested(void) {
}

__attribute__((weak)) void CANDispatch_onFlashLoadRequested(void) {
}

__attribute__((weak)) void CANDispatch_onHostTrafficReceived(void) {
}

/* ---------------------------------------------------------------------------------------------
 * Lifecycle
 * ------------------------------------------------------------------------------------------- */

HAL_StatusTypeDef CANDispatch_init(FDCAN_HandleTypeDef *hfdcan, uint16_t device_id) {
  s_hfdcan = hfdcan;
  s_device_id = device_id;
  s_error_flags = 0;
  s_flash_store_pending = 0;
  s_flash_load_pending = 0;

  /* D-2026-09-07-15: hardware filter stays accept-all, matching BHL's can.c
   * CAN_init(&hfdcan1, 0, 0) exactly. Requires StdFiltersNbr >= 1 in the .ioc (already applied,
   * D-2026-09-07-10). All device-ID/broadcast/FrameFunction filtering happens in software below. */
  FDCAN_FilterTypeDef filter_config;
  filter_config.IdType       = FDCAN_STANDARD_ID;
  filter_config.FilterIndex  = 0;
  filter_config.FilterType   = FDCAN_FILTER_MASK;
  filter_config.FilterConfig = FDCAN_FILTER_TO_RXFIFO0;
  filter_config.FilterID1    = 0;
  filter_config.FilterID2    = 0;

  /* *** FIX (2026-09-12, independent verification finding SW-010, see docs/decisions.md) ***: was
   * `status |= ...` accumulation across all 3 calls unconditionally -- every call ran regardless of
   * an earlier failure (e.g. HAL_FDCAN_Start() and ActivateNotification() would still be attempted
   * even if ConfigFilter() itself failed), and OR-ing distinct HAL_StatusTypeDef enum values
   * together can numerically alias one error code as another (e.g. HAL_ERROR(0x01) |
   * HAL_BUSY(0x02) == 0x03, the same numeric value as HAL_TIMEOUT). Now sequential with an early
   * return on the first failure, matching this codebase's established convention elsewhere
   * (main.c's own init-then-check-then-stop pattern). */
  HAL_StatusTypeDef status = HAL_FDCAN_ConfigFilter(hfdcan, &filter_config);
  if (status != HAL_OK) {
    return status;
  }
  status = HAL_FDCAN_Start(hfdcan);
  if (status != HAL_OK) {
    return status;
  }
  /* NOTE: this does not set the FDCAN1 NVIC interrupt priority -- that's done in
   * stm32g4xx_hal_msp.c's HAL_FDCAN_MspInit (preempt priority 5, placeholder pending
   * coordination with the Motor Controls Engineer's TIM1 ISR priority, per D-2026-09-07-18). */
  return HAL_FDCAN_ActivateNotification(hfdcan, FDCAN_IT_RX_FIFO0_NEW_MESSAGE, 0);
}

void CANDispatch_registerParamTable(const CANDispatch_ParamEntry *table, uint16_t count) {
  s_param_table = table;
  s_param_table_count = count;
}

void CANDispatch_clearErrorFlags(void) {
  s_error_flags = 0U;
}

uint32_t CANDispatch_getErrorFlags(void) {
  return s_error_flags;
}

/* *** NEW (2026-09-12, independent verification finding SW-013, see docs/decisions.md) ***:
 * exposes the same CAN_ERROR_RX_FAULT bit every internal malformed-frame path already sets, for
 * main.c's HAL_FDCAN_RxFifo0Callback() to report a frame this project's fixed CAN protocol
 * (Standard ID, Classic CAN, per CLAUDE.md) doesn't accept -- see that callback's own comment. Kept
 * as a dedicated setter rather than exposing s_error_flags directly, matching this module's
 * existing encapsulation (CANDispatch_getErrorFlags() is read-only). */
void CANDispatch_reportRxFault(CANDispatch_RxFaultReason reason) {
  recordRxFault((uint32_t)reason, 0U);
}

void CANDispatch_reportRxFaultWithInfo(CANDispatch_RxFaultReason reason, uint32_t info) {
  recordRxFault((uint32_t)reason, info);
}

uint32_t CANDispatch_getRxFaultReason(void) { return s_rx_fault_reason; }
uint32_t CANDispatch_getRxFaultCount(void) { return s_rx_fault_count; }
uint32_t CANDispatch_getRxFaultFrame(void) { return s_rx_fault_frame; }

void CANDispatch_clearRxFaultStats(void) {
  uint32_t primask = __get_PRIMASK();
  __disable_irq();
  s_rx_fault_reason = 0U;
  s_rx_fault_count = 0U;
  s_rx_fault_frame = 0U;
  __set_PRIMASK(primask);
}

/* ---------------------------------------------------------------------------------------------
 * Parameter table lookup helpers (D-2026-09-07-16)
 * ------------------------------------------------------------------------------------------- */

static const CANDispatch_ParamEntry *findParam(uint16_t id) {
  if (!s_param_table) {
    return 0;
  }
  for (uint16_t i = 0; i < s_param_table_count; i++) {
    if (s_param_table[i].id == id) {
      return &s_param_table[i];
    }
  }
  return 0;   /* unrecognized parameter ID -- caller sets CAN_ERROR_RX_FAULT */
}

/* ---------------------------------------------------------------------------------------------
 * NMT (D-2026-09-07-17 for the size-check/error-flag path; addressed-node check matches BHL)
 * ------------------------------------------------------------------------------------------- */

static void handleNMT(const CANDispatch_Frame *rx_frame) {
  if (rx_frame->size < 2) {
    RXF(CAN_RXF_NMT_SHORT);
    return;
  }
  uint8_t requested_mode  = rx_frame->data[0];
  uint8_t addressed_node  = rx_frame->data[1];
  if (addressed_node != s_device_id) {
    return;   /* not for us -- not an error, matches BHL */
  }
  CANDispatch_onModeChangeRequested(requested_mode);
}

/* ---------------------------------------------------------------------------------------------
 * SDO read/write (D-2026-09-07-16): same wire format as BHL (top 3 bits of byte0 = ccs,
 * bytes[1:2] = 16-bit parameter_id, bytes[4:7] = 4-byte value for a write), but dispatched
 * through the parameter lookup table instead of a raw struct-offset pointer.
 * ------------------------------------------------------------------------------------------- */

static void handleSDO(const CANDispatch_Frame *rx_frame, CANDispatch_Frame *tx_frame) {
  /* BHL only checks `!rx_frame->size`; this draft checks for the actual minimum frame length
   * for either command shape (a documented, low-cost improvement over BHL flagged in the
   * Question 3 discussion, D-2026-09-07-17 -- BHL never actually implements the stronger check
   * despite that conversation, so this file goes slightly further than what was strictly logged
   * as decided; flagging this explicitly rather than silently sneaking it in). */
  if (rx_frame->size < 3) {
    RXF(CAN_RXF_SDO_SHORT);
    return;
  }

  uint8_t command = rx_frame->data[0];
  uint8_t ccs = command >> 5;
  uint16_t parameter_id = (uint16_t)rx_frame->data[1] | ((uint16_t)rx_frame->data[2] << 8);

  const CANDispatch_ParamEntry *entry = findParam(parameter_id);
  if (!entry) {
    RXF(CAN_RXF_SDO_UNKNOWN_PARAM);
    return;
  }

  if (ccs == 1) {
    /* download (write) */
    if (!entry->writable) {
      RXF(CAN_RXF_SDO_READONLY_WRITE);
      return;
    }
    if (rx_frame->size < 8) {
      RXF(CAN_RXF_SDO_WRITE_SHORT);
      return;
    }
    uint32_t value;
    memcpy(&value, &rx_frame->data[4], sizeof(value));
    memcpy(entry->addr, &value, sizeof(value));
  }
  else if (ccs == 2) {
    /* upload (read) */
    tx_frame->id = (FUNC_TRANSMIT_SDO << CAN_DISPATCH_FUNC_SHIFT) | s_device_id;
    tx_frame->size = 4;
    memcpy(tx_frame->data, entry->addr, sizeof(uint32_t));
  }
  else {
    RXF(CAN_RXF_SDO_BAD_COMMAND);
  }
}

/* ---------------------------------------------------------------------------------------------
 * Main dispatch entry point -- call from HAL_FDCAN_RxFifo0Callback
 * ------------------------------------------------------------------------------------------- */

void CANDispatch_handleRxFrame(const CANDispatch_Frame *rx_frame) {
  s_cur_frame_info = ((uint32_t)rx_frame->size << 16) | (rx_frame->id & 0x7FFU);
  uint16_t device_id = (uint16_t)(rx_frame->id & CAN_DISPATCH_DEVICE_ID_MASK);
  if (device_id != CAN_DISPATCH_BROADCAST_ID && device_id != s_device_id) {
    return;   /* not for us, not a broadcast -- not an error (D-2026-09-07-15) */
  }

  uint16_t func_id = (uint16_t)(rx_frame->id >> CAN_DISPATCH_FUNC_SHIFT);

  CANDispatch_Frame tx_frame;
  tx_frame.id = s_device_id;
  tx_frame.size = 0;
  memset(tx_frame.data, 0, sizeof(tx_frame.data));

  switch (func_id) {
    case FUNC_NMT:
      handleNMT(rx_frame);
      break;

    case FUNC_SYNC_EMCY:
      /* matches BHL: 1-byte device-ID echo */
      tx_frame.size = 1;
      tx_frame.data[0] = (uint8_t)s_device_id;
      break;

    case FUNC_RECEIVE_SDO:
      handleSDO(rx_frame, &tx_frame);
      break;

    case FUNC_RECEIVE_PDO_1:
      /* matches BHL: generic 8-byte echo-back, no controller-state dependency */
      if (rx_frame->size == 8) {
        tx_frame.id = (FUNC_TRANSMIT_PDO_1 << CAN_DISPATCH_FUNC_SHIFT) | s_device_id;
        tx_frame.size = 8;
        memcpy(tx_frame.data, rx_frame->data, 8);
        /* D-2026-09-10-01: BHL kicks the watchdog timer here too, not just on FUNC_HEARTBEAT. */
        CANDispatch_onHostTrafficReceived();
      } else {
        RXF(CAN_RXF_PDO1_SIZE);
      }
      break;

    case FUNC_RECEIVE_PDO_2:
    case FUNC_RECEIVE_PDO_3: {
      /* Wire format kept from BHL (reference/BHL_Recoil/motor_controller.c): payload is two
       * little-endian floats. PDO_2 = [position_target, velocity_target] -> reply
       * [position_measured, velocity_measured]; PDO_3 = [position_target, torque_target] -> reply
       * [position_measured, torque_measured]. Both count as host traffic for the watchdog.
       * Added 2026-10-09 (D-FW-2026-10-01-01): until now these were an unimplemented gap, so a host
       * could change mode but not command any target. Non-finite floats are rejected (a NaN would
       * pass the controllers' clamps) and reported as an RX fault; the targets are not touched. */
      if (rx_frame->size != 8) {
        RXF(CAN_RXF_PDO23_SIZE);
        break;
      }
      float first, second;
      memcpy(&first, &rx_frame->data[0], sizeof(float));
      memcpy(&second, &rx_frame->data[4], sizeof(float));
      if (!isfinite(first) || !isfinite(second)) {
        RXF(CAN_RXF_PDO23_NONFINITE);
        break;
      }
      float pos_meas = 0.f, second_meas = 0.f;
      uint8_t is_pdo2 = (func_id == FUNC_RECEIVE_PDO_2) ? 1U : 0U;
      CANDispatch_onTargetsReceived(is_pdo2, first, second, &pos_meas, &second_meas);
      tx_frame.id = ((is_pdo2 ? FUNC_TRANSMIT_PDO_2 : FUNC_TRANSMIT_PDO_3) << CAN_DISPATCH_FUNC_SHIFT)
                    | s_device_id;
      tx_frame.size = 8;
      memcpy(&tx_frame.data[0], &pos_meas, sizeof(float));
      memcpy(&tx_frame.data[4], &second_meas, sizeof(float));
      CANDispatch_onHostTrafficReceived();
      break;
    }

    case FUNC_RECEIVE_PDO_4:
      /* BHL: fast-frame transmit-only, nothing to do on receive. Not a watchdog kick (matches BHL). */
      break;

    case FUNC_FLASH:
      /* D-2026-09-07-18/20: defer to the main loop, never touch flash here. */
      if (rx_frame->size >= 1) {
        if (rx_frame->data[0] == 1) {
          s_flash_store_pending = 1;
        } else if (rx_frame->data[0] == 2) {
          s_flash_load_pending = 1;
        } else {
          RXF(CAN_RXF_FLASH_BAD_ARG);
        }
      } else {
        RXF(CAN_RXF_FLASH_NO_DATA);
      }
      break;

    case FUNC_HEARTBEAT:
      /* D-2026-09-10-01: Item 4 sub-decision 1 (watchdog) adopted -- Option A, BHL's own
       * mechanism. See CANDispatch_onHostTrafficReceived's doc comment in can_dispatch.h for what
       * this does and does not cover. */
      CANDispatch_onHostTrafficReceived();
      break;

    case FUNC_FAULT_REPORT:
      /* RESERVED (D-2026-09-10-02, Owner request) -- not implemented, no payload/semantics
       * decided. Explicit case (not left to fall into default:) because this is now a recognized
       * reservation, not malformed/unknown traffic -- it must NOT set CAN_ERROR_RX_FAULT. */
      break;

    default:
      /* D-2026-09-07-17: unrecognized FrameFunction now sets the error flag -- BHL's own code
       * leaves this case completely silent (no matching switch case, no default:, tx_frame.size
       * stays 0). This is a deliberate, logged improvement over BHL, not parity. */
      RXF(CAN_RXF_UNKNOWN_FUNCTION);
      break;
  }

  if (tx_frame.size && s_hfdcan) {
    FDCAN_TxHeaderTypeDef tx_header;
    tx_header.Identifier          = tx_frame.id;
    tx_header.IdType              = FDCAN_STANDARD_ID;
    tx_header.TxFrameType         = FDCAN_DATA_FRAME;
    tx_header.ErrorStateIndicator = FDCAN_ESI_PASSIVE;
    tx_header.BitRateSwitch       = FDCAN_BRS_OFF;
    tx_header.FDFormat            = FDCAN_CLASSIC_CAN;
    tx_header.TxEventFifoControl  = FDCAN_NO_TX_EVENTS;
    tx_header.MessageMarker       = 0;
    switch (tx_frame.size) {
      case 1: tx_header.DataLength = FDCAN_DLC_BYTES_1; break;
      case 4: tx_header.DataLength = FDCAN_DLC_BYTES_4; break;
      case 8: tx_header.DataLength = FDCAN_DLC_BYTES_8; break;
      default: tx_header.DataLength = FDCAN_DLC_BYTES_0; break;
    }
    /* *** FIX (2026-09-11, independent verification finding #14, see docs/decisions.md and
     * CAN_ERROR_TX_FAULT's own doc comment, can_dispatch.h) ***: return value was previously
     * discarded -- a full TX FIFO or a bus-off/error-passive condition would silently drop this
     * response with no retry and no error indication anywhere. No retry is attempted here (this
     * function runs in the FDCAN ISR -- retrying a full FIFO by spinning would block RX handling
     * for an unbounded time); flagging the failure is the achievable, non-blocking improvement. */
    if (HAL_FDCAN_AddMessageToTxFifoQ(s_hfdcan, &tx_header, tx_frame.data) != HAL_OK) {
      s_error_flags |= CAN_ERROR_TX_FAULT;
    }
  }
}

/* ---------------------------------------------------------------------------------------------
 * Deferred FUNC_FLASH service -- call from the main loop, NEVER from an ISR.
 * ------------------------------------------------------------------------------------------- */

void CANDispatch_serviceBusOff(void) {
  /* On bus-off (TEC > 255, e.g. a shorted or noisy bus) the FDCAN sets CCCR.INIT itself and stays stopped
   * until software clears it; after that it rejoins the bus once it has seen 128 x 11 recessive bits.
   * Without this the controller would never hear the host again until a power cycle (D-FW-2026-10-09-29). */
  if (s_hfdcan != NULL && (s_hfdcan->Instance->PSR & FDCAN_PSR_BO) != 0U) {
    s_error_flags |= CAN_ERROR_TX_FAULT;
    CLEAR_BIT(s_hfdcan->Instance->CCCR, FDCAN_CCCR_INIT);
  }
}

void CANDispatch_serviceFlashRequest(void) {
  /* *** FIX (2026-09-11, independent verification finding #10, see docs/decisions.md) ***: each
   * flag's read-then-clear was two separate, non-atomic accesses (`if (flag) { flag = 0; ... }`).
   * The FDCAN ISR can set a flag in the narrow window between this function's read (seeing the
   * flag already 1 from an earlier request) and its own write-back-to-0 -- the ISR's fresh `= 1`
   * would then be silently clobbered back to 0 by this function's own clear, losing a second
   * FUNC_FLASH request that arrived within microseconds of the first, with no error indication.
   * Each flag is now taken atomically: read-and-clear happen inside one PRIMASK-save/restore
   * critical section, so an ISR setting the flag can only land cleanly before or after the whole
   * take -- never in the middle of it. */
  uint32_t primask = __get_PRIMASK();
  __disable_irq();
  uint8_t store_pending = s_flash_store_pending;
  s_flash_store_pending = 0;
  __set_PRIMASK(primask);
  if (store_pending) {
    CANDispatch_onFlashStoreRequested();
  }

  primask = __get_PRIMASK();
  __disable_irq();
  uint8_t load_pending = s_flash_load_pending;
  s_flash_load_pending = 0;
  __set_PRIMASK(primask);
  if (load_pending) {
    CANDispatch_onFlashLoadRequested();
  }
}
