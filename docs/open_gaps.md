# Open Gaps — Custom Motor Controller

> Closed entries moved to `open_gaps_archive.md` on 2026-09-26 (context_budget.md S4). Search either file by ID.

## Library-owned items (hardware, procurement, BOM, next-rev parts; cross-references, not copies)

> Replaced 2026-09-28 per HumanoidSkillLibrary/02_standards/knowledge_sync.md (D-FW-2026-09-28-01). Library copy is authoritative; these fw copies were byte-identical to it.

- D-KB-2026-09-28-02, D-2026-08-31-06 RESOLVED in library, see <LIBRARY_ROOT>\04_projects\Custom_Motor_Controller\open_gaps_archive.md (Procurement pass open items (2026-08-31))
- D-KB-2026-09-28-02, D-2026-08-31-06, D-2026-08-31-03 RESOLVED in library, see <LIBRARY_ROOT>\04_projects\Custom_Motor_Controller\open_gaps_archive.md (Backup BOM pass open items (2026-08-31, update))
- D-2026-08-31-06 RESOLVED in library, see <LIBRARY_ROOT>\04_projects\Custom_Motor_Controller\open_gaps_archive.md (CORRECTED (2026-08-31): AS11P2TLRQ candidate has a pinout mismatch, not just a R...; entry cites D-2026-08-31-04)
- D-2026-08-31-06 RESOLVED in library, see <LIBRARY_ROOT>\04_projects\Custom_Motor_Controller\open_gaps_archive.md (UPDATED (2026-08-31): AS11P2TLRQ replacement — NLASB3157MTR2G has no small-qty b...; entry cites D-2026-08-31-05)
- D-2026-09-01-03, D-2026-08-31-09 RESOLVED in library, see <LIBRARY_ROOT>\04_projects\Custom_Motor_Controller\open_gaps_archive.md (NEW (2026-08-31): Backup BOM extended with 5-board and 10-board pricing; three n...; entry cites D-2026-08-31-07)
- D-2026-08-31-09 RESOLVED in library, see <LIBRARY_ROOT>\04_projects\Custom_Motor_Controller\open_gaps_archive.md (NEW (2026-08-31): LPS4018-333MRC (L2) replacement candidate found, Owner decisio...; entry cites D-2026-08-31-08)
- D-2026-09-01-03 OPEN in library, see <LIBRARY_ROOT>\04_projects\Custom_Motor_Controller\open_gaps.md (UPDATED (2026-09-01): Owner's next-revision plan for obsolete/long-lead-time par...; full text in open_gaps_archive.md, same heading + [full text, condensed 2026-09-28])

> Added 2026-09-28 (D-FW-2026-09-28-02, Owner ruling A): six more sections replaced; each fw copy was byte-identical to the library original (commit 6a1f76e).

- KGR-20260830-01, KGR-20260830-04 OPEN in library; KGR-20260830-02, KGR-20260830-03 RESOLVED in library (archive); cites D-2026-09-01-03, D-2026-09-01-04. See <LIBRARY_ROOT>\04_projects\Custom_Motor_Controller\open_gaps.md (Formal KGRs (see 00_company/kgrs/); full text in open_gaps_archive.md, same heading + [full text, condensed 2026-09-28]; authoritative KGR status in 00_company/knowledge_gap_register.md)
- Lower-priority items OPEN in library; D-2026-09-01-01 RESOLVED in library (archive). See <LIBRARY_ROOT>\04_projects\Custom_Motor_Controller\open_gaps.md (Lower-priority open items (not filed as full KGRs); full text in open_gaps_archive.md, same heading + [full text, condensed 2026-09-28])
- No ID; standing note OPEN in library. See <LIBRARY_ROOT>\04_projects\Custom_Motor_Controller\open_gaps.md (Relationship to BHL)
- D-2026-09-01-07, D-2026-08-31-05 OPEN in library, see <LIBRARY_ROOT>\04_projects\Custom_Motor_Controller\open_gaps.md (NEW (2026-09-01): Firmware port delta — reference Recoil firmware vs. this board's actual wiring; full text in open_gaps_archive.md, same heading + [full text, condensed 2026-09-28])
- D-2026-09-01-08, D-2026-09-01-07 OPEN in library, see <LIBRARY_ROOT>\04_projects\Custom_Motor_Controller\open_gaps.md (UPDATED (2026-09-01): Firmware direction changed to clean-sheet rewrite; two of the three port-delta items resolved/deferred; full text in open_gaps_archive.md, same heading + [full text, condensed 2026-09-28])
- D-2026-09-07-08 OPEN in library (spun off from KGR-20260830-02, RESOLVED), see <LIBRARY_ROOT>\04_projects\Custom_Motor_Controller\open_gaps.md (NEW (2026-09-07): D20 TVS standoff margin now thin (~3.1%), not exceeded — spun off from the now-closed KGR-20260830-02; full text in open_gaps_archive.md, same heading + [full text, condensed 2026-09-28])

## UPDATED (2026-09-03): FDCAN bitrate computed (1 Mbps); CAN_TERM naming cross-reference strengthens (not closes) termination-pin item
Open: reference FDCAN timing computes to 1 Mbps at 160 MHz (D-2026-09-03-04), not yet verified on a real bus; blocks confirming the Jetson-side bitrate.
`CAN_TERM` at U8 pin 3 corroborates, does not prove, the termination pin behind D-2026-09-01-08; U1 pin 4 ("S1") unexplained by any source on file.
CAN-ID bit-packing sub-item (D-2026-09-03-02/03) recorded here as unchanged at the time of writing.
Full text: `open_gaps_archive.md`, same heading + [full text, condensed 2026-09-28].

## NEW (2026-09-03): Firmware design phase open items — for Embedded Firmware Engineer / Motor Controls Engineer, not CKE
Six firmware design items listed 2026-09-03 (D-2026-09-03-06), tracked in full in `firmware_design_kickoff.md`: PWM scheme (UL on PC13), current-sense gain chain,
bus-voltage divider ratio, fault philosophy, CAN task/dispatch, and final current/voltage numbers blocked on KGR-20260830-01/-02.
Later entries below record implementation of several of these; this list was not re-audited item by item in this pass.
Full text: `open_gaps_archive.md`, same heading + [full text, condensed 2026-09-28].

## NEW (2026-09-05): SPI2/LAN9252 configuration deferred — current phase interfaces over CAN, not EtherCAT
Deferred by Owner: current phase uses CAN (D-2026-09-03-01/05); LAN9252 pins reserved in CubeMX (SPI2 + control GPIOs), no driver planned yet.
Open when LAN9252 work starts: SPI2 /8 (20 MHz) is a CKE placeholder (D-2026-09-05-03; up to 80 MHz if the driver never uses plain READ);
NSSP/NSS/CRC not checked against the LAN9252 datasheet; nothing validated end to end. Blocks nothing in the current CAN phase.
Full text: `open_gaps_archive.md`, same heading + [full text, condensed 2026-09-28].

## UPDATED (2026-09-07): Current-sense gain chain task explicitly handed off to Embedded Firmware Engineer / Motor Controls Engineer — confirmed unblocked; OPAMP PGA settings queued behind it
Owner tasked the current-sense gain math out (D-2026-09-07-01): compute from actual board resistor values, do not reuse the reference `gain=16`.
Not gated on KGR-20260830-01/02. OPAMP1/2/3 PGA gain settings (left generic per D-2026-09-05-01) queued behind the result.
The STDRIVE101TR gain-equation premise is corrected in the next entry (D-2026-09-07-02).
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

## NEW (2026-09-07): FDCAN1 message filter — CubeMX-side prerequisite (StdFiltersNbr) not yet applied; actual filter is an application-code task, not a CubeMX setting
Recorded 2026-09-07 (D-2026-09-07-09): CubeMX `StdFiltersNbr` needed raising from 0 to 1 (ExtFiltersNbr 0); the real filter is application code.
Pattern to keep: BHL accept-all mask (FilterID1=0, FilterID2=0 to RXFIFO0), per-device filtering in the RX callback, with the deferred CAN task/dispatch work.
Full text: `open_gaps_archive.md`, same heading + [full text, condensed 2026-09-28].

## NEW (2026-09-07): FDCAN1 has no NVIC interrupt enabled — expected/deferred, not a new defect
Recorded 2026-09-07 (D-2026-09-07-11): no FDCAN IRQ handler and no `HAL_NVIC_EnableIRQ()` in `HAL_FDCAN_MspInit()` in the generated code at that time.
Expected while CAN task/dispatch (kickoff Section 5 Item 5) was deferred; recorded as a fact, not an action item.
Full text: `open_gaps_archive.md`, same heading + [full text, condensed 2026-09-28].

## OPEN (2026-09-10): Item 4 sub-decision 2 — bus over/undervoltage threshold values and response action
Open, needs Owner: (1) UV/OV threshold voltages for the 6S1P pack (19.2 V min / 25.2 V max, D-2026-09-07-08; divider characterized, D-2026-09-07-21);
(2) response when crossed (hard PWM disable / MODE_DAMPING ramp / flag-only). BHL defines the parameters but never wires the logic (D-2026-09-10-03). Sub-decisions 1 and 3 closed (D-2026-09-10-01/-02).
2026-09-28 Owner ruling (D-FW-2026-09-28-02): OV trip between 25.2 V pack max and 26 V D20 standoff; divider/ADC accuracy matters. Bench item HW-002.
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

## NEW (2026-09-11): Code review pass on the Motor Controls Engineer's FOC implementation -- 5 findings, NONE fixed yet (append-only: this entry records what was found, not a fix)
Code review of the FOC implementation, 2026-09-11, 5 findings, none fixed as of this entry: (1) dead-time=0 reachable; (2) calibration sweep ignores mode changes, persists garbage;
(3) velocity uses fixed nominal dt; (4) anti-windup gate checks integrator sign, not saturation direction; (5) voltage-override modes lack a v_bus clamp.
Findings 2-5 read as Motor Controls Engineer fixes; finding 1 depends on applying the D-2026-09-11-01 dead-time value.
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

## NEW (2026-09-12): Third follow-up fix -- bus-voltage freshness reaccepted a frozen reading after DWT counter wrap -- see decisions.md D-FW-2026-09-12-08 / docs/software_issues.md SW-033
SW-033 RESOLVED (D-FW-2026-09-12-08): bus-voltage freshness now uses the SW-025 saturating tracker every tick plus a `BusVoltage_hasEverSucceeded()` latch.
Nothing open in this entry beyond bench item HW-013 (retargeted to the tick-based budget). No pin remapped; 51/51 host tests.
Full text: `open_gaps_archive.md`, same heading + [full text, condensed 2026-09-28].

## NEW (2026-09-12): Fifth follow-up fix -- encoder recovery still computed elapsed time across an arbitrarily long dropout -- see decisions.md D-FW-2026-09-12-10 / docs/software_issues.md SW-035
SW-035 RESOLVED (D-FW-2026-09-12-10): encoder recovery reseeds (dt=0) after any gap instead of differentiating across a possibly wrapped interval.
Open Owner question: should a long dropout invalidate accumulated position and require explicit recovery before MODE_POSITION resumes (bench item HW-015).
Full text: `open_gaps_archive.md`, same heading + [full text, condensed 2026-09-28].

## NEW (2026-09-12): Sixth follow-up fix -- ADC recovery failure distinguished internally but never retained/exposed -- see decisions.md D-FW-2026-09-12-11 / docs/software_issues.md SW-036
SW-036 PARTIALLY RESOLVED (D-FW-2026-09-12-11): `BusVoltage_getLastResult()` now retains and exposes the recovery-failed detail.
Open Owner question: escalate a persistent failure to a latched/explicit-recovery policy, or attempt a full ADC reinit (needs current-sense coordination; bench item HW-016).
Full text: `open_gaps_archive.md`, same heading + [full text, condensed 2026-09-28].

## Tombstones (context_budget.md S4, remove after 30 days)

- D-2026-09-03-05 RESOLVED 2026-09-27, see archive (UPDATED (2026-09-03): CAN protocol carryover decided; new open item — CAN ID bit-packing not yet confirmed)
- D-2026-09-03-05 RESOLVED 2026-09-27, see archive (UPDATED (2026-09-03): CAN ID bit-packing — partially resolved by can.c)
- D-2026-09-03-05 RESOLVED 2026-09-27, see archive (UPDATED (2026-09-03): can.h supplied — interface confirmed, bit-packing item unchanged)
- D-2026-09-07-12 RESOLVED 2026-09-27, see archive (NEW (2026-09-07): Current-sense signal path has no ADC consumer — OPAMP1/2/3 gain chain (this session's wor...)
- D-2026-09-07-14 RESOLVED 2026-09-27, see archive (NEW (2026-09-07): TIM1 has no real PWM period/trigger configured, blocks the new ADC injected-conversion sy...)
- D-FW-2026-09-11-07 RESOLVED 2026-09-27, see archive (NEW/RESOLVED (2026-09-11): `/code-review medium` follow-up pass on the just-committed FOC fix set -- 2 find...)
- D-FW-2026-09-11-08 RESOLVED 2026-09-27, see archive (NEW/RESOLVED (2026-09-11): `/code-review high` follow-up pass -- 2 more findings, both fixed same-session)
- D-FW-2026-09-11-09 RESOLVED 2026-09-27, see archive (NEW/RESOLVED (2026-09-11): `/code-review xhigh` follow-up pass -- `ERROR_ENCODER_FAULT` wired (passive repo...)
- D-FW-2026-09-11-12 RESOLVED 2026-09-27, see archive (NEW (2026-09-11): `/code-review xhigh` (multi-agent sweep) -- 15 findings, 2 fixed (independently verified ...)
- SW-031 RESOLVED 2026-09-27, see archive (NEW (2026-09-12): Follow-up fix -- `MODE_DAMPING` bypassed the SW-024 flash-operation inhibit -- see decisi...)
- SW-032 RESOLVED 2026-09-27, see archive (NEW (2026-09-12): Second follow-up fix -- calibration's own flash save never acquired the SW-024 reservatio...)
- SW-034 RESOLVED 2026-09-27, see archive (NEW (2026-09-12): Fourth follow-up fix -- calibration used unchecked/unrefreshed bus voltage at startup and...)
- SW-037 RESOLVED 2026-09-27, see archive (NEW (2026-09-12): Seventh follow-up fix -- calibration could reserve flash after a different calibration se...)
- SW-038 RESOLVED 2026-09-27, see archive (NEW (2026-09-12): Eighth follow-up fix -- controller resets ran after the flash inhibit was released, racin...)
- SW-039 RESOLVED 2026-09-27, see archive (NEW (2026-09-12): Ninth follow-up fix -- calibration held energized, unmonitored 100-500 ms settling interv...)
- SW-040 RESOLVED 2026-09-27, see archive (NEW (2026-09-12): Tenth follow-up fix -- encoder recovery avoided the false delta but resumed control using...)
- SW-041 RESOLVED 2026-09-27, see archive (NEW (2026-09-12): Eleventh follow-up fix -- ADC recovery-failure history was overwritten by the next start ...)
- SW-042 RESOLVED 2026-09-27, see archive (NEW (2026-09-12): Twelfth follow-up fix -- normal repeated encoder samples interrupted position/velocity ou...)
- SW-043 RESOLVED 2026-09-27, see archive (NEW (2026-09-12): Thirteenth follow-up fix -- encoder loss did not immediately invalidate the velocity-read...)
- SW-044 RESOLVED 2026-09-27, see archive (NEW (2026-09-12): Fourteenth follow-up fix -- a failed pre-sweep settling check could still start the forwa...)
- SW-045 RESOLVED 2026-09-27, see archive (NEW (2026-09-12): Fifteenth follow-up fix -- superseded calibration could still change the replacement sess...)
- SW-046 RESOLVED 2026-09-27, see archive (NEW (2026-09-13): Sixteenth follow-up fix -- rejected calibration completion could leave the temporary zero...)
- SW-047 RESOLVED 2026-09-27, see archive (NEW (2026-09-13): Seventeenth follow-up fix -- controller voltage limit did not account for the final duty ...)
- SW-048 RESOLVED 2026-09-27, see archive (NEW (2026-09-13): Eighteenth follow-up fix -- replacement calibration inherited temporary parameters from t...)
- SW-049 RESOLVED 2026-09-27, see archive (NEW (2026-09-13): Nineteenth follow-up fix -- closed-loop operation could begin before cancelled calibratio...)
- SW-050 RESOLVED 2026-09-27, see archive (NEW (2026-09-13): Twentieth follow-up fix -- failed calibration could still force a replacement session int...)
- SW-051 RESOLVED 2026-09-27, see archive (NEW (2026-09-13): Twenty-first follow-up fix -- the corrected voltage limit still did not protect raw ABC o...)
- SW-052, SW-053 RESOLVED 2026-09-27, see archive (NEW (2026-09-13): Twenty-second and twenty-third follow-up fixes -- a cancelled calibration could begin ove...)
