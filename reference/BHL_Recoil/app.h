/*
 * PROVENANCE NOTE (added by CKE, not part of original source):
 * Pasted by Owner 2026-09-03 in chat, verbatim with original formatting/indentation intact.
 * Claimed origin: Recoil motor controller firmware
 * (github.com/T-K-233/Recoil-Motor-Controller-BESC), STM32G4 target. NOT independently
 * verified against the public GitHub repo. Filed as raw material per Owner-provided-document
 * acquisition (Charter S6 Phase 1). Supplied together with app.c and motor_controller.h/.c in
 * response to CKE's flag that the CAN ID bit-packing formula was still unconfirmed
 * (D-2026-09-03-02/03/04).
 */

/*
 * app.h
 *
 *  Created on: Aug 24, 2022
 *      Author: TK
 */

#ifndef INC_APP_H_
#define INC_APP_H_

#include <string.h>
#include <stdio.h>

#include "stm32g4xx_hal.h"

#include "motor_controller.h"
#include "main.h"


/**
 * @brief Initialize Flash Option Bytes to always boot from Flash.
 *
 * @note The device need to be power-cycled to apply the changes.
 */
void APP_initFlashOption();

/**
 * @brief Get the state of the button on the daughter board.
 *
 * @return The state of the user button:
 *         - 0 if the button is not pressed.
 *         - 1 if the button is pressed.
 */
uint8_t APP_getUserButton();

/**
 * @brief Get the value of the potentiometer on the daughter board.
 *
 * @return Scaled value of the user potentiometer reading in range [0.0, 1.0]
 */
float APP_getUserPot();

void APP_init();

void APP_main();

#endif /* INC_APP_H_ */
