"""Bench hook patcher: adds scratch test hooks to a COPY of the firmware (never to the repo).

usage: hookpatch.py <copy>/Core/Src/main.c <copy>/Core/Src/foc_controller.c [<copy>/Core/Src/mode_state_machine.c <copy>/Core/Src/config_store.c [<copy>/Core/Src/as5600.c]]

main.c: CAN frame injection (t_tx_*: lets an SWD script act as the host), encoder poll pause (t_enc_pause_req, ms),
        encoder sample-gap histogram (t_gap_*).
foc_controller.c: peak phase current (t_ipk, reset by writing 0) and a 128-entry x 16-float capture ring
        (t_cap*, freezes 40 ticks after a phase current above t_cap_thr). t_ipk3 = highest phase current held for 3 consecutive
        ticks (write 0 to reset), the rule of the software overcurrent trip.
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


# --- stall-check velocity injection (OB-07, D-FW-2026-11-01-15): only the stall check sees the injected value, the loops keep the real velocity.
# t_vi_period = 0: off. Otherwise per tick: (t_vi_cnt++ % t_vi_period) < t_vi_bad ? t_vi_bad_v : t_vi_good_v (rotor rad/s, divided by the position-controller gear ratio to match the check's unit).
p = sys.argv[2]
s = open(p, newline='').read()
nl = chr(13)+chr(10) if chr(13)+chr(10) in s else chr(10)
k = 'if (demand >= s_stall_fraction * lim && fabsf(s_pc.velocity_measured) * s_pc.gear_ratio < s_stall_speed_rad_s) {'
if k in s and 't_vi_period' not in s:
    s = s.replace(k, '{ extern volatile uint32_t t_vi_period, t_vi_bad, t_vi_cnt; extern volatile float t_vi_bad_v, t_vi_good_v; '
                  'if (t_vi_period) { s_vi_ = (((t_vi_cnt++ % t_vi_period) < t_vi_bad) ? t_vi_bad_v : t_vi_good_v) / s_pc.gear_ratio; } else { s_vi_ = s_pc.velocity_measured; } }' + nl + '      '
                  + k.replace('fabsf(s_pc.velocity_measured)', 'fabsf(s_vi_)'), 1)
    a = 'volatile float t_ipk3 = 0.0f;'
    s = s.replace(a, a + nl + 'volatile uint32_t t_vi_period = 0, t_vi_bad = 0, t_vi_cnt = 0; volatile float t_vi_bad_v = 0.0f, t_vi_good_v = 0.0f; static float s_vi_ = 0.0f;', 1)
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

# --- AS5600 bus-recovery counters (same 5th file, as5600.c): calls, result, failed polls (I2C recovery bug, D-FW-2026-10-21-06) ---
if len(sys.argv) >= 6:
    p = sys.argv[5]
    s = open(p, newline='').read()
    nl = '\r\n' if '\r\n' in s else '\n'
    decl = 'volatile uint32_t t_rec_calls = 0, t_rec_released = 99, t_rec_fail_polls = 0, t_upd_rec_taken = 0;' + nl
    k = 'static uint8_t s_dwt_started = 0U;'
    assert k in s
    s = s.replace(k, decl + k, 1)
    k = '  HAL_I2C_DeInit(hi2c);' + nl + nl + '  __HAL_RCC_GPIOB_CLK_ENABLE();'
    assert k in s, 'recoverBus entry'
    s = s.replace(k, '  t_rec_calls++;' + nl + k, 1)
    k = '  /* Hand the pins back to the peripheral:'
    assert k in s, 'hand back'
    s = s.replace(k, '  t_rec_released = released;' + nl + k, 1)
    k = '    if (dev->fail_count >= AS5600_RECOVERY_FAIL_THRESHOLD &&'
    assert k in s
    s = s.replace(k, '    t_rec_fail_polls++;' + nl + k, 1)
    k = '      (void)AS5600_recoverBus(dev);'
    assert s.count(k) == 1
    s = s.replace(k, '      t_upd_rec_taken++;' + nl + k, 1)
    open(p, 'w', newline='').write(s)

# --- encoder-fault policy input (D-FW-2026-10-24-09, 6th file, motor_hal.c): t_enc_force_policy = N makes the next N polls report an encoder fault to the idle-clear
# policy ONLY (s_encoder.fault, the control path and MotorHAL_isEncoderHealthy() are untouched, so no trip). ---
if len(sys.argv) >= 7:
    p = sys.argv[6]
    s = open(p, newline='').read()
    nl = '\r\n' if '\r\n' in s else '\n'
    k = 'static EncFaultPolicy s_enc_fault_policy;'
    assert k in s, 'policy decl'
    s = s.replace(k, 'volatile uint32_t t_enc_force_policy = 0;' + nl + k, 1)
    k = 'EncFaultPolicy_onPoll(&s_enc_fault_policy, s_encoder.fault,'
    assert s.count(k) == 1, 'policy call'
    s = s.replace(k, 'EncFaultPolicy_onPoll(&s_enc_fault_policy, (uint8_t)(s_encoder.fault || (t_enc_force_policy ? (t_enc_force_policy--, 1U) : 0U)),', 1)
    open(p, 'w', newline='').write(s)

# --- CAN bus-off counter (D-FW-2026-10-24-11, 7th file, can_dispatch.c): t_busoff_cnt counts the passes of CANDispatch_serviceBusOff() that found PSR.BO set ---
if len(sys.argv) >= 8:
    p = sys.argv[7]
    s = open(p, newline='').read()
    nl = '\r\n' if '\r\n' in s else '\n'
    k = 'void CANDispatch_serviceBusOff(void) {'
    assert k in s, 'busoff decl'
    s = s.replace(k, 'volatile uint32_t t_busoff_cnt = 0;' + nl + k, 1)
    k = '    s_error_flags |= CAN_ERROR_TX_FAULT;' + nl + '    CLEAR_BIT(s_hfdcan->Instance->CCCR, FDCAN_CCCR_INIT);'
    assert s.count(k) == 1, 'busoff body'
    s = s.replace(k, '    t_busoff_cnt++;' + nl + k, 1)
    open(p, 'w', newline='').write(s)

# --- control interrupt timing (D-FW-2026-10-24-13, mode_state_machine.c = 3rd file): t_isr_max_cyc, t_isr_n, t_isr_sum_cyc_lo/hi around FocController_tick() in the TIM1 update callback.
# Cycles of the 170 MHz core clock (DWT->CYCCNT), includes any higher-priority interrupt that preempts. Write 0 to each to reset. ---
if len(sys.argv) >= 5:
    p = sys.argv[3]
    s = open(p, newline='').read()
    nl = '\r\n' if '\r\n' in s else '\n'
    k = '  else if (htim->Instance == TIM1) {' + nl + '    FocController_tick();' + nl + '  }'
    assert s.count(k) == 1, 'tick call'
    new = ('  else if (htim->Instance == TIM1) {' + nl +
           '    uint32_t c0_ = DWT->CYCCNT;' + nl +
           '    FocController_tick();' + nl +
           '    { uint32_t d_ = DWT->CYCCNT - c0_; uint32_t o_ = t_isr_sum_cyc_lo; if (d_ > t_isr_max_cyc) t_isr_max_cyc = d_; t_isr_n++; t_isr_sum_cyc_lo += d_; if (t_isr_sum_cyc_lo < o_) t_isr_sum_cyc_hi++; }' + nl +
           '  }')
    s = s.replace(k, new, 1)
    a = 'void HAL_TIM_PeriodElapsedCallback('
    assert s.count(a) == 1, 'callback decl'
    s = s.replace(a, 'volatile uint32_t t_isr_max_cyc = 0, t_isr_n = 0, t_isr_sum_cyc_lo = 0, t_isr_sum_cyc_hi = 0;' + nl + a, 1)
    open(p, 'w', newline='').write(s)

# --- control tick START interval (D-FW-2026-10-24-14, mode_state_machine.c = 3rd file): DWT cycles between consecutive entries of the TIM1 update callback.
# t_tk_min/t_tk_max (cycles), t_tk_n, t_tk_sum_lo/hi; deviation bins from the nominal t_tk_nom (set by the script, default 17000 = 100 us at 170 MHz):
# t_tk_gt2/gt5/gt10/gt20/gt50 count intervals more than 2/5/10/20/50 us away from nominal. Reset: min = 0xFFFFFFFF, everything else 0. ---
if len(sys.argv) >= 5:
    p = sys.argv[3]
    s = open(p, newline='').read()
    nl = '\r\n' if '\r\n' in s else '\n'
    k = '    uint32_t c0_ = DWT->CYCCNT;' + nl
    assert s.count(k) == 1, 'isr hook anchor'
    new = (k +
           '    { static uint32_t pv_ = 0U; uint32_t iv_ = c0_ - pv_; pv_ = c0_;' + nl +
           '      if (iv_ < 100000U && t_tk_n != 0xFFFFFFFFU) {' + nl +
           '        uint32_t o_ = t_tk_sum_lo; if (iv_ < t_tk_min) t_tk_min = iv_; if (iv_ > t_tk_max) t_tk_max = iv_; t_tk_n++; t_tk_sum_lo += iv_; if (t_tk_sum_lo < o_) t_tk_sum_hi++;' + nl +
           '        uint32_t dv_ = (iv_ > t_tk_nom) ? (iv_ - t_tk_nom) : (t_tk_nom - iv_);' + nl +
           '        if (dv_ > 340U) t_tk_gt2++; if (dv_ > 850U) t_tk_gt5++; if (dv_ > 1700U) t_tk_gt10++; if (dv_ > 3400U) t_tk_gt20++; if (dv_ > 8500U) t_tk_gt50++; } }' + nl)
    s = s.replace(k, new, 1)
    a = 'volatile uint32_t t_isr_max_cyc = 0, t_isr_n = 0, t_isr_sum_cyc_lo = 0, t_isr_sum_cyc_hi = 0;'
    assert s.count(a) == 1, 'isr decl'
    s = s.replace(a, a + nl + 'volatile uint32_t t_tk_min = 0xFFFFFFFFU, t_tk_max = 0, t_tk_n = 0, t_tk_sum_lo = 0, t_tk_sum_hi = 0, t_tk_nom = 17000U, t_tk_gt2 = 0, t_tk_gt5 = 0, t_tk_gt10 = 0, t_tk_gt20 = 0, t_tk_gt50 = 0;', 1)
    open(p, 'w', newline='').write(s)

# --- CAN handler timing (D-FW-2026-10-28-03, main.c = 1st file): DWT cycles around CANDispatch_handleRxFrame() per FrameFunction (t_hd_n/sum/max[16]), around each whole
# rxFifoDrain() call (t_dr_n/max/sum_lo, interrupt or main-loop watch), the count of main-loop watch drains (t_wd_n), and around CANDispatch_serviceFlashRequest() (t_fs_n/max). Reset: write 0. ---
if True:
    p = sys.argv[1]
    s = open(p, newline='').read()
    nl = '\r\n' if '\r\n' in s else '\n'
    a = 'volatile uint32_t t_tx_request'
    assert s.count(a) == 1, 'hd decl anchor'
    s = s.replace(a, 'volatile uint32_t t_hd_n[16], t_hd_sum[16], t_hd_max[16];' + nl +
                  'volatile uint32_t t_dr_n = 0, t_dr_max = 0, t_dr_sum = 0, t_wd_n = 0, t_fs_n = 0, t_fs_max = 0;' + nl + a, 1)
    k = '    CANDispatch_handleRxFrame(&rx_frame);'
    assert s.count(k) == 1, 'hd handle anchor'
    s = s.replace(k, '    { uint32_t c0_ = DWT->CYCCNT; CANDispatch_handleRxFrame(&rx_frame); uint32_t d_ = DWT->CYCCNT - c0_; uint32_t f_ = (rx_frame.id >> 7) & 0xFU;' + nl +
                  '      t_hd_n[f_]++; t_hd_sum[f_] += d_; if (d_ > t_hd_max[f_]) t_hd_max[f_] = d_; }', 1)
    k = '  uint32_t fill_at_entry = HAL_FDCAN_GetRxFifoFillLevel(hfdcan, FDCAN_RX_FIFO0);'
    assert s.count(k) == 1, 'hd entry anchor'
    s = s.replace(k, k + nl + '  uint32_t t_dr0_ = DWT->CYCCNT;', 1)
    k = '  CanRxStats_onCallback(&s_rx_stats, fill_at_entry'
    assert s.count(k) == 1, 'hd exit anchor'
    s = s.replace(k, '  { uint32_t d_ = DWT->CYCCNT - t_dr0_; t_dr_n++; t_dr_sum += d_; if (d_ > t_dr_max) t_dr_max = d_; }' + nl + k, 1)
    k = '    rxFifoDrain(&hfdcan1);'
    assert s.count(k) == 1, 'hd watch anchor'
    s = s.replace(k, '    t_wd_n++;' + nl + k, 1)
    k = '    CANDispatch_serviceFlashRequest();'
    assert s.count(k) == 1, 'hd flash anchor'
    s = s.replace(k, '    { uint32_t c0_ = DWT->CYCCNT; CANDispatch_serviceFlashRequest(); uint32_t d_ = DWT->CYCCNT - c0_; if (d_ > 2000U) { t_fs_n++; if (d_ > t_fs_max) t_fs_max = d_; } }', 1)
    open(p, 'w', newline='').write(s)

# --- AS5600 tracker gains as variables (D-FW-2026-10-28-06, as5600.c = 5th file): t_filt_alpha / t_filt_beta, tuned over SWD; only if the source has the tracker ---
if len(sys.argv) >= 6:
    p = sys.argv[5]
    s = open(p, newline='').read()
    nl = '\r\n' if '\r\n' in s else '\n'
    a = '#define AS5600_FILT_ALPHA             0.12f'
    b = '#define AS5600_FILT_BETA              0.008f'
    if a in s and b in s:
        s = s.replace(a, 'volatile float t_filt_alpha = 0.12f;' + nl + 'volatile float t_filt_beta = 0.008f;' + nl + '#define AS5600_FILT_ALPHA             t_filt_alpha', 1)
        s = s.replace(b, '#define AS5600_FILT_BETA              t_filt_beta', 1)
        open(p, 'w', newline='').write(s)

# --- forced I2C poll failures (T-2026-10-28-08, as5600.c = 5th file): t_enc_fail_n > 0 makes the next AS5600_update() RAW_ANGLE reads report HAL_ERROR (one per poll) ---
if len(sys.argv) >= 6:
    p = sys.argv[5]
    s = open(p, newline='').read()
    nl = '\r\n' if '\r\n' in s else '\n'
    a = '  HAL_StatusTypeDef status;' + nl
    k = '                             I2C_MEMADD_SIZE_8BIT, buf, 2, AS5600_I2C_TIMEOUT_MS);' + nl
    if a in s and s.count(k) == 1 and 't_enc_fail_n' not in s:
        s = s.replace(a, a + 'extern volatile uint32_t t_enc_fail_n;' + nl, 1)
        s = s.replace(k, k + '  if (t_enc_fail_n) { t_enc_fail_n--; status = HAL_ERROR; }' + nl, 1)
        s = s.replace('#define AS5600_I2C_TIMEOUT_MS   10U', 'volatile uint32_t t_enc_fail_n = 0;' + nl + '#define AS5600_I2C_TIMEOUT_MS   10U', 1)
        open(p, 'w', newline='').write(s)


# --- frozen encoder angle (T-2026-10-30 P3, as5600.c = 5th file): t_enc_freeze = 0x1000 | angle makes every successful RAW_ANGLE read report that angle (status stays healthy) ---
if len(sys.argv) >= 6:
    p = sys.argv[5]
    s = open(p, newline='').read()
    nl = '\r\n' if '\r\n' in s else '\n'
    k = '  uint16_t raw_angle = (uint16_t)(((uint16_t)buf[0] << 8) | buf[1]) & 0x0FFFU;' + nl
    if k in s and 't_enc_freeze' not in s:
        s = s.replace(k, k + '  { extern volatile uint32_t t_enc_freeze; if (t_enc_freeze) { raw_angle = (uint16_t)(t_enc_freeze & 0x0FFFU); } }' + nl, 1)
        s = s.replace('volatile uint32_t t_enc_fail_n = 0;', 'volatile uint32_t t_enc_fail_n = 0;' + nl + 'volatile uint32_t t_enc_freeze = 0;', 1)
        open(p, 'w', newline='').write(s)

# --- tick offset (T-2026-10-28-13): env HOOK_TICK_OFF=<uint32> makes HAL_GetTick() return uwTick for the first 6 s (boot-time offsets and static initialisers assume a small tick) and uwTick + offset after that (one forward jump at idle), so the 32-bit wrap happens with every consumer's timestamps consistent ---
import os
if os.environ.get('HOOK_TICK_OFF'):
    p = sys.argv[1]
    s = open(p, newline='').read()
    nl = '\r\n' if '\r\n' in s else '\n'
    a = s.index('/* USER CODE BEGIN PV */'); a = s.index('\n', a) + 1
    if 'HAL_GetTick' not in s[a:a + 400]:
        s = s[:a] + 'uint32_t HAL_GetTick(void) { return (uwTick < 6000UL) ? uwTick : (uwTick + ' + os.environ['HOOK_TICK_OFF'] + 'UL); }' + nl + s[a:]
        open(p, 'w', newline='').write(s)
