# Open Gaps Tombstones — Custom Motor Controller (firmware repo)

> One line per resolved item, removed after 30 days at the weekly report (context_budget.md S4 items 1-2). Moved here from `open_gaps.md` 2026-09-28 (D-KB-2026-09-28-11). The archive entry is the permanent record.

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
- D-FW-2026-09-28-04 RESOLVED 2026-09-28, see archive (NEW (2026-09-03): Firmware design phase open items — for Embedded Firmware Engineer / Motor Controls...)
- D-FW-2026-09-28-04 RESOLVED 2026-09-28, see archive (UPDATED (2026-09-07): Current-sense gain chain task explicitly handed off to Embedded Firmware Engin...)
- D-FW-2026-09-28-04 RESOLVED 2026-09-28, see archive (NEW (2026-09-07): FDCAN1 message filter — CubeMX-side prerequisite (StdFiltersNbr) not yet applied; ...)
- D-FW-2026-09-28-04 RESOLVED 2026-09-28, see archive (NEW (2026-09-07): FDCAN1 has no NVIC interrupt enabled — expected/deferred, not a new defect)
- D-FW-2026-09-28-04 RESOLVED 2026-09-28, see archive (NEW (2026-09-11): Code review pass on the Motor Controls Engineer's FOC implementation -- 5 findings...)
- D-FW-2026-09-28-04 RESOLVED 2026-09-28, see archive (NEW (2026-09-12): Third follow-up fix -- bus-voltage freshness reaccepted a frozen reading after DWT...)
- D-FW-2026-10-01-01 RESOLVED 2026-10-01, see archive (UPDATED (2026-09-03): FDCAN bitrate computed (1 Mbps); CAN_TERM naming cross-reference -- sub-item "U1 pin 4 (S1) unexplained" only; rest of that section stays open)
- D-FW-2026-10-01-01 RESOLVED 2026-10-01, see archive (UPDATED (2026-09-03): FDCAN bitrate computed (1 Mbps); CAN_TERM naming cross-reference -- `CAN_TERM` corroborates-not-proves note only; FDCAN bit-rate / Jetson-side line stays open)

## Resolved 2026-10-09 (bench series, decisions/2026-10.md D-FW-2026-10-09-01..20)
- RESOLVED 2026-10-09, see archive (UPDATED (2026-09-03): FDCAN bitrate computed (1 Mbps); CAN_TERM naming cross-reference ): verified at 1 Mbps on the two-board loop (D-FW-2026-10-01-01); Jetson-side check stays in the new OPEN list
- RESOLVED 2026-10-09, see archive (UPDATED (2026-09-07): Current-sense gain chain — topology corrected, still not closed; ): current-sense scaling validated against the DMM (D-FW-2026-10-09-02); OPAMP mode/gain work as built
- RESOLVED 2026-10-09, see archive (UPDATED (2026-09-07): KGR-20260830-01 (motor current rating) — Owner-directed estimate ): OPAMP/PGA selection validated on the bench; KGR-20260830-01 itself stays open in the library
- RESOLVED 2026-10-09, see archive (NEW (2026-09-10): Embedded Firmware Engineer integration pass -- CAN dispatch/current-s): dead time (-01), PC13 limit (HW-006 pass), AS5600 address, config store all exercised on board 2
- RESOLVED 2026-10-09, see archive (NEW (2026-09-10): Motor Controls Engineer FOC pass -- current/position controllers, com): dead time -01, 2 kHz polling -05, pole pairs 14, Kt -03, PI gains -08, calibration constants -01/-19; CAN control targets -16
- RESOLVED 2026-10-09, see archive (NEW (2026-09-11): TIM1 dead-time gap de-escalated -- real STDRIVE101TR/STL220N6F7 datas): dead time decided (-01); scope/BreakState remainder moved to the new OPEN list
- RESOLVED 2026-10-09, see archive (NEW/RESOLVED (2026-09-11): independent read-only verification of a separate 16-finding ): findings #5/#6/#9 were resolved by later passes (-11, -19: encoder gating, flash refused while energized)
- RESOLVED 2026-10-09, see archive (NEW (2026-09-12): Second independent verification pass (11-category Owner checklist) --): AS5600 address, #5/#6/#9 done; SW-008 and OV/UV carried to the new OPEN list
- RESOLVED 2026-10-09, see archive (NEW (2026-09-12): Third independent verification pass (14-item Owner checklist SW-001..): SW-001..SW-012 resolved; HW-001..HW-007 statuses updated 2026-10-09
- RESOLVED 2026-10-09, see archive (NEW (2026-09-12): Fourth independent verification pass (findings A-I + a new HAL_ADC_St): SW-015..SW-022 resolved; SW-019/SW-020 Owner questions carried to the new OPEN list
- RESOLVED 2026-10-09, see archive (NEW (2026-09-12): Fifth independent verification pass (findings 1-8, post commit `2040f): SW-023..SW-030 resolved; HW-014 retune done (-08)
- RESOLVED 2026-10-09, see archive (NEW (2026-09-12): Fifth follow-up fix -- encoder recovery still computed elapsed time a): SW-035 resolved; the long-dropout question is answered: HW-015 pass, coast + trip (-11)
- RESOLVED 2026-10-09, see archive (NEW (2026-09-12): Sixth follow-up fix -- ADC recovery failure distinguished internally ): SW-036 partially fixed; escalation path tested (HW-016); latch/re-init policy carried to the new OPEN list
- D-FW-2026-10-10-05 RESOLVED 2026-10-21 by D-FW-2026-10-21-05 (merged 6676487), see archive (Watchdog counter phase at closed-loop entry)
