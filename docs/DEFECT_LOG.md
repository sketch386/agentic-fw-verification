# Defect log (index)
Closed defects with commit and regression evidence are in the campaign reports (`test_campaign_2026-10-29_report.md` section 1, `test_campaign_2026-10-30_report.md` section 1) and `docs/software_issues_index.md`. Added after the 2026-10-30 report:
| Defect | Root cause | Fix | Evidence |
|---|---|---|---|
| Stall counter carried into the next session (trip at 340 ms instead of 1.09 s) | `s_stall_ticks` only updated inside the commutated block | zero on every mode change, FAULT-POLICY, branch `fix-stall-counter-reset`, master 1036022 | D-FW-2026-10-30-09, `bench_data/t2026-10-30-s2_*` |
| Restore procedure ignored by a newer page-62 record | two-page record, procedure wrote page 63 only | CLAUDE.md corrected | D-FW-2026-10-30-09 |
Open policy items (not defects until the Owner decides): pose hold trips the stall detector after 1 s; stall reaction is IDLE not DAMPING.
| Stall timer defeated by alternating closed-loop mode requests (side effect of the first stall-counter fix) | reset on every mode change including keep_pi | reset only when !keep_pi, FAULT-POLICY, branch fix-stall-keeppi | D-FW-2026-10-30-15, bench_data t2026-10-30-s3_* |
