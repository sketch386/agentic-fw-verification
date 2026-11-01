/* USER CODE BEGIN Header */
/**
  ******************************************************************************
  * @file           : main.c
  * @brief          : Main program body
  ******************************************************************************
  * @attention
  *
  * Copyright (c) 2026 STMicroelectronics.
  * All rights reserved.
  *
  * This software is licensed under terms that can be found in the LICENSE file
  * in the root directory of this software component.
  * If no LICENSE file comes with this software, it is provided AS-IS.
  *
  ******************************************************************************
  */
/* USER CODE END Header */
/* Includes ------------------------------------------------------------------*/
#include "main.h"

/* Private includes ----------------------------------------------------------*/
/* USER CODE BEGIN Includes */
#include "can_dispatch.h"
#include "mode_state_machine.h"
#include "motor_hal.h"
#include "config_store.h"
#include "can_rx_stats.h"
#include "rx_fifo_watch.h"
#include <string.h>
#include "foc_controller.h"
#include "status_led.h"
/* USER CODE END Includes */

/* Private typedef -----------------------------------------------------------*/
/* USER CODE BEGIN PTD */

/* USER CODE END PTD */

/* Private define ------------------------------------------------------------*/
/* USER CODE BEGIN PD */

/* USER CODE END PD */

/* Private macro -------------------------------------------------------------*/
/* USER CODE BEGIN PM */

/* USER CODE END PM */

/* Private variables ---------------------------------------------------------*/
ADC_HandleTypeDef hadc1;
ADC_HandleTypeDef hadc2;

FDCAN_HandleTypeDef hfdcan1;

I2C_HandleTypeDef hi2c1;

OPAMP_HandleTypeDef hopamp1;
OPAMP_HandleTypeDef hopamp2;
OPAMP_HandleTypeDef hopamp3;

SPI_HandleTypeDef hspi2;

TIM_HandleTypeDef htim1;

UART_HandleTypeDef huart3;

/* USER CODE BEGIN PV */

/* App-level state wiring CANDispatch's SDO parameter table to the actual driver modules. This is
 * a first cut (device id, error mirror, measured phase currents, measured bus voltage) -- extend
 * as more of BHL's Parameter table (reference/BHL_Recoil/motor_controller_conf.h) gets real
 * backing state. Kept in main.c rather than a new module since it's pure wiring, not behavior. */
static MotorHAL_Feedback s_feedback;
static uint32_t s_device_id_param;   /* mirrors ConfigStore's device_id, backs PARAM_DEVICE_ID */
static uint32_t s_error_param;       /* mirrors CANDispatch + ModeStateMachine error flags */
/* Read-only mirrors added 2026-10-09 (D-FW-2026-10-01-01) so a host can read the mode and the stored
 * calibration back over SDO; refreshed in the main loop next to s_error_param. */
static uint32_t s_mode_param;        /* PARAM_MODE */
static uint32_t s_pole_pairs_param;  /* PARAM_MOTOR_POLE_PAIRS */
static float s_flux_offset_param;    /* PARAM_ENCODER_FLUX_OFFSET (rad) */
static float s_bus_gain_param = 1.0f;      /* PARAM_POWERSTAGE_BUS_VOLTAGE_GAIN: WRITABLE, validated in the main loop */
static float s_bus_gain_applied = 1.0f;
static uint32_t s_bus_status_param;        /* PARAM_POWERSTAGE_BUS_POLICY_STATUS */
static float s_gear_param = 1.0f;          /* PARAM_POSITION_CONTROLLER_GEAR_RATIO: WRITABLE, validated in the main loop */
static float s_gear_applied = 1.0f;        /* D-FW-2026-10-10-05 */
static uint32_t s_can_term_param = 0U;     /* PARAM_CAN_TERMINATION: WRITABLE (0/1), validated in the main loop */
static uint32_t s_can_term_applied = 0U;   /* D-FW-2026-10-10-06 */
static CanRxStats s_rx_stats;              /* D-FW-2026-10-10-07: updated in HAL_FDCAN_RxFifo0Callback() */
static uint32_t s_rx_stats_reset_param = 0U;
static float s_cal_resultant_param;        /* PARAM_CAL_LAST_RESULTANT (HW-003, 2026-10-21) */
static float s_cal_excursion_param;        /* PARAM_CAL_LAST_EXCURSION */
static uint32_t s_enc_status_param;        /* PARAM_ENCODER_STATUS */
static uint32_t s_rxf_reason_param;       /* PARAM_CAN_RX_FAULT_REASON (D-FW-2026-10-21-03) */
static uint32_t s_rxf_count_param;        /* PARAM_CAN_RX_FAULT_COUNT */
static uint32_t s_rxf_frame_param;        /* PARAM_CAN_RX_FAULT_FRAME */
static uint32_t s_config_defaulted_param; /* PARAM_CONFIG_DEFAULTED, D-FW-2026-10-28-12 */
static uint32_t s_config_slot_param;      /* PARAM_CONFIG_SLOT, D-FW-2026-10-30-04 */
static float s_overcurrent_trip_param;    /* PARAM_OVERCURRENT_TRIP_ACTIVE, D-FW-2026-11-01-10 */
static float s_stall_frac_param = 0.9f, s_stall_frac_applied = 0.9f;     /* PARAM_STALL_*: WRITABLE, validated in the main loop (D-FW-2026-11-01-14) */
static float s_stall_speed_param = 2.0f, s_stall_speed_applied = 2.0f;
static uint32_t s_stall_ms_param = 1000U, s_stall_ms_applied = 1000U;

/* Motor Controls Engineer addition (2026-09-10): read-only FOC telemetry entries, backed by
 * foc_controller.c's pointer getters (position/velocity/torque/i_q/i_d measured). NOT
 * target-setpoint-writable -- see foc_controller.h / this session's final report for why
 * writable CAN parameters for live control targets were deliberately not wired up this pass
 * (matches can_dispatch.c's own stated reason for leaving FUNC_RECEIVE_PDO_2/_PDO_3 unimplemented:
 * that needs Item 4 fault-philosophy coordination with the Embedded Firmware Engineer first).
 *
 * This table is NOT `const` (unlike the original 6-entry version) because the five FOC entries'
 * `.addr` values come from foc_controller.c's pointer-getter FUNCTIONS (FocController_get*Ptr()),
 * which are not compile-time constant expressions in C -- a `static const` array initializer
 * cannot call a function. Those five entries are filled in at runtime, once, in main() (see
 * "USER CODE BEGIN 2" below) after FocController_init() has run, before
 * CANDispatch_registerParamTable() is called. The `(void *)` casts there discard `const`
 * deliberately -- CANDispatch_ParamEntry's `addr` field is untyped/non-const to also support
 * writable entries elsewhere in this table; `writable=0` on these specific entries is what
 * actually prevents an SDO write from touching them. */
static CANDispatch_ParamEntry s_param_table[] = {
  { PARAM_DEVICE_ID,                       &s_device_id_param,   0 },
  { PARAM_ERROR,                           &s_error_param,       0 },
  { PARAM_CURRENT_CONTROLLER_I_A_MEASURED, &s_feedback.i_a,       0 },
  { PARAM_CURRENT_CONTROLLER_I_B_MEASURED, &s_feedback.i_b,       0 },
  { PARAM_CURRENT_CONTROLLER_I_C_MEASURED, &s_feedback.i_c,       0 },
  { PARAM_POWERSTAGE_BUS_VOLTAGE_MEASURED, &s_feedback.v_bus,     0 },
  { PARAM_CURRENT_CONTROLLER_I_Q_MEASURED,       0, 0 },   /* .addr filled in at runtime, see above */
  { PARAM_CURRENT_CONTROLLER_I_D_MEASURED,       0, 0 },
  { PARAM_POSITION_CONTROLLER_TORQUE_MEASURED,   0, 0 },
  { PARAM_POSITION_CONTROLLER_VELOCITY_MEASURED, 0, 0 },
  { PARAM_POSITION_CONTROLLER_POSITION_MEASURED, 0, 0 },
  { PARAM_MODE,                            &s_mode_param,        0 },
  { PARAM_MOTOR_POLE_PAIRS,                &s_pole_pairs_param,  0 },
  { PARAM_ENCODER_FLUX_OFFSET,             &s_flux_offset_param, 0 },
  { PARAM_POWERSTAGE_BUS_VOLTAGE_GAIN,     &s_bus_gain_param,    1 },
  { PARAM_POWERSTAGE_BUS_POLICY_STATUS,    &s_bus_status_param,  0 },
  { PARAM_POSITION_CONTROLLER_GEAR_RATIO,  &s_gear_param,        1 },
  { PARAM_CAN_TERMINATION,                 &s_can_term_param,    1 },
  { PARAM_CAN_RX_FRAMES,                   &s_rx_stats.rx_frames,         0 },
  { PARAM_CAN_RX_CALLBACKS,                &s_rx_stats.callbacks,         0 },
  { PARAM_CAN_RX_DRAIN_CAP_HITS,           &s_rx_stats.drain_cap_hits,    0 },
  { PARAM_CAN_RX_MAX_DRAINED,              &s_rx_stats.max_drained,       0 },
  { PARAM_CAN_RX_MAX_FILL_AT_ENTRY,        &s_rx_stats.max_fill_at_entry, 0 },
  { PARAM_CAN_RX_FIFO_LOST,                &s_rx_stats.fifo_lost_events,  0 },
  { PARAM_CAN_RX_SEQ_RECEIVED,             &s_rx_stats.seq_received,      0 },
  { PARAM_CAN_RX_SEQ_GAPS,                 &s_rx_stats.seq_gaps,          0 },
  { PARAM_CAN_RX_SEQ_BURSTS,               &s_rx_stats.seq_bursts,        0 },
  { PARAM_CAN_RX_STATS_RESET,              &s_rx_stats_reset_param,       1 },
  { PARAM_CAL_LAST_RESULTANT,              &s_cal_resultant_param,        0 },
  { PARAM_CAL_LAST_EXCURSION,              &s_cal_excursion_param,        0 },
  { PARAM_ENCODER_STATUS,                  &s_enc_status_param,           0 },
  { PARAM_CAN_RX_FAULT_REASON,             &s_rxf_reason_param,           0 },
  { PARAM_CAN_RX_FAULT_COUNT,              &s_rxf_count_param,            0 },
  { PARAM_CAN_RX_FAULT_FRAME,              &s_rxf_frame_param,            0 },
  { PARAM_CONFIG_DEFAULTED,                &s_config_defaulted_param,     0 },
  { PARAM_CONFIG_SLOT,                     &s_config_slot_param,          0 },
  { PARAM_OVERCURRENT_TRIP_ACTIVE,         &s_overcurrent_trip_param,     0 },
  { PARAM_STALL_CURRENT_FRACTION,          &s_stall_frac_param,           1 },
  { PARAM_STALL_SPEED_RAD_S,               &s_stall_speed_param,          1 },
  { PARAM_STALL_TRIP_MS,                   &s_stall_ms_param,             1 },
};

/* USER CODE END PV */

/* Private function prototypes -----------------------------------------------*/
void SystemClock_Config(void);
static void MX_GPIO_Init(void);
static void MX_ADC1_Init(void);
static void MX_FDCAN1_Init(void);
static void MX_I2C1_Init(void);
static void MX_OPAMP1_Init(void);
static void MX_OPAMP2_Init(void);
static void MX_OPAMP3_Init(void);
static void MX_TIM1_Init(void);
static void MX_USART3_UART_Init(void);
static void MX_SPI2_Init(void);
static void MX_ADC2_Init(void);
/* USER CODE BEGIN PFP */
static void serviceRxFifoStuck(void);

/* USER CODE END PFP */

/* Private user code ---------------------------------------------------------*/
/* USER CODE BEGIN 0 */
/* Automatic current-sense zero-offset measurement (D-FW-2026-10-09-22). The offsets are RAM-only and read as zero after
 * every boot; before this, the only place they were measured was the 4 s MODE_CALIBRATION sweep (which turns the rotor
 * one revolution each way), so a host could not enter any closed-loop mode after a power-up without running it.
 * They are now measured whenever the controller is NOT energized (outputs off, so the phase currents are zero): first
 * 300 ms after boot, retried every 1 s on failure. Blocking about 100 ms in the main loop. A closed-loop mode request
 * that lands during the measurement is refused by the readiness gate (ERROR_NOT_READY) and can simply be repeated. */
static void serviceCurrentOffsets(void) {
  /* D-FW-2026-10-29-08: elapsed time as an unsigned difference. The old `(int32_t)(now - next_try_ms) < 0` against a deadline set at boot (300) read "not yet" for
   * 2^31 ms (24.8 days) once the uptime passed 2^31 after a failed re-calibration (offsets invalid again, deadline never refreshed), blocking the retry. */
  static uint32_t last_try_ms = 0U;
  static uint8_t tried = 0U;
  if (MotorHAL_areCurrentOffsetsValid() || ModeStateMachine_isEnergized()) {
    return;
  }
  uint32_t now = HAL_GetTick();
  if ((uint32_t)(now - last_try_ms) < (tried ? 1000U : 300U)) {
    return;
  }
  (void)MotorHAL_calibrateCurrentOffsets();
  last_try_ms = HAL_GetTick();
  tried = 1U;
}

