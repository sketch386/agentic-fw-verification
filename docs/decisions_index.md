# Decisions index: Decisions: Custom Motor Controller (firmware)

One line per entry, built 2026-09-26. Find the ID here, then read only that entry (search its heading) in the listed file. Status: read the entry. New entries: add a row here and the entry to the current month file.

| ID | Date | Title | File |
|---|---|---|---|
| D-2026-08-30-01 | 2026-08-30 | Project opened; Owner-authorized CKE Phase 2 external access | decisions/2026-08.md |
| D-2026-08-30-02 | 2026-08-30 | Design package received; first Design Review Report completed | decisions/2026-08.md |
| D-2026-08-30-03 | 2026-08-30 | Owner responses to Design Review Report; updated bring-up confidence assessment | decisions/2026-08.md |
| D-2026-08-31-01 | 2026-08-31 | 25-unit procurement pass (Mouser primary, Digi-Key fallback) | decisions/2026-08.md |
| D-2026-08-31-02 | 2026-08-31 | Backup BOM: backorder resolution + cost-reduction pass | decisions/2026-08.md |
| D-2026-08-31-03 | 2026-08-31 | STL220N6F7 confirmed as STL180N6F7 replacement (Owner-sourced) | decisions/2026-08.md |
| D-2026-08-31-04 | 2026-08-31 | AS11P2TLRQ / NLASB3157MTR2G: pinout mismatch found (corrects D-2026-08-31-02) | decisions/2026-08.md |
| D-2026-08-31-05 | 2026-08-31 | AS11P2TLRQ replacement: NLASB3157MTR2G has no small-quantity buy path; NLAS5123MUR2G identified and pinout-che | decisions/2026-08.md |
| D-2026-08-31-06 | 2026-08-31 | AS11P2TLRQ replacement APPROVED and ordered: NLAS5123MUR2G, confirmed with primary datasheets (supersedes the  | decisions/2026-08.md |
| D-2026-08-31-07 | 2026-08-31 | Backup BOM extended to 5-board and 10-board low-volume run pricing | decisions/2026-08.md |
| D-2026-08-31-08 | 2026-08-31 | LPS4018-333MRC (L2) replacement candidate identified: Vishay/Dale IFSC1515AHER330M01 — Owner decision requeste | decisions/2026-08.md |
| D-2026-08-31-09 | 2026-08-31 | LPS4018-333MRC (L2) replacement APPROVED by Owner: Vishay/Dale IFSC1515AHER330M01 | decisions/2026-08.md |
| D-2026-08-31-10 | 2026-08-31 | 10-assembly production carts built (DigiKey + Mouser), not checked out | decisions/2026-08.md |
| D-2026-09-01-01 | 2026-09-01 | GRM155R61E105KA12D (C25) replacement APPROVED and purchased by Owner: Taiyo Yuden MSASU105CB5105MFNA01 | decisions/2026-09.md |
| D-2026-09-01-02 | 2026-09-01 | 10-assembly production order PLACED by Owner (DigiKey + Mouser) | decisions/2026-09.md |
| D-2026-09-01-03 | 2026-09-01 | Owner responses to open-issues review: thermal mitigation, next-rev sourcing plan, LED | decisions/2026-09.md |
| D-2026-09-01-04 | 2026-09-01 | KGR-20260830-04: Owner supplied a layout screenshot of Q2-Q7 thermal via stitching | decisions/2026-09.md |
| D-2026-09-01-05 | 2026-09-01 | KGR-20260830-04: Layer 1 + Layer 5 views confirm via stitching lands on a real inner plane; 1oz/1oz copper not | decisions/2026-09.md |
| D-2026-09-01-06 | 2026-09-01 | Owner purchased STLINK-V3SET (SWD debug/programming probe) | decisions/2026-09.md |
| D-2026-09-01-07 | 2026-09-01 | Firmware port delta analysis: Recoil reference firmware vs. Custom Motor Controller | decisions/2026-09.md |
| D-2026-09-01-08 | 2026-09-01 | Firmware direction changed: clean-sheet rewrite (FOC concept only, not a Recoil port); CAN-termination pin con | decisions/2026-09.md |
| D-2026-09-03-01 | 2026-09-03 | CAN protocol decision: keep BHL's protocol, target NVIDIA Jetson Orin Nano Super | decisions/2026-09.md |
| D-2026-09-03-02 | 2026-09-03 | Owner supplied can.c: confirms Standard ID + Classic CAN, but ID bit-packing formula still not located | decisions/2026-09.md |
| D-2026-09-03-03 | 2026-09-03 | Owner supplied can.h: confirms driver interface/types, no new resolution on ID bit-packing | decisions/2026-09.md |
| D-2026-09-03-04 | 2026-09-03 | main.c re-supplied (identical, already on file); two new findings from its FDCAN register values | decisions/2026-09.md |
| D-2026-09-03-05 | 2026-09-03 | RESOLVED: CAN ID bit-packing formula found — CAN_ID = (FrameFunction << 7) / DeviceID | decisions/2026-09.md |
| D-2026-09-03-06 | 2026-09-03 | Claude Code setup delivered; firmware design phase begins (Embedded Firmware Engineer / Motor Controls Enginee | decisions/2026-09.md |
| D-2026-09-03-07 | 2026-09-03 | Build system chosen: STM32CubeIDE built-in (managed build) | decisions/2026-09.md |
| D-2026-09-04-01 | 2026-09-04 | LAN9252 (EtherCAT PHY) pins mapped in CubeMX, unconfigured/reserved; one real conflict flagged (PA6); found a  | decisions/2026-09.md |
| D-2026-09-04-02 | 2026-09-04 | RESOLVED: toolchain is CMake (supersedes D-2026-09-03-07); PA6/OPAMP2 conflict resolved by Owner; full pin swe | decisions/2026-09.md |
| D-2026-09-05-01 | 2026-09-05 | Reserved-pin sweep completed (LAN9252_RST + six BEMF/STATUS/SWO reservations); OPAMP3 found disabled mid-sweep | decisions/2026-09.md |
| D-2026-09-05-02 | 2026-09-05 | RCC/clock: PG10-NRST and PF0/PF1-HSE reviewed; decision to follow BHL/Recoil's exact clock tree (HSI+PLL, HSE  | decisions/2026-09.md |
| D-2026-09-05-03 | 2026-09-05 | SPI2 (LAN9252) invalid parameters found and fixed against LAN9252 datasheet; clock config regenerated clean | decisions/2026-09.md |
| D-2026-09-05-04 | 2026-09-05 | FDCAN1 bit-timing set to match BHL/Recoil reference; exact 1 Mbps confirmed at 160MHz PCLK1 | decisions/2026-09.md |
| D-2026-09-07-01 | 2026-09-07 | Task handoff: current-sense gain chain analysis and OPAMP PGA settings assigned to Embedded Firmware Engineer  | decisions/2026-09.md |
| D-2026-09-07-02 | 2026-09-07 | Current-sense signal chain corrected: STDRIVE101TR has NO internal current-sense amplifier; real gain stage is | decisions/2026-09.md |
| D-2026-09-07-03 | 2026-09-07 | BHL/Recoil's actual OPAMP1/2/3 init code pulled as reference: confirms PGA mode + bias-connect pattern recomme | decisions/2026-09.md |
| D-2026-09-07-04 | 2026-09-07 | KGR-20260830-01 (motor current rating): Owner-directed estimate produced from BHL motor-characterization docs  | decisions/2026-09.md |
| D-2026-09-07-05 | 2026-09-07 | OPAMP1/2/3 PGA gain recommendation computed: G=16, using the D-2026-09-07-04 current estimate against the D-20 | decisions/2026-09.md |
| D-2026-09-07-06 | 2026-09-07 | OPAMP1/2/3 applied in CubeMX: Mode = "PGA Internally connected_IO0_BIAS", Gain = 16 — closes the D-2026-09-07- | decisions/2026-09.md |
| D-2026-09-07-07 | 2026-09-07 | Code generation confirmed clean after OPAMP1/2/3 PGA change (closes the open item flagged in D-2026-09-07-06) | decisions/2026-09.md |
| D-2026-09-07-08 | 2026-09-07 | KGR-20260830-02 (battery chemistry/cell count): Owner-supplied battery confirmed as 6S1P LiPo; D20 TVS margin  | decisions/2026-09.md |
| D-2026-09-07-09 | 2026-09-07 | FDCAN1 message filters: corrected scope (this is not a CubeMX GUI task) + BHL's actual real filter config pull | decisions/2026-09.md |
| D-2026-09-07-10 | 2026-09-07 | StdFiltersNbr=1 applied in CubeMX, code regenerated clean — closes the CubeMX-side prerequisite from D-2026-09 | decisions/2026-09.md |
| D-2026-09-07-11 | 2026-09-07 | Code review of generated `.c`/`.h` files: current-sense signal path has no ADC consumer; FDCAN1 has no NVIC in | decisions/2026-09.md |
| D-2026-09-07-12 | 2026-09-07 | ADC2 enabled and injected-conversion groups added to ADC1/ADC2, closing the current-sense ADC gap from D-2026- | decisions/2026-09.md |
| D-2026-09-07-13 | 2026-09-07 | Second code review pass finds a real gap: TIM1 has no PWM period/trigger configured, so the new ADC injected-c | decisions/2026-09.md |
| D-2026-09-07-14 | 2026-09-07 | TIM1 reconfigured to match BHL's PWM/trigger scheme exactly, closes D-2026-09-07-13's gap | decisions/2026-09.md |
| D-2026-09-07-15 | 2026-09-07 | CAN dispatch architecture (Section 5 Item 5), Part 1/5: hardware filter stays accept-all; all device-ID/broadc | decisions/2026-09.md |
| D-2026-09-07-16 | 2026-09-07 | CAN dispatch architecture (Section 5 Item 5), Part 2/5: SDO read/write kept protocol-compatible with BHL, but  | decisions/2026-09.md |
| D-2026-09-07-17 | 2026-09-07 | CAN dispatch architecture (Section 5 Item 5), Part 3/5: unrecognized FrameFunction values will set the same er | decisions/2026-09.md |
| D-2026-09-07-18 | 2026-09-07 | CAN dispatch architecture (Section 5 Item 5), Part 4/5: dispatch stays in the FDCAN ISR for everything except  | decisions/2026-09.md |
| D-2026-09-07-19 | 2026-09-07 | CAN dispatch architecture (Section 5 Item 5), Part 5/5 (final): current-sense tie-in requires no new protocol  | decisions/2026-09.md |
| D-2026-09-07-20 | 2026-09-07 | RM0440 (Owner-supplied) confirms the Part 4 flash-stall concern with primary-source certainty; STM32G431.pdf's | decisions/2026-09.md |
| D-2026-09-07-21 | 2026-09-07 | Section 5 Item 3 (bus-voltage divider ratio) closed: R68=169k/R76=18k independently re-verified directly again | decisions/2026-09.md |
| D-2026-09-07-22 | 2026-09-07 | : Overnight CAN-dispatch/current-sense draft — syntax-check-only verification, not integration-tested | decisions/2026-09.md |
| D-2026-09-10-01 | 2026-09-10 | : Item 4 sub-decision 1 (watchdog timeout) — adopt BHL's actual mechanism (Option A), more precisely character | decisions/2026-09.md |
| D-2026-09-10-02 | 2026-09-10 | : Item 4 sub-decision 3 (active fault reporting) — stays passive; reserved FrameFunction placeholder added at  | decisions/2026-09.md |
| D-2026-09-10-03 | 2026-09-10 | : Item 4 sub-decision 2 (bus over/undervoltage response) — genuinely still open, no BHL pattern exists to adop | decisions/2026-09.md |
| D-2026-09-10-05 | 2026-09-10 | : CAN dispatch / current-sense drafts integrated into Core/Src, Core/Inc; PWM output stage (motor_hal.c) and A | decisions/2026-09.md |
| D-2026-09-10-06 | 2026-09-10 | : Mode/ErrorCode enum values and the mode state machine's transition logic adopted from BHL's `motor_controlle | decisions/2026-09.md |
| D-2026-09-10-07 | 2026-09-10 | : Persistent config storage (flash page 63) implemented; linker script updated to reserve that page | decisions/2026-09.md |
| D-2026-09-10-08 | 2026-09-10 | : FOC control loop implemented (Clarke/Park, current PI, position/velocity cascade, SVPWM) -- new `foc_math`/` | decisions/2026-09.md |
| D-2026-09-10-09 | 2026-09-10 | : pole-pairs default changed to 14 (sourced-but-unconfirmed), citing BHL's MAD M6C12 150KV motor profile | decisions/2026-09.md |
| D-2026-09-10-10 | 2026-09-10 | : TIM1 10kHz ISR infrastructure wired up (NVIC enable, update-interrupt start, ADC injected-conversion start)  | decisions/2026-09.md |
| D-2026-09-10-11 | 2026-09-10 | : `motor_hal.c`/`.h` edited -- encoder I2C decoupled from the 10kHz ISR path (real interface-fit problem, not  | decisions/2026-09.md |
| D-2026-09-10-12 | 2026-09-10 | : Flux-angle/pole-pair calibration sequence implemented -- adapted from BHL's open-loop-ramp + forward/backwar | decisions/2026-09.md |
| D-2026-09-10-13 | 2026-09-10 | : STDRIVE101TR dead time -- ESCALATED, not fixed (genuine "no BHL/datasheet answer to adopt" case) | decisions/2026-09.md |
| D-2026-09-11-01 | 2026-09-11 | : STDRIVE101TR dead time -- de-escalated: real timing data exists, was just never opened (PDF datasheets, not  | decisions/2026-09.md |
| D-FW-2026-09-11-01 | 2026-09-11 | Pre-commit hook added for decisions.md ID format; firmware_design_kickoff.md re-copied from library | decisions/2026-09.md |
| D-FW-2026-09-11-02 | 2026-09-11 | Code-review finding #2/5 fixed: `runCalibrationSequence()` now re-checks mode mid-sweep and refuses to persist | decisions/2026-09.md |
| D-FW-2026-09-11-03 | 2026-09-11 | Code-review finding #3/5 fixed: decimated position/velocity loop now uses real elapsed time between encoder sa | decisions/2026-09.md |
| D-FW-2026-09-11-04 | 2026-09-11 | Code-review finding #4/5 fixed: anti-windup gate now checks output-saturation direction, not integrator sign,  | decisions/2026-09.md |
| D-FW-2026-09-11-05 | 2026-09-11 | Code-review finding #5/5 fixed: voltage-override debug modes now clamp to the same v_bus/sqrt(3) magnitude cei | decisions/2026-09.md |
| D-FW-2026-09-11-06 | 2026-09-11 | Code-review finding #1/5 fixed: `BDTR.DeadTime = 32` (~200ns) now written into `main.c`'s `MX_TIM1_Init()`; CK | decisions/2026-09.md |
| D-FW-2026-09-11-07 | 2026-09-11 | `/code-review medium` follow-up pass on the just-committed fix set: 2 findings fixed (encoder-timestamp-on-fai | decisions/2026-09.md |
| D-FW-2026-09-11-08 | 2026-09-11 | `/code-review high` follow-up pass on D-FW-2026-09-11-07: 2 more findings fixed (partial-failure gap in `AS560 | decisions/2026-09.md |
| D-FW-2026-09-11-09 | 2026-09-11 | `/code-review xhigh` follow-up pass on D-FW-2026-09-11-08: `ERROR_ENCODER_FAULT` wired (passive report only);  | decisions/2026-09.md |
| D-FW-2026-09-11-10 | 2026-09-11 | `/code-review xhigh` (Phase-3 multi-agent sweep) follow-up on D-FW-2026-09-11-09: 2 of 15 findings fixed (both | decisions/2026-09.md |
| D-FW-2026-09-11-11 | 2026-09-11 | Continuing D-FW-2026-09-11-10's deferred `/code-review xhigh` list: 3 more findings fixed (mode-transition PWM | decisions/2026-09.md |
| D-FW-2026-09-11-12 | 2026-09-11 | Completing the `/code-review xhigh` list: findings 6-15 fixed, all 15 of the original 15 now closed (3 lower-p | decisions/2026-09.md |
| D-FW-2026-09-11-13 | 2026-09-11 | The 3 lower-priority `/code-review xhigh` items (never detailed by the original review) investigated and fixed | decisions/2026-09.md |
| D-FW-2026-09-11-14 | 2026-09-11 | `s_encoder` (`AS5600_HandleTypeDef`) qualified `volatile`, closing the one known remaining gap from the `/code | decisions/2026-09.md |
| D-FW-2026-09-11-15 | 2026-09-11 | Independent read-only verification of a 16-finding firmware review, then fixing the 10 findings that need neit | decisions/2026-09.md |
| D-FW-2026-09-12-01 | 2026-09-12 | Second independent verification pass (11 candidate-finding categories, Owner-supplied checklist), fixing 6 con | decisions/2026-09.md |
| D-FW-2026-09-12-02 | 2026-09-12 | Fixed live bit collision between CAN_ERROR_RX_FAULT/TX_FAULT and ERROR_GENERAL/ERROR_ESTOP in the unified PARA | decisions/2026-09.md |
| D-FW-2026-09-12-03 | 2026-09-12 | Third independent verification pass (14-item Owner checklist, SW-001..SW-014), fixing 10 confirmed-unresolved  | decisions/2026-09.md |
| D-FW-2026-09-12-04 | 2026-09-12 | Fourth independent verification pass (findings A-I + a new HAL_ADC_Stop defect found mid-pass), fixing 10 conf | decisions/2026-09.md |
| D-FW-2026-09-12-05 | 2026-09-12 | Fifth independent verification pass (findings 1-8, post commit `2040f10`), fixing all 8 confirmed defects; one | decisions/2026-09.md |
| D-FW-2026-09-12-06 | 2026-09-12 | Follow-up fix: `MODE_DAMPING` bypassed the SW-024 flash-operation inhibit | decisions/2026-09.md |
| D-FW-2026-09-12-07 | 2026-09-12 | Follow-up fix: calibration's own flash save never acquired the SW-024 flash-op reservation | decisions/2026-09.md |
| D-FW-2026-09-12-08 | 2026-09-12 | Follow-up fix: bus-voltage freshness reaccepted a frozen reading after DWT counter wrap | decisions/2026-09.md |
| D-FW-2026-09-12-09 | 2026-09-12 | Follow-up fix: calibration used unchecked/unrefreshed bus voltage at startup and throughout its sweep | decisions/2026-09.md |
| D-FW-2026-09-12-10 | 2026-09-12 | Follow-up fix: encoder recovery still computed elapsed time across an arbitrarily long dropout | decisions/2026-09.md |
| D-FW-2026-09-12-11 | 2026-09-12 | Follow-up fix: ADC recovery failure distinguished internally but never retained/exposed | decisions/2026-09.md |
| D-FW-2026-09-12-12 | 2026-09-12 | Follow-up fix: calibration could reserve flash after a different calibration session re-enabled PWM | decisions/2026-09.md |
| D-FW-2026-09-12-13 | 2026-09-12 | Follow-up fix: controller resets ran after the flash inhibit was released, racing the 10kHz control ISR | decisions/2026-09.md |
| D-FW-2026-09-12-14 | 2026-09-12 | Follow-up fix: calibration held energized, unmonitored 100-500 ms settling intervals | decisions/2026-09.md |
| D-FW-2026-09-12-15 | 2026-09-12 | Follow-up fix: encoder recovery avoided the false delta but resumed control using stale velocity and integrato | decisions/2026-09.md |
| D-FW-2026-09-12-16 | 2026-09-12 | Follow-up fix: ADC recovery-failure history was overwritten by the next start failure | decisions/2026-09.md |
| D-FW-2026-09-12-17 | 2026-09-12 | Follow-up fix: normal repeated encoder samples interrupted position/velocity output | decisions/2026-09.md |
| D-FW-2026-09-12-18 | 2026-09-12 | Follow-up fix: encoder loss did not immediately invalidate the velocity-ready flag | decisions/2026-09.md |
| D-FW-2026-09-12-19 | 2026-09-12 | Follow-up fix: a failed pre-sweep settling check could still start the forward calibration sweep | decisions/2026-09.md |
| D-FW-2026-09-12-20 | 2026-09-12 | Follow-up fix: superseded calibration could still change the replacement session's outputs (previously reporte | decisions/2026-09.md |
| D-FW-2026-09-13-01 | 2026-09-13 | Follow-up fix: rejected calibration completion could leave the temporary zero flux offset active (previously r | decisions/2026-09.md |
| D-FW-2026-09-13-02 | 2026-09-13 | Fix: controller voltage limit did not account for the final duty clamp (newly identified, pre-existing) | decisions/2026-09.md |
| D-FW-2026-09-13-03 | 2026-09-13 | Fix: replacement calibration inherited temporary parameters from the cancelled attempt (previously reported, s | decisions/2026-09.md |
| D-FW-2026-09-13-04 | 2026-09-13 | Fix: closed-loop operation could begin before cancelled calibration restored parameters | decisions/2026-09.md |
| D-FW-2026-09-13-05 | 2026-09-13 | Fix: failed calibration could still force a replacement session into IDLE (already acknowledged, now closed) | decisions/2026-09.md |
| D-FW-2026-09-13-06 | 2026-09-13 | Fix: the corrected voltage limit still did not protect raw ABC override from clipping | decisions/2026-09.md |
| D-FW-2026-09-13-07 | 2026-09-13 | Fix: a cancelled calibration could begin overriding parameters after another mode had started | decisions/2026-09.md |
| D-FW-2026-09-13-08 | 2026-09-13 | Fix: an obsolete calibration could still write non-neutral duty into its replacement session | decisions/2026-09.md |
| D-FW-2026-09-28-01 | 2026-09-28 | Library-owned open_gaps.md sections (procurement, BOM, AS11P2TLRQ, L2, next-rev plan) replaced with cross-refs to library | decisions/2026-09.md |
| D-FW-2026-09-28-02 | 2026-09-28 | Finish open_gaps.md de-dup: 6 library-owned sections to cross-refs, FDCAN/SPI2 kept as fw-owned, OV/UV D20 line, HW-017 nBOOT_SEL, hooksPath | decisions/2026-09.md |
| D-FW-2026-09-28-03 | 2026-09-28 | HW-017 Pass on board 1 (per-board step); open_gaps.md 21 open sections condensed to summaries, full text archived | decisions/2026-09.md |
| D-FW-2026-09-28-04 | 2026-09-28 | Six open_gaps.md sections closed on existing evidence (FDCAN filter/NVIC, gain handoff, SW-033, design-phase index, FOC code review) | decisions/2026-09.md |
| D-FW-2026-09-28-05 | 2026-09-28 | Correction: D-2026-09-10-04 not missing from fw log (library-owned, resolved 2026-09-11); corrects D-FW-2026-09-28-03 | decisions/2026-09.md |
| D-FW-2026-09-28-06 | 2026-09-28 | open_gaps.md short cross-ref format; tombstones moved to open_gaps_tombstones.md (library D-KB-2026-09-28-11) | decisions/2026-09.md |
| D-FW-2026-09-29-01 | 2026-09-29 | PB6/STATUS LED implemented (board-1 confirmed active-high); HAL_Delay "stuck" root cause was boot source, not SysTick | decisions/2026-09.md |
| D-FW-2026-10-01-01 | 2026-10-01 | Boards 1/2 bring-up: clock/I2C/ADC verified; two-board CAN SDO loop works with both ends terminated; CAN_TERM (PC14) high = terminated | decisions/2026-10.md |
| D-FW-2026-10-09-01 | 2026-10-09 | Dead time 200 ns -> 1 us (DTG 0x90, also TIM1.DeadTime=144 in the .ioc): 200 ns shoots through on board 2 | decisions/2026-10.md |
| D-FW-2026-10-09-02 | 2026-10-09 | CURRENT_SENSE_SIGN = -1: with +1 the current loop ran away; confirmed by a static V/I cross-check | decisions/2026-10.md |
| D-FW-2026-10-09-03 | 2026-10-09 | Kt = 0.082 Nm/A and flux linkage 3.895 mWb measured on the MAD 5010; position controller default replaced (was BHL 0.08958); interface stays rotor-side | decisions/2026-10.md |
| D-FW-2026-10-09-04 | 2026-10-09 | Rotor-side inertia 6.1e-5 kg m^2 and friction 0.012 Nm identified from constant-current acceleration runs; used to retune the velocity loop | decisions/2026-10.md |
| D-FW-2026-10-09-05 | 2026-10-09 | AS5600 polled at about 2 kHz (STATUS every 8th poll); angle extrapolated with a measured 1.6 ms lead and a 4-interval slope | decisions/2026-10.md |
| D-FW-2026-10-09-06 | 2026-10-09 | AS5600_recoverBus(): frees a stuck I2C bus without a power cycle; tested 40/40 random resets and SCL held low 30/300 ms | decisions/2026-10.md |
| D-FW-2026-10-09-07 | 2026-10-09 | Velocity = total angle step over total time of the last 4 samples; steps are wrap-corrected, fixing a float-resolution failure after about 100 h of rotation | decisions/2026-10.md |
| D-FW-2026-10-09-08 | 2026-10-09 | Velocity PI 0.006 / 0.03 Nm per rad/s from the identified inertia, friction feedforward 0.02 Nm, position kp 10; step responses measured | decisions/2026-10.md |
| D-FW-2026-10-09-09 | 2026-10-09 | velocity_accel_limit (default 100 rad/s^2 at the rotor): velocity setpoint slew-limited in velocity and position modes | decisions/2026-10.md |
| D-FW-2026-10-09-10 | 2026-10-09 | Per-phase dead-time voltage compensation (0.0065 x v_bus, smooth sign over +/-0.3 A) from the measured static V/I curve | decisions/2026-10.md |
| D-FW-2026-10-09-11 | 2026-10-09 | Stale encoder (0.3 ms) or stale bus reading (10 ms) in a closed-loop mode now coasts and trips to IDLE instead of driving neutral duty | decisions/2026-10.md |
| D-FW-2026-10-09-12 | 2026-10-09 | SW overcurrent trip: any phase above 7.5 A (1.5 x 5 A placeholder) for 3 ticks disables the outputs; board has no hardware OC protection | decisions/2026-10.md |
| D-FW-2026-10-09-13 | 2026-10-09 | Overspeed trip (default 150 rad/s at the rotor, 2 ms): coast, MODE_IDLE, ERROR_OVER_SPEED 0x10000 | decisions/2026-10.md |
| D-FW-2026-10-09-14 | 2026-10-09 | Bus-window trip mechanism (thresholds 0) - SUPERSEDED by D-FW-2026-10-09-21 | decisions/2026-10.md |
| D-FW-2026-10-09-15 | 2026-10-09 | MODE_DAMPING: short-circuit brake only below 10 rad/s, coast above 15: the old brake drew 6.7 A at 40 rad/s | decisions/2026-10.md |
| D-FW-2026-10-09-16 | 2026-10-09 | FUNC_RECEIVE_PDO_2/3 implemented ([pos, vel] and [pos, torque] floats, replies with measured values, non-finite rejected); PDO_4 no-op | decisions/2026-10.md |
| D-FW-2026-10-09-17 | 2026-10-09 | PARAM_MODE (0x010), PARAM_MOTOR_POLE_PAIRS (0x104), PARAM_ENCODER_FLUX_OFFSET (0x13C) readable over SDO | decisions/2026-10.md |
| D-FW-2026-10-09-18 | 2026-10-09 | Mode-state-machine and CAN error words clear when the host successfully re-enters a closed-loop mode (previously never cleared after boot) | decisions/2026-10.md |
| D-FW-2026-10-09-19 | 2026-10-09 | Test record: soak 305 s, regression, CAN fuzz 105,600 frames, ISR timing 35 us, stack 1.3 KB, flash round trip, catch-a-spinning-rotor, low speed | decisions/2026-10.md |
| D-FW-2026-10-09-20 | 2026-10-09 | Corrections: the 3 to 5 A closed-loop 'spikes' were controller behaviour, not ADC glitches; a stale-object build artifact; earlier speed ceilings superseded | decisions/2026-10.md |
| D-FW-2026-10-09-21 | 2026-10-09 | Bus OV/UV policy to library D-KB-2026-10-02-02: OV 25.6/25.4 V regen cut, UV 21.0 V warn / 20.0 V latched fault, per-board bus gain (SDO 0x200); tested with an emulated bus input | decisions/2026-10.md |
| D-FW-2026-10-09-22 | 2026-10-09 | Current-sense offsets measured automatically while idle (before: only in the 4 s rotating calibration); host path NMT IDLE -> VELOCITY -> PDO_2 -> watchdog verified end to end without hook code | decisions/2026-10.md |
| D-FW-2026-10-09-23 | 2026-10-09 | Test record: host-path soak 480 s / 146k frames / 15 mode changes with no drops; 10 reset-while-spinning cycles all recovered | decisions/2026-10.md |
| D-FW-2026-10-09-24 | 2026-10-09 | Test record: control interrupt max 46 us (of 100 us) under about 1,750 random CAN frames per second, same as unloaded | decisions/2026-10.md |
| D-FW-2026-10-09-25 | 2026-10-09 | Test record: position mode via PDO_2 120 s (mean error 0.03 rad, no drops); watchdog 999 ms in position mode, host recovery OK | decisions/2026-10.md |
| D-FW-2026-10-09-26 | 2026-10-09 | Fault handlers now clear TIM1 MOE; independent watchdog (1 s) resets a dead control loop; tested incl. rotating calibration | decisions/2026-10.md |
| D-FW-2026-10-09-27 | 2026-10-09 | Test record: 6,900 random mode requests + 118 flash store requests through the host path, no hang, no uncommanded output, clean boot after | decisions/2026-10.md |
| D-FW-2026-10-09-28 | 2026-10-09 | Test record: 28 min host-path soak, 511k frames, 57 mode changes, no drops, watchdog active | decisions/2026-10.md |
| D-FW-2026-10-09-29 | 2026-10-09 | CAN bus-off recovery added (main loop clears CCCR.INIT); recovery itself untested, regression clean | decisions/2026-10.md |
| D-FW-2026-10-09-30 | 2026-10-09 | Test record: torn/blank/zeroed/CRC-bad stored config all boot to safe defaults; original restored | decisions/2026-10.md |
| D-FW-2026-10-09-31 | 2026-10-09 | Record: shipped velocity limit is 20 rad/s rotor side; soak builds ran 300; Owner must give max joint speed | decisions/2026-10.md |
| D-FW-2026-10-09-32 | 2026-10-09 | Record: max speed held 120 rad/s, trips at 130; max current 4.9 A delivered; encoder jitter limits clean speed to ~100 rad/s; 400 kHz I2C no help; PDO_3 test-ID correction | decisions/2026-10.md |
| D-FW-2026-10-09-33 | 2026-10-09 | Velocity limit set to 100 rad/s rotor side (Owner); live run +/-100 rad/s, 956 rpm, no errors | decisions/2026-10.md |
| D-FW-2026-10-09-34 | 2026-10-09 | Position mode: braking-aware velocity demand; 15 rad step overshot 6.3 rad, now 0.001 rad | decisions/2026-10.md |
| D-FW-2026-10-09-35 | 2026-10-09 | Torque mode: speed limiter holds 100 rad/s instead of overspeed trip when load disappears | decisions/2026-10.md |
| D-FW-2026-10-09-36 | 2026-10-09 | Encoder sample gaps: coast on a stale sample (3 ms) instead of stale-angle commutation; gaps 2-9 ms now ride through at 50/90 rad/s; fault flag needs 8 failed reads | decisions/2026-10.md |
| D-FW-2026-10-09-37 | 2026-10-09 | Soak 95 rad/s with random 1-8 ms encoder pauses: 25 min, 0 drops, peaks to 7.58 A; resume enabled one tick after duty write | decisions/2026-10.md |
| D-FW-2026-10-10-01 | 2026-10-10 | Bus gain calibrated on board 2: 0.9842 (DMM 21.99 V / 22.344 V), written and stored over SWD, persisted across a power cycle; error vs DMM +0.002 to +0.021 V from 19.8 to 25.8 V | decisions/2026-10.md |
| D-FW-2026-10-10-02 | 2026-10-10 | Real-supply sweep of bus OV/UV on board 2 with PWM off: OV 25.6/25.4 V and UV warning 21.0/21.2 V match the DMM to 0.01 V; latch/ramp/entry refusal not reachable with the bridge off | decisions/2026-10.md |
| D-FW-2026-10-10-03 | 2026-10-10 | Records: CLAUDE.md overcurrent/limits lines follow library D-KB-2026-10-10-07/-08; HW-002 and open_gaps catch-up | decisions/2026-10.md |
| D-FW-2026-10-10-04 | 2026-10-10 | UV fault on board 2 with the rotor at 20 rad/s on a real supply: warning 21.0 V, latch 0.3 s below 20.0 V, 500 ms ramp, outputs off, entry refused while latched, released above 21.0 V; peak 1.47 A | decisions/2026-10.md |
| D-FW-2026-10-10-05 | 2026-10-10 | Host interface in output-shaft units: signed gear_ratio stored (SDO 0x01C), scaling at the host boundary only, board 2 left at 15; watchdog-phase-at-entry finding | decisions/2026-10.md |
| D-FW-2026-10-10-06 | 2026-10-10 | CAN_TERM: default off, stored flag (ext_flags bit 0) applied at boot, SDO 0x208 settable; tested on board 2; gear setter flag-bit bug fixed | decisions/2026-10.md |
| D-FW-2026-10-10-07 | 2026-10-10 | CAN Rx drain counters (SDO 0x20C..0x230) in every image, CAN burst host build option (PDO_4 test frames, sequence-gap tracking), loopback check on board 2: 8,000/8,000 frames, 1 per callback, no cap hits | decisions/2026-10.md |
| D-FW-2026-10-10-08 | 2026-10-10 | Two-node CAN burst test (board 1 host, board 2 target): plain 1 Mbps bursts no loss, drain cap unreachable (FIFO depth 3), flash store drops about 182 frames (20 ms); HW-011 passes on a real bus | decisions/2026-10.md |
| D-FW-2026-10-10-09 | 2026-10-10 | HW-012 race on a real two-node bus (new CAN_RACE_HOST image, 12 gaps x 15 = 180 trials): store and energized mode entry never overlapped, exactly one refused up to 5 ms gap; 1 trial 2.0 A peak over the 1.5 A criterion (Partly tested) | decisions/2026-10.md |
| D-FW-2026-10-10-10 | 2026-10-11 | The 2.0 A peak at velocity-mode entry (HW-012 trial 176) is the current-sense noise tail: PWM off already peaks 0.44 to 0.47 A over 5 s, 402 injected entries peaked at most 1.15 A; raw single-sample criterion not usable below about 2.5 A (Owner to confirm a 3-tick rule) | decisions/2026-10.md |
| D-FW-2026-10-10-11 | 2026-10-11 | HW-012 race, mode request first then store, 12 gaps x 15 = 180 trials (CAN_RACE_MODE_FIRST bench option, t_ipk3 3-tick peak): store always refused (FLASH_FAULT), never energized during a flash op, 180/180; 3-tick peak max 0.41 A | decisions/2026-10.md |
| D-FW-2026-10-19-01 | 2026-10-19 | Test 2 TIM1 pin scope, board 2: U, V and W pairs pass (20.0 kHz, 1 us dead time, no overlap); watchdog trip is DAMPING with the low sides held on, entered through a 12.7 us release window (finding, datasheet interlock mitigates, gate nodes unscoped, no firmware change) | decisions/2026-10.md |
| D-FW-2026-10-19-02 | 2026-10-19 | Test 3 rails, board 2 idle: bus reading within 0.1% of the DMM at 20.5/22/25 V, 3V3 3.283 V steady; Owner marks the 3V3 noise good (probe/setup) and Test 3 complete; energized 3V3 not measured | decisions/2026-10.md |
| D-FW-2026-10-20-01 | 2026-10-20 | Test 4 Part A, CAN between boards 1 and 2: differential 2.14 V dominant, about 0 V idle, 1 us bit time, 14000/14000 frames and 0 gaps (362192 later, 0 gaps); single-ended probes show 1.6 V common-mode noise; CANH-CANL measured 61 ohm by the Owner with both boards powered (two 120 ohm in parallel); board 1 now on the burst host image | decisions/2026-10.md |
| D-FW-2026-10-20-02 | 2026-10-20 | HW-012 race in position and torque modes, both orders, board 1 race sweep host to board 2: 720/720 trials, never energized during a store, exactly one request refused in every overlapping trial; 3-tick peak max 0.44 A; HW-012 covered for velocity, position, torque | decisions/2026-10.md |
| D-FW-2026-10-21-01 | 2026-10-21 | HW-003 calibration quality checks: resultant below 0.5 and AS5600 ML flag reject a calibration (error flags 0x80000 / 0x100000, nothing stored), SDO 0x234/0x238/0x23C; bench-tested on board 2 (good accepted, forced and weak-field rejected); data for the 0.5 threshold | decisions/2026-10.md |
| D-FW-2026-10-21-02 | 2026-10-21 | Owner omits the energized 3V3 test (Test 3 Part B) and Test 1 on board 1, bench series closed, goal is finding and fixing firmware bugs; board 2 restored to the plain image with the calibration checks (71632 B verified, config page unchanged) | decisions/2026-10.md |
| D-FW-2026-10-21-03 | 2026-10-21 | ERROR_CAN_RX_FAULT (0x400) on board 2 was caused by OpenOCD verify_image on a running target clobbering s_bus_gain_param at 0x2000002c (rejected as a bad host write), not by the CAN path; reproduced, halted verify does not trigger it; bench procedure fixed, no firmware defect; permanent reason code over SDO added to the backlog (Owner) | decisions/2026-10.md |
| D-FW-2026-10-21-04 | 2026-10-21 | RX-fault reason code, count and frame readable over SDO 0x240/0x244/0x248 (18 reasons, cleared by the 0x230 reset); bench-tested on board 2 without motion, 17/17 injected cases PASS; reasons 13 and 14 (Rx callback) code-read only; plain image 72024 B restored | decisions/2026-10.md |
| D-FW-2026-10-21-05 | 2026-10-21 | Watchdog phase at closed-loop entry: first window was 72 to 999 ms (old), 998 to 1004 ms with the one-block fix (merged 6676487); 16 trials each on board 2 | decisions/2026-10.md |
| D-FW-2026-10-21-06 | 2026-10-21 | BUG fixed and merged (4869bef): after a reset the AS5600 can hold SDA low and AS5600_recoverBus() stopped clocking mid-byte so the slave kept holding it (closed-loop entry refused NOT_READY); reproduced on demand, old code fails 4 of 6 valid positions, fix passes all, resume and reset modes; merged plain build 72052 B on board 2 | decisions/2026-10.md |
| D-FW-2026-10-24-01 | 2026-10-24 | T-2026-10-24-01 baseline smoke, board 2, plain master 72168 B: config page identical to backup, error 0, RX-fault 0, STATUS 0x67, firmware bus value vs DMM at 20/22/25 V within 0.1% except one 25 V read +0.16% (Owner: pass); SDO smoke not done (board 1 off) | decisions/2026-10.md |
| D-FW-2026-10-24-02 | 2026-10-24 | T-2026-10-24-02 energized watchdog phase on merged master, 16 trials: 15 in 998-1004 ms, trial 0 at 1008 ms (finding, not rerun), all mode 0x02 error 0x40, peak 0.29-0.47 A; plain image restored, config page identical | decisions/2026-10.md |
| D-FW-2026-10-24-03 | 2026-10-24 | Records: Owner's closure of HW-003 testing (2026-10-23) filed, open_gaps encoder-gap bullet corrected, test index updated | decisions/2026-10.md |
| D-FW-2026-10-24-04 | 2026-10-24 | T-2026-10-24-04 repeat of the energized watchdog phase on merged master (50 trials, 33 after a flash reset and 17 without): all in 998-1001 ms, the 1008 ms outlier of -02 did not recur; poll period measured 0.9-1.0 ms; plain image restored, config page identical | decisions/2026-10.md |
| D-FW-2026-10-24-05 | 2026-10-24 | T-2026-10-24-05 SDO smoke from a real host (board 1 to board 2): 60/60 replies, no timeouts, 0x100/0x240-0x248/0x01C/0x208 read; 0x100 vs DMM +0.105% (Owner accepted); bench option CAN_SDO_HOST on unmerged branch bench-sdo-host | decisions/2026-10.md |
| D-FW-2026-10-24-06 | 2026-10-24 | T-2026-10-24-06 RX-fault reason 13 on hardware: Extended-ID and Remote frame from board 1 give reason 13, count 2, frame word 0, error flag 0x400 (not cleared by the 0x230 reset), mode unchanged; RXGFC 0x00010000 (filter fields 0) | decisions/2026-10.md |
| D-FW-2026-10-24-07 | 2026-10-24 | T-2026-10-24-07 cold-start error word on board 2: ERROR_ENCODER_FAULT 0x2000 latched after every cold power-up (6 of 6) with a healthy encoder, not after resets; report-only, no firmware change, added to open gaps | decisions/2026-10.md |
| D-FW-2026-10-24-08 | 2026-10-24 | Fix merged into master 446cfc8 (branch fix-encoder-fault-idle-clear, Owner decision): a healthy encoder clears the passive ERROR_ENCODER_FAULT 0x2000 after 100 clean polls when raised in DISABLED/IDLE; the energized trip keeps its evidence; board 2: 5 cold cycles 15/15 reads error 0 (was 0x2000), trip evidence kept 3/3 | decisions/2026-10.md |
| D-FW-2026-10-24-09 | 2026-10-24 | T-2026-10-24-09 encoder-fault idle-clear policy in DISABLED/IDLE/energized with a forced policy input (bench hook, merged a1a3b44): set and cleared 6/6 in DISABLED/IDLE; energized: latched and kept after IDLE 3 s 3/3, cleared by a new session | decisions/2026-10.md |
| D-FW-2026-10-24-10 | 2026-10-24 | T-2026-10-24-10 RX-fault reason 14 forced on board 2 (HAL handle state override): reason 14 recorded, then the Rx FIFO stays full (3 stale frames, RF0L) and reception is dead until a reset; finding, no firmware change | decisions/2026-10.md |
| D-FW-2026-10-24-11 | 2026-10-24 | T-2026-10-24-11 CAN bus-off recovery on hardware (CANH-CANL short, datasheet reviewed): TEC 136 after one failed frame (retransmission off), bus-off reached with 40 frames, firmware clears INIT and flags TX fault, link recovered without reset (60/60 replies); no bus-off counter over SDO | decisions/2026-10.md |
| D-FW-2026-10-24-12 | 2026-10-24 | Fix merged into master a6a7ebf (branch fix-rx-fifo-wedge, Owner decision): flush after a failed Rx read (new reason 19) and main-loop drain of a stuck Rx FIFO (new reason 20); board 2: forced read failure no longer wedges (FIFO fill 0, link continues), interrupt-off drained by the watch (60/60 replies), 10000-frame burst regression clean | decisions/2026-10.md |
| D-FW-2026-10-24-13 | 2026-10-24 | T-2026-10-24-13 Rx FIFO fix while energized (velocity 0) and control-interrupt timing under CAN load: mode kept through forced read failure and interrupt-off bursts, interrupt 33.6 us avg / 43.5 us max in every window (quiet 43.49); fix merged into master a6a7ebf | decisions/2026-10.md |
| D-FW-2026-10-24-14 | 2026-10-24 | T-2026-10-24-14 control tick start jitter with the Rx FIFO fix: real tick period 94.1 us (not 100); within 0.4 us under traffic, forced read failure and single-frame main-loop drains (Rx interrupt off); hooks on branch bench-rxfix-residuals | decisions/2026-10.md |
| D-FW-2026-10-24-15 | 2026-10-24 | T-2026-10-24-15 real CAN heartbeats across an Rx flush (board 1 heartbeat host, no SWD heartbeats): session kept through a 0.5 s flush and an Rx interrupt off; a 1.6 s flush drops to DAMPING at 950 ms (watchdog, as designed) | decisions/2026-10.md |
| D-FW-2026-10-24-16 | 2026-10-24 | T-2026-10-24-16 Rx FIFO fix in motion and other modes (position steps, 20 rad/s, torque, current at rest) under 2000-frame bursts: modes and tracking kept; tick start jitter up to +-12 us only with the Rx interrupt off (3-frame main-loop drains); torque/current did not spin | decisions/2026-10.md |
| D-FW-2026-10-28-01 | 2026-10-28 | Bench setup: second ST-LINK (board 1 = ...33439, board 2 = ...38531) and Uno + 4-relay board commissioned (relay 1 board 1, 2 board 2, 3 CAN short), probe selection by serial in the bench scripts, relay-driven cold starts: board 2 5/5 clean; board 1's AS5600 reports magnet not detected (STATUS 0x13) at every cold start | decisions/2026-10.md |
| D-FW-2026-10-28-02 | 2026-10-28 | T-2026-10-28-02 CAN bus-off with the relay-3 short: DISABLED pulses 0.5/2/5 s x3 and a 10 s short, then energized velocity 0 with real heartbeats; bus-off serviced and link back without reset in all 12 pulses, a 2 s short drops to DAMPING at 1003 ms (watchdog, as designed), 0.5 s keeps the session; peak current 0.35 A | decisions/2026-10.md |
| D-FW-2026-10-28-03 | 2026-10-28 | T-2026-10-28-03 heavier frames (SDO writes, NMT mode changes, FUNC_FLASH, PDO_2) in the main-loop Rx drain, interrupt on/off: handler 6.7 us (SDO write) to 24 us (NMT), tick unaffected with the interrupt on, up to 23.6 us late with it off (was +-12 us), 13% of back-to-back SDO writes lost with it off; mode transitions disturb the tick interval (cause not determined) | decisions/2026-10.md |
| D-FW-2026-10-28-04 | 2026-10-28 | T-2026-10-28-04 torque and current modes with the rotor spinning (no load): torque mode spins and tracks (88 rad/s in 218 ms at 0.04 Nm); 3-tick phase current peaks 2.2 to 2.5 A at 80 to 90 rad/s and 3.35 A at the 100 rad/s limiter (3 A abort fired) with iq 0.5 to 0.7 A, cause open; MODE_CURRENT has no CAN target path; current 0.30 A / -0.40 A did not break away | decisions/2026-10.md |
| D-FW-2026-10-28-05 | 2026-10-28 | T-2026-10-28-05 phase current at speed: the excess is real dq current (id swings +-1 to 2 A, ~speed squared) caused by commutation-angle steps of up to +-0.24 electrical rad at every encoder sample update (5 to 10 ticks apart); average iq correct; no firmware change, options for the Owner | decisions/2026-10.md |
| D-FW-2026-10-28-06 | 2026-10-28 | T-2026-10-28-06 fix attempt for the commutation-angle steps on branch fix-commutation-angle-smoothing (not merged): slope window 8 no effect; alpha-beta tracked angle (0.12/0.008) cuts the 70 rad/s phase peak 1.9 A -> 0.7 A, 100 rad/s limiter spin 3.35 A abort -> 1.4-1.9 A, low speed and reversals unchanged; gap trials inconclusive (rare 3+ A events on master and branch) | decisions/2026-10.md (branch) |
| D-FW-2026-10-28-07 | 2026-10-28 | T-2026-10-28-07 post-merge soak (32 min per image, same profile): merged master 0 events over 3 A in 1094 actions vs 91 in 1180 on pre-merge master, no reset or trip, low-speed regulation equal (+6% max); tracker stays; S6 reference (50 us) was wrong, both 56 us with hooks | decisions/2026-10.md |
| D-FW-2026-10-28-08 | 2026-10-28 | T-2026-10-28-08 one failed I2C encoder poll at 40-70 rad/s dropped the commutation lead: 5.6-11 A peaks and a 7.5 A overcurrent trip at 70 rad/s, old and merged code alike (48/48 trials); fix keeps the tracked state over a failed poll: 48/48 under 1 A | decisions/2026-10.md |
| D-FW-2026-10-28-09 | 2026-10-28 | T-2026-10-28-10 host silence while spinning in torque and current mode: DAMPING 0x02/0x40 at 996-998 ms in 6/6, rotor stops, no re-energizing (board 1 off; with a live host no watchdog, as expected) | decisions/2026-10.md |
| D-FW-2026-10-28-10 | 2026-10-28 | T-2026-10-28-11 FUNC_FLASH store/load while spinning at 20 and 70 rad/s: refused 6/6 with 0x4000, page unchanged, no tick gap, mode kept | decisions/2026-10.md |
| D-FW-2026-10-28-11 | 2026-10-28 | T-2026-10-28-13 uwTick wrap: operation after the wrap correct; crossing it energized not shown (forward-jump emulation stops the encoder poll, cause open) | decisions/2026-10.md |
| D-FW-2026-10-28-12 | 2026-10-28 | T-2026-10-28-09 power cut during a FUNC_FLASH store (40 cuts): no torn record accepted; 14 left the page erased -> silent boot on defaults (calibration lost, closed loop refused); added read-only SDO 0x24C config-defaulted flag (FAULT-POLICY, reporting only) | decisions/2026-10.md |
| D-FW-2026-10-28-13 | 2026-10-29 | T-2026-10-28-15 forty relay-driven cold starts of board 2 on the merged master (off 3.2/7/12/20 s): 40/40 clean; T-12, T-14, T-16 dropped with reasons | decisions/2026-10.md |
| D-FW-2026-10-29-01 | 2026-10-29 | T-2026-10-29-01 reset inside the config-page programming window hung the boot permanently (flash ECC NMI, 3 of 54); fix: NMI tolerated for config-page ECC errors, defaults used, SDO 0x24C = 2 (FAULT-POLICY); 0 hangs in 160 resets after | decisions/2026-10.md |
| D-FW-2026-10-29-02 | 2026-10-29 | T-2026-10-29-02 hostile/odd host frames (SDO gear/gain/term/shape/ID, NMT 0..255, FUNC_FLASH and silence per energized mode, non-finite PDOs): 397 checks, 0 failures | decisions/2026-10.md |
| D-FW-2026-10-29-03 | 2026-10-29 | T-2026-10-29-04 mode request while spinning: PI restart from 0 V shorted the windings (6.5 A at 72 rad/s on VELOCITY to POSITION); PI state kept across CURRENT/TORQUE/VELOCITY/POSITION requests, 0.44-0.65 A after | decisions/2026-10.md |
| D-FW-2026-10-29-04 | 2026-10-29 | T-2026-10-29-05 calibration requested while spinning ran and shorted the windings (3.99 A at 30 rad/s; offsets not corrupted at 10 rad/s); MODE_CALIBRATION now only from DISABLED/IDLE/DEBUG (FAULT-POLICY) | decisions/2026-10.md |
| D-FW-2026-10-29-05 | 2026-10-29 | T-2026-10-29-03 phase-current ADC stopped 23 ms while energized: 6.11 A, no trip (frozen samples); per-tick JEOS freshness check, coast at 2 ticks, trip to IDLE with ERROR_CURRENT_SENSE_FAULT 0x200000 at 4 (FAULT-POLICY); 0.21-0.32 A after, 12 min soak no false trip | decisions/2026-10.md |
| D-FW-2026-10-29-06 | 2026-10-29 | T-2026-10-29-06 random mode storm with the rotor turning (90 s, 1318 actions, closed-loop peaks <= 0.88 A) and T-2026-10-29-07 power cut while spinning (6/6 clean boots) | decisions/2026-10.md |
| D-FW-2026-10-29-07 | 2026-10-29 | T-2026-10-29-08 long holds: 20 min velocity 0 + 7 min position, 106 windows, iq drift < 0.004 A, phase-offset drift 0.02 A, no error | decisions/2026-10.md |
| D-FW-2026-10-29-08 | 2026-10-29 | T-2026-10-29-09 serviceCurrentOffsets retry deadline signed compare blocked the retry after 2^31 ms uptime (reproduced with a tick jump); unsigned elapsed time | decisions/2026-10.md |
| D-FW-2026-10-29-09 | 2026-10-29 | Final regression on the merged image: 60 real power cuts in the store window (0 hangs), forced I2C poll failures <= 0.70 A, 30 min combined soak (1020 actions, 0 trips, max 2.44 A), I2C stuck-bus matrix 16/16 | decisions/2026-10.md |
| D-FW-2026-10-30-01 | 2026-10-30 | P1 ADC freshness guard at 40/70 rad/s and at entry: trips, peak <= 0.44 A, no change | decisions/2026-10.md |
| D-FW-2026-10-30-02 | 2026-10-30 | P2 mode requests from TORQUE/CURRENT sources and 60-98 rad/s: <= 1.67 A, one 3.17 A outlier at 98 rad/s, no change | decisions/2026-10.md |
| D-FW-2026-10-30-03 | 2026-10-30 | P3 stall detection: ERROR_STALL 0x400000, trip after 1 s at the current limit with the rotor under 2 rad/s (FAULT-POLICY); 3/3 trips at 1.09 s, no false trip in a 15 min soak | decisions/2026-10.md |
| D-FW-2026-10-30-04 | 2026-10-30 | P4 two-page config record (pages 63/62, sequence trailer): 300 resets + 40 real power cuts in the store window, 0 lost calibrations, 0 hangs (FAULT-POLICY) | decisions/2026-10.md |
| D-FW-2026-10-30-05 | 2026-10-30 | Regression on the merged image: 20 cold starts, 2 h soak (6308 actions, 0 trips, peak 3.00 A) and 1 h spin at 20 rad/s (iq drift 0.001 A) clean | decisions/2026-10.md |
| D-FW-2026-10-30-06 | 2026-10-30 | Energized OV regen cut at 25.8 V on board 2: braking demand removed (0 negative targets vs control negative); ERROR_OVER_VOLTAGE now raised when energized above the trip (FAULT-POLICY); bus rise from real regen not measurable | decisions/2026-10.md |
| D-FW-2026-10-30-07 | 2026-10-30 | T-2026-10-30-S1 stack high-water: 1140 B under the hostile matrix + 90 s mode storm, 20.1 KB free below; no change | decisions/2026-10.md |
| D-FW-2026-10-30-08 | 2026-10-30 | Third-pass candidate review: remaining items dropped with reasons; MODE_CURRENT without CAN path and the 0x400 latch decided as keep | decisions/2026-10.md |
| D-FW-2026-10-30-09 | 2026-10-30 | Independent review of stall/two-page/OV commits: stale stall counter fixed (FAULT-POLICY, 340 ms to 1.09 s); pose-hold and IDLE-vs-DAMPING escalated; restore procedure corrected | decisions/2026-10.md |
| D-FW-2026-10-30-10 | 2026-10-30 | T1 power cuts in the config erase window: 119/119 clean, trial 120 and board 2 probe lost (inconclusive, rig) | decisions/2026-10.md |
| D-FW-2026-10-30-11 | 2026-10-30 | T2 corrupted record in the unused config page: 75/75 resets keep page 63; ECC fault injection not achieved | decisions/2026-10.md |
| D-FW-2026-10-30-12 | 2026-10-30 | H1 first host test from a USB-CAN adapter (slcan): 1000/1000 SDO replies, 0.42-1.15 ms | decisions/2026-10.md |
| D-FW-2026-10-30-13 | 2026-10-30 | H2/H3 real-host checks: 15/15 rejected frames give the documented reason; FUNC_FLASH window keeps first 3 frames, silent loss after, none from 30 ms; no change | decisions/2026-10.md |
| D-FW-2026-10-30-14 | 2026-10-30 | H4/H5 real-host watchdog and limiter transitions: DAMPING at 0.95 s in all modes, keep-alive by heartbeat or PDO alone, transitions <= 2.44 A; 7-9 % speed overshoot of the 100 rad/s limit noted; no change | decisions/2026-10.md |
| D-FW-2026-10-30-15 | 2026-10-30 | Stall timer must survive closed-loop to closed-loop requests: alternating host defeated it (no trip in 4.5 s); reset only for a new session, trips at 1.53 s (FAULT-POLICY) | decisions/2026-10.md |
| D-FW-2026-10-30-16 | 2026-10-30 | H6 host-driven 420 s soak: board side clean (peak 1.17 A, no unwanted DAMPING); host poll result invalid (harness fixed) | decisions/2026-10.md |
| D-FW-2026-10-30-17 | 2026-10-30 | Stall timer defeated by 100 ms mode alternation (no trip in 6 s): drain-free 94 ms grace after each closed-loop request, trips at 1.30 s (FAULT-POLICY) | decisions/2026-10.md |
| D-FW-2026-10-30-18 | 2026-10-30 | H6b host soak with fixed harness: 7583 SDO polls 0 missed, Rx counters clean, board clean | decisions/2026-10.md |
| D-FW-2026-10-30-19 | 2026-10-30 | H7 CAN-borne mode storm 90 s, 5139 requests: no error, no lost frame, peak 2.58 A | decisions/2026-10.md |
| D-FW-2026-10-30-20 | 2026-10-30 | R1 braking from 90 rad/s (coast, stop, torque, reversal): peak 1.5 A, bus +0.16 V max, clean | decisions/2026-10.md |
| D-FW-2026-10-30-21 | 2026-10-30 | Calibration stack depth at 22 V: 1132 B; calibration good, config restored | decisions/2026-10.md |
| D-FW-2026-10-30-22 | 2026-10-30 | 5 ms mode alternation still prevents the stall trip because it resets the controller each time: accepted | decisions/2026-10.md |
| D-FW-2026-10-30-23 | 2026-10-30 | Owner acceptance of the merged FAULT-POLICY commits; stall trip kept (90 % / 2 rad/s / 1 s), reaction IDLE, loaded runs on a bench fixture at <= 70 % of limit until a thermal limit exists | decisions/2026-10.md |
| D-FW-2026-11-01-01 | 2026-11-01 | OB-01 packet 2 confirmations answered from the code (FUNC_FLASH refused when energized, OC trip 1.5x limit / 3 ticks, calibration refusal by source mode, no erase counter); -01..-09 parked, bench not connected | decisions/2026-11.md |
| D-FW-2026-11-01-02 | 2026-11-01 | T-2026-10-31-02 energized FUNC_FLASH store refused 27/27 (0x4000), mode kept | decisions/2026-11.md |
| D-FW-2026-11-01-03 | 2026-11-01 | T-2026-10-31-03 CAN bus-off, 30 s shorts: recovery in ~1 ms; 60 s and touch check not done | decisions/2026-11.md |
| D-FW-2026-11-01-04 | 2026-11-01 | T-2026-10-31-04 calibration request at 40/50/72 rad/s refused 9/9, peak <= 0.41 A | decisions/2026-11.md |
| D-FW-2026-11-01-05 | 2026-11-01 | T-2026-10-31-05 mode requests out of POSITION at ~100 rad/s: 24/24, peak <= 2.53 A | decisions/2026-11.md |
| D-FW-2026-11-01-06 | 2026-11-01 | T-2026-10-31-06 phase current at 90-98 rad/s: peak <= 1.38 A, id std 0.06-0.42 A | decisions/2026-11.md |
| D-FW-2026-11-01-07 | 2026-11-01 | T-2026-10-31-07 cuts around the calibration store: 40/40 clean (store completes at 3.978 s) | decisions/2026-11.md |
| D-FW-2026-11-01-08 | 2026-11-01 | T-2026-10-31-08 150 cuts around the config store, CAN-side verdict: 150/150 clean | decisions/2026-11.md |
| D-FW-2026-11-01-09 | 2026-11-01 | T-2026-10-31-09 cut while spinning at 40/50 rad/s: 6/6 clean; bus excursion not measured | decisions/2026-11.md |
| D-FW-2026-11-01-10 | 2026-11-01 | OB-02 FAULT-POLICY: software overcurrent trip follows the active limit (1.5 x, 1.0 A floor, 7.5 A ceiling), SDO 0x254; forced events 18/18, -05 and -06 rerun clean | decisions/2026-11.md |
| D-FW-2026-11-01-11 | 2026-11-01 | OB-06: fitted FET not settled by records; tracker constants and velocity estimator; 60 s standstill velocity noise (peak 1.395 rad/s VELOCITY, 0.698 CURRENT) | decisions/2026-11.md |
| D-FW-2026-11-01-12 | 2026-11-01 | OB-03: keep_pi b0e7897 is in the tested image and indexed; stall thresholds are compile-time constants in foc_controller.c | decisions/2026-11.md |
| D-FW-2026-11-01-13 | 2026-11-01 | OB-05: the 2.53 A peak was a CURRENT request at 96 rad/s; peak current versus speed table | decisions/2026-11.md |
| D-FW-2026-11-01-14 | 2026-11-01 | OB-04 FAULT-POLICY: stall thresholds are runtime parameters (SDO 0x258 / 0x25C / 0x260, RAM only, defaults 0.9 / 2.0 rad/s / 1000 ms unchanged); frozen-encoder trips unchanged, time and fraction verified, speed not exercised | decisions/2026-11.md |
| D-FW-2026-11-01-15 | 2026-11-01 | OB-07: a single raw speed sample costs 8 ticks and does not reset the stall timer (no filter in the check); 21 injected cases match the model; 11 % bad ticks is the bound | decisions/2026-11.md |
| D-FW-2026-11-01-16 | 2026-11-01 | OB-10: torque-limit term of the overcurrent threshold forced, SDO 0x254 equals the formula in 12/12 cases (7.317, 2.012, 1.000 A) | decisions/2026-11.md |
| D-FW-2026-11-01-17 | 2026-11-01 | OB-08: -11/-12 run scripts, step-0 analysis, 0.35 A hold = TORQUE host 0.4305 Nm confirmed (frozen encoder), 0.5 A limit by SWD, dry runs | decisions/2026-11.md |
| D-FW-2026-11-01-18 | 2026-11-01 | OB-09: Owner session kit (-10 DAMPING captures, -09 relay cuts at 30/40/50) and run sheet, scripts checked without a scope | decisions/2026-11.md |
| D-FW-2026-11-01-19 | 2026-11-01 | OB-11: run scripts get the 0x254 = 1.000 A go/no-go, reboot abort, step-0 rest angle and non-zero share, step-0 gate on both modes clamped, -12 trial report (1-in-9, 2/3-count rates); git log/diffstat 5831c44..d46fe58 (no Core change); flashed image = 5831c44 build | decisions/2026-11.md |
| D-FW-2026-11-01-20 | 2026-11-01 | OB-12: position mode multi-turn (no turn limit, no position limit; model over 3.75 turns), torque units (host output-side x15, torque limit rotor-side 0.4 Nm = 4.878 A = host 6.0 Nm), offset 0.28 rotor rad for 90 % at the stop, velocity-integrator windup beyond the current limit noted | decisions/2026-11.md |
| D-FW-2026-11-01-21 | 2026-11-01 | OB-13: stoprun.py approach / stiffness / backlash and their analysis, logger row period file; dry run only | decisions/2026-11.md |
| D-FW-2026-11-01-22 | 2026-11-01 | OB-14: slow approach and Arm B on the stop (t_ref timing, 0.0233 host rad offset, step-0 and contact-angle gates), step-0 angle histogram, run sheet; dry run only | decisions/2026-11.md |
| D-FW-2026-11-01-23 | 2026-11-01 | OB-15: unpressed step 0 on the stop (stop0, --phases capture judging), velocity record under each stiffness step and the 0.35 A hold, units table and _out/_rotor names, velocity integrator resets on every mode entry (confirmed), boot leaves MOE 0 and the 5 A limit (confirmed on a cut while energized) | decisions/2026-11.md |
| D-FW-2026-11-01-24 | 2026-11-01 | OB-16: stop current-ramp plan vs test_index: T-2026-11-01-01..03 free, "untested" list corrected (live limits 0.8 and 1.2 A were run on a free rotor in OB-02), -11b naming | decisions/2026-11.md |
| D-FW-2026-11-01-25 | 2026-11-01 | OB-18: SDO 0x254 reads 1.000 / 1.125 / 1.5 / 1.8 / 2.25 A at L 0.5 / 0.75 / 1.0 / 1.2 / 1.5 A, PASS 5/5 (zero-torque entry needed: 0x254 updates on commutated ticks); setlimit accepts 120/150, logger takes limit requests | decisions/2026-11.md |
| D-FW-2026-11-01-26 | 2026-11-01 | OB-17: stoprun.py ramp S1..S4 with stop conditions C1..C8, torque path (no firmware slew), live limit by SWD safe at zero demand, host-sign/end map, return to 0.5 A per trial; dry run and offline logic test only | decisions/2026-11.md |
| D-FW-2026-11-01-27 | 2026-11-01 | OB-19: housing thermocouple, supply readback columns and run metadata (image hash, print material, photo, end of travel) | decisions/2026-11.md |
