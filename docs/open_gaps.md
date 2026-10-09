# Open Gaps — Custom Motor Controller

> Closed entries moved to `open_gaps_archive.md` on 2026-09-26 (context_budget.md S4). Search either file by ID.

> Tombstones for resolved items (removed after 30 days) are in `open_gaps_tombstones.md` (context_budget.md S4 items 1-2).

## Library-owned items (hardware, procurement, BOM, next-rev parts; cross-references, not copies)

> Paths: `lib:` = `<LIBRARY_ROOT>\04_projects\Custom_Motor_Controller\` (context_budget.md S4 item 6).

> Replaced 2026-09-28 per HumanoidSkillLibrary/02_standards/knowledge_sync.md (D-FW-2026-09-28-01). Library copy is authoritative; these fw copies were byte-identical to it.

- D-KB-2026-09-28-02, D-2026-08-31-06 RESOLVED in library -> lib:open_gaps_archive.md "Procurement pass open items (2026-08-31)"
- D-KB-2026-09-28-02, D-2026-08-31-06, D-2026-08-31-03 RESOLVED in library -> lib:open_gaps_archive.md "Backup BOM pass open items (2026-08-31, update)"
- D-2026-08-31-06 RESOLVED in library -> lib:open_gaps_archive.md "CORRECTED (2026-08-31): AS11P2TLRQ candidate has a pinout mi..."; cites D-2026-08-31-04
- D-2026-08-31-06 RESOLVED in library -> lib:open_gaps_archive.md "UPDATED (2026-08-31): AS11P2TLRQ replacement — NLASB3157MTR2..."; cites D-2026-08-31-05
- D-2026-09-01-03, D-2026-08-31-09 RESOLVED in library -> lib:open_gaps_archive.md "NEW (2026-08-31): Backup BOM extended with 5-board and 10-bo..."; cites D-2026-08-31-07
- D-2026-08-31-09 RESOLVED in library -> lib:open_gaps_archive.md "NEW (2026-08-31): LPS4018-333MRC (L2) replacement candidate ..."; cites D-2026-08-31-08
- D-2026-09-01-03 OPEN in library -> lib:open_gaps.md "UPDATED (2026-09-01): Owner's next-revision plan for obsolet..."

> Added 2026-09-28 (D-FW-2026-09-28-02, Owner ruling A): six more sections replaced; each fw copy was byte-identical to the library original (commit 6a1f76e).

- KGR-20260830-01, KGR-20260830-04 OPEN in library; KGR-20260830-02, KGR-20260830-03 RESOLVED in library (archive); cites D-2026-09-01-03, D-2026-09-01-04 -> lib:open_gaps.md "Formal KGRs (see 00_company/kgrs/)"; authoritative KGR status in 00_company/knowledge_gap_register.md
- Lower-priority items OPEN in library; D-2026-09-01-01 RESOLVED in library (archive) -> lib:open_gaps.md "Lower-priority open items (not filed as full KGRs)"
- No ID; standing note OPEN in library -> lib:open_gaps.md "Relationship to BHL"
- D-2026-09-01-07, D-2026-08-31-05 OPEN in library -> lib:open_gaps.md "NEW (2026-09-01): Firmware port delta — reference Recoil fir..."
- D-2026-09-01-08, D-2026-09-01-07 OPEN in library -> lib:open_gaps.md "UPDATED (2026-09-01): Firmware direction changed to clean-sh..."
- D-2026-09-07-08 OPEN in library (spun off from KGR-20260830-02, RESOLVED) -> lib:open_gaps.md "NEW (2026-09-07): D20 TVS standoff margin now thin (~3.1%), ..."

## UPDATED (2026-09-03): FDCAN bitrate computed (1 Mbps); CAN_TERM naming cross-reference strengthens (not closes) termination-pin item
Open: reference FDCAN timing computes to 1 Mbps at 160 MHz (D-2026-09-03-04), not yet verified on a real bus; blocks confirming the Jetson-side bitrate.
CAN-ID bit-packing sub-item (D-2026-09-03-02/03) recorded here as unchanged at the time of writing.
Full text: `open_gaps_archive.md`, same heading + [full text, condensed 2026-09-28].

## NEW (2026-09-05): SPI2/LAN9252 configuration deferred — current phase interfaces over CAN, not EtherCAT
Deferred by Owner: current phase uses CAN (D-2026-09-03-01/05); LAN9252 pins reserved in CubeMX (SPI2 + control GPIOs), no driver planned yet.
Open when LAN9252 work starts: SPI2 /8 (20 MHz) is a CKE placeholder (D-2026-09-05-03; up to 80 MHz if the driver never uses plain READ);
NSSP/NSS/CRC not checked against the LAN9252 datasheet; nothing validated end to end. Blocks nothing in the current CAN phase.
Full text: `open_gaps_archive.md`, same heading + [full text, condensed 2026-09-28].

## UPDATED (2026-09-07): Current-sense gain chain — topology corrected, still not closed; new sub-item: OPAMP Mode likely needs to change from Standalone to PGA
Topology corrected (D-2026-09-07-02): STDRIVE101TR has no current-sense amp; the gain stage is STM32G431 OPAMP1/2/3 with R64/67/80 level shift off shunts R54/55/56.
Open as recorded: (1) CubeMX OPAMP Mode "Standalone" looks inconsistent with the netlist (VINM grounded), PGA mode suggested, Owner makes CubeMX changes;
(2) PGA gain value and ADC-counts-to-amps coefficient blocked on KGR-20260830-01. Optional RM0440 KGR not requested.
Full text: `open_gaps_archive.md`, same heading + [full text, condensed 2026-09-28].

## UPDATED (2026-09-07): KGR-20260830-01 (motor current rating) — Owner-directed estimate now available; OPAMP PGA gain selection unblocked (still needs bench validation to fully close)
KGR-20260830-01 estimate (D-2026-09-07-04): ~10-15 A continuous / ~25-35 A peak per phase for MAD M6C12 150KV; EXPERIMENTAL, KGR stays Researching.
Unblocks OPAMP PGA gain selection targeting ~30 A full scale (D-2026-09-07-02/03, R64/67/80).
Open: bench thermal test to close the KGR for real once hardware exists.
Full text: `open_gaps_archive.md`, same heading + [full text, condensed 2026-09-28].

## OPEN (2026-09-10): Item 4 sub-decision 2 — bus over/undervoltage threshold values and response action
Open, needs Owner: (1) UV/OV threshold voltages for the 6S1P pack (19.2 V min / 25.2 V max, D-2026-09-07-08; divider characterized, D-2026-09-07-21);
(2) response when crossed (hard PWM disable / MODE_DAMPING ramp / flag-only). BHL defines the parameters but never wires the logic (D-2026-09-10-03). Sub-decisions 1 and 3 closed (D-2026-09-10-01/-02).
2026-09-28 Owner ruling (D-FW-2026-09-28-02): OV trip between 25.2 V pack max and 26 V D20 standoff; divider/ADC accuracy matters. Bench item HW-002.
- D-KB-2026-10-02-02 DECIDED in library (thresholds + response) -> lib:decisions/2026-10.md; fw mechanism (D-FW-2026-10-01-01) still at 0, implement. Cross-ref D-KB-2026-10-09-01.
Full text: `open_gaps_archive.md`, same heading + [full text, condensed 2026-09-28].

## NEW (2026-09-10): Embedded Firmware Engineer integration pass -- CAN dispatch/current-sense drafts, PWM output stage, AS5600L encoder driver, mode state machine, bus-voltage path, and persistent config storage all now in Core/Src, Core/Inc, compiling cleanly
EFE integration pass (D-2026-09-10-05/06/07): CAN dispatch, PWM output stage, AS5600L driver, mode state machine, bus voltage, config storage in Core/.
Open as recorded: TIM1 DeadTime=0 / BreakState=DISABLE flagged as a shoot-through risk before `MotorHAL_enablePWM()` on hardware (see dead-time entries below);
`CLAUDE.md` cites D-2026-09-10-04 (PC13/14/15 pin-domain limit) but no such decision entry exists; CKE to supply. The pin limit itself is bench item HW-006.
Full text: `open_gaps_archive.md`, same heading + [full text, condensed 2026-09-28].

## NEW (2026-09-10): Motor Controls Engineer FOC pass -- current/position controllers, commutation math, TIM1 10kHz ISR wiring, flux-angle calibration sequence implemented
MCE FOC pass (D-2026-09-10-08..-13). Closed in-entry: TIM1 ISR branch, TIM1 NVIC priority 2, TIM1/ADC injected start (D-2026-09-10-10), ISR-safe feedback (D-2026-09-10-11), current limit enforced.
Open as recorded: dead time (escalated, D-2026-09-10-13); blocking AS5600L I2C driver, DMA/IRQ driver suggested for EFE (position loop ~1-1.1 kHz vs 2 kHz nominal);
pole pairs 14, PI gains, Kt from the unconfirmed MAD M6C12 profile (D-2026-09-10-09); no writable CAN/SDO control targets yet; calibration constants not bench-validated (D-2026-09-10-12).
Full text: `open_gaps_archive.md`, same heading + [full text, condensed 2026-09-28].

## NEW (2026-09-11): TIM1 dead-time gap de-escalated -- real STDRIVE101TR/STL220N6F7 datasheet timing data found, computed recommendation supplied
Dead-time recommendation (D-2026-09-11-01): `BDTR.DeadTime = 32`, ~200 ns at 160 MHz (assumes default CKD), from datasheet timing; ~70% confidence, not bench-validated.
Still needed as recorded: EFE writes DeadTime/confirms CKD in `MX_TIM1_Init()`; scope check on GHS/GLS; BreakState=DISABLE fault-philosophy question;
actual gate-resistor value vs the FET datasheet's R_G=4.7 ohm test condition. Blocks PWM enable with the gate driver connected. Bench item HW-005.
Full text: `open_gaps_archive.md`, same heading + [full text, condensed 2026-09-28].

## NEW/RESOLVED (2026-09-11): independent read-only verification of a separate 16-finding firmware review; 10 findings fixed, 3 skipped pending Owner fault-philosophy input
Verification of a 16-finding review (D-FW-2026-09-11-15): 10 fixed (1-4, 7, 8, 10-15), no pin remapped; TIM1 CH4 PWM1/TRGO fix needs bench scope confirmation.
Skipped pending Owner fault philosophy: #5 energized modes before valid calibration, #6 stale/faulty encoder data ungated, #9 flash erase stalls the 10 kHz loop ~22-24.5 ms;
#16 full fix (bus voltage onto an injected ADC channel) not attempted. Later passes below revisit #5, #6, #9 and #16.
Full text: `open_gaps_archive.md`, same heading + [full text, condensed 2026-09-28].

## NEW (2026-09-12): Second independent verification pass (11-category Owner checklist) -- 4 confirmed defects fixed, see decisions.md D-FW-2026-09-12-01 for full evidence/rationale
Second pass (D-FW-2026-09-12-01) fixed: AS5600L address 0x36 to 0x40; #5/#6 via calibration_valid + encoder-health gating (Owner asked to double-check); #9 narrowed (CAN flash reject while energized).
Also recorded: bus-voltage ISR read RESOLVED (SW-003, D-FW-2026-09-12-03); current-offset plausibility PARTIALLY RESOLVED (SW-012, threshold is HW-003).
Open: OV/UV response (D-2026-09-10-03); SW-008 mode-transition/fault precedence, Owner to decide which error bits block and what clears them (deferred 2026-09-12; design in `ModeStateMachine_clearError()` doc comment).
Full text: `open_gaps_archive.md`, same heading + [full text, condensed 2026-09-28].

## NEW (2026-09-12): Third independent verification pass (14-item Owner checklist SW-001..SW-014) -- 10 confirmed defects fixed (partial on 1), 1 already-fixed, 1 no-change-needed, 1 blocked-by-decision -- see decisions.md D-FW-2026-09-12-03
Third pass (D-FW-2026-09-12-03): SW-001..SW-006, SW-009..SW-011 resolved, SW-012 partial; issue tracking moved to software_issues.md / hardware_validation_issues.md by ID.
Open as recorded: SW-008, OV/UV response (D-2026-09-10-03), HW-001..HW-007. No pin remapped; clean build; 26/26 host tests.
Full text: `open_gaps_archive.md`, same heading + [full text, condensed 2026-09-28].

## NEW (2026-09-12): Fourth independent verification pass (findings A-I + a new HAL_ADC_Stop defect) -- see decisions.md D-FW-2026-09-12-04 / docs/software_issues.md SW-015..SW-022
Fourth pass (D-FW-2026-09-12-04): SW-015..SW-022 resolved (SW-016 HAL_ADC_Stop defect, SW-017 DWT wrap regression, SW-020 reverses SW-007).
Open as recorded: SW-008; Owner decisions on SW-019 `ERROR_POWERSTAGE_ERROR` latching and SW-020 rollback-vs-two-flag; reviewer questions on SW-016 error bit
and bus-voltage rate limiting (defaulted conservatively); HW-001..HW-011. No pin remapped; clean build; 39/39 host tests.
Full text: `open_gaps_archive.md`, same heading + [full text, condensed 2026-09-28].

## NEW (2026-09-12): Fifth independent verification pass (findings 1-8, post commit `2040f10`) -- see decisions.md D-FW-2026-09-12-05 / docs/software_issues.md SW-023..SW-030
Fifth pass (D-FW-2026-09-12-05): SW-023..SW-030 resolved; SW-027 supersedes SW-020's restore; SW-028 scale fix roughly doubles physical loop gain, retune is HW-014.
Open as recorded: SW-008; SW-019 latching policy; SW-020/SW-027 rollback-vs-two-flag Owner question; OV/UV response (D-2026-09-10-03); HW-001..HW-016.
No pin remapped; clean build; 47/47 host tests.
Full text: `open_gaps_archive.md`, same heading + [full text, condensed 2026-09-28].

## NEW (2026-09-12): Fifth follow-up fix -- encoder recovery still computed elapsed time across an arbitrarily long dropout -- see decisions.md D-FW-2026-09-12-10 / docs/software_issues.md SW-035
SW-035 RESOLVED (D-FW-2026-09-12-10): encoder recovery reseeds (dt=0) after any gap instead of differentiating across a possibly wrapped interval.
Open Owner question: should a long dropout invalidate accumulated position and require explicit recovery before MODE_POSITION resumes (bench item HW-015).
Full text: `open_gaps_archive.md`, same heading + [full text, condensed 2026-09-28].

## NEW (2026-09-12): Sixth follow-up fix -- ADC recovery failure distinguished internally but never retained/exposed -- see decisions.md D-FW-2026-09-12-11 / docs/software_issues.md SW-036
SW-036 PARTIALLY RESOLVED (D-FW-2026-09-12-11): `BusVoltage_getLastResult()` now retains and exposes the recovery-failed detail.
Open Owner question: escalate a persistent failure to a latched/explicit-recovery policy, or attempt a full ADC reinit (needs current-sense coordination; bench item HW-016).
Full text: `open_gaps_archive.md`, same heading + [full text, condensed 2026-09-28].