#ifdef CAN_BURST_HOST
/* CAN burst host build (D-FW-2026-10-10-07, HW-011/HW-012): this image, flashed to the SECOND controller (motor
 * disconnected, nothing commanded), sends bursts of FUNC_RECEIVE_PDO_4 test frames to a target controller. PDO_4 is
 * ignored by the dispatcher (no reply, no watchdog kick), so the target only counts them: the receive counters
 * (SDO 0x20C..0x22C) and the sequence-gap counter show whether every frame arrived. Frames carry a running
 * sequence number (LE uint32, restarts at 0 every burst) and CAN_RX_STATS_MAGIC. Build options (CMake cache):
 * CAN_BURST_TARGET_ID, CAN_BURST_COUNT, CAN_BURST_GAP_US, CAN_BURST_PERIOD_MS, CAN_BURST_FLASH_FIRST. The same
 * variables are plain RAM so a debugger can change them. */
#ifndef CAN_BURST_TARGET_ID
#define CAN_BURST_TARGET_ID  1U
#endif
#ifndef CAN_BURST_COUNT
#define CAN_BURST_COUNT      2000U
#endif
#ifndef CAN_BURST_GAP_US
#define CAN_BURST_GAP_US     0U        /* 0 = as fast as the Tx FIFO and bus allow */
#endif
#ifndef CAN_BURST_PERIOD_MS
#define CAN_BURST_PERIOD_MS  3000U
#endif
#ifndef CAN_BURST_START_MS
#define CAN_BURST_START_MS   3000U     /* first burst this long after boot (raise it to have time to move the probe) */
#endif
#ifndef CAN_BURST_MAX_BURSTS
#define CAN_BURST_MAX_BURSTS 0U        /* 0 = unlimited; otherwise stop after this many bursts (use a small number with
                                          CAN_BURST_FLASH_FIRST: every burst erases the target's config page) */
#endif
#ifndef CAN_BURST_TERMINATE
#define CAN_BURST_TERMINATE  0U        /* 1 = this image switches its own CAN termination on at boot (RAM only, the
                                          stored flag is not changed) */
#endif
#ifndef CAN_BURST_FLASH_FIRST
#define CAN_BURST_FLASH_FIRST 0U       /* 1 = send a FUNC_FLASH store request just before each burst (HW-012: the target's
                                          flash page erase stalls its CPU for about 24 ms; wears the target's flash) */
#endif
volatile uint32_t g_burst_target_id = CAN_BURST_TARGET_ID;
volatile uint32_t g_burst_count = CAN_BURST_COUNT;
volatile uint32_t g_burst_gap_us = CAN_BURST_GAP_US;
volatile uint32_t g_burst_period_ms = CAN_BURST_PERIOD_MS;
volatile uint32_t g_burst_flash_first = CAN_BURST_FLASH_FIRST;
volatile uint32_t g_burst_enable = 1U;
volatile uint32_t g_burst_max_bursts = CAN_BURST_MAX_BURSTS;
volatile uint32_t g_burst_bursts_done = 0U;
volatile uint32_t g_burst_frames_sent = 0U;     /* accepted into the Tx FIFO, all bursts */
volatile uint32_t g_burst_tx_waits = 0U;        /* times the Tx FIFO was full when a frame was ready */
volatile uint32_t g_burst_tx_timeouts = 0U;     /* frames abandoned because the Tx FIFO stayed full */

static uint8_t burstSendFrame(uint32_t id, const uint8_t *data, uint8_t len) {
  FDCAN_TxHeaderTypeDef h;
  h.Identifier = id;
  h.IdType = FDCAN_STANDARD_ID;
  h.TxFrameType = FDCAN_DATA_FRAME;
  h.DataLength = (len == 1U) ? FDCAN_DLC_BYTES_1 : ((len == 2U) ? FDCAN_DLC_BYTES_2 : FDCAN_DLC_BYTES_8);
  h.ErrorStateIndicator = FDCAN_ESI_PASSIVE;
  h.BitRateSwitch = FDCAN_BRS_OFF;
  h.FDFormat = FDCAN_CLASSIC_CAN;
  h.TxEventFifoControl = FDCAN_NO_TX_EVENTS;
  h.MessageMarker = 0U;
  uint32_t t0 = HAL_GetTick();
  while (HAL_FDCAN_GetTxFifoFreeLevel(&hfdcan1) == 0U) {
    g_burst_tx_waits++;
    if ((HAL_GetTick() - t0) > 50U) {
      g_burst_tx_timeouts++;
      return 0U;
    }
  }
  if (HAL_FDCAN_AddMessageToTxFifoQ(&hfdcan1, &h, (uint8_t *)data) != HAL_OK) {
    g_burst_tx_timeouts++;
    return 0U;
  }
  g_burst_frames_sent++;
  return 1U;
}

static __attribute__((unused)) void serviceBurstHost(void) {   /* unused in the CAN_RACE_HOST and CAN_SDO_HOST builds */
  static uint32_t next_ms = CAN_BURST_START_MS;     /* give the target time to boot */
  if (!g_burst_enable || (int32_t)(HAL_GetTick() - next_ms) < 0) {
    return;
  }
  if (g_burst_max_bursts != 0U && g_burst_bursts_done >= g_burst_max_bursts) {
    return;
  }
  next_ms = HAL_GetTick() + g_burst_period_ms;
  uint32_t target = g_burst_target_id & 0x7FU;
  if (g_burst_flash_first) {
    uint8_t store = 1U;
    (void)burstSendFrame((FUNC_FLASH << CAN_DISPATCH_FUNC_SHIFT) | target, &store, 1U);
  }
  uint32_t gap_cycles = g_burst_gap_us * (SystemCoreClock / 1000000U);
  uint32_t count = (g_burst_count > 5000U) ? 5000U : g_burst_count;   /* 5000 x 111 us = 0.56 s: stays inside the 1 s IWDG */
  for (uint32_t seq = 0U; seq < count; seq++) {
    uint8_t d[8];
    uint32_t magic = CAN_RX_STATS_MAGIC;
    memcpy(&d[0], &seq, 4);
    memcpy(&d[4], &magic, 4);
    (void)burstSendFrame((FUNC_RECEIVE_PDO_4 << CAN_DISPATCH_FUNC_SHIFT) | target, d, 8U);
    if (gap_cycles != 0U) {
      uint32_t c0 = DWT->CYCCNT;
      while ((DWT->CYCCNT - c0) < gap_cycles) { }
    }
  }
  g_burst_bursts_done++;
}

#ifdef CAN_RACE_HOST
/* CAN race host (D-FW-2026-10-10-09, HW-012 / SW-024 residual): instead of bursts, every CAN_RACE_PERIOD_MS this image
 * runs one trial against the target: a PDO_4 marker frame (data = trial index, so the target's sequence-tracker shows
 * which trial is current), a heartbeat (restarts the target's watchdog counter), a FUNC_FLASH store request, a wait of
 * the trial's gap (queue-to-queue, DWT cycle counter), then an NMT request for MODE_VELOCITY, 150 ms later NMT IDLE.
 * Gaps are swept in order, CAN_RACE_TRIALS_PER_GAP trials each. Sends nothing else; the target is observed over SWD.
 * The Tx FIFO is in FIFO mode (not queue mode), so the frames leave in the order they are queued. */
#ifndef CAN_RACE_TRIALS_PER_GAP
#define CAN_RACE_TRIALS_PER_GAP 15U
#endif
#ifndef CAN_RACE_MODE_BYTE
#define CAN_RACE_MODE_BYTE      0x12U    /* NMT mode the trial requests: 0x12 velocity (default), 0x13 position, 0x11 torque, 0x10 current */
#endif
#ifndef CAN_RACE_MODE_FIRST
#define CAN_RACE_MODE_FIRST     0U       /* 1 = NMT mode request first, then the store after the gap */
#endif
#ifndef CAN_RACE_PERIOD_MS
#define CAN_RACE_PERIOD_MS      700U
#endif
static const uint32_t k_race_gaps_us[] = { 0U, 10U, 25U, 50U, 100U, 200U, 300U, 500U, 1000U, 2000U, 5000U, 30000U };
#define CAN_RACE_GAP_COUNT (sizeof(k_race_gaps_us) / sizeof(k_race_gaps_us[0]))
#ifdef CAN_RACE_SWEEP
/* CAN_RACE_SWEEP: one image runs blocks of CAN_RACE_TRIALS_PER_GAP x CAN_RACE_GAP_COUNT trials for each mode in
 * k_race_modes, store first then mode first, so a single flash covers every combination (HW-012, other modes). */
static const uint8_t k_race_modes[] = { 0x13U, 0x11U };   /* position, torque */
#define CAN_RACE_MODE_COUNT (sizeof(k_race_modes) / sizeof(k_race_modes[0]))
#define CAN_RACE_BLOCKS (CAN_RACE_MODE_COUNT * 2U)
#else
#define CAN_RACE_BLOCKS 1U
#endif
volatile uint32_t g_race_trial = 0U;             /* next trial index */
volatile uint32_t g_race_total = CAN_RACE_TRIALS_PER_GAP * CAN_RACE_GAP_COUNT * CAN_RACE_BLOCKS;
volatile uint32_t g_race_block = 0U;             /* block of the last trial (sweep builds) */
volatile uint32_t g_race_last_gap_us = 0U;

static void serviceRaceHost(void) {
  static uint32_t next_ms = CAN_BURST_START_MS;
  if (!g_burst_enable || g_race_trial >= g_race_total || (int32_t)(HAL_GetTick() - next_ms) < 0) {
    return;
  }
  next_ms = HAL_GetTick() + CAN_RACE_PERIOD_MS;
  uint32_t idx = g_race_trial;
  uint32_t gap_us = k_race_gaps_us[(idx / CAN_RACE_TRIALS_PER_GAP) % CAN_RACE_GAP_COUNT];
  uint32_t block = idx / (CAN_RACE_TRIALS_PER_GAP * CAN_RACE_GAP_COUNT);
  g_race_block = block;
#ifdef CAN_RACE_SWEEP
  uint8_t race_mode = k_race_modes[(block / 2U) % CAN_RACE_MODE_COUNT];
  uint32_t mode_first = block & 1U;            /* even blocks store first, odd blocks mode first */
#else
  uint8_t race_mode = (uint8_t)CAN_RACE_MODE_BYTE;
  uint32_t mode_first = CAN_RACE_MODE_FIRST;
#endif
  uint32_t target = g_burst_target_id & 0x7FU;
  g_race_last_gap_us = gap_us;
  {
    uint8_t d[8];
    uint32_t magic = CAN_RX_STATS_MAGIC;
    memcpy(&d[0], &idx, 4);
    memcpy(&d[4], &magic, 4);
    (void)burstSendFrame((FUNC_RECEIVE_PDO_4 << CAN_DISPATCH_FUNC_SHIFT) | target, d, 8U);
  }
  HAL_Delay(5U);
  {
    uint8_t hb = 0U;
    (void)burstSendFrame((FUNC_HEARTBEAT << CAN_DISPATCH_FUNC_SHIFT) | target, &hb, 1U);
  }
  HAL_Delay(5U);
  uint8_t store = 1U;
  uint8_t nmt_vel[2] = { race_mode, (uint8_t)target };
  uint8_t nmt_idle[2] = { 0x01U, (uint8_t)target };
  if (mode_first) {
    (void)burstSendFrame((FUNC_NMT << CAN_DISPATCH_FUNC_SHIFT) | target, nmt_vel, 2U);   /* mode request first ... */
  } else {
    (void)burstSendFrame((FUNC_FLASH << CAN_DISPATCH_FUNC_SHIFT) | target, &store, 1U);  /* ... or the store first */
  }
  if (gap_us != 0U) {
    uint32_t c0 = DWT->CYCCNT;
    uint32_t gap_cycles = gap_us * (SystemCoreClock / 1000000U);
    while ((DWT->CYCCNT - c0) < gap_cycles) { }
  }
  if (mode_first) {
    (void)burstSendFrame((FUNC_FLASH << CAN_DISPATCH_FUNC_SHIFT) | target, &store, 1U);
  } else {
    (void)burstSendFrame((FUNC_NMT << CAN_DISPATCH_FUNC_SHIFT) | target, nmt_vel, 2U);
  }
  HAL_Delay(150U);
  (void)burstSendFrame((FUNC_NMT << CAN_DISPATCH_FUNC_SHIFT) | target, nmt_idle, 2U);
  g_race_trial = idx + 1U;
  g_burst_bursts_done++;
}
#endif /* CAN_RACE_HOST */
#ifdef CAN_SDO_HOST
/* CAN SDO host (D-FW-2026-10-24-05 / -06): bench image for the FIRST controller (motor disconnected, nothing commanded),
 * built with CAN_BURST_HOST and CAN_SDO_HOST. It sends SDO read requests to a target controller, one outstanding at a
 * time, and records the replies in g_sdo_tbl (the SDO reply carries only the 4 value bytes and does not echo the
 * parameter ID, so replies are matched by order). Build options (CMake cache): CAN_SDO_POLL (1 = poll the list
 * automatically after CAN_BURST_START_MS, 0 = only on command), CAN_SDO_ROUNDS (rounds then stop, 0 = unlimited),
 * CAN_SDO_GAP_MS. Commands, written into g_sdo_cmd by a debugger (the main loop clears it): 1 = send one Extended-ID
 * data frame (ID 0x18F00000 | target), 2 = send one Remote frame with the Standard ID of an SDO request to the target,
 * 3 = send one SDO read of list entry g_sdo_cmd_arg. It sends no FUNC_FLASH, no write and no mode request. */
