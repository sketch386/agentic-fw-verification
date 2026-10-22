"""Bench hook patcher: adds scratch test hooks to a COPY of the firmware (never to the repo).

usage: hookpatch.py <copy>/Core/Src/main.c <copy>/Core/Src/foc_controller.c [<copy>/Core/Src/mode_state_machine.c <copy>/Core/Src/config_store.c [<copy>/Core/Src/as5600.c [<copy>/Core/Src/can_dispatch.c]]]

main.c: CAN frame injection (t_tx_*: lets an SWD script act as the host), encoder poll pause (t_enc_pause_req, ms),
        encoder sample-gap histogram (t_gap_*).
foc_controller.c: peak phase current (t_ipk, reset by writing 0) and a 128-entry x 16-float capture ring
        (t_cap*, freezes 40 ticks after a phase current above t_cap_thr). t_ipk3 = highest phase current held for 3 consecutive
        ticks (write 0 to reset), the rule of the software overcurrent trip.
can_dispatch.c (optional, RX-fault trace): every site that sets CAN_ERROR_RX_FAULT records its line number (t_rxf_site, 0x8xxxxxxx = the
        caller's return address for CANDispatch_reportRxFormatFault), the frame being handled (t_rxf_id/size/lo/hi) and the first occurrence
        (t_rxf_first_*), plus t_rxf_count and t_frames_seen.
as5600.c (optional, HW-003): on t_agc_request = 1 the next angle poll also reads the AS5600 AGC and MAGNITUDE registers into
        t_agc and t_mag (t_agc_count++), the field-strength measure of the magnet gap.
mode_state_machine.c, config_store.c (optional, HW-012 race): counters of flash-store requests (t_store_req/ok/
        refused/fail, t_store_energized = energized seen inside a store) and of NMT MODE_VELOCITY requests
        (t_mode_req/enter/refused, t_mode_viol = energized entry while a flash op was in progress).
"""
import sys
# --- injection hook (tx) ---
_p = sys.argv[1]
_s = open(_p, newline='').read()
_nl = '\r\n' if '\r\n' in _s else '\n'
_decl = 'volatile uint32_t t_tx_request = 0, t_tx_id = 0, t_tx_size = 0, t_tx_lo = 0, t_tx_hi = 0, t_tx_count = 0;' + _nl
_a = _s.index('/* USER CODE BEGIN PV */'); _a = _s.index('\n', _a) + 1
_s = _s[:_a] + _decl + _s[_a:]
_k = '    serviceCurrentOffsets();'
_i = _s.index(_k); _j = _s.index('\n', _i) + 1
_hook = ('    if (t_tx_request) { CANDispatch_Frame hf; hf.id = t_tx_id; hf.size = (uint8_t)t_tx_size; '
         'memcpy(&hf.data[0], (const void*)&t_tx_lo, 4); memcpy(&hf.data[4], (const void*)&t_tx_hi, 4); '
         't_tx_request = 0U; CANDispatch_handleRxFrame(&hf); t_tx_count++; }' + _nl)
_s = _s[:_j] + _hook + _s[_j:]
if '#include <string.h>' not in _s:
    _s = _s.replace('#include "main.h"', '#include "main.h"' + _nl + '#include <string.h>', 1)
open(_p, 'w', newline='').write(_s)
# --- remaining hooks (pause, gaps, peak current, capture ring) ---
import sys
p = sys.argv[1]
s = open(p, newline='').read()
nl = '\r\n' if '\r\n' in s else '\n'
decl = ('volatile uint32_t t_gap_max_us = 0, t_gap_gt1 = 0, t_gap_gt15 = 0, t_gap_gt2 = 0, t_gap_gt3 = 0, t_gap_n = 0;' + nl +
        'volatile uint32_t t_enc_pause_req = 0, t_enc_pause_until = 0;' + nl)
