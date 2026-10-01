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