#ifndef CAN_SDO_POLL
#define CAN_SDO_POLL   1U
#endif
#ifndef CAN_SDO_ROUNDS
#define CAN_SDO_ROUNDS 10U
#endif
#ifndef CAN_SDO_GAP_MS
#define CAN_SDO_GAP_MS 100U
#endif
#ifndef CAN_SDO_HB_MS
#define CAN_SDO_HB_MS  0U      /* >0: also send a FUNC_HEARTBEAT to the target every this many ms (from CAN_BURST_START_MS on), independent of the SDO polling (D-FW-2026-10-24-15) */
#endif
#define CAN_SDO_REPLY_TIMEOUT_MS 50U
static const uint16_t k_sdo_params[] = { 0x100U, 0x240U, 0x244U, 0x248U, 0x01CU, 0x208U };
#define CAN_SDO_PARAM_COUNT (sizeof(k_sdo_params) / sizeof(k_sdo_params[0]))
typedef struct {
  uint32_t tx;           /* requests sent */
  uint32_t rx;           /* replies matched */
  uint32_t timeouts;     /* no reply within CAN_SDO_REPLY_TIMEOUT_MS */
  uint32_t last_id;      /* ID of the last reply */
  uint32_t last_size;    /* DLC of the last reply */
  uint32_t last_value;   /* the 4 reply bytes, little endian */
  uint32_t lat_min_us;   /* request queued -> reply seen in the Rx callback */
  uint32_t lat_max_us;
} SdoHostEntry;
volatile SdoHostEntry g_sdo_tbl[CAN_SDO_PARAM_COUNT];
volatile uint32_t g_sdo_param_ids[CAN_SDO_PARAM_COUNT];
volatile uint32_t g_sdo_poll_enable = CAN_SDO_POLL;
volatile uint32_t g_sdo_hb_period_ms = CAN_SDO_HB_MS;
volatile uint32_t g_sdo_hb_sent = 0U;
volatile uint32_t g_sdo_max_rounds = CAN_SDO_ROUNDS;
volatile uint32_t g_sdo_rounds_done = 0U;
volatile uint32_t g_sdo_cmd = 0U;
volatile uint32_t g_sdo_cmd_arg = 0U;
volatile uint32_t g_sdo_ext_sent = 0U;
volatile uint32_t g_sdo_rtr_sent = 0U;
volatile uint32_t g_sdo_tx_fail = 0U;
volatile uint32_t g_sdo_unexpected = 0U;       /* frames received that were not the awaited reply */
volatile uint32_t g_sdo_unexpected_last_id = 0U;
static volatile uint32_t s_sdo_pending = 0U;   /* list index + 1 of the request awaiting a reply, 0 = none */
static volatile uint32_t s_sdo_t0_cyc = 0U;
static uint32_t s_sdo_t0_ms = 0U;

/* Called from the Rx callback (ISR), before the dispatcher. */
static void sdoHostOnFrame(const CANDispatch_Frame *f) {
  uint32_t pend = s_sdo_pending;
  if (pend != 0U && f->id == ((FUNC_TRANSMIT_SDO << CAN_DISPATCH_FUNC_SHIFT) | (g_burst_target_id & 0x7FU)) && f->size == 4U) {
    volatile SdoHostEntry *e = &g_sdo_tbl[pend - 1U];
    uint32_t us = (DWT->CYCCNT - s_sdo_t0_cyc) / (SystemCoreClock / 1000000U);
    uint32_t v;
    memcpy(&v, f->data, 4);
    e->last_id = f->id;
    e->last_size = f->size;
    e->last_value = v;
    if (e->rx == 0U || us < e->lat_min_us) { e->lat_min_us = us; }
    if (us > e->lat_max_us) { e->lat_max_us = us; }
    e->rx++;
    s_sdo_pending = 0U;
  } else {
    g_sdo_unexpected++;
    g_sdo_unexpected_last_id = f->id;
  }
}

static uint8_t sdoHostSendRaw(uint32_t id, uint32_t id_type, uint32_t frame_type, uint32_t dlc, const uint8_t *data) {
  FDCAN_TxHeaderTypeDef h;
  h.Identifier = id;
  h.IdType = id_type;
  h.TxFrameType = frame_type;
  h.DataLength = dlc;
  h.ErrorStateIndicator = FDCAN_ESI_PASSIVE;
  h.BitRateSwitch = FDCAN_BRS_OFF;
  h.FDFormat = FDCAN_CLASSIC_CAN;
  h.TxEventFifoControl = FDCAN_NO_TX_EVENTS;
  h.MessageMarker = 0U;
  uint32_t t0 = HAL_GetTick();
  while (HAL_FDCAN_GetTxFifoFreeLevel(&hfdcan1) == 0U) {
    if ((HAL_GetTick() - t0) > 50U) {
      g_sdo_tx_fail++;
      return 0U;
    }
  }
  if (HAL_FDCAN_AddMessageToTxFifoQ(&hfdcan1, &h, (uint8_t *)data) != HAL_OK) {
    g_sdo_tx_fail++;
    return 0U;
  }
  return 1U;
}

static void sdoHostRead(uint32_t idx) {
  uint8_t d[8] = { 0x40U, (uint8_t)(k_sdo_params[idx] & 0xFFU), (uint8_t)(k_sdo_params[idx] >> 8), 0U, 0U, 0U, 0U, 0U };
  g_sdo_tbl[idx].tx++;
  s_sdo_t0_ms = HAL_GetTick();
  s_sdo_t0_cyc = DWT->CYCCNT;
  s_sdo_pending = idx + 1U;
  if (!sdoHostSendRaw((FUNC_RECEIVE_SDO << CAN_DISPATCH_FUNC_SHIFT) | (g_burst_target_id & 0x7FU), FDCAN_STANDARD_ID,
                      FDCAN_DATA_FRAME, FDCAN_DLC_BYTES_8, d)) {
    s_sdo_pending = 0U;
  }
}

static void serviceSdoHost(void) {
  static uint32_t next_ms = CAN_BURST_START_MS;
  static uint32_t cursor = 0U;
  static uint32_t init_done = 0U;
  if (!init_done) {
    for (uint32_t i = 0U; i < CAN_SDO_PARAM_COUNT; i++) { g_sdo_param_ids[i] = k_sdo_params[i]; }
    init_done = 1U;
  }
  if (g_sdo_hb_period_ms != 0U && g_burst_enable) {
    static uint32_t hb_next_ms = CAN_BURST_START_MS;
    if ((int32_t)(HAL_GetTick() - hb_next_ms) >= 0) {
      uint8_t hb = 0U;
      hb_next_ms = HAL_GetTick() + g_sdo_hb_period_ms;
      if (sdoHostSendRaw((FUNC_HEARTBEAT << CAN_DISPATCH_FUNC_SHIFT) | (g_burst_target_id & 0x7FU), FDCAN_STANDARD_ID,
                         FDCAN_DATA_FRAME, FDCAN_DLC_BYTES_1, &hb)) { g_sdo_hb_sent++; }
    }
  }
  if (s_sdo_pending != 0U) {
    if ((HAL_GetTick() - s_sdo_t0_ms) > CAN_SDO_REPLY_TIMEOUT_MS) {
      g_sdo_tbl[s_sdo_pending - 1U].timeouts++;
      s_sdo_pending = 0U;
    }
    return;
  }
  if (!g_burst_enable) {
    return;
  }
  uint32_t cmd = g_sdo_cmd;
  if (cmd != 0U) {
    uint32_t target = g_burst_target_id & 0x7FU;
    g_sdo_cmd = 0U;
    if (cmd == 1U) {
      uint8_t d[8] = { 0xE1U, 0x00U, 0x00U, 0x00U, 0x00U, 0x00U, 0x00U, 0x00U };
      if (sdoHostSendRaw(0x18F00000U | target, FDCAN_EXTENDED_ID, FDCAN_DATA_FRAME, FDCAN_DLC_BYTES_8, d)) { g_sdo_ext_sent++; }
    } else if (cmd == 2U) {
      if (sdoHostSendRaw((FUNC_RECEIVE_SDO << CAN_DISPATCH_FUNC_SHIFT) | target, FDCAN_STANDARD_ID, FDCAN_REMOTE_FRAME,
                         FDCAN_DLC_BYTES_0, NULL)) { g_sdo_rtr_sent++; }
    } else if (cmd == 3U) {
      sdoHostRead(g_sdo_cmd_arg % CAN_SDO_PARAM_COUNT);
    }
    return;
  }
  if (!g_sdo_poll_enable || (int32_t)(HAL_GetTick() - next_ms) < 0) {
    return;
  }
  if (g_sdo_max_rounds != 0U && g_sdo_rounds_done >= g_sdo_max_rounds) {
    return;
  }
  next_ms = HAL_GetTick() + CAN_SDO_GAP_MS;
  sdoHostRead(cursor);
  cursor++;
  if (cursor >= CAN_SDO_PARAM_COUNT) {
    cursor = 0U;
    g_sdo_rounds_done++;
  }
}
#ifdef CAN_SDO_HEAVY
/* Heavy-frame cycle (D-FW-2026-10-28-03, bench host only): a 250 ms cycle of the frames that cost the target the most to handle, to load its main-loop Rx
 * drain: +0 ms three SDO writes back to back (0x01C gear 15.0, 0x208 termination 0, 0x200 bus gain 0.9842 = the values board 2 already holds), +20 ms
 * FUNC_FLASH store every CAN_SDO_HEAVY_FLASH_EVERY-th cycle (target is in IDLE then), +80 ms NMT MODE_VELOCITY, +120 ms an SDO write 0x208 and two PDO_2
 * (targets 0), +200 ms NMT MODE_IDLE. Runs from CAN_BURST_START_MS on while g_heavy_enable is 1. Counters g_heavy_*. */
volatile uint32_t g_heavy_enable = 1U;
volatile uint32_t g_heavy_cycles = 0U;
volatile uint32_t g_heavy_sent = 0U;
volatile uint32_t g_heavy_flash_sent = 0U;
static void heavySend(uint32_t func, uint8_t dlc_bytes, const uint8_t *d) {
  uint32_t dlc = (dlc_bytes == 8U) ? FDCAN_DLC_BYTES_8 : ((dlc_bytes == 2U) ? FDCAN_DLC_BYTES_2 : FDCAN_DLC_BYTES_1);
  if (sdoHostSendRaw((func << CAN_DISPATCH_FUNC_SHIFT) | (g_burst_target_id & 0x7FU), FDCAN_STANDARD_ID, FDCAN_DATA_FRAME, dlc, d)) { g_heavy_sent++; }
}
static void heavyWrite(uint16_t param, uint32_t value) {
  uint8_t d[8] = { 0x20U, (uint8_t)(param & 0xFFU), (uint8_t)(param >> 8), 0U, 0U, 0U, 0U, 0U };
  memcpy(&d[4], &value, 4);
  heavySend(FUNC_RECEIVE_SDO, 8U, d);
}
static void serviceHeavyHost(void) {
  static uint32_t cycle_start = 0U;
  static uint32_t step = 0U;
  if (!g_burst_enable || !g_heavy_enable || HAL_GetTick() < (CAN_BURST_START_MS + CAN_SDO_HEAVY_DELAY_MS)) { return; }
  if (cycle_start == 0U) { cycle_start = HAL_GetTick(); step = 0U; }
  uint32_t t = HAL_GetTick() - cycle_start;
  uint8_t nmt[2] = { 0U, (uint8_t)(g_burst_target_id & 0x7FU) };
  uint8_t pdo[8] = { 0U, 0U, 0U, 0U, 0U, 0U, 0U, 0U };
  if (step == 0U && t >= 0U) {
#if CAN_SDO_HEAVY_MODE == 1
    heavyWrite(0x208U, 0U); heavyWrite(0x208U, 0U); heavyWrite(0x208U, 0U);   /* steady-energized variant: only writes that are accepted while energized */
#else
    heavyWrite(0x01CU, 0x41700000U); heavyWrite(0x208U, 0U); heavyWrite(0x200U, 0x3F7BF488U);
#endif
    step = 1U;
  } else if (step == 1U && t >= 20U) {
    if (CAN_SDO_HEAVY_MODE == 0 && (g_heavy_cycles % CAN_SDO_HEAVY_FLASH_EVERY) == (CAN_SDO_HEAVY_FLASH_EVERY - 1U)) {
      uint8_t fl = 1U;
      heavySend(FUNC_FLASH, 1U, &fl); g_heavy_flash_sent++;
    }
    step = 2U;
  } else if (step == 2U && t >= 80U) {
    if (CAN_SDO_HEAVY_MODE == 0) { nmt[0] = 0x12U; heavySend(FUNC_NMT, 2U, nmt); }
    step = 3U;
  } else if (step == 3U && t >= 120U) {
    heavyWrite(0x208U, 0U); heavySend(FUNC_RECEIVE_PDO_2, 8U, pdo); heavySend(FUNC_RECEIVE_PDO_2, 8U, pdo);
    step = 4U;
  } else if (step == 4U && t >= 200U) {
    if (CAN_SDO_HEAVY_MODE == 0) { nmt[0] = 0x01U; heavySend(FUNC_NMT, 2U, nmt); }
    step = 5U;
  } else if (step == 5U && t >= 250U) {
    g_heavy_cycles++;
    cycle_start = HAL_GetTick();
    step = 0U;
  }
}
#endif /* CAN_SDO_HEAVY */
#endif /* CAN_SDO_HOST */
#endif /* CAN_BURST_HOST */

