# Hardware-validation issues index

Built 2026-09-26. All open until tested, except where Status says otherwise.

| ID | Severity | Status | Title | File |
|---|---|---|---|---|
| HW-001 |  | Not tested. | Final motor current-loop rating (KGR-20260830-01) | hardware_validation_issues.md |
| HW-002 |  | Not tested (blocked on the Owner decisio | Bus over/undervoltage threshold + response action (D-2026-09-10-03) | hardware_validation_issues.md |
| HW-003 |  | Not tested. | Calibration circular-mean resultant-vector-magnitude threshold (SW-012 residual) | hardware_validation_issues.md |
| HW-004 |  | Not tested. | Phase order / encoder mechanical-direction sign convention | hardware_validation_issues.md |
| HW-005 |  | Not tested. | STDRIVE101TR dead-time / BreakState review | hardware_validation_issues.md |
| HW-006 |  | Not tested (pre-existing tracked item, r | PC13/14/15 pin-domain current/speed limit at real switching frequency | hardware_validation_issues.md |
| HW-007 |  | Not tested. | DWT cycle-counter behavior under the real debug probe (SW-005 residual) | hardware_validation_issues.md |
| HW-008 |  | Not tested. | Bus-voltage/current-sense ADC interaction after the HAL_ADC_Stop fix (SW-016 residual) | hardware_validation_issues.md |
| HW-009 |  | Not tested. | Encoder max-sample-age budget tuning under real main-loop scheduling (SW-018 residual) | hardware_validation_issues.md |
| HW-010 |  | Not tested. | Current-offset calibration noise, repeatability, and practical acceptance window (SW-021 r | hardware_validation_issues.md |
| HW-011 |  | Not tested. | CAN Rx FIFO drain behavior and RF0N semantics under real burst traffic (SW-022 residual) | hardware_validation_issues.md |
| HW-012 |  | Not tested. | Flash-op/mode-change race timing under real FDCAN ISR load (SW-024 residual) | hardware_validation_issues.md |
| HW-013 |  | Not tested. | Bus-voltage sample-freshness budget tuning under real TIM1 ISR scheduling (SW-033 residual | hardware_validation_issues.md |
| HW-014 |  | Not tested. | Control-loop gain retuning after the voltage/duty scale-factor correction (SW-028 residual | hardware_validation_issues.md |
| HW-015 |  | Not tested. | Position/velocity recovery behavior across a real encoder dropout (SW-029 residual) | hardware_validation_issues.md |
| HW-016 |  | Not tested. | Bus-voltage ADC regular-group recovery-failure escalation path (SW-030 residual) | hardware_validation_issues.md |
| HW-017 |  | Pass, board 1 (Owner 2026-09-28); required per board | nBOOT_SEL first-flash option-byte programming (STM32G431CBU6) | hardware_validation_issues.md |
