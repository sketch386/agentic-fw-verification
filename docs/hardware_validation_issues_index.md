# Hardware-validation issues index

Built 2026-09-26. All open until tested, except where Status says otherwise. Statuses updated 2026-10-09 from the bench series in D-FW-2026-10-09-01..20.

| ID | Severity | Status | Title | File |
|---|---|---|---|---|
| HW-001 |  | Not tested (KGR-20260830-01 open) (2026-10-09) | Final motor current-loop rating (KGR-20260830-01) | hardware_validation_issues.md |
| HW-002 |  | Partly tested, board 2 (2026-10-10): OV 25.6/25.4 V, UV warning 21.0/21.2 V, UV latch 300 ms, 500 ms ramp, outputs off, entry refusal and release pass on a real supply (rotor at 20 rad/s), gain 0.9842; OV regen cut under real regen and board 1 pending | Bus over/undervoltage threshold + response action (D-2026-09-10-03) | hardware_validation_issues.md |
| HW-003 |  | Implemented and bench-tested on board 2 (2026-10-21, D-FW-2026-10-21-01): resultant below 0.5 and AS5600 ML reject a calibration (flags 0x80000/0x100000); good accepted, forced and weak-field rejected; board 1 and a second independent failure case untested | Calibration circular-mean resultant-vector-magnitude threshold (SW-012 residual) | hardware_validation_issues.md |
| HW-004 |  | Pass, board 2 (2026-10-09) | Phase order / encoder mechanical-direction sign convention | hardware_validation_issues.md |
| HW-005 |  | Pin side measured on board 2 (2026-10-19, D-FW-2026-10-19-01): U, V and W pairs 1 us dead time, no overlap, 20.0 kHz; gate nodes still not scoped, including the DAMPING release window | STDRIVE101TR dead-time / BreakState review | hardware_validation_issues.md |
| HW-006 |  | Pass, board 2 (Owner captures 2026-10-08; all runs at 20 kHz) | PC13/14/15 pin-domain current/speed limit at real switching frequency | hardware_validation_issues.md |
| HW-007 |  | Pass, board 2 (2026-10-09) | DWT cycle-counter behavior under the real debug probe (SW-005 residual) | hardware_validation_issues.md |
| HW-008 |  | Pass, board 2 (2026-10-09) | Bus-voltage/current-sense ADC interaction after the HAL_ADC_Stop fix (SW-016 residual) | hardware_validation_issues.md |
| HW-009 |  | Pass, board 2 (2026-10-09) | Encoder max-sample-age budget tuning under real main-loop scheduling (SW-018 residual) | hardware_validation_issues.md |
| HW-010 |  | Pass, board 2 (2026-10-05..09) | Current-offset calibration noise, repeatability, and practical acceptance window (SW-021 r | hardware_validation_issues.md |
| HW-011 |  | Pass, board 2 on a real two-node bus (2026-10-10, D-FW-2026-10-10-08): plain 1 Mbps bursts, no loss, one callback per frame; the drain cap of 8 is unreachable (FIFO depth 3) | CAN Rx FIFO drain behavior and RF0N semantics under real burst traffic (SW-022 residual) | hardware_validation_issues.md |
| HW-012 |  | Partly tested (2026-10-10, D-FW-2026-10-10-09): store vs velocity-mode request on a real bus, board 2 (fw 48c3706 + bench hooks, motor 5010 free, 22 V, 0.3 A, board 1 race host), gaps 0/10/25/50/100/200/300/500/1000/2000/5000/30000 us x 15 = 180 trials: never energized during a store, exactly one refused up to 5 ms; 1 trial at 2.0 A over the 1.5 A raw-sample criterion (current-sense noise tail, D-FW-2026-10-10-10; criterion needs Owner decision); mode-first order also 180/180 (D-FW-2026-10-10-11); position and torque both orders 720/720 (2026-10-20, D-FW-2026-10-20-02); current and damping modes and FUNC_FLASH load untested | Flash-op/mode-change race timing under real FDCAN ISR load (SW-024 residual) | hardware_validation_issues.md |
| HW-013 |  | Pass with a finding, board 2 (2026-10-09) | Bus-voltage sample-freshness budget tuning under real TIM1 ISR scheduling (SW-033 residual | hardware_validation_issues.md |
| HW-014 |  | Done, board 2 (2026-10-09) | Control-loop gain retuning after the voltage/duty scale-factor correction (SW-028 residual | hardware_validation_issues.md |
| HW-015 |  | Pass, board 2 (2026-10-09), behaviour changed (2026-10-09) | Position/velocity recovery behavior across a real encoder dropout (SW-029 residual) | hardware_validation_issues.md |
| HW-016 |  | Pass for the escalation path, board 2 (2026-10-09) | Bus-voltage ADC regular-group recovery-failure escalation path (SW-030 residual) | hardware_validation_issues.md |
| HW-017 |  | Pass, boards 1 and 2 (board 2 option bytes re-read 2026-10-09) | nBOOT_SEL first-flash option-byte programming (STM32G431CBU6) | hardware_validation_issues.md |
