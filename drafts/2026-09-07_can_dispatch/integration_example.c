/*
 * integration_example.c
 *
 * NOT a real firmware file -- illustrates how can_dispatch.c and current_sense.c are meant to be
 * wired into main.c / stm32g4xx_it.c once the real controller-state struct exists. This is a
 * sketch to hand to tomorrow's local Claude Code session, not a compiled/tested source file --
 * it references hadc1/hadc2/hfdcan1/htim1 as if they were the real CubeMX-generated globals,
 * which they are (per this project's own generated main.c), but the surrounding controller
 * struct, mode state machine, and main loop shown below are illustrative placeholders only.
 */

#include "can_dispatch.h"
#include "current_sense.h"

extern ADC_HandleTypeDef hadc1;
extern ADC_HandleTypeDef hadc2;
extern FDCAN_HandleTypeDef hfdcan1;

/* Placeholder controller state -- REPLACE with the real struct once the FOC/position/velocity
 * control loop is designed (not part of today's walkthrough). Fields here only cover what
 * Section 5 Item 5 actually decided: device identity, a module-local error mirror, and the
 * current-sense values. */
typedef struct {
  uint32_t device_id;
  uint32_t error;         /* mirrors CANDispatch_getErrorFlags() -- see note in main loop below */
  CurrentSense current_sense;
} ExampleControllerState;

static ExampleControllerState s_controller;

/* Parameter table (D-2026-09-07-16) -- extend with the rest of BHL's Parameter enum as the real
 * controller-state struct grows. `writable` follows a conservative default here (measured/status
 * values read-only, device_id read-only until an explicit provisioning decision is made) -- this
 * default was NOT discussed today and should be reviewed, not assumed correct. */
static const CANDispatch_ParamEntry s_param_table[] = {
  { PARAM_DEVICE_ID,                       &s_controller.device_id,                     0 },
  { PARAM_ERROR,                           &s_controller.error,                          0 },
  { PARAM_CURRENT_CONTROLLER_I_A_MEASURED, &s_controller.current_sense.i_a_measured,     0 },
  { PARAM_CURRENT_CONTROLLER_I_B_MEASURED, &s_controller.current_sense.i_b_measured,     0 },
  { PARAM_CURRENT_CONTROLLER_I_C_MEASURED, &s_controller.current_sense.i_c_measured,     0 },
};

void Example_APP_init(void) {
  s_controller.device_id = 1;   /* PARAM_DEVICE_ID's real value -- DEVICE_CAN_ID convention, [1,63] */
  s_controller.error = 0;

  CurrentSense_init(&s_controller.current_sense, &hadc1, &hadc2);
  CANDispatch_init(&hfdcan1, (uint16_t)s_controller.device_id);
  CANDispatch_registerParamTable(s_param_table,
      sizeof(s_param_table) / sizeof(s_param_table[0]));

  /* CurrentSense_calibrateOffset(&s_controller.current_sense); -- call this from the real
   * calibration sequence once one exists, with the motor confirmed de-energized. Not called
   * here because no such sequence exists yet in this draft. */
}

/* Wire into the existing HAL_FDCAN_RxFifo0Callback (main.c/app.c) */
void Example_HAL_FDCAN_RxFifo0Callback(FDCAN_HandleTypeDef *hfdcan, uint32_t RxFifo0ITs) {
  FDCAN_RxHeaderTypeDef rx_header;
  CANDispatch_Frame rx_frame;
  HAL_FDCAN_GetRxMessage(hfdcan, FDCAN_RX_FIFO0, &rx_header, rx_frame.data);
  rx_frame.id = rx_header.Identifier;
  /* DataLength -> byte-count conversion omitted here for brevity -- copy the switch statement
   * already present in Sources/Web/BHL/Recoil/can.c's CAN_getRxFrame, it is HAL-mechanical and
   * was not part of today's design discussion. */
  CANDispatch_handleRxFrame(&rx_frame);
}

/* Wire into the existing TIM1 period-elapsed callback (the same ISR that will run the FOC loop
 * at 10kHz, per D-2026-09-07-19 -- current sense is read here by direct polling, no separate
 * ADC-complete interrupt). */
void Example_TIM1_PeriodElapsedCallback(void) {
  CurrentSense_update(&s_controller.current_sense);
  /* ... FOC/position/current control loop goes here -- not part of today's design walkthrough ... */
}

/* Wire into the main loop (APP_main-equivalent) */
void Example_main_loop(void) {
  CANDispatch_serviceFlashRequest();   /* D-2026-09-07-18: flash ops happen ONLY here, never in the ISR */
  s_controller.error = CANDispatch_getErrorFlags();   /* crude mirror -- real error-aggregation
                                                        * policy belongs to Item 4, not decided */
}