/* USER CODE END 0 */

/**
  * @brief  The application entry point.
  * @retval int
  */
int main(void)
{

  /* USER CODE BEGIN 1 */

  /* USER CODE END 1 */

  /* MCU Configuration--------------------------------------------------------*/

  /* Reset of all peripherals, Initializes the Flash interface and the Systick. */
  HAL_Init();

  /* USER CODE BEGIN Init */

  /* USER CODE END Init */

  /* Configure the system clock */
  SystemClock_Config();

  /* USER CODE BEGIN SysInit */

  /* USER CODE END SysInit */

  /* Initialize all configured peripherals */
  MX_GPIO_Init();
  MX_ADC1_Init();
  MX_FDCAN1_Init();
  MX_I2C1_Init();
  MX_OPAMP1_Init();
  MX_OPAMP2_Init();
  MX_OPAMP3_Init();
  MX_TIM1_Init();
  MX_USART3_UART_Init();
  MX_SPI2_Init();
  MX_ADC2_Init();
  /* USER CODE BEGIN 2 */

  /* Driver/peripheral-layer bring-up. Order matters: MotorHAL before ModeStateMachine (the mode
   * state machine calls MotorHAL_disablePWM()/setPhaseDuty() during transitions), ConfigStore
   * after both (it applies loaded/default values into them), CANDispatch last (its hooks call
   * into ModeStateMachine/ConfigStore, which must already be initialized). FocController_init()
   * added last (Motor Controls Engineer, 2026-09-10) -- reads ConfigStore's current-limit
   * placeholder, so it must run after ConfigStore_init(). */
  MotorHAL_init(&hadc1, &hadc2, &htim1, &hi2c1);
  ModeStateMachine_init();
  ConfigStore_init();
  FocController_init();

  /* *** FIX (2026-09-11, independent verification finding #1, see docs/decisions.md) ***:
   * MX_OPAMP1/2/3_Init() (CubeMX-generated, above) only ever called HAL_OPAMP_Init() -- confirmed
   * by direct read of stm32g4xx_hal_opamp.c that OPAMP_CSR_OPAMPxEN (the actual amplifier enable
   * bit) is set ONLY inside HAL_OPAMP_Start(), never HAL_OPAMP_Init(). Without this, all three
   * current-sense PGA amplifiers were configured but never powered on -- ADC_CHANNEL_VOPAMP1/2/3
   * would sample a disabled analog block. Placed here (USER CODE BEGIN 2), not inside the
   * CubeMX-generated MX_OPAMPx_Init() functions, so a future CubeMX regeneration doesn't silently
   * drop this. */
  if (HAL_OPAMP_Start(&hopamp1) != HAL_OK) { Error_Handler(); }
  if (HAL_OPAMP_Start(&hopamp2) != HAL_OK) { Error_Handler(); }
  if (HAL_OPAMP_Start(&hopamp3) != HAL_OK) { Error_Handler(); }

  /* *** FIX (2026-09-11, independent verification finding #4, see docs/decisions.md) ***: ADC1/2
   * were never calibrated. RM0440's own ADC calibration section states "Calibration is preliminary
   * to any ADC operation. It removes the offset error which may vary from chip to chip due to
   * process or bandgap variation." Must run before the ADC is enabled (HAL_ADCEx_InjectedStart()/
   * BusVoltage_read()'s HAL_ADC_Start() below, both of which set ADEN=1) -- RM0440: "Calibration
   * can only be initiated when the ADC is disabled (ADEN = 0)." Both ADC1 and ADC2 are configured
   * single-ended throughout this project (ADC_SINGLE_ENDED), so calibrated for that mode only. */
  if (HAL_ADCEx_Calibration_Start(&hadc1, ADC_SINGLE_ENDED) != HAL_OK) { Error_Handler(); }
  if (HAL_ADCEx_Calibration_Start(&hadc2, ADC_SINGLE_ENDED) != HAL_OK) { Error_Handler(); }

  /* *** MOTOR CONTROLS ENGINEER ADDITIONS (2026-09-10), see docs/decisions.md *** -- infrastructure
   * this control loop depends on that nothing in the codebase wired up yet:
   *
   * 1. ADC1/ADC2 injected conversions were configured (channels, TIM1-TRGO trigger) but never
   *    actually STARTED anywhere (no HAL_ADCEx_InjectedStart() call existed) -- current_sense.c's
   *    HAL_ADCEx_InjectedGetValue() calls would have returned stale/undefined data without this.
   * 2. TIM1's update interrupt was configured at the NVIC level (stm32g4xx_hal_msp.c) but the
   *    interrupt itself (UIE) and the counter were never enabled (no HAL_TIM_Base_Start_IT(&htim1)
   *    call existed anywhere) -- the 10kHz FOC tick (mode_state_machine.c's
   *    HAL_TIM_PeriodElapsedCallback TIM1 branch) would never have fired without this. Calling
   *    this once here (independent of MotorHAL_enablePWM()/disablePWM(), which toggle TIM1's
   *    CH1-3 PWM channels and therefore its CEN bit -- HAL_TIM_PWM_Stop() unconditionally clears
   *    CEN, confirmed by reading stm32g4xx_hal_tim.c directly) matches
   *    reference/BHL_Recoil/powerstage.c's own PowerStage_start(), which likewise calls
   *    HAL_TIM_Base_Start_IT() once, separately from the per-channel HAL_TIM_PWM_Start() calls.
   *
   * *** FIX (2026-09-11, code-review finding, see docs/decisions.md) ***: this block moved to
   * BEFORE CANDispatch_init() below (previously ran after it). CANDispatch_init() activates the
   * FDCAN RX-new-message notification, and a CAN NMT frame requesting MODE_CALIBRATION or a
   * closed-loop mode dispatches synchronously from the FDCAN ISR (can_dispatch.h's documented
   * contract) straight into ModeStateMachine_setMode(), which can call MotorHAL_enablePWM(). With
   * the old ordering, a CAN frame landing in the window between CANDispatch_init() returning and
   * this block running could enable PWM before current-sense ADC data existed and before
   * FocController_tick() was wired to fire at all. Starting this infrastructure first closes that
   * window structurally, rather than relying on ModeStateMachine_setMode() always setting neutral
   * duty first as the only mitigation.
   *
   * *** FIX (2026-09-11, independent verification finding #13, see docs/decisions.md) ***: all
   * three calls below now check their return value -- previously discarded. A silent failure here
   * (e.g. HAL_BUSY/HAL_ERROR from a misconfigured injected group or timer) would have left
   * current-sense and/or the entire 10kHz control loop non-functional with zero diagnostic trace. */
  if (HAL_ADCEx_InjectedStart(&hadc1) != HAL_OK) { Error_Handler(); }
  if (HAL_ADCEx_InjectedStart(&hadc2) != HAL_OK) { Error_Handler(); }
  if (HAL_TIM_Base_Start_IT(&htim1) != HAL_OK) { Error_Handler(); }

  s_device_id_param = ConfigStore_getData()->device_id;
  s_error_param = 0U;
  s_bus_gain_applied = ConfigStore_getBusVoltageGain();
  s_bus_gain_param = s_bus_gain_applied;
  s_gear_applied = ConfigStore_getHostGearRatio();
  s_gear_param = s_gear_applied;
  FocController_setHostGearRatio(s_gear_applied);
  /* CAN termination (D-FW-2026-10-10-06): the pin was initialized low (off) in MX_GPIO_Init(); a stored "on" is applied
   * here. An old, unmarked or corrupt record reads as off. */
#if defined(CAN_BURST_HOST) && (CAN_BURST_TERMINATE != 0U)
  ConfigStore_setCanTermination(1U);   /* host build: terminate this end of the test bus (RAM only, not stored) */
#endif
  s_can_term_applied = ConfigStore_getCanTermination() ? 1U : 0U;
  s_can_term_param = s_can_term_applied;
  HAL_GPIO_WritePin(CAN_TERM_GPIO_Port, CAN_TERM_Pin, s_can_term_applied ? GPIO_PIN_SET : GPIO_PIN_RESET);

  /* Fill in the FOC telemetry param-table entries' addresses -- must happen at runtime (see
   * s_param_table's own comment above for why), after FocController_init(), before
   * CANDispatch_registerParamTable() below. Indices match the FOC block's declaration order. */
  s_param_table[6].addr  = (void *)FocController_getIqMeasuredPtr();
  s_param_table[7].addr  = (void *)FocController_getIdMeasuredPtr();
  s_param_table[8].addr  = (void *)FocController_getTorqueMeasuredPtr();
  s_param_table[9].addr  = (void *)FocController_getVelocityMeasuredPtr();
  s_param_table[10].addr = (void *)FocController_getPositionMeasuredPtr();

  /* *** FIX (2026-09-12, independent verification finding SW-010, see docs/decisions.md) ***: was
   * unchecked -- every other init call in this block (HAL_OPAMP_Start, HAL_ADCEx_Calibration_Start,
   * HAL_ADCEx_InjectedStart, HAL_TIM_Base_Start_IT above) already routes a failure to
   * Error_Handler(); this call was the one exception. A failure here (e.g.
   * HAL_FDCAN_ActivateNotification() not actually arming the RX-new-message interrupt) would have
   * left the application running with CAN reception silently non-functional -- no NMT/SDO/PDO frame
   * would ever be dispatched, and the only visible symptom would eventually be a generic watchdog
   * timeout, not attributable to this specific cause. */
  if (CANDispatch_init(&hfdcan1, (uint16_t)s_device_id_param) != HAL_OK) { Error_Handler(); }
  CANDispatch_registerParamTable(s_param_table,
      sizeof(s_param_table) / sizeof(s_param_table[0]));

  /* NOT called here: MotorHAL_calibrateCurrentOffsets() -- must run with the motor confirmed
   * de-energized; serviceCurrentOffsets() (main loop, D-FW-2026-10-09-22) now does that automatically while the
   * controller is idle, and MODE_CALIBRATION still repeats it. Now called from
   * foc_controller.c's runCalibrationSequence() (Motor Controls Engineer, 2026-09-10) instead of
   * unconditionally at boot, matching this comment's original intent. */

  /* Independent watchdog (D-FW-2026-10-09-26): ~1 s, started once everything slow has run. Kicked (FocController_kickWatchdog)
   * from the main loop and the calibration waits, only while the 10 kHz control tick is advancing, so a dead control interrupt or a hung main
   * loop ends in a reset (outputs off at boot). Frozen while a debugger halts the core. */
  __HAL_DBGMCU_FREEZE_IWDG();
  IWDG->KR = 0xCCCCU;
  IWDG->KR = 0x5555U;
  IWDG->PR = 3U;      /* LSI 32 kHz / 32 = 1 kHz */
  IWDG->RLR = 1000U;  /* ~1 s */
  for (uint32_t n = 0U; n < 1000000U && IWDG->SR != 0U; n++) { }
  IWDG->KR = 0xAAAAU;

  /* USER CODE END 2 */

  /* Infinite loop */
  /* USER CODE BEGIN WHILE */
  while (1)
  {
    /* USER CODE END WHILE */

    /* USER CODE BEGIN 3 */
    /* D-2026-09-07-18/20: flash store/load only ever happens here, in the main loop -- never in
     * the FDCAN ISR (see can_dispatch.h / config_store.h for why). */
    CANDispatch_serviceFlashRequest();
    CANDispatch_serviceBusOff();
    serviceRxFifoStuck();   /* D-FW-2026-10-24-12 */

    FocController_kickWatchdog();

    /* Crude error-flag mirror for the PARAM_ERROR SDO read -- real aggregation/clearing policy
     * (which errors are sticky, who can clear what) is part of Item 4 (safety/fault philosophy)
     * and not fully decided; this just ORs the two sources of truth this pass has. */
    s_error_param = CANDispatch_getErrorFlags() | ModeStateMachine_getError();
    s_mode_param = (uint32_t)ModeStateMachine_getMode();
    s_pole_pairs_param = MotorHAL_getPolePairs();
    s_flux_offset_param = MotorHAL_getFluxOffsetRad();
    s_cal_resultant_param = FocController_getLastCalibrationResultantMagnitude();
    s_cal_excursion_param = FocController_getLastCalibrationExcursionRad();
    s_enc_status_param = MotorHAL_getEncoderStatus();
    s_rxf_reason_param = CANDispatch_getRxFaultReason();
    s_rxf_count_param = CANDispatch_getRxFaultCount();
    s_rxf_frame_param = CANDispatch_getRxFaultFrame();
    s_config_defaulted_param = ConfigStore_wasDefaulted();
    s_config_slot_param = ConfigStore_getSlotInfo();
    s_overcurrent_trip_param = FocController_getActiveOvercurrentTripA();

    /* Bus-voltage / phase-current / encoder feedback snapshot for SDO polling (current-sense
     * stays SDO-poll-only, no proactive broadcast, matching D-2026-09-07-19). The Motor Controls
     * Engineer's own 10kHz control loop should call MotorHAL_getFeedback() directly for anything
     * timing-critical rather than relying on this main-loop-rate snapshot. As of 2026-09-10 this
     * call itself no longer touches I2C (see motor_hal.h) -- MotorHAL_pollEncoder() below is what
     * refreshes the encoder sample this snapshot's (and the ISR's) theta_e is derived from. As of
     * 2026-09-12 (SW-003) this call also no longer touches the bus-voltage ADC directly --
     * MotorHAL_serviceBusVoltage(), called just above, is what refreshes v_bus. */
    /* *** NEW (2026-09-12, independent verification finding SW-003, see docs/decisions.md) ***:
     * services the actual bus-voltage ADC transaction (previously performed inline by
     * BusVoltage_read(), including from ISR context -- see that function's doc comment for why it
     * moved here). Main-loop-only, mirrors MotorHAL_pollEncoder()'s own existing convention below.
     * Placed before MotorHAL_getFeedback() so this snapshot's v_bus is freshly latched. */
    MotorHAL_serviceBusVoltage();
    FocController_serviceBusPolicy();
    s_bus_status_param = FocController_getBusStatus();
    serviceCurrentOffsets();
    /* Host write of the per-board bus-voltage gain: accepted only for a finite value in [0.9, 1.1] while the controller
     * is not energized; anything else is reverted and counted as an RX fault. Persist with FUNC_FLASH store. */
    if (MotorHAL_getBusVoltageGain() != s_bus_gain_applied && s_bus_gain_param == s_bus_gain_applied) {
      /* gain changed underneath us (FUNC_FLASH load): resync the host-visible mirror */
      s_bus_gain_applied = MotorHAL_getBusVoltageGain();
      s_bus_gain_param = s_bus_gain_applied;
    }
    if (s_bus_gain_param != s_bus_gain_applied) {
      float g = s_bus_gain_param;
      if (!ModeStateMachine_isEnergized() && ConfigStore_setBusVoltageGain(g)) {
        MotorHAL_setBusVoltageGain(g);
        s_bus_gain_applied = g;
      } else {
        s_bus_gain_param = s_bus_gain_applied;
        CANDispatch_reportRxFault(CAN_RXF_BUS_GAIN_REJECTED);
      }
    }
    /* Host gear ratio (D-FW-2026-10-10-05): same acceptance rule as the bus gain above. Only while not energized,
     * because the host's position/velocity/torque targets change meaning with it. */
    if (ConfigStore_getHostGearRatio() != s_gear_applied && s_gear_param == s_gear_applied) {
      /* changed underneath us (FUNC_FLASH load): resync, and re-point the controller's host scale */
      if (!ModeStateMachine_isEnergized()) {
        s_gear_applied = ConfigStore_getHostGearRatio();
        s_gear_param = s_gear_applied;
        FocController_setHostGearRatio(s_gear_applied);
      }
    }
    if (s_gear_param != s_gear_applied) {
      float g = s_gear_param;
      if (!ModeStateMachine_isEnergized() && ConfigStore_setHostGearRatio(g)) {
        FocController_setHostGearRatio(g);
        s_gear_applied = g;
      } else {
        s_gear_param = s_gear_applied;
        CANDispatch_reportRxFault(CAN_RXF_GEAR_REJECTED);
      }
    }
    /* CAN termination: an SDO write of 0 or 1 is applied at once (not tied to the energized state: the host is
     * changing its own bus termination), anything else is reverted and counted as an RX fault. A FUNC_FLASH load
     * that changes the stored flag is applied the same way. */
    if ((ConfigStore_getCanTermination() ? 1U : 0U) != s_can_term_applied && s_can_term_param == s_can_term_applied) {
      s_can_term_applied = ConfigStore_getCanTermination() ? 1U : 0U;
      s_can_term_param = s_can_term_applied;
      HAL_GPIO_WritePin(CAN_TERM_GPIO_Port, CAN_TERM_Pin, s_can_term_applied ? GPIO_PIN_SET : GPIO_PIN_RESET);
    }
    if (s_can_term_param != s_can_term_applied) {
      uint32_t v = s_can_term_param;
      if (v <= 1U) {
        ConfigStore_setCanTermination((uint8_t)v);
        s_can_term_applied = v;
        HAL_GPIO_WritePin(CAN_TERM_GPIO_Port, CAN_TERM_Pin, v ? GPIO_PIN_SET : GPIO_PIN_RESET);
      } else {
        s_can_term_param = s_can_term_applied;
        CANDispatch_reportRxFault(CAN_RXF_TERM_REJECTED);
      }
    }
    /* Stall thresholds (D-FW-2026-11-01-14): a write to any of the three is applied together if all three are in range, otherwise all three revert and one RX fault is counted. Not tied to the energized state, not stored. */
    if (s_stall_frac_param != s_stall_frac_applied || s_stall_speed_param != s_stall_speed_applied || s_stall_ms_param != s_stall_ms_applied) {
      float f = s_stall_frac_param, v = s_stall_speed_param;
      uint32_t ms = s_stall_ms_param;
      if (FocController_setStallParams(f, v, ms)) {
        s_stall_frac_applied = f;
        s_stall_speed_applied = v;
        s_stall_ms_applied = ms;
      } else {
        s_stall_frac_param = s_stall_frac_applied;
        s_stall_speed_param = s_stall_speed_applied;
        s_stall_ms_param = s_stall_ms_applied;
        CANDispatch_reportRxFault(CAN_RXF_STALL_PARAM_REJECTED);
      }
    }
    /* Rx counters: a write of 1 clears them (anything else is rejected). */
    if (s_rx_stats_reset_param != 0U) {
      if (s_rx_stats_reset_param == 1U) {
        __disable_irq();
        CanRxStats_reset(&s_rx_stats);
        __enable_irq();
        CANDispatch_clearRxFaultStats();
      } else {
        CANDispatch_reportRxFault(CAN_RXF_STATS_RESET_REJECTED);
      }
      s_rx_stats_reset_param = 0U;
    }
#ifdef CAN_BURST_HOST
#ifdef CAN_SDO_HOST
    serviceSdoHost();
#ifdef CAN_SDO_HEAVY
    serviceHeavyHost();
#endif
#elif defined(CAN_RACE_HOST)
    serviceRaceHost();
#else
    serviceBurstHost();
#endif
#endif
    FocController_refreshHostTelemetry();
    MotorHAL_getFeedback(&s_feedback);

    /* *** MOTOR CONTROLS ENGINEER ADDITIONS (2026-09-10), see docs/decisions.md *** */
    /* Blocking, ~800-900us worst case (I2C1 at this board's real ~103kHz timing) -- main-loop-only
     * by design, see motor_hal.h's MotorHAL_pollEncoder() doc comment for the full derivation of
     * why this must never be called from the 10kHz TIM1 ISR. */
    MotorHAL_pollEncoder();

    /* Services a pending flux-angle/pole-pair calibration request (set from mode_state_machine.c's
     * MODE_CALIBRATION case via FocController_notifyCalibrationRequested()). No-op unless a
     * calibration is actually pending; blocks for the duration of the sequence when one is (see
     * foc_controller.c) -- safe here (main loop, not an ISR). */
    FocController_service();
  }
  /* USER CODE END 3 */
}

