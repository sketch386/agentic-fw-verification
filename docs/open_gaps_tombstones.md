# Open Gaps Tombstones — Custom Motor Controller (firmware repo)

> One line per resolved item, removed after 30 days at the weekly report (context_budget.md S4 items 1-2). Moved here from `open_gaps.md` 2026-09-28 (D-KB-2026-09-28-11). The archive entry is the permanent record.

## Tombstones (context_budget.md S4, remove after 30 days)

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
- D-FW-2026-10-28-12 / D-FW-2026-10-29-01 RESOLVED 2026-10-30 by D-FW-2026-10-30-04 (CKE weekly move, D-KB-2026-10-30-01), see archive (Config page tear)
- No stall detection (found 2026-10-29) RESOLVED 2026-10-30 by D-FW-2026-10-30-03 (CKE weekly move, D-KB-2026-10-30-01), see archive (No stall / locked-rotor detection)
- Two-page config record RESOLVED 2026-10-30 by D-FW-2026-10-30-04 (CKE weekly move, D-KB-2026-10-30-01), see archive (Two-page config record)
