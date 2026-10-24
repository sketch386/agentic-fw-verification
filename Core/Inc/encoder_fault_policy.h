/*
 * encoder_fault_policy.h
 *
 * When the passive ERROR_ENCODER_FAULT report may be cleared again (D-FW-2026-10-24-08, Owner decision 2026-10-24
 * after D-FW-2026-10-24-07: a cold power-up left the bit latched with a healthy encoder). Header-only and HAL-free so
 * the same code runs in the firmware (motor_hal.c) and in tests/test_pure_logic.c.
 *
 * Rule: the bit is cleared again after ENC_FAULT_CLEAR_POLLS consecutive polls without an encoder fault, but only if
 *   - the bit was raised while the controller was in MODE_DISABLED or MODE_IDLE (a fault seen while energized, in a
 *     calibration or in any other mode stays latched until the next closed-loop session or reset, as before: it is
 *     evidence of a dropout during a run), and
 *   - it was not set by the energized trip to IDLE (foc_controller.c calls EncFaultPolicy_latchTrip() first), and
 *   - the controller is in MODE_DISABLED or MODE_IDLE at the moment of the clear.
 * A clean error word (bit not set) resets the "latched" mark, so every new session starts fresh.
 */
#ifndef INC_ENCODER_FAULT_POLICY_H_
#define INC_ENCODER_FAULT_POLICY_H_

#include <stdint.h>

#define ENC_FAULT_CLEAR_POLLS 100U    /* about 100 ms of clean encoder polls at the main-loop poll rate */

typedef struct {
  uint32_t healthy_polls;   /* consecutive polls without an encoder fault, saturates at ENC_FAULT_CLEAR_POLLS */
  uint32_t latched;         /* 1 = the set bit is evidence (raised outside DISABLED/IDLE, or by a trip): never auto-cleared */
  uint32_t auto_clears;     /* times the bit was cleared by this policy */
} EncFaultPolicy;

typedef enum {
  ENC_FAULT_NONE = 0,
  ENC_FAULT_SET = 1,        /* caller sets ERROR_ENCODER_FAULT */
  ENC_FAULT_CLEAR = 2       /* caller clears ERROR_ENCODER_FAULT */
} EncFaultAction;

static inline void EncFaultPolicy_reset(EncFaultPolicy *p) {
  p->healthy_polls = 0U;
  p->latched = 0U;
  p->auto_clears = 0U;
}

/* Call once per encoder poll, with interrupts masked (it reads the error word and writes the policy state).
 * fault: the encoder's fault flag after this poll. bit_set: ERROR_ENCODER_FAULT is set in the error word now.
 * safe_mode: the controller is in MODE_DISABLED or MODE_IDLE now. */
static inline EncFaultAction EncFaultPolicy_onPoll(EncFaultPolicy *p, uint8_t fault, uint8_t bit_set, uint8_t safe_mode) {
  if (!bit_set) {
    p->latched = 0U;
  }
  if (fault) {
    p->healthy_polls = 0U;
    if (!safe_mode) {
      p->latched = 1U;
    }
    return bit_set ? ENC_FAULT_NONE : ENC_FAULT_SET;
  }
  if (p->healthy_polls < ENC_FAULT_CLEAR_POLLS) {
    p->healthy_polls++;
  }
  if (bit_set && !p->latched && safe_mode && p->healthy_polls >= ENC_FAULT_CLEAR_POLLS) {
    p->auto_clears++;
    return ENC_FAULT_CLEAR;
  }
  return ENC_FAULT_NONE;
}

/* The energized trip to IDLE for a lost encoder: call BEFORE setting the error bit. */
static inline void EncFaultPolicy_latchTrip(EncFaultPolicy *p) {
  p->latched = 1U;
}

#endif /* INC_ENCODER_FAULT_POLICY_H_ */