/**
  * @brief System Clock Configuration
  * @retval None
  */
void SystemClock_Config(void)
{
  RCC_OscInitTypeDef RCC_OscInitStruct = {0};
  RCC_ClkInitTypeDef RCC_ClkInitStruct = {0};

  /** Configure the main internal regulator output voltage
  */
  HAL_PWREx_ControlVoltageScaling(PWR_REGULATOR_VOLTAGE_SCALE1_BOOST);

  /** Initializes the RCC Oscillators according to the specified parameters
  * in the RCC_OscInitTypeDef structure.
  */
  RCC_OscInitStruct.OscillatorType = RCC_OSCILLATORTYPE_HSI;
  RCC_OscInitStruct.HSIState = RCC_HSI_ON;
  RCC_OscInitStruct.HSICalibrationValue = RCC_HSICALIBRATION_DEFAULT;
  RCC_OscInitStruct.PLL.PLLState = RCC_PLL_ON;
  RCC_OscInitStruct.PLL.PLLSource = RCC_PLLSOURCE_HSI;
  RCC_OscInitStruct.PLL.PLLM = RCC_PLLM_DIV1;
  RCC_OscInitStruct.PLL.PLLN = 20;
  RCC_OscInitStruct.PLL.PLLP = RCC_PLLP_DIV2;
  RCC_OscInitStruct.PLL.PLLQ = RCC_PLLQ_DIV2;
  RCC_OscInitStruct.PLL.PLLR = RCC_PLLR_DIV2;
  if (HAL_RCC_OscConfig(&RCC_OscInitStruct) != HAL_OK)
  {
    Error_Handler();
  }

  /** Initializes the CPU, AHB and APB buses clocks
  */
  RCC_ClkInitStruct.ClockType = RCC_CLOCKTYPE_HCLK|RCC_CLOCKTYPE_SYSCLK
                              |RCC_CLOCKTYPE_PCLK1|RCC_CLOCKTYPE_PCLK2;
  RCC_ClkInitStruct.SYSCLKSource = RCC_SYSCLKSOURCE_PLLCLK;
  RCC_ClkInitStruct.AHBCLKDivider = RCC_SYSCLK_DIV1;
  RCC_ClkInitStruct.APB1CLKDivider = RCC_HCLK_DIV1;
  RCC_ClkInitStruct.APB2CLKDivider = RCC_HCLK_DIV1;

  if (HAL_RCC_ClockConfig(&RCC_ClkInitStruct, FLASH_LATENCY_4) != HAL_OK)
  {
    Error_Handler();
  }
}

/**
  * @brief ADC1 Initialization Function
  * @param None
  * @retval None
  */
static void MX_ADC1_Init(void)
{

  /* USER CODE BEGIN ADC1_Init 0 */

  /* USER CODE END ADC1_Init 0 */

  ADC_MultiModeTypeDef multimode = {0};
  ADC_ChannelConfTypeDef sConfig = {0};
  ADC_InjectionConfTypeDef sConfigInjected = {0};

  /* USER CODE BEGIN ADC1_Init 1 */

  /* USER CODE END ADC1_Init 1 */

  /** Common config
  */
  hadc1.Instance = ADC1;
  hadc1.Init.ClockPrescaler = ADC_CLOCK_SYNC_PCLK_DIV4;
  hadc1.Init.Resolution = ADC_RESOLUTION_12B;
  hadc1.Init.DataAlign = ADC_DATAALIGN_RIGHT;
  hadc1.Init.GainCompensation = 0;
  hadc1.Init.ScanConvMode = ADC_SCAN_DISABLE;
  hadc1.Init.EOCSelection = ADC_EOC_SINGLE_CONV;
  hadc1.Init.LowPowerAutoWait = DISABLE;
  hadc1.Init.ContinuousConvMode = DISABLE;
  hadc1.Init.NbrOfConversion = 1;
  hadc1.Init.DiscontinuousConvMode = DISABLE;
  hadc1.Init.ExternalTrigConv = ADC_SOFTWARE_START;
  hadc1.Init.ExternalTrigConvEdge = ADC_EXTERNALTRIGCONVEDGE_NONE;
  hadc1.Init.DMAContinuousRequests = DISABLE;
  hadc1.Init.Overrun = ADC_OVR_DATA_PRESERVED;
  hadc1.Init.OversamplingMode = DISABLE;
  if (HAL_ADC_Init(&hadc1) != HAL_OK)
  {
    Error_Handler();
  }

  /** Configure the ADC multi-mode
  */
  multimode.Mode = ADC_MODE_INDEPENDENT;
  if (HAL_ADCEx_MultiModeConfigChannel(&hadc1, &multimode) != HAL_OK)
  {
    Error_Handler();
  }

  /** Configure Regular Channel
  */
  sConfig.Channel = ADC_CHANNEL_1;
  sConfig.Rank = ADC_REGULAR_RANK_1;
  sConfig.SamplingTime = ADC_SAMPLETIME_2CYCLES_5;
  sConfig.SingleDiff = ADC_SINGLE_ENDED;
  sConfig.OffsetNumber = ADC_OFFSET_NONE;
  sConfig.Offset = 0;
  if (HAL_ADC_ConfigChannel(&hadc1, &sConfig) != HAL_OK)
  {
    Error_Handler();
  }

  /** Configure Injected Channel
  */
  sConfigInjected.InjectedChannel = ADC_CHANNEL_VOPAMP1;
  sConfigInjected.InjectedRank = ADC_INJECTED_RANK_1;
  /* *** FIX (2026-09-11, independent verification finding #3, see docs/decisions.md) ***: was
   * ADC_SAMPLETIME_2CYCLES_5 (62.5ns at this board's 40MHz ADC clock, PCLK2/4). STM32G431.pdf
   * (DS12589 Rev 6) Table 74 "OPAMP characteristics": TS_OPAMP_VOUT ("ADC sampling time when
   * reading the OPAMP output, OPAINTOEN=1") minimum is 200ns at VDDA>=2V -- 62.5ns violated this by
   * more than 3x. 12.5 cycles = 312.5ns clears the minimum with margin while keeping conversion
   * time low. (reference/BHL_Recoil/main.c uses the same 2.5-cycle setting at the same clock --
   * this is not a deviation introduced here, it's inherited from BHL, which appears to have the
   * identical datasheet-minimum violation.) */
  sConfigInjected.InjectedSamplingTime = ADC_SAMPLETIME_12CYCLES_5;
  sConfigInjected.InjectedSingleDiff = ADC_SINGLE_ENDED;
  sConfigInjected.InjectedOffsetNumber = ADC_OFFSET_NONE;
  sConfigInjected.InjectedOffset = 0;
  sConfigInjected.InjectedNbrOfConversion = 1;
  sConfigInjected.InjectedDiscontinuousConvMode = DISABLE;
  sConfigInjected.AutoInjectedConv = DISABLE;
  sConfigInjected.QueueInjectedContext = DISABLE;
  sConfigInjected.ExternalTrigInjecConv = ADC_EXTERNALTRIGINJEC_T1_TRGO;
  sConfigInjected.ExternalTrigInjecConvEdge = ADC_EXTERNALTRIGINJECCONV_EDGE_RISING;
  sConfigInjected.InjecOversamplingMode = DISABLE;
  if (HAL_ADCEx_InjectedConfigChannel(&hadc1, &sConfigInjected) != HAL_OK)
  {
    Error_Handler();
  }
  /* USER CODE BEGIN ADC1_Init 2 */

  /* USER CODE END ADC1_Init 2 */

}

