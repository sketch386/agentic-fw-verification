# Architecture review (index)
Authoritative sources are not copied here: `CLAUDE.md` (hardware quick reference and limits), `docs/firmware_design_kickoff.md` (static snapshot), `docs/decisions_index.md`.
- MCU STM32G431CBU6; gate driver STDRIVE101TR (6 inputs, TIM1 complementary PWM 20 kHz, 1 us dead time); 3 shunts into OPAMP1-3; AS5600L encoder on I2C1; FDCAN1 Classic CAN 1 Mbps; IWDG 1 s; 6S LiPo bus (19.2-25.2 V).
- Control: FOC current loop in the TIM1 interrupt (tick 94.1 us), velocity/position/torque modes, software overcurrent 7.5 A, overspeed 150 rad/s, bus OV/UV policy, ADC freshness guard, stall trip, two-page config record.
- No hardware overcurrent protection, no thermal limit, no absolute joint position.
- Unresolved (Owner): motor current rating (KGR-20260830-01), gate-node timing (HW-005), stall/hold policy and fail-safe reaction (D-FW-2026-10-30-09), board 1 bus-gain calibration.
- Verification limits: bench rig is board 2, no load, supply about 25.4 V now (22 V for most tests), 1 A limit.
