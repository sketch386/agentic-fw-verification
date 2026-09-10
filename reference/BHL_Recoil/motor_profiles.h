/*
 * PROVENANCE NOTE (added by CKE, not part of original source):
 * Pasted by Owner 2026-08-24 via "Motor Controller Source files.docx" as
 * evidence for KGR-20260824-01. Claimed origin: Recoil motor controller
 * firmware (github.com/T-K-233/Recoil-Motor-Controller-BESC), STM32G4 /
 * B-G431B-ESC1 target (per file contents: stm32g4xx_hal.h includes).
 * NOT independently verified against the public GitHub repo -- that repo
 * could not be fetched this session (robots.txt / 404 / 403, see
 * Sources/Web/BHL/2026-08-24_foc_firmware_timing.md). Filed as raw
 * material per Owner-provided-document acquisition (Charter S6 Phase 1).
 * Reflowed from a Word document (pandoc extraction); original line
 * breaks/formatting may differ slightly from the source repo, content
 * not altered.
 */

/*
* motor_profiles.h
*
* Created on: Sep 5, 2023
* Author: tk
* Revise：csx
*/
#ifndef INC_MOTOR_PROFILES_H_
#define INC_MOTOR_PROFILES_H_
#include "motor_controller_conf.h"
/** ======== Motor Profile Definitions ======== **/
#ifdef MOTORPROFILE_MAD_M6C12_150KV
#define MOTOR_POLE_PAIRS 14
#define MOTOR_TORQUE_CONSTANT 0.08958f
#define MOTOR_PHASE_RESISTANCE 0.1379327499999995f
#define MOTOR_PHASE_INDUCTANCE 3.039166666666666668e-05f
#define MOTOR_CALIBRATION_CURRENT 5
#endif
/*
#ifdef MOTORPROFILE_MAD_M6C12_150KV
#define MOTOR_POLE_PAIRS 14
#define MOTOR_TORQUE_CONSTANT 0.0919f
#define MOTOR_PHASE_RESISTANCE 0.1886f
#define MOTOR_PHASE_INDUCTANCE 0.0000325f
#define MOTOR_CALIBRATION_CURRENT 5
#endif
*/
#ifdef MOTORPROFILE_MAD_5010_110KV
#define MOTOR_POLE_PAIRS 14
#define MOTOR_TORQUE_CONSTANT 0.1176f
#define MOTOR_PHASE_RESISTANCE 0.6193f
#define MOTOR_PHASE_INDUCTANCE 0.0000850f
#define MOTOR_CALIBRATION_CURRENT 3
#endif
#ifdef MOTORPROFILE_MAD_5010_310KV
#define MOTOR_POLE_PAIRS 14
//#define MOTOR_TORQUE_CONSTANT 370
#define MOTOR_PHASE_RESISTANCE 0.05735062549544696f
#define MOTOR_PHASE_INDUCTANCE 3.325681588015225e-05f
#define MOTOR_CALIBRATION_CURRENT 5
#endif
#ifdef MOTORPROFILE_MAD_5010_370KV
#define MOTOR_POLE_PAIRS 14
//#define MOTOR_TORQUE_CONSTANT 370
#define MOTOR_PHASE_RESISTANCE 0.03000304860153151f
#define MOTOR_PHASE_INDUCTANCE 1.0717319302328058e-05f
#define MOTOR_CALIBRATION_CURRENT 5
#endif
#ifdef MOTORPROFILE_MAD_5010_200KV
#define MOTOR_POLE_PAIRS 14
#define MOTOR_TORQUE_CONSTANT 0.06588f
#define MOTOR_PHASE_RESISTANCE 0.1522674999995f
#define MOTOR_PHASE_INDUCTANCE 2.649166666666666668e-05f
#define MOTOR_CALIBRATION_CURRENT 3
#endif
#endif /* INC_MOTOR_PROFILES_H_ */