/**
  * @brief ADC2 Initialization Function
  * @param None
  * @retval None
  */
static void MX_ADC2_Init(void)
{

  /* USER CODE BEGIN ADC2_Init 0 */

  /* USER CODE END ADC2_Init 0 */

  ADC_InjectionConfTypeDef sConfigInjected = {0};

  /* USER CODE BEGIN ADC2_Init 1 */

  /* USER CODE END ADC2_Init 1 */

  /** Common config
  */
  hadc2.Instance = ADC2;
  hadc2.Init.ClockPrescaler = ADC_CLOCK_SYNC_PCLK_DIV4;
  hadc2.Init.Resolution = ADC_RESOLUTION_12B;
  hadc2.Init.DataAlign = ADC_DATAALIGN_RIGHT;
  hadc2.Init.GainCompensation = 0;
  hadc2.Init.ScanConvMode = ADC_SCAN_ENABLE;
  hadc2.Init.EOCSelection = ADC_EOC_SINGLE_CONV;
  hadc2.Init.LowPowerAutoWait = DISABLE;
  hadc2.Init.ContinuousConvMode = DISABLE;
  hadc2.Init.NbrOfConversion = 1;
  hadc2.Init.DiscontinuousConvMode = DISABLE;
  hadc2.Init.DMAContinuousRequests = DISABLE;
  hadc2.Init.Overrun = ADC_OVR_DATA_PRESERVED;
  hadc2.Init.OversamplingMode = DISABLE;
  if (HAL_ADC_Init(&hadc2) != HAL_OK)
  {
    Error_Handler();
  }

  /** Configure Injected Channel
  */
  sConfigInjected.InjectedChannel = ADC_CHANNEL_VOPAMP2;
  sConfigInjected.InjectedRank = ADC_INJECTED_RANK_1;
  /* *** FIX (2026-09-11, independent verification finding #3, see docs/decisions.md) *** -- same
   * fix/rationale as ADC1's VOPAMP1 above; this InjectedSamplingTime value is also reused below for
   * VOPAMP3_ADC2 (rank 2), which doesn't set it separately. */
  sConfigInjected.InjectedSamplingTime = ADC_SAMPLETIME_12CYCLES_5;
  sConfigInjected.InjectedSingleDiff = ADC_SINGLE_ENDED;
  sConfigInjected.InjectedOffsetNumber = ADC_OFFSET_NONE;
  sConfigInjected.InjectedOffset = 0;
  sConfigInjected.InjectedNbrOfConversion = 2;
  sConfigInjected.InjectedDiscontinuousConvMode = DISABLE;
  sConfigInjected.AutoInjectedConv = DISABLE;
  sConfigInjected.QueueInjectedContext = DISABLE;
  sConfigInjected.ExternalTrigInjecConv = ADC_EXTERNALTRIGINJEC_T1_TRGO;
  sConfigInjected.ExternalTrigInjecConvEdge = ADC_EXTERNALTRIGINJECCONV_EDGE_RISING;
  sConfigInjected.InjecOversamplingMode = DISABLE;
  if (HAL_ADCEx_InjectedConfigChannel(&hadc2, &sConfigInjected) != HAL_OK)
  {
    Error_Handler();
  }

  /** Configure Injected Channel
  */
  sConfigInjected.InjectedChannel = ADC_CHANNEL_VOPAMP3_ADC2;
  sConfigInjected.InjectedRank = ADC_INJECTED_RANK_2;
  if (HAL_ADCEx_InjectedConfigChannel(&hadc2, &sConfigInjected) != HAL_OK)
  {
    Error_Handler();
  }
  /* USER CODE BEGIN ADC2_Init 2 */

  /* USER CODE END ADC2_Init 2 */

}

/**
  * @brief FDCAN1 Initialization Function
  * @param None
  * @retval None
  */
static void MX_FDCAN1_Init(void)
{

  /* USER CODE BEGIN FDCAN1_Init 0 */

  /* USER CODE END FDCAN1_Init 0 */

  /* USER CODE BEGIN FDCAN1_Init 1 */

  /* USER CODE END FDCAN1_Init 1 */
  hfdcan1.Instance = FDCAN1;
  hfdcan1.Init.ClockDivider = FDCAN_CLOCK_DIV1;
  hfdcan1.Init.FrameFormat = FDCAN_FRAME_CLASSIC;
  hfdcan1.Init.Mode = FDCAN_MODE_NORMAL;
  hfdcan1.Init.AutoRetransmission = DISABLE;
  hfdcan1.Init.TransmitPause = DISABLE;
  hfdcan1.Init.ProtocolException = DISABLE;
  hfdcan1.Init.NominalPrescaler = 16;
  hfdcan1.Init.NominalSyncJumpWidth = 1;
  hfdcan1.Init.NominalTimeSeg1 = 7;
  hfdcan1.Init.NominalTimeSeg2 = 2;
  hfdcan1.Init.DataPrescaler = 1;
  hfdcan1.Init.DataSyncJumpWidth = 1;
  hfdcan1.Init.DataTimeSeg1 = 1;
  hfdcan1.Init.DataTimeSeg2 = 1;
  hfdcan1.Init.StdFiltersNbr = 1;
  hfdcan1.Init.ExtFiltersNbr = 0;
  hfdcan1.Init.TxFifoQueueMode = FDCAN_TX_FIFO_OPERATION;
  if (HAL_FDCAN_Init(&hfdcan1) != HAL_OK)
  {
    Error_Handler();
  }
  /* USER CODE BEGIN FDCAN1_Init 2 */
#ifdef CAN_BURST_LOOPBACK
  /* External loopback (CCCR.TEST + TEST.LBCK, as HAL_FDCAN does for FDCAN_MODE_EXTERNAL_LOOPBACK): the node receives
   * its own frames, so a burst host image can exercise the receive counters with no second board. Test builds only. */
  SET_BIT(hfdcan1.Instance->CCCR, FDCAN_CCCR_TEST);
  SET_BIT(hfdcan1.Instance->TEST, FDCAN_TEST_LBCK);
#endif

  /* USER CODE END FDCAN1_Init 2 */

}

/**
  * @brief I2C1 Initialization Function
  * @param None
  * @retval None
  */
static void MX_I2C1_Init(void)
{

  /* USER CODE BEGIN I2C1_Init 0 */

  /* USER CODE END I2C1_Init 0 */

  /* USER CODE BEGIN I2C1_Init 1 */

  /* USER CODE END I2C1_Init 1 */
  hi2c1.Instance = I2C1;
  hi2c1.Init.Timing = 0x30D29DE4;
  hi2c1.Init.OwnAddress1 = 0;
  hi2c1.Init.AddressingMode = I2C_ADDRESSINGMODE_7BIT;
  hi2c1.Init.DualAddressMode = I2C_DUALADDRESS_DISABLE;
  hi2c1.Init.OwnAddress2 = 0;
  hi2c1.Init.OwnAddress2Masks = I2C_OA2_NOMASK;
  hi2c1.Init.GeneralCallMode = I2C_GENERALCALL_DISABLE;
  hi2c1.Init.NoStretchMode = I2C_NOSTRETCH_DISABLE;
  if (HAL_I2C_Init(&hi2c1) != HAL_OK)
  {
    Error_Handler();
  }

  /** Configure Analogue filter
  */
  if (HAL_I2CEx_ConfigAnalogFilter(&hi2c1, I2C_ANALOGFILTER_ENABLE) != HAL_OK)
  {
    Error_Handler();
  }

  /** Configure Digital filter
  */
  if (HAL_I2CEx_ConfigDigitalFilter(&hi2c1, 0) != HAL_OK)
  {
    Error_Handler();
  }
  /* USER CODE BEGIN I2C1_Init 2 */

  /* USER CODE END I2C1_Init 2 */

}

/**
  * @brief OPAMP1 Initialization Function
  * @param None
  * @retval None
  */
static void MX_OPAMP1_Init(void)
{

  /* USER CODE BEGIN OPAMP1_Init 0 */

  /* USER CODE END OPAMP1_Init 0 */

  /* USER CODE BEGIN OPAMP1_Init 1 */

  /* USER CODE END OPAMP1_Init 1 */
  hopamp1.Instance = OPAMP1;
  hopamp1.Init.PowerMode = OPAMP_POWERMODE_NORMALSPEED;
  hopamp1.Init.Mode = OPAMP_PGA_MODE;
  hopamp1.Init.NonInvertingInput = OPAMP_NONINVERTINGINPUT_IO0;
  hopamp1.Init.InternalOutput = ENABLE;
  hopamp1.Init.TimerControlledMuxmode = OPAMP_TIMERCONTROLLEDMUXMODE_DISABLE;
  hopamp1.Init.PgaConnect = OPAMP_PGA_CONNECT_INVERTINGINPUT_IO0_BIAS;
  hopamp1.Init.PgaGain = OPAMP_PGA_GAIN_16_OR_MINUS_15;
  hopamp1.Init.UserTrimming = OPAMP_TRIMMING_FACTORY;
  if (HAL_OPAMP_Init(&hopamp1) != HAL_OK)
  {
    Error_Handler();
  }
  /* USER CODE BEGIN OPAMP1_Init 2 */

  /* USER CODE END OPAMP1_Init 2 */

}

/**
  * @brief OPAMP2 Initialization Function
  * @param None
  * @retval None
  */
static void MX_OPAMP2_Init(void)
{

  /* USER CODE BEGIN OPAMP2_Init 0 */

  /* USER CODE END OPAMP2_Init 0 */

  /* USER CODE BEGIN OPAMP2_Init 1 */

  /* USER CODE END OPAMP2_Init 1 */
  hopamp2.Instance = OPAMP2;
  hopamp2.Init.PowerMode = OPAMP_POWERMODE_NORMALSPEED;
  hopamp2.Init.Mode = OPAMP_PGA_MODE;
  hopamp2.Init.NonInvertingInput = OPAMP_NONINVERTINGINPUT_IO0;
  hopamp2.Init.InternalOutput = ENABLE;
  hopamp2.Init.TimerControlledMuxmode = OPAMP_TIMERCONTROLLEDMUXMODE_DISABLE;
  hopamp2.Init.PgaConnect = OPAMP_PGA_CONNECT_INVERTINGINPUT_IO0_BIAS;
  hopamp2.Init.PgaGain = OPAMP_PGA_GAIN_16_OR_MINUS_15;
  hopamp2.Init.UserTrimming = OPAMP_TRIMMING_FACTORY;
  if (HAL_OPAMP_Init(&hopamp2) != HAL_OK)
  {
    Error_Handler();
  }
  /* USER CODE BEGIN OPAMP2_Init 2 */

  /* USER CODE END OPAMP2_Init 2 */

}

/**
  * @brief OPAMP3 Initialization Function
  * @param None
  * @retval None
  */
static void MX_OPAMP3_Init(void)
{

  /* USER CODE BEGIN OPAMP3_Init 0 */

  /* USER CODE END OPAMP3_Init 0 */

  /* USER CODE BEGIN OPAMP3_Init 1 */

  /* USER CODE END OPAMP3_Init 1 */
  hopamp3.Instance = OPAMP3;
  hopamp3.Init.PowerMode = OPAMP_POWERMODE_NORMALSPEED;
  hopamp3.Init.Mode = OPAMP_PGA_MODE;
  hopamp3.Init.NonInvertingInput = OPAMP_NONINVERTINGINPUT_IO0;
  hopamp3.Init.InternalOutput = ENABLE;
  hopamp3.Init.TimerControlledMuxmode = OPAMP_TIMERCONTROLLEDMUXMODE_DISABLE;
  hopamp3.Init.PgaConnect = OPAMP_PGA_CONNECT_INVERTINGINPUT_IO0_BIAS;
  hopamp3.Init.PgaGain = OPAMP_PGA_GAIN_16_OR_MINUS_15;
  hopamp3.Init.UserTrimming = OPAMP_TRIMMING_FACTORY;
  if (HAL_OPAMP_Init(&hopamp3) != HAL_OK)
  {
    Error_Handler();
  }
  /* USER CODE BEGIN OPAMP3_Init 2 */

  /* USER CODE END OPAMP3_Init 2 */

}

/**
  * @brief SPI2 Initialization Function
  * @param None
  * @retval None
  */