s = s.replace('volatile uint32_t t_tx_request', decl + 'volatile uint32_t t_tx_request', 1)
k = '    MotorHAL_pollEncoder();'
assert k in s
new = ('    if (t_enc_pause_req) { t_enc_pause_until = HAL_GetTick() + t_enc_pause_req; t_enc_pause_req = 0U; }' + nl +
       '    if ((int32_t)(HAL_GetTick() - t_enc_pause_until) >= 0) { MotorHAL_pollEncoder(); }' + nl +
       '    { static uint32_t pt = 0; float a_; uint8_t h_; uint32_t t_; MotorHAL_getEncoderSnapshot(&a_, &h_, &t_);' + nl +
       '      if (t_ != pt) { uint32_t g_ = (t_ - pt) / (SystemCoreClock / 1000000U); pt = t_;' + nl +
       '        if (t_gap_n > 0U) { if (g_ > t_gap_max_us) t_gap_max_us = g_;' + nl +
       '          if (g_ > 1000U) t_gap_gt1++; if (g_ > 1500U) t_gap_gt15++; if (g_ > 2000U) t_gap_gt2++; if (g_ > 3000U) t_gap_gt3++; }' + nl +
       '        t_gap_n++; } }')
s = s.replace(k, new, 1)
open(p, 'w', newline='').write(s)
p = sys.argv[2]
s = open(p, newline='').read()
nl = '\r\n' if '\r\n' in s else '\n'
s = s.replace('void FocController_tick(void) {', 'volatile float t_ipk = 0.0f;' + nl + 'void FocController_tick(void) {', 1)
k = '  MotorHAL_getFeedback(&fb);   /* fast path, ISR-safe -- see motor_hal.h */'
assert k in s
s = s.replace(k, k + nl + '  { float m = fabsf(fb.i_a); if (fabsf(fb.i_b) > m) m = fabsf(fb.i_b); if (fabsf(fb.i_c) > m) m = fabsf(fb.i_c); if (m > t_ipk) t_ipk = m; }', 1)
open(p, 'w', newline='').write(s)

# capture ring in foc_controller.c (second pass)
s = open(sys.argv[2], newline='').read()
nl = '\r\n' if '\r\n' in s else '\n'
decl = ('volatile float t_cap[128][16]; volatile uint32_t t_cap_idx = 0, t_cap_frozen = 0, t_cap_post = 0, t_cap_arm = 0; volatile float t_cap_thr = 5.2f;' + nl)
s = s.replace('volatile float t_ipk = 0.0f;', decl + 'volatile float t_ipk = 0.0f;', 1)
k = '  { float m = fabsf(fb.i_a);'
assert k in s
cap = ('  if (t_cap_arm && !t_cap_frozen) { volatile float *e = t_cap[t_cap_idx & 127U];' + nl +
       '    e[0] = fb.i_a; e[1] = fb.i_b; e[2] = fb.i_c; e[3] = s_cc.i_q_measured; e[4] = s_cc.i_d_measured; e[5] = s_cc.v_q_setpoint; e[6] = s_cc.v_d_setpoint; e[7] = (float)s_feedback_coasting; e[8] = fb.theta_e; e[9] = s_pc.velocity_measured; e[10] = s_cc.i_q_target; e[11] = (float)s_pc.velocity_valid; { float ma_; uint8_t mh_; uint32_t mt_; MotorHAL_getEncoderSnapshot(&ma_, &mh_, &mt_); e[12] = ma_; e[13] = (float)(mt_ & 0xFFFFFFU); e[14] = (float)(DWT->CYCCNT & 0xFFFFFFU); e[15] = fb.v_bus; }' + nl +
       '    t_cap_idx++;' + nl +
       '    { float m2 = fabsf(fb.i_a); if (fabsf(fb.i_b) > m2) m2 = fabsf(fb.i_b); if (fabsf(fb.i_c) > m2) m2 = fabsf(fb.i_c);' + nl +
       '      if (m2 > t_cap_thr && t_cap_post == 0U) t_cap_post = 1U; }' + nl +
       '    if (t_cap_post) { if (++t_cap_post > 40U) t_cap_frozen = 1U; } }' + nl)
s = s.replace(k, cap + k, 1)
open(sys.argv[2], 'w', newline='').write(s)

