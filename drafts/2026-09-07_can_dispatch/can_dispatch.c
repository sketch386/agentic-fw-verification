/*
 * can_dispatch.c
 *
 * DRAFT -- see can_dispatch.h and README.md in this folder for full context/status. Written
 * overnight 2026-09-07/08, updated 2026-09-10, NOT bench-validated, NOT reviewed by Owner.
 * Implements decisions.md D-2026-09-07-15 through -20 and D-2026-09-10-01/02.
 */

#include "can_dispatch.h"
#include <string.h>

static FDCAN_HandleTypeDef *s_hfdcan = 0;
static uint16_t s_device_id = 0;
static volatile uint32_t s_error_flags = 0;

static const CANDispatch_ParamEntry *s_param_table = 0;
static uint16_t s_param_table_count = 0;

/* FUNC_FLASH deferral (D-2026-09-07-18/20): the ISR only sets one of these flags; the actual
 * flash operation happens in CANDispatch_serviceFlashRequest(), called from the main loop. */
static volatile uint8_t s_flash_store_pending = 0;
static volatile uint8_t s_flash_load_pending = 0;

/* ---------------------------------------------------------------------------------------------
 * Weak default hooks -- overridden by the rest of the firmware once it exists. Kept here (not
 * left undefined) so this module links standalone.
 * ------------------------------------------------------------------------------------------- */
__attribute__((weak)) void CANDispatch_onModeChangeRequested(uint8_t requested_mode) {
  (void)requested_mode;
  /* Not implemented -- Item 4 (safety/fault philosophy) and the mode state machine are not
   * decided/designed yet. Left as a no-op rather than guessed at. */
}

__attribute__((weak)) void CANDispatch_onFlashStoreRequested(void) {
  /* Not implemented -- persistent config storage design not covered today. */
}

__attribute__((weak)) void CANDispatch_onFlashLoadRequested(void) {
  /* Not implemented -- persistent config storage design not covered today. */
}

__attribute__((weak)) void CANDispatch_onHostTrafficReceived(void) {
  /* Not implemented here -- D-2026-09-10-01: BHL kicks a dedicated free-running hardware timer
   * (htim2) at this point; the timer itself and its timeout-response ISR belong to whatever
   * module ends up owning the mode state machine, not this one. Left as a no-op so this module
   * still links standalone before that exists. */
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

  HAL_StatusTypeDef status = HAL_OK;
  status |= HAL_FDCAN_ConfigFilter(hfdcan, &filter_config);
  status |= HAL_FDCAN_Start(hfdcan);
  status |= HAL_FDCAN_ActivateNotification(hfdcan, FDCAN_IT_RX_FIFO0_NEW_MESSAGE, 0);
  /* NOTE: this does not set the FDCAN1 NVIC interrupt priority. Per D-2026-09-07-18, the caller
   * (main.c / HAL_FDCAN_MspInit) must set FDCAN1's NVIC priority numerically LOWER than TIM1's
   * update-interrupt priority so the current loop can preempt CAN handling if it ever needs to.
   * NOT verified against BHL's own NVIC configuration in this draft -- check before relying on
   * it working the way this comment assumes. */
  return status;
}

void CANDispatch_registerParamTable(const CANDispatch_ParamEntry *table, uint16_t count) {
  s_param_table = table;
  s_param_table_count = count;
}

uint32_t CANDispatch_getErrorFlags(void) {
  return s_error_flags;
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
    s_error_flags |= CAN_ERROR_RX_FAULT;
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
    s_error_flags |= CAN_ERROR_RX_FAULT;
    return;
  }

  uint8_t command = rx_frame->data[0];
  uint8_t ccs = command >> 5;
  uint16_t parameter_id = (uint16_t)rx_frame->data[1] | ((uint16_t)rx_frame->data[2] << 8);

  const CANDispatch_ParamEntry *entry = findParam(parameter_id);
  if (!entry) {
    s_error_flags |= CAN_ERROR_RX_FAULT;
    return;
  }

  if (ccs == 1) {
    /* download (write) */
    if (!entry->writable) {
      s_error_flags |= CAN_ERROR_RX_FAULT;
      return;
    }
    if (rx_frame->size < 8) {
      s_error_flags |= CAN_ERROR_RX_FAULT;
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
    s_error_flags |= CAN_ERROR_RX_FAULT;
  }
}

/* ---------------------------------------------------------------------------------------------
 * Main dispatch entry point -- call from HAL_FDCAN_RxFifo0Callback
 * ------------------------------------------------------------------------------------------- */

void CANDispatch_handleRxFrame(const CANDispatch_Frame *rx_frame) {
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
        s_error_flags |= CAN_ERROR_RX_FAULT;
      }
      break;

    case FUNC_RECEIVE_PDO_2:
    case FUNC_RECEIVE_PDO_3:
    case FUNC_RECEIVE_PDO_4:
      /* NOT IMPLEMENTED in this draft. BHL's PDO_2/3 set position/velocity/torque targets and
       * echo back measured position/velocity/torque -- that needs the position/current
       * controller state, which was not part of today's design walkthrough (Section 5 Item 5
       * covered dispatch architecture only). Deliberately left as a documented gap rather than
       * guessed at; wire these up once the control-loop state struct and Item 4 (fault
       * philosophy, since PDO writes set live targets) are designed.
       * REMINDER (D-2026-09-10-01): BHL also kicks the watchdog timer from PDO_2/PDO_3 (not
       * PDO_4) -- when those cases get real bodies, add a CANDispatch_onHostTrafficReceived()
       * call there too, matching PDO_1 above, or the watchdog surface will be incomplete. */
      break;

    case FUNC_FLASH:
      /* D-2026-09-07-18/20: defer to the main loop, never touch flash here. */
      if (rx_frame->size >= 1) {
        if (rx_frame->data[0] == 1) {
          s_flash_store_pending = 1;
        } else if (rx_frame->data[0] == 2) {
          s_flash_load_pending = 1;
        } else {
          s_error_flags |= CAN_ERROR_RX_FAULT;
        }
      } else {
        s_error_flags |= CAN_ERROR_RX_FAULT;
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
      s_error_flags |= CAN_ERROR_RX_FAULT;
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
    HAL_FDCAN_AddMessageToTxFifoQ(s_hfdcan, &tx_header, tx_frame.data);
  }
}

/* ---------------------------------------------------------------------------------------------
 * Deferred FUNC_FLASH service -- call from the main loop, NEVER from an ISR.
 * ------------------------------------------------------------------------------------------- */

void CANDispatch_serviceFlashRequest(void) {
  if (s_flash_store_pending) {
    s_flash_store_pending = 0;
    CANDispatch_onFlashStoreRequested();
  }
  if (s_flash_load_pending) {
    s_flash_load_pending = 0;
    CANDispatch_onFlashLoadRequested();
  }
}