static void MX_SPI2_Init(void)
{

  /* USER CODE BEGIN SPI2_Init 0 */

  /* USER CODE END SPI2_Init 0 */

  /* USER CODE BEGIN SPI2_Init 1 */

  /* USER CODE END SPI2_Init 1 */
  /* SPI2 parameter configuration*/
  hspi2.Instance = SPI2;
  hspi2.Init.Mode = SPI_MODE_MASTER;
  hspi2.Init.Direction = SPI_DIRECTION_2LINES;
  hspi2.Init.DataSize = SPI_DATASIZE_8BIT;
  hspi2.Init.CLKPolarity = SPI_POLARITY_LOW;
  hspi2.Init.CLKPhase = SPI_PHASE_1EDGE;
  hspi2.Init.NSS = SPI_NSS_SOFT;
  hspi2.Init.BaudRatePrescaler = SPI_BAUDRATEPRESCALER_8;
  hspi2.Init.FirstBit = SPI_FIRSTBIT_MSB;
  hspi2.Init.TIMode = SPI_TIMODE_DISABLE;
  hspi2.Init.CRCCalculation = SPI_CRCCALCULATION_DISABLE;
  hspi2.Init.CRCPolynomial = 7;
  hspi2.Init.CRCLength = SPI_CRC_LENGTH_DATASIZE;
  hspi2.Init.NSSPMode = SPI_NSS_PULSE_ENABLE;
  if (HAL_SPI_Init(&hspi2) != HAL_OK)
  {
    Error_Handler();
  }
  /* USER CODE BEGIN SPI2_Init 2 */

  /* USER CODE END SPI2_Init 2 */

}

/**
  * @brief TIM1 Initialization Function
  * @param None
  * @retval None
  */
static void MX_TIM1_Init(void)
{

  /* USER CODE BEGIN TIM1_Init 0 */

  /* USER CODE END TIM1_Init 0 */

  TIM_MasterConfigTypeDef sMasterConfig = {0};
  TIM_OC_InitTypeDef sConfigOC = {0};
  TIM_BreakDeadTimeConfigTypeDef sBreakDeadTimeConfig = {0};

  /* USER CODE BEGIN TIM1_Init 1 */

  /* USER CODE END TIM1_Init 1 */
  htim1.Instance = TIM1;
  htim1.Init.Prescaler = 0;
  htim1.Init.CounterMode = TIM_COUNTERMODE_CENTERALIGNED1;
  htim1.Init.Period = 3999;
  htim1.Init.ClockDivision = TIM_CLOCKDIVISION_DIV1;
  htim1.Init.RepetitionCounter = 3;
  htim1.Init.AutoReloadPreload = TIM_AUTORELOAD_PRELOAD_DISABLE;
  if (HAL_TIM_PWM_Init(&htim1) != HAL_OK)
  {
    Error_Handler();
  }
  if (HAL_TIM_OC_Init(&htim1) != HAL_OK)
  {
    Error_Handler();
  }
  sMasterConfig.MasterOutputTrigger = TIM_TRGO_OC4REF;
  sMasterConfig.MasterOutputTrigger2 = TIM_TRGO2_RESET;
  sMasterConfig.MasterSlaveMode = TIM_MASTERSLAVEMODE_DISABLE;
  if (HAL_TIMEx_MasterConfigSynchronization(&htim1, &sMasterConfig) != HAL_OK)
  {
    Error_Handler();
  }
  sConfigOC.OCMode = TIM_OCMODE_PWM1;
  sConfigOC.Pulse = 0;
  sConfigOC.OCPolarity = TIM_OCPOLARITY_HIGH;
  sConfigOC.OCNPolarity = TIM_OCNPOLARITY_HIGH;
  sConfigOC.OCFastMode = TIM_OCFAST_DISABLE;
  sConfigOC.OCIdleState = TIM_OCIDLESTATE_RESET;
  sConfigOC.OCNIdleState = TIM_OCNIDLESTATE_RESET;
  if (HAL_TIM_PWM_ConfigChannel(&htim1, &sConfigOC, TIM_CHANNEL_1) != HAL_OK)
  {
    Error_Handler();
  }
  if (HAL_TIM_PWM_ConfigChannel(&htim1, &sConfigOC, TIM_CHANNEL_2) != HAL_OK)
  {
    Error_Handler();
  }
  if (HAL_TIM_PWM_ConfigChannel(&htim1, &sConfigOC, TIM_CHANNEL_3) != HAL_OK)
  {
    Error_Handler();
  }
  /* *** FIX (2026-09-11, independent verification finding #2, see docs/decisions.md) ***: OCMode
   * was TIM_OCMODE_TIMING ("Frozen", OC4M=0000). RM0440's own Output Compare mode description
   * states Frozen mode's "comparison...has no effect on the outputs" and that oc4ref "keeps the
   * state it had before entering the frozen state" -- i.e. oc4ref NEVER transitions on a CCR4
   * compare match. Since TRGO is configured as TIM_TRGO_OC4REF (sMasterConfig above) and ADC1/2's
   * injected conversions trigger on TRGO's RISING EDGE, a permanently-static oc4ref means the
   * injected conversions driving current-sense (VOPAMP1/2/3) never trigger at all -- independent
   * of, and in addition to, the OPAMP-not-started fix above.
   * reference/BHL_Recoil/main.c's own CH4 configuration (lines ~614-634) never resets OCMode away
   * from TIM_OCMODE_PWM1 (set once, reused for CH1-3 AND CH4) before configuring CH4 -- confirmed
   * by direct read. docs/decisions.md D-2026-09-07-14's claim that this project's CH4 config
   * "matches BHL's working values exactly" is INCORRECT for this specific field; this fix actually
   * matches BHL's mode, not just its Pulse value. Changing OCMode to PWM1 does NOT reintroduce the
   * PA11/FDCAN1_RX physical-pin conflict CH4 was chosen to avoid: CH4's channel-enable bit (CC4E)
   * is never set anywhere in this codebase (no HAL_TIM_OC_Start()/HAL_TIM_PWM_Start() call exists
   * for TIM_CHANNEL_4), and CC4E -- not OCMode -- is what gates whether a channel's compare-match
   * behavior reaches its physical pin; oc4ref (the TRGO source) is generated by OCMode alone,
   * independent of CC4E. No pin is added, remapped, or newly driven by this change. NEEDS BENCH
   * CONFIRMATION (scope/logic-analyzer on TRGO, or the ADC injected-conversion-complete flag) once
   * hardware exists -- flagged, not something this fix can self-verify without real silicon. */
  sConfigOC.OCMode = TIM_OCMODE_PWM1;
  sConfigOC.Pulse = 3998;
  if (HAL_TIM_OC_ConfigChannel(&htim1, &sConfigOC, TIM_CHANNEL_4) != HAL_OK)
  {
    Error_Handler();
  }
  sBreakDeadTimeConfig.OffStateRunMode = TIM_OSSR_DISABLE;
  sBreakDeadTimeConfig.OffStateIDLEMode = TIM_OSSI_DISABLE;
  sBreakDeadTimeConfig.LockLevel = TIM_LOCKLEVEL_OFF;
  /* *** FIX (2026-09-11, code-review finding #1/5, Motor Controls Engineer, see docs/decisions.md
   * D-FW-2026-09-11-02) ***: DeadTime = 32 (0x20), giving 200ns at this board's confirmed 160MHz
   * TIM1 clock (D-2026-09-05-02), per the computed recommendation in decisions.md D-2026-09-11-01.
   * That recommendation's derivation assumed CR1.CKD is left at its reset value (no deadtime-
   * generator clock division) -- htim1.Init.ClockDivision above is TIM_CLOCKDIVISION_DIV1 (the
   * reset value), independently confirmed by this edit reading this exact file, so the assumption
   * holds for THIS build as of this edit. Per that decision entry's own framing this still needs a
   * second, independent Embedded Firmware Engineer sign-off on the CKD assumption before being
   * treated as fully closed (see docs/open_gaps.md), and the 200ns figure itself is a computed,
   * NOT bench-validated, value (~70% confidence) -- do not energize the gate driver on real
   * hardware without an oscilloscope check across each half-bridge's GHS/GLS nodes first.
   * BreakState is deliberately left at TIM_BREAK_DISABLE -- a separate, still-open fault-philosophy
   * question (whether an external break/fault input should hard-disable PWM), not touched here. */
  /* *** CHANGED (2026-10-09, D-FW-2026-10-01-01) ***: DeadTime = 0x90 = 1 us (DTG[7:6]=10: (64+16)*2*tDTS,
   * tDTS = 6.25 ns). The 200 ns value above shoot-through-collapsed the 22 V bus on bench board 2 (the
   * STDRIVE101TR in INH/INL mode adds no dead time of its own, and the 33 ohm gate resistors plus the
   * STL180N6F7 gate charge are slower than 200 ns); 1 us ran every closed-loop, calibration, soak and fault
   * test since (bus draw about 100 mA unloaded) and also fixed the calibration quality metric (0.08 -> 0.79).
   * Values between 200 ns and 1 us are untested. Still not scope-verified at the gate nodes. */
  sBreakDeadTimeConfig.DeadTime = 0x90;
  sBreakDeadTimeConfig.BreakState = TIM_BREAK_DISABLE;
  sBreakDeadTimeConfig.BreakPolarity = TIM_BREAKPOLARITY_HIGH;
  sBreakDeadTimeConfig.BreakFilter = 0;
  sBreakDeadTimeConfig.BreakAFMode = TIM_BREAK_AFMODE_INPUT;
  sBreakDeadTimeConfig.Break2State = TIM_BREAK2_DISABLE;
  sBreakDeadTimeConfig.Break2Polarity = TIM_BREAK2POLARITY_HIGH;
  sBreakDeadTimeConfig.Break2Filter = 0;
  sBreakDeadTimeConfig.Break2AFMode = TIM_BREAK_AFMODE_INPUT;
  sBreakDeadTimeConfig.AutomaticOutput = TIM_AUTOMATICOUTPUT_DISABLE;
  if (HAL_TIMEx_ConfigBreakDeadTime(&htim1, &sBreakDeadTimeConfig) != HAL_OK)
  {
    Error_Handler();
  }
  /* USER CODE BEGIN TIM1_Init 2 */

  /* USER CODE END TIM1_Init 2 */
  HAL_TIM_MspPostInit(&htim1);

}

/**
  * @brief USART3 Initialization Function
  * @param None
  * @retval None
  */
static void MX_USART3_UART_Init(void)
{

  /* USER CODE BEGIN USART3_Init 0 */

  /* USER CODE END USART3_Init 0 */

  /* USER CODE BEGIN USART3_Init 1 */

  /* USER CODE END USART3_Init 1 */
  huart3.Instance = USART3;
  huart3.Init.BaudRate = 115200;
  huart3.Init.WordLength = UART_WORDLENGTH_8B;
  huart3.Init.StopBits = UART_STOPBITS_1;
  huart3.Init.Parity = UART_PARITY_NONE;
  huart3.Init.Mode = UART_MODE_TX_RX;
  huart3.Init.HwFlowCtl = UART_HWCONTROL_NONE;
  huart3.Init.OverSampling = UART_OVERSAMPLING_16;
  huart3.Init.OneBitSampling = UART_ONE_BIT_SAMPLE_DISABLE;
  huart3.Init.ClockPrescaler = UART_PRESCALER_DIV1;
  huart3.AdvancedInit.AdvFeatureInit = UART_ADVFEATURE_NO_INIT;
  if (HAL_UART_Init(&huart3) != HAL_OK)
  {
    Error_Handler();
  }
  if (HAL_UARTEx_SetTxFifoThreshold(&huart3, UART_TXFIFO_THRESHOLD_1_8) != HAL_OK)
  {
    Error_Handler();
  }
  if (HAL_UARTEx_SetRxFifoThreshold(&huart3, UART_RXFIFO_THRESHOLD_1_8) != HAL_OK)
  {
    Error_Handler();
  }
  if (HAL_UARTEx_DisableFifoMode(&huart3) != HAL_OK)
  {
    Error_Handler();
  }
  /* USER CODE BEGIN USART3_Init 2 */

  /* USER CODE END USART3_Init 2 */

}

/**
  * @brief GPIO Initialization Function
  * @param None
  * @retval None
  */