# --- HW-012 race counters (optional 3rd/4th file) ---
if len(sys.argv) >= 5:
    p = sys.argv[3]
    s = open(p, newline='').read()
    nl = '\r\n' if '\r\n' in s else '\n'
    old = ('void CANDispatch_onModeChangeRequested(uint8_t requested_mode) {' + nl +
           '  ModeStateMachine_setMode((MSM_Mode)requested_mode);' + nl + '}')
    assert old in s
    new = ('volatile uint32_t t_mode_req = 0, t_mode_enter = 0, t_mode_refused = 0, t_mode_viol = 0;' + nl +
           'void CANDispatch_onModeChangeRequested(uint8_t requested_mode) {' + nl +
           '  ModeStateMachine_setMode((MSM_Mode)requested_mode);' + nl +
           '  if (requested_mode >= MODE_CURRENT && requested_mode <= MODE_POSITION) {' + nl +
           '    t_mode_req++;' + nl +
           '    if (ModeStateMachine_isEnergized()) { t_mode_enter++; if (s_flash_op_in_progress) { t_mode_viol++; } }' + nl +
           '    else { t_mode_refused++; }' + nl +
           '  }' + nl + '}')
    open(p, 'w', newline='').write(s.replace(old, new, 1))
    p = sys.argv[4]
    s = open(p, newline='').read()
    nl = '\r\n' if '\r\n' in s else '\n'
    old = ('void CANDispatch_onFlashStoreRequested(void) {' + nl +
           '  if (!ModeStateMachine_beginFlashOp()) {' + nl +
           '    ModeStateMachine_setErrorBits(ERROR_FLASH_FAULT);' + nl +
           '    return;' + nl +
           '  }' + nl +
           '  if (ConfigStore_save() != HAL_OK) {' + nl +
           '    ModeStateMachine_setErrorBits(ERROR_FLASH_FAULT);' + nl +
           '  }' + nl +
           '  ModeStateMachine_endFlashOp();' + nl + '}')
    assert old in s
    new = ('volatile uint32_t t_store_req = 0, t_store_ok = 0, t_store_refused = 0, t_store_fail = 0, t_store_energized = 0;' + nl +
           'void CANDispatch_onFlashStoreRequested(void) {' + nl +
           '  t_store_req++;' + nl +
           '  if (!ModeStateMachine_beginFlashOp()) {' + nl +
           '    t_store_refused++;' + nl +
           '    ModeStateMachine_setErrorBits(ERROR_FLASH_FAULT);' + nl +
           '    return;' + nl +
           '  }' + nl +
           '  if (ModeStateMachine_isEnergized()) { t_store_energized++; }' + nl +
           '  if (ConfigStore_save() != HAL_OK) {' + nl +
           '    t_store_fail++;' + nl +
           '    ModeStateMachine_setErrorBits(ERROR_FLASH_FAULT);' + nl +
           '  } else {' + nl +
           '    t_store_ok++;' + nl +
           '  }' + nl +
           '  if (ModeStateMachine_isEnergized()) { t_store_energized++; }' + nl +
           '  ModeStateMachine_endFlashOp();' + nl + '}')
    open(p, 'w', newline='').write(s.replace(old, new, 1))

# --- t_ipk3 (HW-012 follow-up): 3-tick peak = highest level kept for 3 consecutive 10 kHz ticks (the software trip's rule) ---
p = sys.argv[2]
s = open(p, newline='').read()
nl = '\r\n' if '\r\n' in s else '\n'
a = 'volatile float t_ipk = 0.0f;'
assert s.count(a) == 1
s = s.replace(a, 'volatile float t_ipk3 = 0.0f;' + nl + a, 1)
b = 'if (m > t_ipk) t_ipk = m; }'
assert s.count(b) == 1
s = s.replace(b, 'if (m > t_ipk) t_ipk = m;' + nl +
              '    { static float p1_ = 0.0f, p2_ = 0.0f; float m3_ = (m < p1_) ? m : p1_; if (p2_ < m3_) { m3_ = p2_; } '
              'if (m3_ > t_ipk3) t_ipk3 = m3_; p2_ = p1_; p1_ = m; } }', 1)
open(p, 'w', newline='').write(s)

