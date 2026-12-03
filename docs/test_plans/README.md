# Bench test plans

These are **plans, not results.** They were written by the Verification & Test role in the companion repo [`ai-engineering-org-kit`](https://github.com/sketch386/ai-engineering-org-kit), reviewed by the Chief Engineer role, and approved or revised there. Results of what actually ran are in `docs/test_campaign_*_report.md` and `docs/bench_data/`.

| File | What it plans | Status in this snapshot |
|---|---|---|
| `bench_test_plan_2026-10-30.md` (Rev 2) | Stall and trip tests, soaks, gate and thermal preconditions for loaded runs | Approved with changes. No-load parts ran. Loaded tests are gated on open knowledge-gap requests |
| `bench_test_plan_2026-11-01_stop_current_ramp.md` (Rev 9) | Maximum steady current against a 90 degree mechanical stop | Dry runs at zero demand only. No loaded run is recorded here |
| `session_checklist_2026-11-02.md` | Owner session checklist and shutdown order | Checklist for a bench session |

The older plan `docs/bench_test_plan_2026-10-19.md` stays where it is.

## How to read them

- Every plan carries an `Index checked: docs/test_index.md @ <hash>` line and an `Already tested` section. The rule (test planning standard in the companion repo) is that a plan must check what was already tested before proposing a run.
- `Confidence: XX%` appears on decisions and preconditions. See the companion repo's charter for the scale.
- IDs such as `D-KB-...` and `KGR-...` are decision records and knowledge-gap requests. They live in `ai-engineering-org-kit` (`04_projects/Custom_Motor_Controller/decisions/` and `00_company/kgrs/`). `D-FW-...` and `T-...` IDs are in this repo's `docs/decisions/` and `docs/test_index.md`.
- "Owner" is the human (Lorenzo). The Chief Engineer is an AI role to which he delegated day-to-day decisions on 2026-10-31.
- Docs only cover the no-load bench. Loaded, thermal and real-stall behavior is untested.