static void MX_GPIO_Init(void)
{
  GPIO_InitTypeDef GPIO_InitStruct = {0};
  /* USER CODE BEGIN MX_GPIO_Init_1 */

  /* USER CODE END MX_GPIO_Init_1 */

  /* GPIO Ports Clock Enable */
  __HAL_RCC_GPIOC_CLK_ENABLE();
  __HAL_RCC_GPIOA_CLK_ENABLE();
  __HAL_RCC_GPIOB_CLK_ENABLE();

  /*Configure GPIO pin Output Level */
  HAL_GPIO_WritePin(CAN_TERM_GPIO_Port, CAN_TERM_Pin, GPIO_PIN_RESET);

  /*Configure GPIO pin Output Level */
  HAL_GPIO_WritePin(LAN9252_RST_GPIO_Port, LAN9252_RST_Pin, GPIO_PIN_RESET);

  /*Configure GPIO pin Output Level */
  HAL_GPIO_WritePin(LAN9252_nCS_GPIO_Port, LAN9252_nCS_Pin, GPIO_PIN_SET);

  /*Configure GPIO pin : CAN_TERM_Pin */
  GPIO_InitStruct.Pin = CAN_TERM_Pin;
  GPIO_InitStruct.Mode = GPIO_MODE_OUTPUT_PP;
  GPIO_InitStruct.Pull = GPIO_NOPULL;
  GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_LOW;
  HAL_GPIO_Init(CAN_TERM_GPIO_Port, &GPIO_InitStruct);

  /*Configure GPIO pins : BEMF1_Pin LAN9252_SYNC1_Pin */
  GPIO_InitStruct.Pin = BEMF1_Pin|LAN9252_SYNC1_Pin;
  GPIO_InitStruct.Mode = GPIO_MODE_INPUT;
  GPIO_InitStruct.Pull = GPIO_NOPULL;
  HAL_GPIO_Init(GPIOA, &GPIO_InitStruct);

  /*Configure GPIO pin : LAN9252_RST_Pin */
  GPIO_InitStruct.Pin = LAN9252_RST_Pin;
  GPIO_InitStruct.Mode = GPIO_MODE_OUTPUT_PP;
  GPIO_InitStruct.Pull = GPIO_NOPULL;
  GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_LOW;
  HAL_GPIO_Init(LAN9252_RST_GPIO_Port, &GPIO_InitStruct);

  /*Configure GPIO pins : BEMF2_Pin LAN9252_SYNC0_Pin */
  GPIO_InitStruct.Pin = BEMF2_Pin|LAN9252_SYNC0_Pin;
  GPIO_InitStruct.Mode = GPIO_MODE_INPUT;
  GPIO_InitStruct.Pull = GPIO_NOPULL;
  HAL_GPIO_Init(GPIOC, &GPIO_InitStruct);

  /*Configure GPIO pins : LAN9252_nINT_Pin BEMF3_Pin SWO_DEBUG_Pin GPIO_BEMF_Pin */
  GPIO_InitStruct.Pin = LAN9252_nINT_Pin|BEMF3_Pin|SWO_DEBUG_Pin|GPIO_BEMF_Pin;
  GPIO_InitStruct.Mode = GPIO_MODE_INPUT;
  GPIO_InitStruct.Pull = GPIO_NOPULL;
  HAL_GPIO_Init(GPIOB, &GPIO_InitStruct);

  /*Configure GPIO pin : LAN9252_nCS_Pin */
  GPIO_InitStruct.Pin = LAN9252_nCS_Pin;
  GPIO_InitStruct.Mode = GPIO_MODE_OUTPUT_PP;
  GPIO_InitStruct.Pull = GPIO_NOPULL;
  GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_LOW;
  HAL_GPIO_Init(LAN9252_nCS_GPIO_Port, &GPIO_InitStruct);

  /*Configure GPIO pin Output Level */
  HAL_GPIO_WritePin(STATUS_GPIO_Port, STATUS_Pin, GPIO_PIN_RESET);

  /*Configure GPIO pin : STATUS_Pin */
  GPIO_InitStruct.Pin = STATUS_Pin;
  GPIO_InitStruct.Mode = GPIO_MODE_OUTPUT_PP;
  GPIO_InitStruct.Pull = GPIO_NOPULL;
  GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_LOW;
  HAL_GPIO_Init(STATUS_GPIO_Port, &GPIO_InitStruct);

  /* USER CODE BEGIN MX_GPIO_Init_2 */

  /* USER CODE END MX_GPIO_Init_2 */
}

/* USER CODE BEGIN 4 */

/* DLC-enum -> byte-count conversion, adapted from reference/BHL_Recoil/can.c's CAN_getRxFrame
 * (D-2026-09-07-15..19 cites this as the reference dispatch pattern; integration_example.c in
 * drafts/2026-09-07_can_dispatch/ explicitly left this conversion as "copy the switch statement
 * already present in can.c" -- done here). Runs in FDCAN1_IT0_IRQHandler's ISR context, for every
 * FrameFunction except FUNC_FLASH (deferred to the main loop by CANDispatch_handleRxFrame itself,
 * see can_dispatch.h). */
/* Discards the frames still queued in Rx FIFO 0 by acknowledging the get index (what HAL_FDCAN_GetRxMessage() does after a read). Used after a failed
   * read, which would otherwise leave them behind and let the FIFO fill up (D-FW-2026-10-24-10, -12). Returns how many were discarded. */
static uint32_t rxFifoFlush(FDCAN_HandleTypeDef *hfdcan) {
  uint32_t n = 0U;
  while (n < 8U && HAL_FDCAN_GetRxFifoFillLevel(hfdcan, FDCAN_RX_FIFO0) > 0U) {
    uint32_t gi = (hfdcan->Instance->RXF0S & FDCAN_RXF0S_F0GI) >> FDCAN_RXF0S_F0GI_Pos;
    hfdcan->Instance->RXF0A = gi;
    n++;
  }
  return n;
}

static void rxFifoDrain(FDCAN_HandleTypeDef *hfdcan);

void HAL_FDCAN_RxFifo0Callback(FDCAN_HandleTypeDef *hfdcan, uint32_t RxFifo0ITs) {
  if ((RxFifo0ITs & FDCAN_IT_RX_FIFO0_NEW_MESSAGE) == 0U) {
    return;
  }
  rxFifoDrain(hfdcan);
}

/* The drain loop proper: called from the Rx interrupt and, under masked interrupts, from serviceRxFifoStuck(). */
static void rxFifoDrain(FDCAN_HandleTypeDef *hfdcan) {

  /* *** FIX (2026-09-12, independent verification finding H/SW-022, see docs/decisions.md) ***:
   * verified via direct read of Drivers/STM32G4xx_HAL_Driver/Src/stm32g4xx_hal_fdcan.c that
   * FDCAN_IT_RX_FIFO0_NEW_MESSAGE is a normal, persistent interrupt enable, NOT one-shot:
   * HAL_FDCAN_IRQHandler only clears the IR status flag (__HAL_FDCAN_CLEAR_FLAG) before
   * dispatching to this callback -- it never touches the IE enable bit that
   * HAL_FDCAN_ActivateNotification() sets. The previous re-arm call at the end of this function
   * (removed) was therefore dead weight, re-setting a bit that was already set -- this file's own
   * prior comment flagged it as "NOT bench-verified," which this trace now resolves conclusively.
   *
   * Replaced with a bounded drain loop (HAL_FDCAN_GetRxFifoFillLevel()): Rx FIFO 0 can physically
   * hold more than one message: if two arrived close enough together that only one interrupt
   * fired before this callback ran, the second would otherwise sit unprocessed until the next
   * new-message event. Bounded both by the FIFO's own fixed physical depth (fill level strictly
   * decreases by one each successful HAL_FDCAN_GetRxMessage(), which pops the oldest entry) and by
   * an explicit iteration cap as defense-in-depth. */
  uint32_t fill_at_entry = HAL_FDCAN_GetRxFifoFillLevel(hfdcan, FDCAN_RX_FIFO0);
  uint32_t drained = 0U;
  for (;
       drained < CAN_RX_STATS_DRAIN_CAP && HAL_FDCAN_GetRxFifoFillLevel(hfdcan, FDCAN_RX_FIFO0) > 0U;
       drained++) {
    FDCAN_RxHeaderTypeDef rx_header;
    CANDispatch_Frame rx_frame;
    if (HAL_FDCAN_GetRxMessage(hfdcan, FDCAN_RX_FIFO0, &rx_header, rx_frame.data) != HAL_OK) {
      /* *** FIX (2026-09-12, independent verification finding H/SW-022, see docs/decisions.md) ***:
       * previously returned silently -- now reports the same CAN_ERROR_RX_FAULT bit every other
       * malformed-frame path already sets. Stops draining rather than looping: a GetRxMessage
       * failure may mean the FIFO's own state is inconsistent, so retrying immediately is not
       * assumed safe. */
      CANDispatch_reportRxFault(CAN_RXF_RX_READ_FAIL);
      /* D-FW-2026-10-24-12: the frames left in the FIFO could never be read and, once 3 had piled up, no further interrupt came and reception
       * was dead until a reset (D-FW-2026-10-24-10). Discard them and say how many. */
      CANDispatch_reportRxFaultWithInfo(CAN_RXF_RX_FIFO_FLUSHED, rxFifoFlush(hfdcan));
      break;
    }

    /* *** NEW (2026-09-12, independent verification finding SW-013, see docs/decisions.md) ***:
     * this project's CAN protocol is fixed as Standard ID, Classic CAN (CLAUDE.md) -- reject
     * anything else before it ever reaches CANDispatch_handleRxFrame()'s FrameFunction/DeviceID
     * decoding, which assumes a Standard 11-bit Identifier and a Classic-CAN Data frame's 0-8 byte
     * payload. An Extended-ID frame, a Remote frame (no payload, but rx_frame.data would hold
     * whatever stale bytes were in that buffer), or a CAN-FD/BRS frame (up to 64 bytes, only the
     * first 8 of which HAL_FDCAN_GetRxMessage() would have copied into this 8-byte rx_frame.data)
     * could all reach the dispatcher and be decoded as if they were ordinary Standard/Classic
     * frames -- reported, not silently dropped, via CANDispatch_reportRxFault(CAN_RXF_RX_FORMAT). Continues
     * draining rather than stopping: this is a fault in the specific frame, not the FIFO. */
    if (rx_header.IdType != FDCAN_STANDARD_ID || rx_header.RxFrameType != FDCAN_DATA_FRAME
        || rx_header.FDFormat != FDCAN_CLASSIC_CAN) {
      CANDispatch_reportRxFault(CAN_RXF_RX_FORMAT);
      continue;
    }

    rx_frame.id = rx_header.Identifier;
    switch (rx_header.DataLength) {
      case FDCAN_DLC_BYTES_0: rx_frame.size = 0; break;
      case FDCAN_DLC_BYTES_1: rx_frame.size = 1; break;
      case FDCAN_DLC_BYTES_2: rx_frame.size = 2; break;
      case FDCAN_DLC_BYTES_3: rx_frame.size = 3; break;
      case FDCAN_DLC_BYTES_4: rx_frame.size = 4; break;
      case FDCAN_DLC_BYTES_5: rx_frame.size = 5; break;
      case FDCAN_DLC_BYTES_6: rx_frame.size = 6; break;
      case FDCAN_DLC_BYTES_7: rx_frame.size = 7; break;
      case FDCAN_DLC_BYTES_8: rx_frame.size = 8; break;
      default: rx_frame.size = 0; break;
    }

#ifdef CAN_SDO_HOST
    sdoHostOnFrame(&rx_frame);
#endif
    CanRxStats_onFrame(&s_rx_stats, rx_frame.id, rx_frame.data, rx_frame.size);
    CANDispatch_handleRxFrame(&rx_frame);
  }
  /* HW-011 counters (D-FW-2026-10-10-07): fill on entry, frames drained, anything left when the loop ended, and the
   * peripheral's own message-lost flag (cleared here so each overrun is counted once). */
  CanRxStats_onCallback(&s_rx_stats, fill_at_entry, drained, HAL_FDCAN_GetRxFifoFillLevel(hfdcan, FDCAN_RX_FIFO0));
  if ((hfdcan->Instance->IR & FDCAN_IR_RF0L) != 0U) {
    hfdcan->Instance->IR = FDCAN_IR_RF0L;
    CanRxStats_onFifoLost(&s_rx_stats);
  }
}

/* Main-loop check for an Rx FIFO that is non-empty with no Rx callback for RX_FIFO_WATCH_STUCK_MS (a missed interrupt, or leftovers of a failed read):
   * drains it the same way the interrupt would, with interrupts masked, and records reason CAN_RXF_RX_FIFO_STUCK (D-FW-2026-10-24-12). */
static void serviceRxFifoStuck(void) {
  static RxFifoWatch watch;
  uint32_t fill = HAL_FDCAN_GetRxFifoFillLevel(&hfdcan1, FDCAN_RX_FIFO0);
  if (!RxFifoWatch_onPass(&watch, fill, s_rx_stats.callbacks, HAL_GetTick())) {
    return;
  }
  uint32_t primask = __get_PRIMASK();
  __disable_irq();
  fill = HAL_FDCAN_GetRxFifoFillLevel(&hfdcan1, FDCAN_RX_FIFO0);
  if (fill > 0U) {
    CANDispatch_reportRxFaultWithInfo(CAN_RXF_RX_FIFO_STUCK, fill);
    rxFifoDrain(&hfdcan1);
  }
  __set_PRIMASK(primask);
}

/* USER CODE END 4 */

/**
  * @brief  This function is executed in case of error occurrence.
  * @retval None
  */
void Error_Handler(void)
{
  /* USER CODE BEGIN Error_Handler_Debug */
  /* User can add his own implementation to report the HAL error return state */
  MotorHAL_faultKillOutputs();
  __disable_irq();
  while (1)
  {
  }
  /* USER CODE END Error_Handler_Debug */
}
#ifdef USE_FULL_ASSERT
/**
  * @brief  Reports the name of the source file and the source line number
  *         where the assert_param error has occurred.
  * @param  file: pointer to the source file name
  * @param  line: assert_param error line source number
  * @retval None
  */
void assert_failed(uint8_t *file, uint32_t line)
{
  /* USER CODE BEGIN 6 */
  /* User can add his own implementation to report the file name and line number,
     ex: printf("Wrong parameters value: file %s on line %d\r\n", file, line) */
  /* USER CODE END 6 */
}
#endif /* USE_FULL_ASSERT */