# --- AS5600 AGC / MAGNITUDE read on request (optional 5th file, HW-003) ---
if len(sys.argv) >= 6:
    p = sys.argv[5]
    s = open(p, newline='').read()
    nl = '\r\n' if '\r\n' in s else '\n'
    k = '  /* Commit the whole sample together inside one short PRIMASK critical section (SW-004). */'
    assert k in s
    hook = ('  if (t_agc_request) {' + nl +
            '    uint8_t agcb[3];' + nl +
            '    if (HAL_I2C_Mem_Read(dev->hi2c, AS5600_I2C_ADDR, AS5600_REG_AGC, I2C_MEMADD_SIZE_8BIT, agcb, 3, AS5600_I2C_TIMEOUT_MS) == HAL_OK) {' + nl +
            '      t_agc = agcb[0]; t_mag = ((uint32_t)(agcb[1] & 0x0FU) << 8) | agcb[2]; t_agc_count++;' + nl +
            '    }' + nl +
            '    t_agc_request = 0U;' + nl +
            '  }' + nl)
    s = s.replace(k, hook + k, 1)
    decl = 'volatile uint32_t t_agc_request = 0, t_agc = 0, t_mag = 0, t_agc_count = 0;' + nl
    s = s.replace('#define AS5600_I2C_TIMEOUT_MS   10U', decl + '#define AS5600_I2C_TIMEOUT_MS   10U', 1)
    open(p, 'w', newline='').write(s)

# --- CAN RX-fault trace (optional 6th file, can_dispatch.c): which site set CAN_ERROR_RX_FAULT, and which frame was being handled ---
if len(sys.argv) >= 7:
    p = sys.argv[6]
    s = open(p, newline='').read()
    nl = '\r\n' if '\r\n' in s else '\n'
    n_sites = s.count('s_error_flags |= CAN_ERROR_RX_FAULT;')
    assert n_sites >= 10, n_sites
    s = s.replace('s_error_flags |= CAN_ERROR_RX_FAULT;', 'RXF_SET(__LINE__);')
    decl = ('volatile uint32_t t_rxf_count = 0, t_rxf_site = 0, t_rxf_id = 0, t_rxf_size = 0, t_rxf_lo = 0, t_rxf_hi = 0;' + nl +
            'volatile uint32_t t_rxf_first_site = 0, t_rxf_first_id = 0, t_rxf_first_size = 0, t_rxf_first_lo = 0, t_rxf_first_hi = 0, t_rxf_first_tick = 0;' + nl +
            'volatile uint32_t t_cur_id = 0, t_cur_size = 0, t_cur_lo = 0, t_cur_hi = 0, t_frames_seen = 0;' + nl +
            '#define RXF_SET(site) do { s_error_flags |= CAN_ERROR_RX_FAULT; t_rxf_count++; t_rxf_site = (uint32_t)(site); '
            't_rxf_id = t_cur_id; t_rxf_size = t_cur_size; t_rxf_lo = t_cur_lo; t_rxf_hi = t_cur_hi; '
            'if (t_rxf_count == 1U) { t_rxf_first_site = (uint32_t)(site); t_rxf_first_id = t_cur_id; t_rxf_first_size = t_cur_size; '
            't_rxf_first_lo = t_cur_lo; t_rxf_first_hi = t_cur_hi; t_rxf_first_tick = HAL_GetTick(); } } while (0)' + nl)
    k = 'static volatile uint32_t s_error_flags = 0;'
    assert k in s
    s = s.replace(k, decl + k, 1)
    # record the frame being handled
    k2 = '  uint16_t device_id = (uint16_t)(rx_frame->id & CAN_DISPATCH_DEVICE_ID_MASK);'
    assert k2 in s
    rec = ('  t_frames_seen++; t_cur_id = rx_frame->id; t_cur_size = rx_frame->size; '
           'memcpy((void*)&t_cur_lo, &rx_frame->data[0], 4); memcpy((void*)&t_cur_hi, &rx_frame->data[4], 4);' + nl)
    s = s.replace(k2, rec + k2, 1)
    # reportRxFormatFault is called from main.c: the site is the caller's return address (map with nm / addr2line)
    k3 = 'void CANDispatch_reportRxFormatFault(void) {' + nl + '  RXF_SET(__LINE__);'
    assert k3 in s, 'reportRxFormatFault shape'
    s = s.replace(k3, 'void CANDispatch_reportRxFormatFault(void) {' + nl + '  RXF_SET(0x80000000UL | (uint32_t)__builtin_return_address(0));', 1)
    open(p, 'w', newline='').write(s)
