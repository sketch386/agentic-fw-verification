<!-- Open Gaps: Custom Motor Controller (firmware) split 2026-09-26 per 02_standards/context_budget.md. Closed entries, moved in full. Append only; immutable. -->

# Open Gaps: Custom Motor Controller (firmware): archive

## Resolved 2026-08-30 (Owner responses, see decisions.md D-2026-08-30-03)
- AS5600L DIR-pin populate/DNP conflict — resolved (R4 populated/R5 DNP; BOM line 30
  still needs the corresponding line-item fix before assembly).
- STDRIVE101 CP/SCREF/nFAULT hardware protection — confirmed intentional
  (software/shunt-based fault detection this rev; hardware protection planned for
  rev 2). Risk-accepted by Owner, not an open question.
- PB8/BOOT0 vs I2C1_SCL — confirmed firmware-configurable via `nBOOT_SEL` option
  byte; not a bricking risk (SWD recovers regardless). Action: make option-byte
  programming a mandatory first-flash step.
- VCP RX/TX swap — confirmed likely firmware-fixable via USART `SWAP` register;
  Embedded Firmware Engineer follow-up needed to implement; does not block bring-up
  (SWD/programming path unaffected).
- Sheet numbering/revision-label inconsistency — Owner will correct.
- JP1/JP2/JP3 — confirmed deliberately DNP by default.
- Missing 24LC014 EEPROM — disregard; not applicable to this design.
- LAN9252/off-board-module theory for J9/J10 headers — confirmed correct in the
  original review pass.

## RESOLVED (2026-08-31): STL180N6F7 MOSFET backorder
Owner supplied and CKE verified STL220N6F7 as a same-package/same-pinout, spec-meeting-or-better
replacement — In-Stock 6,026 at DigiKey. See D-2026-08-31-03 in decisions.md. This closes the
"largest dollar-value line at risk" item raised in the prior entry. Remaining Owner decisions are
unchanged: STM32G431CBU6 sourcing path, XT30(2+2)PB-M.G.B connector, and AS11P2TLRQ Ron caveat.

## RESOLVED (2026-08-31): AS11P2TLRQ (U1 analog switch) replacement approved and ordered
Owner supplied primary datasheets for both AS11P2TLRQ's sibling (AS11P2TLR) and the NLAS5123MUR2G
candidate, closing the evidence-tier gap noted above. Both parts' pinouts are now confirmed
against their own manufacturer datasheets and cross-checked against this board's netlist: a
180-degree-rotated placement of NLAS5123MUR2G aligns every pin function and matches the
CAN_TERM control-logic polarity. Ron at the board's 3.3V rail is a close match. 25 units (Cut
Tape, DigiKey DK# 488-NLAS5123MUR2GCT-ND, $19.09) added to the live DigiKey cart — not checked
out. Backup BOM spreadsheet U1 row updated to "Approved" (green) with a 180-degree installation
note for assembly. See D-2026-08-31-06 in decisions.md. This closes the AS11P2TLRQ item; remaining
open items are unchanged: STM32G431CBU6 sourcing path and XT30(2+2)PB-M.G.B connector.

## RESOLVED (2026-09-03): CAN ID bit-packing formula
Owner supplied app.c/app.h, closing the item opened in D-2026-09-03-01 and tracked through
D-2026-09-03-02/03/04. Confirmed formula, sourced directly from app.c's TIM8 telemetry-broadcast
code: **CAN_ID = (FrameFunction << 7) | DeviceID** — standard CANopen COB-ID convention, 4-bit
function code high, 7-bit device ID field low, within the already-confirmed 11-bit Standard ID.
The full CAN protocol spec needed to reimplement "BHL's CAN protocol" on new clean-sheet firmware
is now complete and Tier 1 sourced: FrameFunction codes + Parameter table (motor_controller_conf.h),
Standard ID + Classic CAN (can.c), ~1 Mbps nominal bitrate (computed from main.c's FDCAN register
values), and now the ID packing formula (app.c). See D-2026-09-03-05 in decisions.md. Remaining
optional reference (not a blocker): motor_controller.c/.h, which contains the actual SDO/NMT
dispatch and FOC control loop — Owner's direction is to write that logic fresh regardless, so
this is nice-to-have context, not a gap.

## RESOLVED (2026-09-07): FDCAN1 StdFiltersNbr applied in CubeMX
Per decisions.md D-2026-09-07-10: `StdFiltersNbr` raised from 0 to 1, code regenerated clean.
Closes the CubeMX-side prerequisite noted in the item above. The actual filter content
(application code, accept-all pattern) remains deferred with Section 5 Item 5, unchanged.

## RESOLVED (2026-09-07): Current-sense ADC path added — OPAMP1/2/3 outputs now have an ADC consumer
Per decisions.md D-2026-09-07-12: ADC2 enabled, injected-conversion groups added to both ADC1
(Vopamp1) and ADC2 (Vopamp2, Vopamp3), all triggered by Timer 1's TRGO event on the rising edge,
matching BHL's proven pattern. Code regenerated clean. Closes the gap raised in the item above.
Still open, deferred (not a defect): whether the injected-conversion-complete interrupt needs
enabling in NVIC, an application-code decision belonging with the not-yet-written current-sense
read logic.

## RESOLVED (2026-09-07): TIM1 PWM period/trigger scheme now matches BHL, unblocks the ADC injected-conversion sync
Per decisions.md D-2026-09-07-14: Counter Mode -> Center Aligned mode1, Period -> 3999,
Repetition Counter -> 3, Channel4 -> Output Compare No Output (Pulse=3998, no physical pin,
avoids the PA11/FDCAN1_RX conflict), Trigger Event Selection TRGO -> Output Compare (OC4REF).
Matches BHL's working values exactly. Code regenerated clean. Closes the item above. The full
current-sense chain (OPAMP gain -> ADC injected conversion -> PWM-synced trigger) is now
internally consistent end to end at the CubeMX-configuration level; only application-code
read/scale logic and the still-EXPERIMENTAL current rating (KGR-20260830-01) remain.

## RESOLVED (2026-09-07): CAN task/dispatch architecture (Section 5 Item 5) closed at the design-decision level; ADC injected-conversion-complete NVIC question closed with real sourced evidence; one new item surfaced (RM0440 verification needed)
Per decisions.md D-2026-09-07-15 through -19 (design walkthrough with Owner, no firmware code
written — implementation happens in a separate local Claude Code session against the firmware git
repo): all five sub-questions from the 2026-09-03 firmware design phase list's item 5 are now
resolved as design decisions. Summary: hardware FDCAN filter stays accept-all (software does
device-ID/broadcast/FrameFunction dispatch, matching BHL); SDO read/write stays wire-compatible
with BHL but uses an explicit parameter lookup table instead of BHL's raw struct-byte-offset
dereference (flagged improvement); unrecognized FrameFunction values now set an error flag BHL
leaves silent (flagged improvement); dispatch runs in the FDCAN ISR except `FUNC_FLASH`, which
defers to the main loop; current-sense ties into the existing Parameter table IDs with no new
protocol work, stays SDO-poll-only (no proactive broadcast), matching BHL.

**This also resolves, with real evidence, the open question carried since D-2026-09-07-12/14 and
restated in firmware_design_kickoff.md Sections 9/11** ("whether the injected-conversion-complete
interrupt needs enabling in NVIC"): sourced directly from BHL's `powerstage.c`
(`PowerStage_updatePhaseCurrent`), the answer is no — BHL polls `HAL_ADCEx_InjectedGetValue()`
directly inside the same TIM1 10kHz periodic ISR that runs the FOC loop, with no separate NVIC
interrupt for ADC injected-conversion-complete anywhere in the source. Our design will do the same.

**New item, not previously on file:** whether the STM32G431 (believed Category-2, single-bank
flash) stalls code execution MCU-wide during a flash erase/program operation. This matters because
the CAN dispatch design (D-2026-09-07-18) defers `FUNC_FLASH` handling to the main loop specifically
to keep a potential flash-erase stall away from the 10kHz current-loop ISR — a real safety-relevant
design choice, but the underlying claim (single-bank stall behavior, actual erase/program timing for
this exact part) is Moderate confidence, general STM32G4-family knowledge, **not sourced from the
on-file STM32G431 datasheet or RM0440** (RM0440 is not currently in the knowledge base, per
firmware_design_kickoff.md Sections 7/10's existing note that the on-file PDF is the datasheet, not
the reference manual). **Recommend filing a Knowledge Gap Request to CKE for RM0440 access (or
specifically the Flash/embedded-flash-memory section)** to confirm single-bank architecture and real
erase/program timing before this is treated as a closed technical fact — the main-loop-deferral
decision itself is sound regardless of the exact mechanism, but the specific stall claim motivating
its urgency should not stay unverified indefinitely.

## RESOLVED (2026-09-07): RM0440 flash-stall Knowledge Gap Request — Owner supplied RM0440 directly; single-bank stall behavior confirmed with real timing numbers
Per decisions.md D-2026-09-07-20: Owner added `rm0440 stm32g4.pdf` (STM32G4 series reference
manual, Rev 9) to `design/incoming/`. Confirmed directly from the primary source: STM32G431/G441 are
Category 2 devices, single-bank flash only, no read-while-write capability under any configuration.
RM0440's Category-2 chapter (Section 5.3.5) states "any attempt to read the flash memory stalls the
bus" during a program/erase operation — this is a family-wide behavior (identical wording appears in
the Category 3 chapter), not a Category-2-specific quirk, and it applies to code execution itself
since instructions are fetched from flash. The on-file `STM32G431.pdf` datasheet's own Table 46
("Flash memory characteristics") gives the real numbers: page (2 KB) erase 22.02 ms typ / 24.47 ms
max, mass erase 22.13 ms typ / 24.6 ms max, single 64-bit programming 81.7 µs typ / 83.35 µs max.
This closes the KGR recommended in the entry below with Very High confidence (Tier 1, primary
source, quantified) — the design decision it informs (defer `FUNC_FLASH` handling from the FDCAN ISR
to the main loop, per D-2026-09-07-18) is unchanged, now on confirmed evidentiary footing rather
than a flagged general-knowledge inference.

## RESOLVED (2026-09-07): Bus-voltage divider ratio (Section 5 Item 3) independently re-verified against the netlist
Per decisions.md D-2026-09-07-21: R68=169k/R76=18k re-confirmed directly from `Motor Driver.NET`
(not just cited from KGR-20260830-02), topology confirmed (V+ -> R68 -> PA0/BUSV -> R76 -> GND).
ADC scaling math is fully known: full-scale 3.3V ADC = ~34.3V bus. This closes the "not yet traced
from the schematic" item. Does not decide fault/threshold behavior — that remains Section 5 Item 4
(safety/fault philosophy), still open.

## RESOLVED (2026-09-11, CKE): CLAUDE.md's D-2026-09-10-04 citation fixed -- it was never a missing entry, it was a missing path
Per the bright-line ownership test in `02_standards/knowledge_sync.md` (confirmed same day, D-KB-2026-09-11-03), D-2026-09-10-04 is a hardware finding (PC13/14/15 datasheet-sourced drive-strength/speed limit, plus a correction to prior guidance) — it does not change firmware source, build config, or a compiled parameter, so it correctly lives in the HumanoidSkillLibrary project's own `04_projects/Custom_Motor_Controller/decisions.md`, not in this repo's `docs/decisions.md`. The gap was never a missing decisions.md entry to author here; it was `CLAUDE.md` citing a bare ID without the cross-repo path, exactly the pattern `knowledge_sync.md`'s ID-namespacing rule ("never the bare ID alone") exists to prevent. Fixed by editing `CLAUDE.md`'s hardware quick-reference line to cite it as "HumanoidSkillLibrary `decisions.md` D-2026-09-10-04" instead of a bare `D-2026-09-10-04`. No new decisions.md entry needed in this repo. The underlying hardware fact (PC13/14/15 pin-domain bench check) remains open and unchanged -- only the citation was broken.
- **AS5600L register-map reuse from BHL's (non-L) AS5600 driver is not independently verified against a primary AS5600L datasheet in this repo's `docs/`.** See decisions.md D-2026-09-10-05. Flagged for a bench I2C-scan/register-readback sanity check once hardware is available.
- **TIM2 (safety watchdog) and FDCAN1's NVIC interrupt are both hand-added to `stm32g4xx_hal_msp.c`/`stm32g4xx_it.c` rather than CubeMX-generated** -- this session has no CubeMX GUI access. If/when the Owner opens this project in CubeMX and regenerates, TIM2 in particular (not in the current `.ioc` at all) needs to be added there and the hand-written init in `mode_state_machine.c` reconciled with whatever CubeMX produces, or the two will conflict. NVIC priorities chosen for TIM2 (3) and FDCAN1 (5) are placeholders, not yet cross-checked against the Motor Controls Engineer's still-unimplemented TIM1 10kHz control-loop ISR priority (which should almost certainly preempt both).
- **`HAL_TIM_PeriodElapsedCallback` is now defined (strong symbol) in `mode_state_machine.c`, handling only `TIM2`.** This is a single global weak HAL callback -- when the Motor Controls Engineer implements the TIM1 10kHz control-loop tick, they must extend this same function (or refactor it into a shared dispatcher) rather than defining a second `HAL_TIM_PeriodElapsedCallback` elsewhere, which would be a duplicate-symbol link error. Flagged prominently in `mode_state_machine.c`'s own comments as well.
- **Build state confirmed:** `cmake --preset Debug && cmake --build --preset Debug` succeeds cleanly (zero warnings) as of this pass, including a full from-scratch reconfigure+rebuild. Nothing in this pass has been tested on real hardware via the STLINK-V3SET -- this is code-only, compiled-but-unverified-on-hardware work.

## RESOLVED (2026-09-11, Motor Controls Engineer): all 5 code-review findings above fixed; one item still needs Embedded Firmware Engineer confirmation (append-only follow-up, original finding text above left unchanged)
Picked up all 5 findings from the code-review entry directly above, fixed one at a time, `cmake --preset Debug && cmake --build --preset Debug` run clean (zero warnings) after each individual fix, per task brief:

1. **Dead-time reachability -- FIXED.** `main.c`'s `MX_TIM1_Init()` `sBreakDeadTimeConfig.DeadTime` changed from `0` to `32` (~200ns at this board's 160MHz TIM1 clock), applying D-2026-09-11-01's computed recommendation. `BreakState` deliberately left at `TIM_BREAK_DISABLE` (separate, still-open fault-philosophy question, out of this fix's scope). See decisions.md D-FW-2026-09-11-06. **Still open, NOT closed by this fix:** (a) the `CR1.CKD`-at-reset-value assumption underlying the 200ns derivation was independently read and confirmed directly from `main.c` by this same role making the edit (`htim1.Init.ClockDivision = TIM_CLOCKDIVISION_DIV1`, the reset value) -- but per this session's task brief, that self-check does NOT substitute for the Embedded Firmware Engineer's own independent confirmation of the same assumption, which is still needed before this is treated as fully closed; (b) the 200ns figure itself remains a computed, NOT bench-validated value (~70% confidence, D-2026-09-11-01) -- an oscilloscope check across each half-bridge's GHS/GLS nodes is still required before any bench power-up with the gate driver connected at real bus voltage/current.
2. **`runCalibrationSequence()` mode re-check -- FIXED.** Now polls `ModeStateMachine_getMode()` at the top of every blocking-loop iteration (bus-wait, voltage-ramp, both angle-sweep passes) and bails out immediately -- motor released, `flux_offset` restored, no `ConfigStore_save()` call, no mode/error-bit write of its own -- the instant the mode is no longer `MODE_CALIBRATION`. See decisions.md D-FW-2026-09-11-02.
3. **Decimated position/velocity loop nominal-dt bug -- FIXED.** New `MotorHAL_getEncoderSampleTimestampMs()` (motor_hal.h/.c) timestamps each real encoder sample at capture time; `foc_controller.c`'s decimated loop now divides the position delta by the REAL elapsed time between the two samples actually used, falling back to `dt=0` (held velocity estimate, via `PositionController_update()`'s existing `dt_s > 1e-6f` guard) when no new sample has arrived yet, instead of a fixed nominal value that didn't match the real ~1-1.1kHz main-loop-bound encoder refresh rate. See decisions.md D-FW-2026-09-11-03.
4. **Anti-windup sign bug -- FIXED in both files.** `current_controller.c`'s `CurrentController_update()` and `position_controller.c`'s `PositionController_update()` velocity-PI branch both now gate integration on `saturated && (error * unclamped_output > 0)` (the actual output-saturation direction) instead of `error * integrator <= 0` (the integrator's own stored sign). See decisions.md D-FW-2026-09-11-04.
5. **Voltage-override magnitude clamp -- FIXED.** `MODE_VQD_OVERRIDE`/`MODE_VALPHABETA_OVERRIDE`/`MODE_VABC_OVERRIDE` in `foc_controller.c` now clamp their host-settable voltage targets to the same `v_bus/sqrt(3)` linear-SVPWM magnitude ceiling the closed-loop current controller already enforces, applied immediately before each mode's `FOC_invParkTransform`/`FOC_invClarkSVPWM`/`applyPhaseVoltages()` hand-off. See decisions.md D-FW-2026-09-11-05.

**No escalations required for findings 2-5** -- all four are pure local logic-correctness fixes with no BHL precedent to check or adopt (confirmed and stated explicitly in each corresponding decisions.md entry), consistent with the task brief's own expectation. Finding 1's only remaining open item is the EFE-confirmation flag noted above, not a new escalation.

All changes left uncommitted in the working tree per this session's task brief (no `git commit`/`git add` run).

**Update (2026-09-11, same day):** the above 5 fixes were subsequently committed (Owner-requested,
outside this entry's original task brief) — see git log, commit "Fix 5 code-review findings in FOC
implementation". A follow-up `/code-review medium` pass was then run against the resulting working
tree and found 2 new items, both since fixed -- see the entry immediately below this one for detail
rather than editing this paragraph further (append-only).

## RESOLVED (2026-09-11): 3 more of the 13 deferred `/code-review xhigh` findings fixed (mode-transition PWM-enable race, ADC1 regular-conversion re-entrancy, encoder torn-read timestamp)
Continuing the deferred list above at the Owner's request. Each independently re-verified against
source before fixing (same standard as the entry above's 2 critical fixes) -- see decisions.md
D-FW-2026-09-11-11 for full detail on each:
3. **Mode-transition PWM-enable race -- FIXED.** `ModeStateMachine_setMode()` now writes `s_mode`
   immediately before each `MotorHAL_enablePWM()` call site, not only at the function's
   end-of-function write, closing the window where a TIM1 preemption could see the stale
   pre-transition mode while PWM was already physically live.
4. **ADC1 regular-conversion re-entrancy -- FIXED.** `BusVoltage_read()`'s
   Start/PollForConversion/GetValue/Stop transaction is now wrapped in a
   `__disable_irq()`/`__enable_irq()` critical section. **Correction to the original finding:** the
   review's "up to 10ms ISR stall" failure scenario does not match `HAL_ADC_Start()`'s actual
   source (it returns `HAL_BUSY` immediately if a conversion is already ongoing, never entering
   `PollForConversion`) -- the real hazard, confirmed by direct read, is a `DR`-register data race
   (regular-group `ADSTART` auto-clears on completion, so a preemption in the narrow post-EOC
   window can let the preempting context start a new conversion and race for the same register),
   not a stall.
5. **Encoder torn-read timestamp -- FIXED.** Timestamp capture moved from `motor_hal.c` (stamped
   after `AS5600_update()` fully returns) into `as5600.c` itself (stamped immediately after
   `raw_angle` is written, before the second/STATUS I2C read even starts) -- a new
   `AS5600_HandleTypeDef.raw_angle_tick_ms` field. Confirmed this was NOT a rare edge case: the
   ~800-900us I2C transaction vastly exceeds TIM1's 100us tick period, so the old torn-read window
   was hit on essentially every single poll, not occasionally.

`cmake --build --preset Debug` verified clean (zero warnings). No BHL precedent needed for any of
the three (architecture/timing-specific to this board, not ported code). 10 of the original 15
findings now remain deferred (6-15 above, minus nothing further resolved yet).

## RESOLVED (2026-09-11): all remaining 10 deferred `/code-review xhigh` findings (6-15) fixed -- all 15 of the original list now closed
Completed the deferred list at the Owner's continued request. See decisions.md D-FW-2026-09-11-12
for full detail on each:
6. **CAN telemetry corrupted during MODE_CALIBRATION -- FIXED.** `i_q_measured`/`i_d_measured`/
   `torque_measured` are now frozen (not updated) during `MODE_CALIBRATION`, since `theta_e` is
   deliberately hijacked for the calibration sweep's own raw-mechanical-angle math during that
   window. Position/velocity telemetry confirmed NOT affected (angle source is theta_e-independent)
   and left ungated.
7. **`MODE_VABC_OVERRIDE` combined-magnitude clamp gap -- FIXED.** Now computes the equivalent
   alpha-beta vector via `FOC_clarkTransform()` and uniformly scales all 3 phases if it exceeds
   `v_limit`, instead of clamping each phase independently.
8. **`ModeStateMachine_setErrorBits()` non-atomic RMW race -- FIXED.** Wrapped in
   `__disable_irq()`/`__enable_irq()`; 3 other direct `s_error |=` write sites in the same file
   (bypassing the function) routed through it instead.
9. **Pre-commit hook regex missing H3 (`###`) decisions.md entries -- FIXED.** Both the match and
   exclusion patterns broadened from `^\+## D-` to `^\+#{2,3} D-`. Sanity-tested against synthetic
   H2/H3 valid/invalid lines.
10. **Stale dead-time warnings in `foc_controller.h`/`motor_hal.h` -- FIXED.** Both rewritten to
    reflect that `DeadTime=32` was actually applied (D-FW-2026-09-11-06), and what specifically
    remains open (independent EFE confirmation of the `CKD` assumption; bench oscilloscope check;
    `BreakState` unchanged/still open).
11. **No abort check around the ~100ms `MotorHAL_calibrateCurrentOffsets()` call -- FIXED.**
    Bracketed with `calibrationAborted()` checks before and after, routed into the function's
    existing abort-handling tail (not a bare early return, which would have skipped restoring
    `pole_pairs`/`flux_offset`). Note: the original "frozen ADC reads" framing no longer applies on
    its own since D-FW-2026-09-11-10 already fixed `MotorHAL_disablePWM()` to keep TIM1's
    counter/TRGO running -- but running/persisting a calibration step after an abort was requested
    is still wrong regardless.
12. **`ConfigStore_save()`'s return value discarded -- FIXED.** Now checked; sets
    `ERROR_CALIBRATION_ERROR` on failure (no dedicated "persistence failed" bit exists; a new one
    was judged out of scope). Live-applied flux_offset deliberately not reverted on a save failure.
13. **Non-`volatile` ISR/main-loop-shared state -- FIXED for `s_pole_pairs`/`s_flux_offset_rad`.**
    `s_encoder_sample_tick_ms` no longer exists as a separate variable (folded into
    `AS5600_HandleTypeDef.raw_angle_tick_ms`). **Known remaining gap, not fixed:** `s_encoder`
    itself (the `AS5600_HandleTypeDef` instance) is also main-loop-written/ISR-read but not
    `volatile` -- fixing that would require volatile-qualifying every `AS5600_*()` function
    signature in `as5600.h`/`.c` too, judged too invasive for this pass. Flagging for a future pass.
14. **Calibration sweep double-sampling the absolute-zero rotor position -- FIXED.** Forward loop
    bound changed to exclude the redundant wrap-around endpoint; backward loop's start index
    adjusted to match -- both now sample exactly the same set of distinct positions, once per
    direction.
15. **`main.c` boot ordering (CAN before ADC/TIM1 ready) -- FIXED.** The
    `HAL_ADCEx_InjectedStart()`/`HAL_TIM_Base_Start_IT()` block moved to run before
    `CANDispatch_init()`, closing the window structurally instead of relying solely on the existing
    "neutral duty set first" mitigation.

`cmake --build --preset Debug` verified clean (zero warnings) after each fix in this batch,
confirmed incrementally. No BHL precedent needed for any of the 10 (all architecture/repo-specific,
not ported code).

**Still open, genuinely not addressed by any entry in this whole series:**
- The `s_encoder` (`AS5600_HandleTypeDef`) `volatile`-qualification gap noted under finding 13
  above.
- ~~3 lower-priority items the original `/code-review xhigh` review noted but did not detail~~ --
  **RESOLVED, see entry below.**

## RESOLVED (2026-09-11): the 3 previously-undetailed lower-priority `/code-review xhigh` items investigated and fixed
Per Owner request to also address the 3 items above (cut from the original review's 15-slot
ranking, never detailed beyond a one-line label). Each had to be independently investigated from
scratch -- no prior description existed to inherit. See decisions.md D-FW-2026-09-11-13 for full
detail:
1. **Calibration voltage-ramp lag -- FIXED.** `runCalibrationSequence()`'s voltage-ramp loop
   computed `phase_current` from feedback fetched BEFORE that same iteration's voltage was applied
   -- the exit condition always checked one iteration behind, so the loop always applied one extra
   voltage step beyond what was needed. Reordered to apply-voltage -> delay -> measure -> compute,
   so the exit check now reflects the voltage actually just applied.
2. **Dormant `position_offset` read/write asymmetry -- FIXED.**
   `PositionController_setPositionTarget()` adds `position_offset` on the way in, but
   `FocController_getPositionMeasuredPtr()` (the CAN telemetry pointer) returned the raw
   `position_measured` field, bypassing the (never-called) offset-subtracting getter entirely.
   Confirmed `position_offset` has no setter anywhere (provably always 0.f today, so this was purely
   latent) but would have broken host round-trip consistency the moment it's ever wired up. Added a
   `position_measured_reported` field (kept in sync inside `PositionController_update()`) and
   pointed the telemetry accessor at it instead -- internal control math untouched.
3. **Missing sign-guard on `v_limit` -- FIXED.** `FOC_clampVectorMagnitude()`'s (and the
   structurally identical `MODE_VABC_OVERRIDE` inline logic's) scale factor `limit/mag` would go
   negative if `limit` were ever negative, flipping the clamped vector's sign/direction instead of
   safely zeroing it. Not currently reachable (`v_limit` is always `v_bus`-derived, and
   `BusVoltage_read()` cannot return negative) -- a defensive fix. Both now guard `limit <= 0` by
   forcing the output straight to zero.

`cmake --build --preset Debug` verified clean (zero warnings). No BHL precedent needed for any of
the 3 (control-loop correctness/defensive-programming, not ported code).

**This closes the entire `/code-review xhigh` multi-agent sweep** -- all 15 ranked findings plus
these 3 extras are now fixed. The one remaining known gap from the whole series is the `s_encoder`
`volatile`-qualification item noted above, deliberately left open (bigger, more-invasive
ripple-effect change).

## RESOLVED (2026-09-11): activate the pre-commit hook -- restoring a record that went missing from this file
This item (`git config core.hooksPath hooks` not yet run) was originally opened in this file
earlier the same day. It's since been done and independently confirmed twice: once by whichever
session ran the command and appended a matching resolution to the knowledge library's own copy of
this item (`HumanoidSkillLibrary/04_projects/Custom_Motor_Controller/open_gaps.md`), and again by a
later CKE session that read `.git/config` directly and found `hooksPath = hooks` under `[core]`.
The hook is genuinely active. **This entry exists because the original OPEN item in *this* file
was overwritten rather than marked RESOLVED** -- likely as an incidental side effect of the
code-review entry directly above being added in the same spot, not a deliberate edit -- leaving no
record here that the item had ever been tracked or closed, even though the knowledge library's
mirrored copy correctly kept its history. See the knowledge library's decisions.md
D-KB-2026-09-11-06 for the full finding. No further action needed on the hook itself; noting this
so the append-in-place-for-resolutions convention (already followed everywhere else on this page)
gets a clean track record here too.

## RESOLVED (2026-09-11): `s_encoder` (`AS5600_HandleTypeDef`) volatile-qualification gap -- the one remaining item from the `/code-review xhigh` series
Per Owner request, closed the single known gap left open across the whole `/code-review xhigh`
series (first flagged under the "13 findings deferred" entry's finding 13, restated in every
resolution entry since). See decisions.md D-FW-2026-09-11-14 for full detail: `motor_hal.c`'s
`s_encoder` is now `volatile` (it's shared between the main loop and the 10kHz TIM1 ISR, same
pattern as `s_pole_pairs`/`s_flux_offset_rad`), and all 4 `AS5600_*()` function signatures in
`as5600.h`/`.c` were updated to accept `volatile`-qualified pointers to match -- passing a
`volatile` object's address to a plain-pointer-typed function silently discards the qualifier,
which would have defeated the whole fix. Confirmed via grep that `motor_hal.c` is the only caller
of any `AS5600_*()` function -- a fully contained, 4-signature change. `cmake --build --preset Debug`
verified clean (zero warnings), confirming no call site was missed.

**The entire `/code-review xhigh` multi-agent sweep -- all 15 ranked findings, the 3
previously-undetailed extras, and this volatile-qualification gap -- is now fully closed with no
known remaining items.**

## RESOLVED (2026-09-12): CAN_ERROR_RX_FAULT/TX_FAULT bit collision with ERROR_GENERAL/ERROR_ESTOP -- see decisions.md D-FW-2026-09-12-02

Found while answering a CAN-protocol documentation question (not a formal review pass) and fixed
same-session. `can_dispatch.h`'s `CAN_ERROR_RX_FAULT`(was 0x0001)/`CAN_ERROR_TX_FAULT`(was 0x0002)
collided with `mode_state_machine.h`'s `ERROR_GENERAL`(0x0001)/`ERROR_ESTOP`(0x0002) once OR'd
together into `main.c`'s single `PARAM_ERROR` word. This was previously (incorrectly) noted above
as "dormant" -- it is not: `CAN_ERROR_RX_FAULT` is set on any malformed or unrecognized CAN frame,
so the collision is live on ordinary bus traffic. Fixed by repointing the two `can_dispatch.h`
defines at the bit positions `mode_state_machine.h` already reserved for this
(`ERROR_CAN_RX_FAULT`/`ERROR_CAN_TX_FAULT`, 0x0400/0x0800) but never wired up. No remaining open
item here. **PIN REMAPPING: NONE.**

Clean reconfigure + full rebuild (`cmake --preset Debug` then
`cmake --build --preset Debug --clean-first`) verified: 46/46 objects, zero warnings, zero errors.

<!-- Moved 2026-09-27 by Embedded Firmware Engineer triage, full text unchanged except the appended RESOLVED line. -->

## UPDATED (2026-09-03): CAN protocol carryover decided; new open item — CAN ID bit-packing not yet confirmed
Owner decided: keep BHL's CAN protocol, target the NVIDIA Jetson Orin Nano Super as host (closes
the open question from the prior update). Jetson Orin Nano Super has one native CAN controller
(NVIDIA `mttcan` SocketCAN driver, J17 header CAN_RX/CAN_TX, needs external transceiver same as
any CAN node) supporting 10 kbps-1 Mbps classic CAN and CAN-FD up to 15 Mbps if ever needed —
confirmed against NVIDIA's own Jetson Linux Developer Guide (Tier 1). Re-read
`motor_controller_conf.h` in full and confirmed the concrete protocol content to preserve:
CANopen-style `FrameFunction` codes (NMT/SYNC-EMCY/TIME/4xPDO-pairs/SDO-pair/FLASH/HEARTBEAT),
`DEVICE_CAN_ID` node range [1,63], and a full `Parameter` addressing table (0x000-0x140+).

**New open item:** the exact bit-packing of FrameFunction + DeviceID into the 11-bit standard
CAN identifier is NOT in `motor_controller_conf.h` or `main.c` (both on file) — must live in a
CAN driver/comms source file not yet acquired. Standard CANopen packing (function code high
bits, node ID low bits) is a plausible inference from the enum shape but is NOT sourced/
confirmed. **Owner decision or additional source needed** before new firmware hard-codes any
specific COB-ID packing: either supply the Recoil CAN driver source file, or make an explicit
call to formalize the packing (which still counts as "keeping the protocol" — same function
codes and parameter table either way). See D-2026-09-03-01 in decisions.md.

RESOLVED 2026-09-27, D-2026-09-03-05

## UPDATED (2026-09-03): CAN ID bit-packing — partially resolved by can.c
Owner-supplied `can.c` (generic FDCAN driver wrapper, archived to
Sources/Web/BHL/Recoil/can.c) confirms Recoil's CAN traffic is Standard (11-bit) ID, Classic CAN
only (not CAN-FD) — both now Tier 1 confirmed, and both good news for Jetson Orin Nano Super
compatibility (native `mttcan` driver handles Standard ID Classic CAN natively, no FD needed).
**Still open:** the actual formula packing `FrameFunction` (4 bits) + `DEVICE_CAN_ID` (6 bits)
into the 11-bit identifier is not in can.c — that file treats the CAN ID as an opaque value
already built by a higher layer. Still need either that higher-layer comms/protocol source file
or an explicit Owner/EE decision on the packing scheme before new firmware hard-codes one. See
D-2026-09-03-02 in decisions.md.

RESOLVED 2026-09-27, D-2026-09-03-05

## UPDATED (2026-09-03): can.h supplied — interface confirmed, bit-packing item unchanged
Owner-supplied `can.h` (header for the can.c driver already on file) archived to
Sources/Web/BHL/Recoil/can.h. Confirms the CAN_Frame struct/enum interface; contains no
FrameFunction/DEVICE_CAN_ID/Parameter references, so it does not resolve the ID bit-packing open
item from D-2026-09-03-02 — that item is unchanged and still needs a comms/protocol-layer
source file (not yet supplied) or an explicit Owner/EE packing decision. See D-2026-09-03-03 in
decisions.md.

RESOLVED 2026-09-27, D-2026-09-03-05

## NEW (2026-09-07): Current-sense signal path has no ADC consumer — OPAMP1/2/3 gain chain (this session's work) cannot currently be read by firmware
Per decisions.md D-2026-09-07-11 (code review of generated `.c`/`.h` files): `main.c`'s
`MX_ADC1_Init()` has one regular channel only (bus voltage, PA0) and no injected channels; ADC2
is not enabled as a peripheral anywhere in the project (`.ioc` `Mcu.IPNb=12` list confirmed, no
ADC2). Since OPAMP1's internal output is only reachable via ADC1 and OPAMP2/OPAMP3's only via
ADC2, none of the three PGA outputs configured in D-2026-09-07-02 through -07 have a path into
the digital domain as currently generated. This is a real blocker for reading any phase current,
not yet a CubeMX task the Owner has started. BHL's working reference pattern (ADC1: injected,
3 conversions, `T1_TRGO`-triggered, rank1=`VOPAMP1`; ADC2: injected, 2 conversions, same trigger,
rank1=`VOPAMP2`, rank2=`VOPAMP3_ADC2`) is recorded in D-2026-09-07-11 as the pattern to follow
when this is actioned. Recommend prioritizing this before hardware bring-up — the current-sense
chain is otherwise non-functional even though the analog gain stage is correctly configured.

RESOLVED 2026-09-27, D-2026-09-07-12

## NEW (2026-09-07): TIM1 has no real PWM period/trigger configured, blocks the new ADC injected-conversion sync from doing anything useful
Per decisions.md D-2026-09-07-13 (second full code-review pass): `MX_TIM1_Init()` is still at
CubeMX generic defaults, up-counting, Period=65535, MasterOutputTrigger=TIM_TRGO_RESET, no CH4
configured. BHL's working reference uses center-aligned counting, Period=3999, a dedicated CH4
(pulse=3998) whose OC4REF drives TRGO, giving a periodic PWM-synced ADC trigger. Without this,
the ADC1/ADC2 injected conversions just wired up (D-2026-09-07-12) have nothing reliable to
trigger from. This is a PWM-architecture decision (switching frequency, counting mode, trigger
generation) that belongs to the Embedded Firmware Engineer / Motor Controls Engineer per Section
5 Item 1 of firmware_design_kickoff.md — mirroring BHL's exact values is a reasonable starting
point (same MCU, same 160MHz TIM1 clock, reproduces the same ~10kHz PWM/sample rate) but is not
yet an Owner or engineer decision. Not yet actioned.

RESOLVED 2026-09-27, D-2026-09-07-14

## NEW/RESOLVED (2026-09-11): `/code-review medium` follow-up pass on the just-committed FOC fix set -- 2 findings, both fixed same-session
Ran `/code-review medium` against the working tree right after the 5-finding fix set above was
committed. Findings, ranked most-severe first, both fixed immediately (not left open):
1. **`motor_hal.c`'s `MotorHAL_pollEncoder()` stamped the new encoder-sample timestamp
   unconditionally, even when `AS5600_update()`'s I2C read fails** -- a regression in the D-FW-
   2026-09-11-03 real-dt fix itself: `as5600.c` leaves `raw_angle` unchanged on a failed
   transaction, but the timestamp advanced anyway, so a run of failed polls followed by one success
   could make the real elapsed-time-based dt calculation read far too short, producing an
   artificial velocity spike into the velocity-PI loop. **FIXED:** timestamp now only written on
   `AS5600_update() == HAL_OK`. See decisions.md D-FW-2026-09-11-07.
2. **Duplicated vector-magnitude clamp math** between `current_controller.c`'s final P+I clamp and
   `foc_controller.c`'s voltage-override clamp (`clampVoltageVector2()`, added by the fix set
   above) -- pure maintainability issue, not a correctness bug. **FIXED:** factored into one shared
   `FOC_clampVectorMagnitude()` inline helper in `foc_math.h`; both call sites now use it. See
   decisions.md D-FW-2026-09-11-07.

`cmake --build --preset Debug` verified clean (zero warnings) after both fixes applied together.
No BHL precedent needed for either (both are this board's own driver/math-layer code, not ported).

**Update (2026-09-11, same day):** the above 2 fixes were committed (Owner-requested). A further
`/code-review high` pass then found 2 more findings, both fixed same-session -- see the entry
immediately below rather than editing this paragraph further (append-only).

RESOLVED 2026-09-27, D-FW-2026-09-11-07

## NEW/RESOLVED (2026-09-11): `/code-review high` follow-up pass -- 2 more findings, both fixed same-session
Ran `/code-review high` against the working tree right after the entry above's 2-finding fix set
was committed. Findings, both fixed immediately:
1. **`AS5600_update()`'s return value didn't distinguish "angle not refreshed" from "angle
   refreshed but the follow-on STATUS read also failed."** `as5600.c` writes `dev->raw_angle` as
   soon as the first (RAW_ANGLE) I2C read succeeds, but the function used to return non-`HAL_OK` if
   the *second* (STATUS) read also failed -- so `motor_hal.c`'s `MotorHAL_pollEncoder()` (whose
   HAL_OK-gated timestamp write was just added by the entry above) would skip stamping the sample
   timestamp on a STATUS-only I2C failure even though the angle itself was genuinely fresh,
   silently reintroducing the exact dt-corruption bug that same entry had just fixed -- via the
   second I2C transaction instead of no transaction at all. **FIXED:** `AS5600_update()` now
   returns `HAL_OK` whenever the RAW_ANGLE read succeeds, independent of the STATUS read's outcome;
   `as5600.h`'s doc comment states this contract explicitly. `motor_hal.c` needed no code change,
   only a comment update. See decisions.md D-FW-2026-09-11-08.
2. **A third, previously-missed copy of the vector-magnitude clamp math.**
   `current_controller.c`'s `(i_q_target, i_d_target)` clamp still hand-rolled the same
   `sqrtf`+scale pattern the prior entry's dedup was meant to eliminate -- that pass only found 2
   of the 3 duplicates. **FIXED:** switched to the same shared `FOC_clampVectorMagnitude()` helper
   the other two sites already use. See decisions.md D-FW-2026-09-11-08.

`cmake --build --preset Debug` verified clean (zero warnings) after both fixes. No BHL precedent
needed for either. Left uncommitted as of this entry -- Owner to decide whether/when to commit.
**Correction (2026-09-11, same day, flagged by a `/code-review xhigh` pass):** this sentence
became stale the instant these 2 fixes were committed (`git commit` landed them in commit
`e14137d`, same day) -- they were NOT left uncommitted for long; see the entry below for the
`/code-review xhigh` pass that caught this and what it found.

RESOLVED 2026-09-27, D-FW-2026-09-11-08

## NEW/RESOLVED (2026-09-11): `/code-review xhigh` follow-up pass -- `ERROR_ENCODER_FAULT` wired (passive report only), duplicated comments trimmed, stale sentence above corrected
Ran `/code-review xhigh` against the working tree right after the entry above's 2-finding fix set
was committed (`e14137d`). Findings:
1. **`dev->fault`/`AS5600_isMagnetDetected()` were never actually consumed anywhere in the
   firmware**, despite `as5600.h`'s own doc comment (added by the entry above) telling callers to
   check it -- an encoder losing magnet lock or every STATUS I2C read failing would set the flag
   with zero downstream consequence (no CAN fault frame, no mode transition, no safe-stop).
   **FIXED (report-only):** `mode_state_machine.h` already had an unused `ERROR_ENCODER_FAULT` bit
   defined -- `MotorHAL_pollEncoder()` now sets it via `ModeStateMachine_setErrorBits()` whenever
   `s_encoder.fault` is set, matching the already-adopted passive-fault-reporting convention
   (D-2026-09-10-02). Deliberately does NOT force a mode change or disable PWM -- what automatic
   response (if any) an encoder fault should trigger is a fault-philosophy decision, same category
   as the still-open bus over/undervoltage response item above, not invented here. See
   decisions.md D-FW-2026-09-11-09.
2. **The `AS5600_update()` HAL_OK-contract rationale was restated in near-duplicate prose across
   5 locations** (`as5600.h`, `as5600.c`, `motor_hal.c`, plus this file and decisions.md).
   **FIXED for the 3 code-comment copies:** `as5600.c`/`motor_hal.c` now just point at `as5600.h`'s
   doc comment (kept as the one authoritative statement) instead of each restating it in full. The
   decisions.md/open_gaps.md copies were deliberately left as-is -- this project's append-only
   decision-log convention means each entry is meant to be a self-contained historical record, not
   something subject to single-sourcing. See decisions.md D-FW-2026-09-11-09.
3. **The stale "Left uncommitted" sentence** in the entry directly above -- see the correction note
   appended there.

`cmake --build --preset Debug` verified clean (zero warnings). No BHL precedent needed (finding 1
uses this repo's own already-defined enum value; findings 2/3 are documentation-only).

RESOLVED 2026-09-27, D-FW-2026-09-11-09

## NEW (2026-09-11): `/code-review xhigh` (multi-agent sweep) -- 15 findings, 2 fixed (independently verified critical), 13 deferred here for triage
Ran `/code-review xhigh` (a multi-phase, multi-agent deep sweep) against the working tree right
after the entry above was committed (`9198acf`). Returned 15 findings, a much larger batch than
prior passes. The Owner was asked how to scope this given the size/severity and chose: fix the 2
most severe (independently verified against source before fixing, not taken on the review's word
alone), defer the rest here rather than working through all 15 in one pass.

**FIXED (2, both independently re-verified against source):**
1. **`config_store.c`'s `applyDefaults()` still set `pole_pairs = 1U`**, contradicting
   `decisions.md` D-2026-09-10-09's own explicit claim that this field had already been changed to
   14 alongside `motor_hal.c` -- it never actually was (confirmed by direct read + `git` history).
   On any boot with blank/unformatted flash, this silently overwrote the correct 14 default,
   breaking commutation-angle math and persisting the wrong value back to flash on any subsequent
   calibration. **FIXED:** now sets `pole_pairs = 14U`, actually fulfilling the already-recorded
   D-2026-09-10-09 decision.
2. **TIM1's counter can permanently stop while the device sits in `MODE_IDLE`** (its normal
   resting state), halting the whole 10kHz control loop and ADC-injected current-sense sampling
   until the device happens to re-enter `MODE_CALIBRATION` or a closed-loop mode. Traced through
   the actual HAL macro source (`stm32g4xx_hal_tim.h`) to confirm: `HAL_TIM_PWM_Stop()` clears
   `CR1.CEN` once every channel is disabled, which `MotorHAL_disablePWM()` always triggers (it
   stops all 6 channels), and `MODE_IDLE`/`MODE_DISABLED`/`MODE_DEBUG` never call
   `MotorHAL_enablePWM()` to restart it. A prior fix (D-2026-09-10-10) tried to prevent exactly
   this with a one-time boot-time `HAL_TIM_Base_Start_IT()` call, but that reasoning didn't survive
   a later `HAL_TIM_PWM_Stop()` call re-clearing CEN. **FIXED:** `MotorHAL_disablePWM()` now
   force-re-enables CEN (`__HAL_TIM_ENABLE()`) immediately after its existing Stop calls -- safe,
   since those same calls already clear `BDTR.MOE`, so physical gate-driver outputs stay off
   regardless of the counter running.

Both logged as decisions.md D-FW-2026-09-11-10, `cmake --build --preset Debug` verified clean.

**DEFERRED (13, reported by the review but NOT independently re-verified by this role beyond what's
summarized below -- treat as unconfirmed until triaged):**
3. Race condition: `ModeStateMachine_setMode()` calls `MotorHAL_enablePWM()` several instructions
   before its final `s_mode = mode` write, with no critical section, across 3 different interrupt
   priorities -- a higher-priority ISR (TIM1, priority 2) can act on the stale pre-transition mode
   while PWM is already physically re-enabled (e.g. during a TIM2-watchdog-triggered
   MODE_DAMPING transition).
4. ADC re-entrancy: `MotorHAL_getFeedback()`'s `BusVoltage_read()` does a blocking
   `HAL_ADC_Start/PollForConversion/Stop` on `hadc1`; now called from both the main loop and the
   10kHz TIM1 ISR (this diff's own addition), which can preempt mid-conversion and race for the
   same ADC state machine/EOC flag -- potentially stalling the ISR for up to the full timeout.
5. `MotorHAL_pollEncoder()` stamps the sample timestamp only after `AS5600_update()` fully
   returns, but `raw_angle` is written ~400-500us earlier (after just the first I2C read) --
   if TIM1 preempts mid-call, a (fresh-angle, stale-timestamp) pair is observable, reintroducing a
   narrower version of the dt-corruption bug D-FW-2026-09-11-07/-08 fixed.
6. `FocController_tick()` unconditionally computes/exposes `i_q_measured`/`i_d_measured`/
   `torque_measured` via `theta_e` every tick, even during `MODE_CALIBRATION` when
   `runCalibrationSequence()` has hijacked `theta_e` for its own raw-mechanical-angle purposes --
   a host polling those CAN parameters during calibration reads meaningless values (and
   `torque_measured`'s low-pass filter carries the corruption ~5-10 ticks past calibration's end,
   since `PositionController_reset()` never resets it).
7. `MODE_VABC_OVERRIDE` clamps `v_a`/`v_b`/`v_c` independently via `FOC_clampf()`, unlike
   `MODE_VQD_OVERRIDE`/`MODE_VALPHABETA_OVERRIDE`'s joint `FOC_clampVectorMagnitude()` -- combined
   vector magnitude can exceed the linear-SVPWM ceiling by ~33% for a combination that passes each
   independent per-phase check.
8. `ModeStateMachine_setErrorBits()`'s `s_error |= bits` is a non-atomic read-modify-write called
   from 3+ priority contexts, including the new high-frequency main-loop `ERROR_ENCODER_FAULT`
   caller added by D-FW-2026-09-11-09 -- a race can silently drop a bit set by a preempted ISR
   (e.g. `ERROR_WATCHDOG_TIMEOUT` lost under a main-loop encoder-fault report).
9. **`hooks/pre-commit`'s own enforcement regex, `^\+## D-`, only matches exactly two `#`
   characters** -- an `### D-...` (H3) entry, the style this repo's own decisions.md already used
   for 14 entries (D-2026-09-07-22 through D-2026-09-11-01), is silently invisible to the D-FW-
   format check the hook exists to enforce.
10. `foc_controller.h`'s top-level dead-time safety-warning paragraph still says DeadTime is
    unset/unfixed, but `main.c` set it to 32 back in D-FW-2026-09-11-06 -- stale, and specifically
    omits the real remaining caveat (CKD assumption still needs independent EFE confirmation).
11. `runCalibrationSequence()`'s ~100ms `MotorHAL_calibrateCurrentOffsets()` call has no
    `calibrationAborted()` check around it, unlike every other stage of the same function -- a
    mode change mid-call stops TIM1's TRGO/ADC-injected trigger (via `MotorHAL_disablePWM()`) but
    the offset-averaging loop keeps reading now-frozen ADC values into the persisted zero offset.
12. `runCalibrationSequence()`'s final `ConfigStore_save()` call discards its `HAL_StatusTypeDef`
    return -- a flash-programming failure after a successful calibration is never detected/reported;
    the next power cycle silently reverts to defaults.
13. `s_pole_pairs`/`s_flux_offset_rad`/`s_encoder_sample_tick_ms` (`motor_hal.c`) are shared between
    main-loop/calibration writers and the 10kHz ISR reader but not qualified `volatile`, unlike
    `s_mode`/`s_error`/`s_calibration_requested` -- currently masked by real cross-TU function calls
    at `-O0`/`-Os` without LTO, but fragile against a future inlining/LTO change.
14. Calibration sweep samples the rotor's absolute-zero position twice as heavily as every other
    position (forward+backward sweep both include index 0 and the wrap-around endpoint) -- a small
    systematic skew in the averaged `flux_offset`, unrelated to actual motor physics.
15. `main.c`'s boot order lets `CANDispatch_init()` (which can synchronously call
    `MotorHAL_enablePWM()` via an NMT mode-change frame) run before
    `HAL_ADCEx_InjectedStart()`/`HAL_TIM_Base_Start_IT(&htim1)` later in the same sequence -- a CAN
    frame landing in that narrow window could enable PWM before current-sense data exists and
    before `FocController_tick()` is wired to fire. Reported as mitigated in practice (neutral duty
    is always set immediately before `MotorHAL_enablePWM()`) but not structurally prevented.

Also noted by the review but not detailed above (cut from the original 15-slot ranking, per the
review's own note, but flagged as real/low-severity, worth a follow-up look): a calibration
voltage-ramp lag, a dormant position_offset read/write asymmetry, and a missing sign-guard on
`v_limit`.

RESOLVED 2026-09-27, D-FW-2026-09-11-12

## NEW (2026-09-12): Follow-up fix -- `MODE_DAMPING` bypassed the SW-024 flash-operation inhibit -- see decisions.md D-FW-2026-09-12-06 / docs/software_issues.md SW-031

Immediately after the fifth pass landed, an independent reviewer found SW-024's flash-op inhibit
had been applied to `MODE_CALIBRATION` and the closed-loop group but missed the third
`MotorHAL_enablePWM()` call site, `MODE_DAMPING` -- confirmed real and fixed with the identical
check. **RESOLVED:** SW-031. **PIN REMAPPING: NONE** (single added `if` guard in
`mode_state_machine.c`). Incremental rebuild clean (2/2 objects, zero warnings); no new host test
needed (single guard on an already-tested path).

RESOLVED 2026-09-27, SW-031

## NEW (2026-09-12): Second follow-up fix -- calibration's own flash save never acquired the SW-024 reservation -- see decisions.md D-FW-2026-09-12-07 / docs/software_issues.md SW-032

Same reviewer found `runCalibrationSequence()`'s own end-of-sequence `ConfigStore_save()` call --
the original motivating case for the PWM-disable-before-save ordering (SW-006/SW-019) -- never
used SW-024's flash-op reservation at all, since `ModeStateMachine_beginFlashOp()` can't be called
from `MODE_CALIBRATION` (it requires `!isEnergized()`). Fixed with a new atomic
`ModeStateMachine_completeCalibrationAndReserveFlash()` that verifies mode, transitions to
`MODE_IDLE`, and reserves the flash op as one uninterruptible step. **RESOLVED:** SW-032. **PIN
REMAPPING: NONE** (`mode_state_machine.h`/`.c`, `foc_controller.c` only). Incremental rebuild clean,
zero warnings; no new host test (cross-module ISR/main-loop concurrency behavior, not pure logic).

RESOLVED 2026-09-27, SW-032

## NEW (2026-09-12): Fourth follow-up fix -- calibration used unchecked/unrefreshed bus voltage at startup and throughout its sweep -- see decisions.md D-FW-2026-09-12-09 / docs/software_issues.md SW-034

SW-026's checked bus-voltage acquisition only ever reached the voltage-ramp loop -- the initial
wait loop, the initial voltage application, and both sweeps (plus their settling delays) all
discarded the result, and the runtime freshness gate never applies to `MODE_CALIBRATION`. Fixed by
checking every acquisition site (6 total) in `runCalibrationSequence()`, reusing the same
check-then-`cal_failed` pattern already used for the ramp loop. **RESOLVED:** SW-034. **PIN
REMAPPING: NONE** (`foc_controller.c` only). Incremental rebuild clean; no new host test (pure
sequencing around an already-tested boolean primitive).

RESOLVED 2026-09-27, SW-034

## NEW (2026-09-12): Seventh follow-up fix -- calibration could reserve flash after a different calibration session re-enabled PWM -- see decisions.md D-FW-2026-09-12-12 / docs/software_issues.md SW-037

SW-032's flash-reservation fix checked only `s_mode == MODE_CALIBRATION`, which cannot distinguish
a calibration attempt's OWN session from a DIFFERENT, later attempt also sitting in
MODE_CALIBRATION -- two queued CAN requests processed back-to-back in one FDCAN ISR invocation
(`HAL_FDCAN_RxFifo0Callback`'s drain loop) can take the mode IDLE then back to CALIBRATION while
the original attempt is still paused mid-tail, letting it persist its own stale result under the
new attempt's identity. Also, live `MotorHAL`/`ConfigStore` state was mutated with the computed
result BEFORE this ownership check even ran. Fixed with a monotonic
`ModeStateMachine_getCalibrationGeneration()` counter, captured at dispatch time and re-verified
(alongside a second atomic PWM-disable confirmation) inside
`ModeStateMachine_completeCalibrationAndReserveFlash()`; the computed `flux_offset` now stays a
local variable until that ownership check succeeds. **RESOLVED:** SW-037. **PIN REMAPPING: NONE**
(`mode_state_machine.h`/`.c`, `foc_controller.c` only). Clean full rebuild (46/46 objects); 57/57
host characterization tests pass, including a bug-reproduction case.

RESOLVED 2026-09-27, SW-037

## NEW (2026-09-12): Eighth follow-up fix -- controller resets ran after the flash inhibit was released, racing the 10kHz control ISR -- see decisions.md D-FW-2026-09-12-13 / docs/software_issues.md SW-038

Calibration's completion tail released the flash-op inhibit and then directly called
`CurrentController_reset()`/`PositionController_reset()` from the main loop -- each several
sequential, non-atomic field writes -- with nothing stopping a CAN-requested energized mode from
being entered in between and `FocController_tick()` (10kHz TIM1 ISR) actively computing output
against the same structures mid-reset. Found on inspection that `FocController_tick()` already
resets these structures itself, safely, from within its own ISR context, the instant it observes a
mode change -- and the calibration tail's own mode transition (already atomic, via
`ModeStateMachine_completeCalibrationAndReserveFlash()`) triggers that existing mechanism well
before the tail's own duplicate call was ever reached. Fixed by deleting the redundant call rather
than adding a new synchronization primitive. **RESOLVED:** SW-038. **PIN REMAPPING: NONE**
(`foc_controller.c` only). Clean full rebuild (46/46 objects); 57/57 host tests unaffected (no new
pure logic -- a redundant-call deletion).

RESOLVED 2026-09-27, SW-038

## NEW (2026-09-12): Ninth follow-up fix -- calibration held energized, unmonitored 100-500 ms settling intervals -- see decisions.md D-FW-2026-09-12-14 / docs/software_issues.md SW-039

Four blocking `HAL_Delay()` calls in `runCalibrationSequence()` (three 500ms settles, one 100ms
per-ramp-step delay) held an already-applied open-loop voltage with nothing re-checking bus-voltage
acquisition, encoder health, or a mid-hold abort request until the full delay elapsed --
`MODE_CALIBRATION` bypasses `FocController_tick()`'s ordinary per-tick freshness gate entirely, so
none of that monitoring happened any other way. Fixed with a new `calibrationServiceWait()` helper
that chunks each delay into 10ms pieces and re-checks after every chunk, stopping immediately on
the first failure. **RESOLVED:** SW-039. **PIN REMAPPING: NONE** (`foc_controller.c`,
`tests/test_pure_logic.c` only). Clean full rebuild (46/46 objects); 65/65 host characterization
tests pass, including a bug-reproduction case.

RESOLVED 2026-09-27, SW-039

## NEW (2026-09-12): Tenth follow-up fix -- encoder recovery avoided the false delta but resumed control using stale velocity and integrators -- see decisions.md D-FW-2026-09-12-15 / docs/software_issues.md SW-040

SW-035's dt=0 reseed correctly stopped a false velocity SPIKE across an encoder gap, but left
`velocity_measured` frozen at its pre-dropout value with nothing marking it stale --
`PositionController_update()`'s velocity-error/torque cascade used that stale value immediately on
the recovery tick, and `velocity_integrator` was left untouched. `FocController_tick()`'s output
gate also only checked `encoder_ready`, letting MODE_POSITION/MODE_VELOCITY output resume before
the decimated update that re-evaluates velocity even ran. This corrects an earlier claim in
SW-035's own write-up that both concerns were already solved by the same fix -- see
`docs/software_issues.md` SW-035's new "PARTIALLY SUPERSEDED" note. Fixed with a new
`PositionController.velocity_valid` flag requiring a genuine second sample before the
velocity/torque cascade may run or commutated output may resume for those two modes; velocity is
never replaced with an assumed zero, and torque_setpoint/velocity_integrator simply hold their last
values in the meantime. **Explicitly NOT decided:** SW-035's still-open Owner question (explicit
recovery action after a long-enough dropout) is unchanged. **RESOLVED:** SW-040. **PIN REMAPPING:
NONE** (`position_controller.h`/`.c`, `foc_controller.c`, `tests/test_pure_logic.c` only). Clean
full rebuild (46/46 objects); 71/71 host characterization tests pass, including a bug-reproduction
case built from the reviewer's own 20 rad/s example.

RESOLVED 2026-09-27, SW-040

## NEW (2026-09-12): Eleventh follow-up fix -- ADC recovery-failure history was overwritten by the next start failure -- see decisions.md D-FW-2026-09-12-16 / docs/software_issues.md SW-041

SW-036's `s_last_result` retains only the single most recent `BusVoltage_service()` call's outcome
-- a genuine regular-group recovery failure is silently overwritten by the very next call's
predictable, indistinguishable-looking start failure (ADSTART stayed stuck), losing the more
serious condition entirely unless observed in a short window. Fixed with a second,
independently-latched fact (`s_recovery_ever_failed`/`s_recovery_failure_tick_cycles`) that a later
call's own result cannot overwrite; `BusVoltage_getLastResult()` is unchanged. **Explicitly NOT
decided:** the reviewer's own recommendation named the clear/acknowledge and
auto-recovery-vs-persistent-inhibit question an Owner decision -- the SAME one SW-036 already
logged, not re-decided here. **RESOLVED (observability only):** SW-041. **PIN REMAPPING: NONE**
(`bus_voltage.h`/`.c` only). Clean full rebuild (46/46 objects); 71/71 host tests unaffected (no new
pure logic -- a retained-state latch).

RESOLVED 2026-09-27, SW-041

## NEW (2026-09-12): Twelfth follow-up fix -- normal repeated encoder samples interrupted position/velocity output -- see decisions.md D-FW-2026-09-12-17 / docs/software_issues.md SW-042

A regression in SW-040: this board's encoder poll cadence (~800-900us) is slower than the decimated
position loop's own nominal period (~500us), so two consecutive decimated ticks legitimately seeing
the same sample timestamp (no gap) computed `elapsed_cycles=0` the same way a genuine post-gap
reseed does -- SW-040's `velocity_valid` rule couldn't tell them apart, invalidating velocity and
suppressing MODE_POSITION/MODE_VELOCITY output on roughly every other decimated tick under ordinary
operation. Fixed with a `new_sample_since_last_update` check: when no genuinely new sample, no
flagged gap, and not the first-ever call, the decimated tick now does nothing at all, holding
everything (including velocity_valid) exactly as-is. **RESOLVED:** SW-042. **PIN REMAPPING: NONE**
(`foc_controller.c`, `tests/test_pure_logic.c` only). Clean full rebuild (46/46 objects); 77/77 host
characterization tests pass, reproducing the reviewer's own A->B->B->C verification scenario.

RESOLVED 2026-09-27, SW-042

## NEW (2026-09-12): Thirteenth follow-up fix -- encoder loss did not immediately invalidate the velocity-ready flag -- see decisions.md D-FW-2026-09-12-18 / docs/software_issues.md SW-043

A residual gap in SW-040/SW-042: `velocity_valid` is only ever written inside
`PositionController_update()`, which only runs on a decimated tick when `encoder_ready` is true --
so a loss shorter than one decimation period (up to ~400us) recovering entirely between two
decimated updates never touched it, letting output resume immediately on stale targets the instant
`encoder_ready` flipped back true, before any recovery reseed ran. Fixed by invalidating
`velocity_valid` immediately, every tick, at the same point `s_encoder_gap_since_last_position_update`
is already latched -- verified this cannot interfere with SW-042's ordinary-duplicate-sample fix,
since the two conditions are disjoint. **RESOLVED:** SW-043. **PIN REMAPPING: NONE**
(`foc_controller.c`, `tests/test_pure_logic.c` only). Clean full rebuild (46/46 objects); 82/82 host
characterization tests pass, including a bug-reproduction case.

RESOLVED 2026-09-27, SW-043

## NEW (2026-09-12): Fourteenth follow-up fix -- a failed pre-sweep settling check could still start the forward calibration sweep -- see decisions.md D-FW-2026-09-12-19 / docs/software_issues.md SW-044

The pre-forward-sweep `calibrationServiceWait()` correctly sets `cal_failed` on a detected failure,
but the forward sweep's own loop condition checked only `!cal_aborted` -- unlike the backward loop
right below it, which already checks both `!cal_aborted && !cal_failed`. A transient failure that
cleared by the time the loop's own checks ran would let the forward sweep proceed to command real
open-loop voltage anyway; persistence stayed blocked downstream, but continued commanded motion
after a detected failure is a defect regardless. Fixed by adding the missing `!cal_failed` to the
forward loop's condition, matching its sibling. **RESOLVED:** SW-044. **PIN REMAPPING: NONE**
(`foc_controller.c` only). Clean full rebuild (46/46 objects); 82/82 host tests unaffected (no new
pure logic -- reuses SW-023's existing energize-guard characterization).

RESOLVED 2026-09-27, SW-044

## NEW (2026-09-12): Fifteenth follow-up fix -- superseded calibration could still change the replacement session's outputs (previously reported, still open after SW-037/SW-038) -- see decisions.md D-FW-2026-09-12-20 / docs/software_issues.md SW-045

SW-037/SW-038 closed the ownership race for flash persistence and the redundant controller reset,
but the completion tail's OTHER output-affecting writes -- the unconditional duty/pole_pairs
release, the cal_aborted/cal_failed flux_offset restore, and a separate, unprotected early
MotorHAL_disablePWM() call that ran before the ownership check -- remained ungated, letting a
superseded attempt A still corrupt a genuinely active attempt B's PWM/duty/parameters. Per the
reviewer's own point that a separate check-then-write would retain the race, fixed with a new
ModeStateMachine_releaseCalibrationOutputsIfCurrent() that makes the ownership check and every
output write one atomic step, called first in the tail; the redundant early disablePWM() call is
removed entirely. **Explicitly bounded, not eliminated:** the cal_failed path's error/mode-force
calls still run a few instructions after the atomic release, a residual few-instruction-scale (not
sweep- or flash-write-scale) window, logged not silently accepted. **RESOLVED:** SW-045. **PIN
REMAPPING: NONE** (`mode_state_machine.h`/`.c`, `foc_controller.c`, `tests/test_pure_logic.c`
only). Clean full rebuild (46/46 objects); 86/86 host characterization tests pass, including a
bug-reproduction case.

RESOLVED 2026-09-27, SW-045

## NEW (2026-09-13): Sixteenth follow-up fix -- rejected calibration completion could leave the temporary zero flux offset active (previously reported, still open after SW-045) -- see decisions.md D-FW-2026-09-13-01 / docs/software_issues.md SW-046

`runCalibrationSequence()` temporarily overrides live pole_pairs/flux_offset to (1, 0.0) for its
whole sweep. SW-045's release function only restored the originals when ownership was confirmed
still current, reasoning the new owner would handle its own state -- true only when the new owner
is ANOTHER calibration attempt. If the mode changed to something that is not calibration at all,
nothing else in this codebase ever restores those values, leaving live flux offset stuck at 0
indefinitely while calibration_valid still claims a good persisted record exists -- a subsequently
entered closed-loop mode would then commutate using the wrong values undetected. Fixed by having
ModeStateMachine_releaseCalibrationOutputsIfCurrent() distinguish three outcomes atomically: own
session (restore everything), superseded by a new calibration attempt (restore nothing, that
attempt owns its own setup), or lost to a non-calibration mode (restore pole_pairs/flux_offset,
not duty). **RESOLVED:** SW-046. **PIN REMAPPING: NONE** (`mode_state_machine.h`/`.c`,
`foc_controller.c`, `tests/test_pure_logic.c` only). Clean full rebuild (46/46 objects); 92/92 host
characterization tests pass, including a bug-reproduction case.

RESOLVED 2026-09-27, SW-046

## NEW (2026-09-13): Seventeenth follow-up fix -- controller voltage limit did not account for the final duty clamp (newly identified, pre-existing) -- see decisions.md D-FW-2026-09-13-02 / docs/software_issues.md SW-047

current_controller.c's v_limit (v_bus/sqrt(3)) and three matching voltage-override ceilings in
foc_controller.c assumed the final PWM stage could realize any duty in [0,1], but
applyPhaseVoltages() actually clamps duty to [0.02, 0.98]. Reproduced the reviewer's own numerical
example exactly with the real production formulas: a 30-degree vector at the old ceiling clips
from a requested 24V to a realized 23.04V, and the anti-windup saturation check (using the same
uncorrected ceiling) never recognized this actuator-stage clipping as saturation. Fixed by adopting
the reviewer's own conservative, angle-independent bound: new FOC_REALIZABLE_VOLTAGE_FRACTION_F
(= (DUTY_MAX-DUTY_MIN) * v_bus/sqrt(3)) in foc_math.h, applied at every v_bus/sqrt(3) ceiling in
the codebase. **Explicitly not implemented:** an exact angle-dependent limit, or feeding real
modulation saturation back into anti-windup -- logged as possible future refinements.
**RESOLVED:** SW-047. **PIN REMAPPING: NONE** (`foc_math.h`, `current_controller.c`,
`foc_controller.c`, `tests/test_pure_logic.c` only). Clean full rebuild (46/46 objects); 96/96 host
characterization tests pass, including a 360-degree vector-angle sweep through the real production
modulation formulas.

RESOLVED 2026-09-27, SW-047

## NEW (2026-09-13): Eighteenth follow-up fix -- replacement calibration inherited temporary parameters from the cancelled attempt (previously reported, still open after SW-046) -- see decisions.md D-FW-2026-09-13-03 / docs/software_issues.md SW-048

SW-046's mode_is_calibration special case withheld the pole_pairs/flux_offset restore when
ownership was lost to ANOTHER calibration attempt B, reasoning B would overwrite these values
itself -- true about what B writes, but runCalibrationSequence() also READS the live values first
(as B's own "prior" rollback capture) before overwriting them, so withholding the restore handed B
attempt A's cancelled temporary (1, 0.0) values as if they were the true prior calibration,
corrupting B's own sweep math and any persisted result. Fixed by removing the special case
entirely -- pole_pairs/flux_offset are now restored unconditionally whenever ownership is lost, for
any reason, since two calibration attempts' runCalibrationSequence() calls are provably serialized
and can never race this restore. **RESOLVED:** SW-048. **PIN REMAPPING: NONE**
(`mode_state_machine.h`/`.c`, `foc_controller.c`, `tests/test_pure_logic.c` only). Clean full
rebuild (46/46 objects); 99/99 host characterization tests pass, including a direct simulation of
the reviewer's own suggested software test (pole_pairs=14, nonzero offset).

RESOLVED 2026-09-27, SW-048

## NEW (2026-09-13): Nineteenth follow-up fix -- closed-loop operation could begin before cancelled calibration restored parameters -- see decisions.md D-FW-2026-09-13-04 / docs/software_issues.md SW-049

SW-045/046/048 correctly close the race around RESTORING pole_pairs/flux_offset once a calibration
attempt ends, but the temporary substitution stays live for the sweep's entire blocking duration,
and a racing CAN request can already move the mode into a previously-calibrated, now-legally-
reachable closed-loop mode well before the blocking sequence ever notices and restores -- the very
next 10kHz tick then commutates using the wrong parameters for real, physically-wrong current, with
restoring eventually not undoing the incorrect control action that already happened. Fixed with a
new s_calibration_params_pending_cleanup inhibit (matching the existing s_flash_op_in_progress
pattern): set before the temporary override is applied, cleared atomically together with the
actual restore, and checked by the closed-loop/override group's readiness gate alongside the
existing flash-op check. **RESOLVED:** SW-049. **PIN REMAPPING: NONE**
(`mode_state_machine.h`/`.c`, `foc_controller.c`, `tests/test_pure_logic.c` only). Clean full
rebuild (46/46 objects); 103/103 host characterization tests pass, including a bug-reproduction
case.

RESOLVED 2026-09-27, SW-049

## NEW (2026-09-13): Twentieth follow-up fix -- failed calibration could still force a replacement session into IDLE (already acknowledged, now closed) -- see decisions.md D-FW-2026-09-13-05 / docs/software_issues.md SW-050

SW-045's own "Remaining limitations" already named this exact residual and left it open as an
accepted short window: every calibration-failure exit reported the error and forced MODE_IDLE via
two separate, unprotected calls, with no ownership check covering the gap between them -- a
brand-new calibration attempt could take over in that gap, and the stale attempt's own setMode()
call would then terminate it. A further reviewer finding pressed on this and requested an audit of
every calibration-failure exit, which surfaced two ADDITIONAL vulnerable sites beyond the one
already flagged, plus confirmed a fourth candidate site is already safe (protected by the still-
held flash-op reservation). Fixed with a new ModeStateMachine_failCalibrationIfCurrent() that
combines ownership verification, output shutdown, failure reporting, and the MODE_IDLE transition
into one atomic operation, applied at all three vulnerable exits. **RESOLVED:** SW-050. **PIN
REMAPPING: NONE** (`mode_state_machine.h`/`.c`, `foc_controller.c`, `tests/test_pure_logic.c`
only). Clean full rebuild (46/46 objects); 109/109 host characterization tests pass, including a
direct simulation of the reviewer's own suggested software test.

RESOLVED 2026-09-27, SW-050

## NEW (2026-09-13): Twenty-first follow-up fix -- the corrected voltage limit still did not protect raw ABC override from clipping -- see decisions.md D-FW-2026-09-13-06 / docs/software_issues.md SW-051

SW-047's FOC_REALIZABLE_VOLTAGE_FRACTION_F correction was applied to all three voltage-override
modes, but MODE_VABC_OVERRIDE deliberately bypasses the centered SVPWM technique that correction
was derived against -- an uncentered command has a worse peak-phase-to-magnitude ratio, and the
Clarke transform used for this mode's limiting check is mathematically blind to any common-mode
component added equally to all three phases. Reproduced the reviewer's own (12,-6,-6)V example
exactly: reported as safe under the old check, yet duty_a still clipped. Fixed by replacing the
Clarke-magnitude check with a direct peak-per-phase-voltage check, scaling all three phases
uniformly if the worst phase exceeds the realizable range -- no centering introduced.
**RESOLVED:** SW-051. **PIN REMAPPING: NONE** (`foc_controller.c`, `tests/test_pure_logic.c`
only). Clean full rebuild (46/46 objects); 116/116 host characterization tests pass, including a
common-mode-component case per the reviewer's own suggested test scope.

RESOLVED 2026-09-27, SW-051

## NEW (2026-09-13): Twenty-second and twenty-third follow-up fixes -- a cancelled calibration could begin overriding parameters after another mode had started, and an obsolete calibration could still write non-neutral duty into its replacement session -- see decisions.md D-FW-2026-09-13-07/-08 / docs/software_issues.md SW-052/SW-053

Two further reviewer findings on the calibration ownership-race series (SW-037/045/046/048/049/050):
(1) ModeStateMachine_beginCalibrationParamOverride() (SW-049) was a bare, unconditional flag set --
a blocking encoder poll between calibration's last ownership check and this call gives a racing CAN
request room to move a previously-calibrated unit into a closed-loop mode before the pending-cleanup
flag is ever set, letting the stale attempt apply its temporary override on top of that new mode's
live parameters. Fixed by making the function generation-aware and atomic, matching this file's
established pattern. (2) the sweep/ramp loops' own per-iteration open-loop duty writes were never
brought under the same ownership discipline -- a stale attempt's unprotected write can overwrite a
brand-new attempt's just-established neutral duty, corrupting that new attempt's own current-offset
calibration (sampling "zero-current" ADC offsets while a real voltage is still applied). Fixed with
a new ModeStateMachine_setCalibrationDutyIfCurrent() atomic write, routed through every one of
openLoopSetAngleVoltage()'s four call sites. **RESOLVED:** SW-052, SW-053. **PIN REMAPPING: NONE**
(`mode_state_machine.h`/`.c`, `foc_controller.c`, `tests/test_pure_logic.c` only). Clean full
rebuild (46/46 objects); 122/122 host characterization tests pass, including bug-reproduction cases
for both findings.

RESOLVED 2026-09-27, SW-052, SW-053

## UPDATED (2026-09-03): FDCAN bitrate computed (1 Mbps); CAN_TERM naming cross-reference strengthens (not closes) termination-pin item [full text, condensed 2026-09-28]
Re-read of main.c (confirmed identical to the copy already on file) yielded two new findings by
direct analysis of its FDCAN/clock register values, not new source material: (1) the reference
firmware's FDCAN nominal bitrate computes to exactly 1 Mbps (from NominalPrescaler/TimeSeg
values and the 160MHz SYSCLK, cross-checked against motor_controller_conf.h's own comment) —
useful default for Jetson-side `ip link ... bitrate 1000000`, to be verified against real bus
behavior once hardware is up; (2) the reference firmware's `GPIO_CAN_TERM_Pin` name matches the
netlist's own "CAN_TERM" net name at U8 pin 3, corroborating (not proving) that this is the pin
behind Owner's D-2026-09-01-08 confirmation. U1 pin 4 ("S1") remains unexplained by any source
on file. The CAN-ID bit-packing item (D-2026-09-03-02/03) is UNCHANGED — main.c's `APP_init()`/
`APP_main()` are declared, not defined, in this file; that logic is still not on file. See
D-2026-09-03-04 in decisions.md.

## NEW (2026-09-03): Firmware design phase open items — for Embedded Firmware Engineer / Motor Controls Engineer, not CKE [full text, condensed 2026-09-28]
Tracked in full in `firmware_design_kickoff.md`. Summary list (distinct from CKE's own KGRs
above, though items 6 below overlap with KGR-20260830-01/02):
1. PWM generation scheme given the STDRIVE101TR's 6 independent gate-driver input lines and UL
   landing on PC13 (timer AF capability unconfirmed).
2. Current-sense gain chain — needs the STDRIVE101TR datasheet gain equation (file on hand,
   design/incoming/stdrive101.pdf, not yet read against this question) worked through with the
   actual board resistor values.
3. Bus-voltage divider ratio — not yet traced from the schematic (only the PA0 ADC pin is
   confirmed).
4. Safety/fault philosophy for the new design — a fresh decision, not inherited from any
   reference.
5. CAN task/dispatch architecture — protocol content is fully specified; the C implementation is
   a fresh design.
6. Blocked on KGR-20260830-01 (motor current rating) and KGR-20260830-02 (battery voltage/
   chemistry) for final current-loop and voltage-threshold numbers.
See D-2026-09-03-06 in decisions.md and firmware_design_kickoff.md for full detail.

## NEW (2026-09-05): SPI2/LAN9252 configuration deferred — current phase interfaces over CAN, not EtherCAT [full text, condensed 2026-09-28]
Owner clarified: the current firmware phase uses **CAN bus** as the host interface (per the
existing BHL-carryover CAN protocol work, D-2026-09-03-01/05). The LAN9252 (EtherCAT PHY) is a
later phase — its pins are reserved/mapped in CubeMX (SPI2 + control GPIOs) so nothing else can
claim them, but no driver work is planned yet.

**Revisit when LAN9252 work actually begins:**
- SPI2's Prescaler=/8 (20MHz Baud Rate) is CKE's own conservative placeholder (see
  D-2026-09-05-03 in decisions.md) chosen only to clear a CubeMX invalid-parameter warning at
  the new 160MHz clock — not a value derived from an actual LAN9252 driver's needs. Once a real
  driver exists, this should be reconsidered: up to 80MHz is supported by the LAN9252 if the
  driver commits to only FASTREAD/WRITE/dual/quad instructions and never the plain 30MHz-capped
  READ instruction.
- SPI2's other Advanced Parameters (NSSP Mode, NSS Signal Type=Software, CRC Calculation) were
  not cross-checked against the LAN9252 datasheet this session — only Data Size and Baud Rate
  were verified as wrong and fixed.
- General note: nothing about the LAN9252/SPI2 pin reservations should be treated as validated
  end-to-end (no driver, no EtherCAT stack work, no interrupt handling for LAN9252_nINT) — this
  is intentionally a "claim the pins, decide later" state per the Owner's original instruction.

## UPDATED (2026-09-07): Current-sense gain chain task explicitly handed off to Embedded Firmware Engineer / Motor Controls Engineer — confirmed unblocked; OPAMP PGA settings queued behind it [full text, condensed 2026-09-28]
Item 2 from the 2026-09-03 firmware design phase list (above) is not gated on KGR-20260830-01/02
(those only affect final current-loop/voltage-threshold tuning, not the gain-chain math itself).
Owner has explicitly tasked this out: work `design/incoming/stdrive101.pdf`'s current-sense-amp
gain equation against the actual resistor values in `design/incoming/Motor Driver BOM.xlsx`
(both files confirmed present). Do not reuse the reference firmware's `gain=16` constant without
recomputing. Once resolved, OPAMP1/2/3 PGA gain settings in the CubeMX project (left generic per
D-2026-09-05-01) can be set from the result. See decisions.md D-2026-09-07-01.

## UPDATED (2026-09-07): Current-sense gain chain — topology corrected, still not closed; new sub-item: OPAMP Mode likely needs to change from Standalone to PGA [full text, condensed 2026-09-28]
Per decisions.md D-2026-09-07-02: the earlier assumption of a "STDRIVE101TR gain equation" was
wrong — that IC has no internal current-sense amplifier (its OUT1/2/3 pins are the motor phase
terminals used for BEMF sensing; its only current-related feature is a fixed-threshold
overcurrent comparator, already defeated/unused in this design). The real (and only) gain stage
is the STM32G431's own internal OPAMP1/2/3, fed by an external resistor level-shift network
(R64/67/80 per phase) off the shunt resistors (R54/55/56). This item is now much better
characterized (network transfer function derived from sourced netlist+BOM values) but is
**still open** on two counts:
1. CubeMX's OPAMP1/2/3 Mode is currently "Standalone Internally connected_IO," which appears
   inconsistent with the netlist (no VOUT-to-VINM feedback resistor exists — VINM is grounded).
   The STM32G431 datasheet's PGA gain options (2/4/8/16/32/64 non-inverting) suggest Mode should
   be changed to PGA. Not yet actioned in CubeMX (Owner will make CubeMX changes).
2. The specific PGA gain value and final ADC-counts-to-amps coefficient remain blocked on
   KGR-20260830-01 (motor/actuator current rating, High, still OPEN) — unchanged.
Also flagged, not yet requested: the on-file STM32G431.pdf is the datasheet, not the full
RM0440 reference manual — a KGR for RM0440 would raise confidence on exactly how "Standalone
with no feedback resistor" behaves versus PGA mode, if Owner wants that closed before the Mode
change is committed.

## UPDATED (2026-09-07): KGR-20260830-01 (motor current rating) — Owner-directed estimate now available; OPAMP PGA gain selection unblocked (still needs bench validation to fully close) [full text, condensed 2026-09-28]
Per decisions.md D-2026-09-07-04: ~10-15A continuous / ~25-35A peak per phase, for the MAD
M6C12 150KV motor, triangulated from BHL's own bench test, BHL's deployed firmware ADC scaling
constant, and this board's own shunt/MOSFET thermal ceilings (all three independently land in
a consistent ~20-35A band). This is an EXPERIMENTAL-classified estimate, not a manufacturer
spec — KGR-20260830-01 stays Researching, not Closed. It is now sufficient to proceed with
selecting an OPAMP1/2/3 PGA gain (2/4/8/16/32/64, per D-2026-09-07-02/03) targeting ~30A
full-scale ADC deflection using this board's own resistor network (R64/67/80, D-2026-09-07-02).
Recommend closing the KGR for real via a bench thermal test once hardware is available.

## NEW (2026-09-07): FDCAN1 message filter — CubeMX-side prerequisite (StdFiltersNbr) not yet applied; actual filter is an application-code task, not a CubeMX setting [full text, condensed 2026-09-28]
Per decisions.md D-2026-09-07-09: CubeMX has no field for the filter's actual ID/mask content —
only `StdFiltersNbr`/`ExtFiltersNbr` (currently 0/0), which just reserve filter RAM slot count.
Owner should raise `StdFiltersNbr` to 1 in CubeMX (ExtFiltersNbr stays 0, Standard ID only).
The real filter — BHL's own reference uses a deliberate accept-all mask filter (FilterID1=0,
FilterID2=0, routed to RXFIFO0) with all per-device/per-function filtering done in software in
the RX callback — is application code and belongs with the CAN task/dispatch architecture
(Section 5 Item 5 of firmware_design_kickoff.md), which the Owner has explicitly deferred.
Recorded here so the accept-all pattern isn't reinvented differently when that work starts.

## NEW (2026-09-07): FDCAN1 has no NVIC interrupt enabled — expected/deferred, not a new defect [full text, condensed 2026-09-28]
Per decisions.md D-2026-09-07-11: no FDCAN IRQ handler in `stm32g4xx_it.c`, no
`HAL_NVIC_EnableIRQ()` in `HAL_FDCAN_MspInit()`. Consistent with the CAN task/dispatch
architecture (Section 5 Item 5) being explicitly deferred by the Owner — recorded as a verified
fact of the current generated code so it isn't mistaken for an oversight later, not something
requiring action now.

## OPEN (2026-09-10): Item 4 sub-decision 2 — bus over/undervoltage threshold values and response action [full text, condensed 2026-09-28]
Owner adopted Option A (BHL's exact pattern) for Item 4 sub-decisions 1 (watchdog timeout, see decisions.md
D-2026-09-10-01) and 3 (active fault reporting stays passive, see D-2026-09-10-02, plus a new reserved
FrameFunction placeholder added at Owner's request). Sub-decision 2 (bus over/undervoltage) turned out to have
no BHL precedent to adopt: direct source review (decisions.md D-2026-09-10-03) found BHL defines the
threshold parameters and an ERROR_OVER_VOLTAGE bit but never actually wires up the comparison/response logic
anywhere in the reviewed source. Genuinely open, needs Owner input on:
1. Actual undervoltage/overvoltage threshold voltages for the confirmed 6S1P pack (19.2V min / 25.2V max,
   D-2026-09-07-08), given the bus-voltage divider is now fully characterized (D-2026-09-07-21).
2. What the firmware does when a threshold is crossed (hard PWM disable / MODE_DAMPING ramped shutdown,
   matching the watchdog response for consistency / flag-only with no automatic action).
Not fabricable from BHL source — asked Owner directly in chat 2026-09-10 rather than guessing at
safety-relevant setpoints.
- 2026-09-28 (Owner ruling, D-FW-2026-09-28-02): Overvoltage trip must sit between pack max 25.2 V (D-2026-09-07-08) and D20 standoff 26 V (under 1 V of window); divider/ADC accuracy matters. See D20 item.

## NEW (2026-09-10): Embedded Firmware Engineer integration pass -- CAN dispatch/current-sense drafts, PWM output stage, AS5600L encoder driver, mode state machine, bus-voltage path, and persistent config storage all now in Core/Src, Core/Inc, compiling cleanly [full text, condensed 2026-09-28]
See decisions.md D-2026-09-10-05/06/07 for full detail. Summary of new open items surfaced by this pass (distinct from the already-open items above):
- **TIM1 DeadTime=0 / BreakState=DISABLE, flagged for Motor Controls Engineer / Owner review before ever calling `MotorHAL_enablePWM()` on real hardware.** `main.c`'s CubeMX-generated `MX_TIM1_Init()` correctly matches the decided Period/RepetitionCounter/CenterAligned1/CH4-TRGO values (D-2026-09-07-14), but its `TIM_BreakDeadTimeConfigTypeDef` was left at CubeMX defaults: `DeadTime = 0`, `BreakState/OSSR/OSSI = DISABLE`. With TIM1's hardware complementary-output feature driving all 6 STDRIVE101TR gate lines directly, zero dead time between a channel's high-side/low-side complementary outputs is a real shoot-through risk. This was never part of the D-2026-09-07-13/-14 decision and has not been assigned a value by anyone. Per the Embedded Firmware Engineer's charter ("flag anything that touches... power-stage assumptions" for the Motor Controls Engineer's input), this is flagged, not fixed -- needs a dead-time value derived from STDRIVE101TR's actual switching characteristics (propagation delay, rise/fall time) before PWM output is ever enabled with the gate driver connected.
- **`docs/decisions.md` D-2026-09-10-04 is referenced by `CLAUDE.md`'s hardware quick-reference section (the PC13/14/15 3mA-sink/2MHz-limited pin domain note) but does not exist anywhere in `decisions.md`.** Not authored by this role (Embedded Firmware Engineer) since the underlying research/citation is CKE's to supply, not something to fabricate. Flagging as a documentation gap for whoever owns that decision log entry to fill in, rather than silently working around the missing citation. The underlying hardware fact itself (PC13/14/15 pin-domain current/speed limit) is still treated in code/comments as needing a bench check once boards arrive, consistent with CLAUDE.md's own framing.

## NEW (2026-09-10): Motor Controls Engineer FOC pass -- current/position controllers, commutation math, TIM1 10kHz ISR wiring, flux-angle calibration sequence implemented [full text, condensed 2026-09-28]
See decisions.md D-2026-09-10-08 through -13 for full detail. Updates/closes some items above, surfaces new ones:
- **TIM1 DeadTime=0 item (above): STILL OPEN, now formally escalated rather than just flagged.** This role searched all of `docs/` for an STDRIVE101TR turn-on/turn-off propagation-delay spec to compute a real DTG value and found none anywhere (D-2026-09-10-13) -- genuinely no BHL/datasheet answer to adopt, same category as the bus over/undervoltage threshold gap below. **Needs Owner input (either a real STDRIVE101TR datasheet timing figure, or a directly-supplied dead-time value) before any bench power-up with the gate driver connected** -- every FOC code path that applies real PWM depends on `MotorHAL_enablePWM()`, which depends on this.
- **`HAL_TIM_PeriodElapsedCallback`'s TIM1 branch is now implemented** (`mode_state_machine.c`, calls `FocController_tick()`) -- closes the item above about extending rather than duplicating this callback.
- **TIM1 NVIC priority is now decided: 2** (numerically lower/more urgent than TIM2's 3 and FDCAN1's 5) -- closes the "not yet cross-checked" placeholder note above. Still only bench-relevant once hardware exists; not verified with a scope/logic analyzer.
- **New finding: TIM1's update interrupt and ADC1/ADC2's injected conversions were never actually STARTED anywhere in the codebase** (no `HAL_TIM_Base_Start_IT(&htim1)`, no `HAL_ADCEx_InjectedStart()` calls existed before this pass) -- the current-sense chain and the 10kHz tick would not have worked even with the ISR callback branch and NVIC priority in place. Fixed in `main.c` (D-2026-09-10-10). Also found and fixed: a `HAL_TIM_Base_MspInit()` TIM1 branch would have been dead code (that callback is never invoked for `htim1` given how `MX_TIM1_Init()` calls `HAL_TIM_PWM_Init()`, not `HAL_TIM_Base_Init()`) -- the NVIC enable was placed in `HAL_TIM_PWM_MspInit()`'s existing TIM1 branch instead, which does fire.
- **New finding: `motor_hal.c`'s original `MotorHAL_getFeedback()` was not actually safe to call from the 10kHz ISR as its own doc comment claimed.** It called `AS5600_update()` (I2C) inline; this board's real I2C1 timing (~103kHz, decoded from `main.c`'s `hi2c1.Init.Timing`) means that call blocks ~800-900us -- 8-9x the entire 10kHz ISR budget. `as5600.h`'s own doc comment had already flagged this as unsafe for ISR use, pre-dating this fix. Resolved (D-2026-09-10-11) by decoupling: `MotorHAL_getFeedback()` no longer touches I2C (ISR-safe now); a new `MotorHAL_pollEncoder()` does the actual I2C read and must only be called from the main loop (now wired into `main.c`'s `while(1)`). **Root cause not fixed (out of Motor Controls Engineer's mandate, driver-layer):** `as5600.c` is fully blocking/polling I2C with no DMA or interrupt-driven transfer -- `reference/BHL_Recoil/encoder.h`'s own doc comment suggests BHL's real (unsupplied) driver streams reads and is much faster. **Flagged as a good follow-up for the Embedded Firmware Engineer:** a DMA- or interrupt-driven AS5600L I2C driver would remove the main-loop-vs-ISR split entirely and let the position loop run closer to its nominal 2kHz rate instead of the ~1-1.1kHz this main-loop-polling architecture can actually achieve.
- **Pole-pairs default changed from 1 to 14** (`motor_hal.c`, `config_store.c`) -- sourced from `reference/BHL_Recoil/motor_profiles.h`'s `MOTORPROFILE_MAD_M6C12_150KV` profile per the same evidence already on file (D-2026-09-07-04), explicitly still NOT a confirmed spec for this board's actual motor (D-2026-09-10-09). Current-loop PI gains and the motor torque constant are derived from the same motor-profile assumption -- if the motor identity is later confirmed wrong, all of these need revisiting together.
- **Current-limit placeholder (`config_store.h`'s `current_limit_placeholder_mA`, 5A) is now actually read and enforced** by `CurrentController.i_limit` (via `FocController_init()`) -- closes the "nothing currently reads/enforces this field" note from D-2026-09-07-07/the config_store entry above. Still the same conservative placeholder, KGR-20260830-01 still open.
- **No writable CAN/SDO parameters exist yet for live control targets** (torque/velocity/position/current setpoints). `foc_controller.h` exposes setter functions (`FocController_setTorqueTarget()` etc.) ready for CAN wiring, and a handful of new READ-ONLY telemetry parameters were added to `main.c`'s SDO table (`PARAM_CURRENT_CONTROLLER_I_Q/D_MEASURED`, `PARAM_POSITION_CONTROLLER_TORQUE/VELOCITY/POSITION_MEASURED` -- new IDs added to `can_dispatch.h`'s `CANDispatch_Parameter` enum, matching BHL's numeric IDs exactly), but target-SETTING was deliberately left unwired this pass, matching `can_dispatch.c`'s own stated reason for leaving `FUNC_RECEIVE_PDO_2`/`_PDO_3` unimplemented (needs Item 4 fault-philosophy coordination first, since a PDO/SDO write sets a live control target). **Needs coordination with the Embedded Firmware Engineer** to wire actual host control once that's ready.
- **Calibration sequence implemented** (`foc_controller.c`'s `runCalibrationSequence()`, D-2026-09-10-12), triggered non-blocking from `mode_state_machine.c`'s `MODE_CALIBRATION` case, serviced blocking from `main.c`'s main loop. Deliberately does NOT build BHL's per-LUT-entry cogging-compensation table (RAM/complexity tradeoff, see decisions.md) -- only a single scalar flux offset. All numeric constants (target current, voltage ramp step, sweep step count/delay, bail-out fraction) are this role's own conservative first-cut choices, NOT bench-validated.
- **Build state confirmed (this pass):** `cmake --preset Debug && cmake --build --preset Debug` succeeds cleanly (zero warnings, `-Wall` enabled) from a full reconfigure+rebuild, including all new modules (`foc_math`, `current_controller`, `position_controller`, `foc_controller`). RAM usage 3512B/32KB (10.7%), FLASH 54788B/126KB (42.5%). Nothing in this pass has been tested on real hardware -- compiled-but-unverified-on-hardware, same as every other pass to date.

## NEW (2026-09-11): TIM1 dead-time gap de-escalated -- real STDRIVE101TR/STL220N6F7 datasheet timing data found, computed recommendation supplied [full text, condensed 2026-09-28]
See decisions.md D-2026-09-11-01 for full detail. This is a status update to the "TIM1 DeadTime=0 item" entries above (2026-09-10, both the Embedded Firmware Engineer's original flag and the Motor Controls Engineer's D-2026-09-10-13 escalation) -- those entries are left as-is (append-only convention); this replaces their "no evidence exists anywhere" conclusion.
- **What changed:** D-2026-09-10-13's exhaustive grep was scoped to this repo's own `docs/*.md` files and correctly found nothing there -- it never opened the two manufacturer PDF datasheets already sitting in `design/incoming/` (`stdrive101.pdf`, `STL220N6F7.pdf`), which a markdown-only text search cannot see into. Reading both directly surfaced real switching-timing tables.
- **Confirmed:** this board's TIM1-complementary-PWM-into-6-independent-INHx/INLx-pins wiring means DT/MODE is grounded, the STDRIVE101TR's own internal dead-time generator is disabled, and dead time genuinely must come from `BDTR.DTG` in firmware -- same conclusion as before, now confirmed against the datasheet's own pin-mode description rather than inferred.
- **Recommended value:** `BDTR.DeadTime = 32` (~200 ns at this board's 160 MHz TIM1 clock, assuming default `CR1.CKD` -- needs Embedded Firmware Engineer confirmation), derived from real driver propagation-delay (max 120 ns) and MOSFET switching-time (typ-only, 68+35=103 ns turn-off / 41+45=86 ns turn-on) figures, roughly 2x the bare-minimum 97 ns calculated value to cover the FET data being Typ-only (no datasheet max) and this board's actual gate-resistor value being unconfirmed. Moderate-High confidence (~70%), NOT bench-validated.
- **Still needed:** (1) Embedded Firmware Engineer to actually write `DeadTime`/confirm `CKD` into `MX_TIM1_Init()`'s `sBreakDeadTimeConfig` in `main.c` -- not done by this entry, which supplies the number/derivation only; (2) a scope check across each half-bridge's GHS/GLS nodes once boards exist, before trusting this at full bus voltage/current; (3) `BreakState=TIM_BREAK_DISABLE` remains a separate, still-untouched fault-philosophy question; (4) the board's actual gate-resistor value, to validate against the FET datasheet's R_G=4.7Ω test condition.

## NEW (2026-09-11): Code review pass on the Motor Controls Engineer's FOC implementation -- 5 findings, NONE fixed yet (append-only: this entry records what was found, not a fix) [full text, condensed 2026-09-28]
Ran `/code-review` against the working-tree diff covering `foc_math.c`, `current_controller.c`, `position_controller.c`, `foc_controller.c`, and the supporting wiring changes (`main.c`, `mode_state_machine.c`, `motor_hal.c/.h`, `stm32g4xx_hal_msp.c`, `stm32g4xx_it.c`, `can_dispatch.h`) from the 2026-09-10 Motor Controls Engineer FOC pass (item above). Ranked most-severe first:
1. **Dead-time=0 is now actually reachable, not just latent.** This diff is the first code that calls `MotorHAL_enablePWM()` while driving real commutated voltage (`runCalibrationSequence()` and `FocController_tick()` in closed-loop modes). Cross-reference: the dead-time value itself was de-escalated with a real recommendation in the entry directly above this one (`BDTR.DeadTime = 32`, ~200ns) -- that fix is still unapplied to `main.c` as of this entry, so the hazard this finding describes is still live.
2. **`foc_controller.c`'s `runCalibrationSequence()` (~line 146) never re-checks `ModeStateMachine_getMode()` during its multi-second blocking sweep.** A host-issued mode change mid-calibration (e.g. NMT to `MODE_IDLE`) disables PWM out from under the still-running sweep via the FDCAN ISR, but the sweep keeps running against a now-coasting rotor and unconditionally persists the resulting garbage `flux_offset`/`pole_pairs` to flash via `ConfigStore_save()` at the end, with no error flagged.
3. **`foc_controller.c`'s decimated position/velocity loop (~line 308) divides the position delta by a fixed nominal dt, not the encoder's real (slower, variable, ~1-1.1kHz) main-loop-polled refresh rate.** When a sample is stale, velocity reads near-zero despite real motion; when a fresh sample lands late, velocity reads roughly 2x too high that tick -- feeds spurious `torque_setpoint` spikes into `MODE_VELOCITY`/`MODE_POSITION`.
4. **Anti-windup gate in `current_controller.c` (~line 101) and the duplicated pattern in `position_controller.c` (~line 146) compares the new error's sign against the integrator's own sign, not against the actual output-saturation direction.** Can fail to halt integration in the specific case (proportional term dominating, opposite sign, output already saturated) that clamped-integration anti-windup exists to catch.
5. **Voltage-override debug modes (`MODE_VQD_OVERRIDE`/`MODE_VALPHABETA_OVERRIDE`/`MODE_VABC_OVERRIDE`, `foc_controller.c` ~line 333) apply host-settable voltage targets with no v_bus-derived magnitude clamp**, unlike the closed-loop current controller's `v_bus/sqrt(3)` limit -- an out-of-range target silently distorts the output waveform (post the final duty clamp) instead of being bounded predictably.
None of these have been fixed as of this entry. Not yet assigned to a role -- findings 2-5 read as Motor Controls Engineer fixes (their own modules); finding 1 is cross-cutting (depends on the Embedded Firmware Engineer applying the already-computed dead-time fix from the entry above).

## NEW/RESOLVED (2026-09-11): independent read-only verification of a separate 16-finding firmware review; 10 findings fixed, 3 skipped pending Owner fault-philosophy input [full text, condensed 2026-09-28]
Owner requested an independent, read-only re-verification (not accept-on-faith) of 16 findings from
a firmware review covering `main.c`, the HAL implementation, the linker script, and RM0440/the
STM32G431 datasheet as authoritative hardware references -- then, in a follow-up, asked for only
the findings fixable without Owner input or real-hardware bench testing to actually be fixed. See
decisions.md D-FW-2026-09-11-15 for the full verification trace (primary-source citations,
BHL cross-checks, exact code locations) and fix rationale for each of the 10 below.

**Fixed (10):**
1. **OPAMP1-3 never enabled** -- `HAL_OPAMP_Start()` added (was configured via `HAL_OPAMP_Init()`
   only; confirmed via HAL source that `OPAMP_CSR_OPAMPxEN` is set only in `_Start()`).
2. **TIM1 CH4 `TIM_OCMODE_TIMING` ("Frozen") likely didn't drive TRGO** -- changed to
   `TIM_OCMODE_PWM1`, confirmed via RM0440's own OC1M description and a direct comparison against
   `reference/BHL_Recoil/main.c`'s CH4 config (BHL uses PWM1, never Frozen, for this same channel --
   this repo's own D-2026-09-07-14 "matches BHL exactly" claim was wrong for this one field). **NO
   PIN TOUCHED** -- CC4E (channel output enable) was and remains 0, so CH4 still has no physical pin
   regardless of OCMode; only the internal TRGO-source signal (`oc4ref`) behavior changes. **Needs
   bench confirmation** (scope/logic-analyzer on TRGO or the ADC injected-conversion-complete flag)
   once hardware exists.
3. **VOPAMP ADC sampling time (62.5ns) below datasheet minimum (200ns)** -- raised to
   `ADC_SAMPLETIME_12CYCLES_5` (312.5ns) for all 3 VOPAMP channels. Confirmed via STM32G431.pdf
   Table 74's `TS_OPAMP_VOUT` spec. Note: BHL uses the same original (too-short) setting -- inherited,
   not introduced here.
4. **ADC1/2 never calibrated** -- `HAL_ADCEx_Calibration_Start()` added for both, before
   `HAL_ADCEx_InjectedStart()` (RM0440: calibration requires ADEN=0).
7. **Flux-offset calibration incorrectly arithmetic-averaged wrapped angles** -- replaced with a
   proper circular mean (`atan2f` of summed cos/sin components), which doesn't collapse toward the
   wrong answer when the true offset is near the +-pi wrap boundary the way a plain wrapped-scalar
   average does.
8. **`ModeStateMachine_setMode()` reentrancy race (CAN/watchdog mode-transition race)** -- entire
   function body wrapped in a PRIMASK-save/restore critical section, closing a broader race than the
   earlier `s_mode`-ordering fix addressed (a watchdog-triggered emergency stop could previously be
   silently undone by a preempted-and-resumed CAN-triggered mode change).
10. **Foreground test-and-clear of flash-request flags could lose a request** -- each flag is now
    taken via an atomic (PRIMASK-protected) read-and-clear.
11. **Config store lacked torn-write/semantic protection** -- `reserved0` repurposed as a CRC32 over
    the payload fields (struct size unchanged), checked alongside magic/version on load; added
    range/finite checks for `device_id`/`pole_pairs`/`flux_offset_rad`/`watchdog_timeout_ms` as
    defense-in-depth. (`bus_under/overvoltage_threshold_v` and `current_limit_placeholder_mA`
    deliberately NOT range-checked -- neither is read/enforced anywhere yet, nothing to validate
    against.)
12. **Watchdog timeout arithmetic could underflow/overflow** -- clamped to `[10,60000]` ms in both
    `configureWatchdogTimer()` and `ModeStateMachine_setWatchdogTimeoutMs()`, independent of what any
    caller (including the now-also-fixed ConfigStore path) validated.
13. **Ignored HAL return values** -- `main.c`'s boot-time `HAL_ADCEx_InjectedStart`/
    `HAL_TIM_Base_Start_IT(&htim1)` now route to `Error_Handler()`; `mode_state_machine.c`'s
    `HAL_TIM_Base_Init`/`Start_IT(&htim2)` now set `ERROR_INITIALIZATION_ERROR`.
14. **CAN TX error handling** -- `HAL_FDCAN_AddMessageToTxFifoQ()`'s return is now checked, setting
    a new `CAN_ERROR_TX_FAULT` bit on failure. (RX-side length/DLC validation was independently
    reviewed and found to already be reasonably thorough -- not the "incomplete" framing the
    original finding implied. SDO-write value-range validation still has no reachable path to
    protect, since no `s_param_table` entry is writable yet -- not scaffolded prematurely.)
15. **Interrupt masking didn't preserve caller's PRIMASK** -- **this was a gap in code this same
    role added earlier in this session**, not legacy code. `bus_voltage.c`'s `BusVoltage_read()` and
    `mode_state_machine.c`'s `ModeStateMachine_setErrorBits()` both converted from bare
    `__disable_irq()`/`__enable_irq()` to `__get_PRIMASK()`/`__set_PRIMASK()` save/restore; the new
    critical sections added for findings 8 and 10 above used the correct pattern from the start.

**Skipped, per Owner instruction to fix only what doesn't need Owner input or bench testing:**
5. **Energized modes enterable before valid calibration** and 6. **control/calibration can use
   stale/faulty encoder data ungated** -- both need a fault-philosophy decision (hard block vs. soft
   warning vs. other), same category as the still-open bus over/undervoltage item above.
9. **Flash erase can suspend the 10kHz loop ~22-24.47ms with no mode gate** -- confirmed broader
   than originally scoped (host-triggerable at any time via `FUNC_FLASH`, not just calibration's own
   save) -- the mode-gating policy itself (refuse/defer/queue) is a fault-philosophy decision.
16's full architectural fix (bus-voltage onto an injected ADC channel, matching current-sense's
   pattern) is a bigger CubeMX-touching change, also not attempted this pass -- the PRIMASK part of
   16 (finding 15) IS fixed, reducing but not eliminating the underlying jitter source.

**PIN REMAPPING: NONE.** Confirmed and stated explicitly for every one of the 10 fixes above (see
decisions.md D-FW-2026-09-11-15's own per-finding "No pin touched" notes) -- no internal or external
pin was remapped, reassigned, or newly driven by any of this pass's changes.

`cmake --build --preset Debug` verified clean (zero warnings) after each fix, plus one final full
from-scratch `rm -rf build && cmake --preset Debug && cmake --build --preset Debug` (46/46 objects)
at the end of the pass.

## NEW (2026-09-12): Second independent verification pass (11-category Owner checklist) -- 4 confirmed defects fixed, see decisions.md D-FW-2026-09-12-01 for full evidence/rationale [full text, condensed 2026-09-28]

**RESOLVED this pass:**
1. **AS5600L I2C address was the plain-AS5600 default (0x36), not AS5600L's actual default (0x40)**
   -- confirmed against the primary AS5600L datasheet found on disk (not previously available in
   this session). Every I2C transaction to the encoder would have NAK'd on real hardware; this is
   the most severe defect found across both verification passes. **Fixed:** `AS5600_I2C_ADDR` now
   `(0x40U << 1)`. Register map/byte-order/STATUS-bit-position claims independently re-confirmed
   correct against the same datasheet (only the address was wrong).
2. **Above open items 5 & 6, re-examined and now judged mechanically closable without new
   fault-philosophy input** (see decisions.md D-FW-2026-09-12-01 item 2's own "Note to Owner" --
   flagging that this reopens something previously marked skipped, please double-check the
   judgment): `ConfigStore_Data` gained a `calibration_valid` flag (set only on a genuinely complete,
   non-aborted, non-failed `runCalibrationSequence()`), and `MotorHAL_isEncoderHealthy()` was added
   (thin wrapper over the existing `s_encoder.fault` signal, no new threshold). `mode_state_machine.c`
   now refuses entry into POSITION/VELOCITY/TORQUE/CURRENT/VQD_OVERRIDE/VALPHABETA_OVERRIDE/
   VABC_OVERRIDE unless both are true, setting a new `ERROR_NOT_READY` bit otherwise. MODE_DAMPING is
   deliberately NOT gated (it's the safe fallback target; gating it risks the opposite failure).
   `runCalibrationSequence()` itself also gained 3 encoder-health checks (before the sweep starts,
   and once per sample in each direction) so a magnet dropout mid-sweep now fails the calibration
   (`ERROR_CALIBRATION_ERROR`, discard results, restore prior flux offset) instead of silently
   persisting a bogus flux_offset.
3. **Above open item 9, re-examined and narrowed to what's mechanically fixable now**: the
   CAN-triggered flash paths specifically (`CANDispatch_onFlashStoreRequested`/
   `onFlashLoadRequested`) now refuse to touch flash while `ModeStateMachine_isEnergized()` (new
   accessor, true for every mode except DISABLED/IDLE/DEBUG) and set a new `ERROR_FLASH_FAULT` bit
   instead -- REJECT policy chosen over defer/queue as the smallest, most bounded option. Does NOT
   touch `ConfigStore_save()`/`load()` themselves, so `runCalibrationSequence()`'s own
   end-of-sequence save is unaffected. `ConfigStore_save()` also now surfaces a `HAL_FLASH_Lock()`
   failure it previously discarded.

**STILL OPEN, unchanged or newly named this pass:**
- Bus over/undervoltage response (D-2026-09-10-03) -- unchanged, still needs Owner threshold/response
  decision.
- **Mode-transition/fault precedence** (finding #7 of this pass's checklist): the "a blocking fault
  takes precedence over every ordinary mode request, ordinary commands must not re-enable PWM"
  invariant is NOT enforced -- e.g. a CAN command can re-enter a closed-loop mode immediately after a
  watchdog-forced MODE_DAMPING, without the host ever clearing `ERROR_WATCHDOG_TIMEOUT`. This matches
  BHL's own adopted mechanism (D-2026-09-10-01) and this project's settled passive-fault-reporting
  decision (D-2026-09-10-02) exactly -- changing it would be a genuinely NEW fault-response-philosophy
  decision (unlike items 1-3 above), not a mechanical gap-closure. Needs Owner input: should any
  error bits be "blocking" (refuse ordinary mode changes until explicitly cleared), and if so which
  ones, and what clears them?
- ~~**Bus-voltage read inside the 10kHz ISR...**~~ **RESOLVED 2026-09-12, see decisions.md
  D-FW-2026-09-12-03 (SW-003) / docs/software_issues.md.** The transaction was moved to a
  main-loop-only `BusVoltage_service()`; the ISR now only reads a cached value. No CubeMX
  ADC-channel-grouping change needed after all -- the fix didn't require moving V_BUS onto the
  injected group, just moving WHEN the existing regular-group transaction runs.
- ~~**Current-offset calibration results are accepted unconditionally**...~~ **PARTIALLY RESOLVED
  2026-09-12, see decisions.md D-FW-2026-09-12-03 (SW-012) / docs/software_issues.md.**
  Exact-degeneracy, stuck-encoder, and NaN/Inf checks added (no threshold invented). A real
  numeric plausibility/coherence threshold against the gain chain's nominal bias is still open --
  logged as HW-003 in the new `docs/hardware_validation_issues.md`, needs bench noise data.
- **NEW top open item (2026-09-12): Mode-transition/fault precedence, formalized as SW-008.** Same
  substance as the "Mode-transition/fault precedence" item above (still unresolved, still needs
  Owner input) -- raised directly with the user during the 2026-09-12 pass; the user explicitly
  chose to defer again rather than authorize a minimal version. A ready-to-implement design is now
  documented in `mode_state_machine.h`'s `ModeStateMachine_clearError()` doc comment.

**PIN REMAPPING: NONE.** Confirmed for all 4 fixes above (decisions.md D-FW-2026-09-12-01's own
per-item "No pin touched" notes) -- item 1 changes an I2C wire-protocol address, not a pin; items 2-4
are pure software/state-machine logic.

## NEW (2026-09-12): Third independent verification pass (14-item Owner checklist SW-001..SW-014) -- 10 confirmed defects fixed (partial on 1), 1 already-fixed, 1 no-change-needed, 1 blocked-by-decision -- see decisions.md D-FW-2026-09-12-03 [full text, condensed 2026-09-28]

Full per-issue evidence, disposition, and verification now lives in two new dedicated logs rather
than this file's own inline format: **`docs/software_issues.md`** (SW-001..SW-014, all confirmed
software defects, dispositions, files changed) and **`docs/hardware_validation_issues.md`**
(HW-001..HW-007, everything needing real hardware -- final current rating, bus over/undervoltage
thresholds, calibration coherence threshold, phase order, dead-time, PC13 pin domain, DWT-under-
real-debug-probe). Future passes should update those two logs by issue ID rather than adding new
prose sections here.

**RESOLVED this pass:** SW-001 (per-boot current-offset readiness), SW-002 (continuous encoder
fault response in the tick), SW-003 (bus-voltage ISR polling, see above), SW-004 (encoder sample
coherence), SW-005 (encoder timestamp resolution, DWT microseconds), SW-006 (flash-during-
calibration PWM ordering), SW-009 (PWM enable/disable return values), SW-010 (CAN init sequencing),
SW-011 (current-limit structural validation), SW-012 partial (calibration-result degeneracy
checks, see above).

**STILL OPEN:** SW-008 (blocking-fault precedence -- see the top item above), bus
over/undervoltage response (D-2026-09-10-03, unchanged), HW-001 through HW-007 in the new
hardware-validation log.

**PIN REMAPPING: NONE.** Confirmed for every fix this pass (decisions.md D-FW-2026-09-12-03's own
summary) -- all pure software logic in hand-written `Core/Src`/`Core/Inc` files, plus edits
confined to pre-existing `USER CODE` markers in `main.c`. No `.ioc`/CubeMX-generated file touched.

Clean reconfigure + full rebuild (`cmake --preset Debug` then `cmake --build --preset Debug`)
verified: zero warnings, zero errors. New host-executable characterization tests
(`tests/test_pure_logic.c`, MSVC `cl.exe`): 26/26 pass.

## NEW (2026-09-12): Fourth independent verification pass (findings A-I + a new HAL_ADC_Stop defect) -- see decisions.md D-FW-2026-09-12-04 / docs/software_issues.md SW-015..SW-022 [full text, condensed 2026-09-28]

Independent senior-reviewer re-examination of the previous two passes' own work (bus-voltage
servicing, the DWT timestamp, calibration persistence, CAN RX handling) rather than new ground --
found and fixed a real regression from the immediately-prior pass (SW-017, DWT microsecond
wraparound) and a more severe pre-existing defect uncovered while verifying finding A's own stated
precondition (SW-016, `HAL_ADC_Stop()` could abort phase-current sensing / disable ADC1 --
predates both prior passes). Full details in `docs/software_issues.md`'s SW-015 through SW-022 and
`docs/hardware_validation_issues.md`'s HW-008 through HW-011 (plus updates to HW-003/HW-007) --
future passes should keep updating those two logs by ID rather than this file.

**RESOLVED this pass:** SW-015 (bus-voltage PRIMASK removed), SW-016 (HAL_ADC_Stop
injected-group/ADC1-disable defect), SW-017 (DWT wraparound regression from the prior pass),
SW-018 (encoder sample staleness, health/freshness kept separate), SW-019 (PWM-disable-failure
before flash write), SW-020 (calibration_valid rollback on save failure -- **reverses the prior
pass's SW-007 "no change" disposition**, see that entry's note), SW-021 (current-offset validity,
ADC-rail + injected-liveness proof), SW-022 (CAN RX failure reporting, redundant re-arm removed,
bounded FIFO drain added).

**STILL OPEN:** SW-008 (blocking-fault precedence, unchanged, still deferred), two Owner
decisions (SW-019's `ERROR_POWERSTAGE_ERROR` latching policy, SW-020's rollback-vs-two-flag
tradeoff), two reviewer questions with no response yet (SW-016's error-bit choice and
bus-voltage rate-limiting, both defaulted conservatively), HW-001 through HW-011 in the
hardware-validation log.

**PIN REMAPPING: NONE.** Confirmed for every fix this pass (decisions.md D-FW-2026-09-12-04's own
summary) -- all pure software logic (register-level HAL/LL calls, critical-section removal,
return-value checks, state-flag corrections) in hand-written `Core/Src`/`Core/Inc` files, plus
`main.c` edits confined to pre-existing `USER CODE` markers. No `.ioc`/CubeMX-generated file
touched.

Clean reconfigure + full rebuild (`cmake --preset Debug` then `cmake --build --preset Debug
--clean-first`) verified: 46/46 objects, zero warnings, zero errors. Host-executable
characterization tests (`tests/test_pure_logic.c`, MSVC `cl.exe`): 39/39 pass, including a new
case that reproduces the SW-017 bug directly to demonstrate the regression was real.

## NEW (2026-09-12): Fifth independent verification pass (findings 1-8, post commit `2040f10`) -- see decisions.md D-FW-2026-09-12-05 / docs/software_issues.md SW-023..SW-030 [full text, condensed 2026-09-28]

Follow-up independent-reviewer pass, 8 new findings, all 8 confirmed real defects and fixed. One
fix (SW-027) supersedes the previous pass's SW-020 "restore prior value" mechanism after tracing a
case (re-calibration of an already-valid unit) where restoring the flag vouched for live data that
was never actually persisted -- see SW-020's own entry for the superseding note. One fix (SW-028)
corrects a voltage/duty scale-factor bug that, while a byte-for-byte port of BHL's own reference
formula, was internally inconsistent with this codebase's own unity-gain inverse-Clarke and
`v_limit` convention -- this roughly doubles the real, physical loop-gain relationship the existing
(already-flagged-as-conservative) control gains were implicitly tuned against, logged as HW-014 for
bench retuning before further use. Full details in `docs/software_issues.md`'s SW-023 through
SW-030 and `docs/hardware_validation_issues.md`'s HW-012 through HW-016 -- future passes should
keep updating those two logs by ID rather than this file.

**RESOLVED this pass:** SW-023 (voltage applied after current-offset cal failure), SW-024 (flash
op / CAN mode-change check-then-act race, new atomic inhibit), SW-025 (encoder freshness
wraparound at `FocController_tick()`'s output gate, new wrap-immune tracker -- intentionally scoped,
`mode_state_machine.c`'s entry gate unchanged, see that entry), SW-026 (bus-voltage acquisition
failure now gates commutated output the same way encoder staleness does), SW-027 (calibration_valid
save-failure handling, supersedes SW-020's restore mechanism), SW-028 (voltage-to-duty conversion
scale-factor fix), SW-029 (position/velocity controller state now gated on encoder readiness, not
just final PWM output), SW-030 (ADC recovery-failure now diagnostically distinct from an ordinary
timeout).

**STILL OPEN:** SW-008 (blocking-fault precedence, unchanged), SW-019's `ERROR_POWERSTAGE_ERROR`
latching policy (unchanged), SW-020/SW-027's rollback-vs-two-flag tradeoff (SW-027 tightened the
default, the underlying Owner question is unchanged), bus over/undervoltage response
(D-2026-09-10-03, unchanged), HW-001 through HW-016 in the hardware-validation log.

**PIN REMAPPING: NONE.** Confirmed for every fix this pass (decisions.md D-FW-2026-09-12-05's own
summary) -- all pure software logic (critical-section additions, return-value checks, a new pure
helper function, a corrected arithmetic formula, a reordered guard condition) in hand-written
`Core/Src`/`Core/Inc` files. No `main.c` changes were needed this pass; no `.ioc`/CubeMX-generated
file touched.

Incremental rebuild (`cmake --build --preset Debug`, on top of the fourth pass's clean reconfigure)
verified: 46/46 objects, zero warnings, zero errors. Host-executable characterization tests
(`tests/test_pure_logic.c`, MSVC `cl.exe`): 47/47 pass, including bug-reproduction cases for
findings 3 and 6 demonstrating the old behavior was genuinely wrong, not just asserted fixed.

## NEW (2026-09-12): Third follow-up fix -- bus-voltage freshness reaccepted a frozen reading after DWT counter wrap -- see decisions.md D-FW-2026-09-12-08 / docs/software_issues.md SW-033 [full text, condensed 2026-09-28]

SW-026's bus-voltage freshness check used the same plain age arithmetic SW-025 had already proven
periodic for the encoder (frozen readings read "fresh" again every ~26.8s DWT wrap) -- reachable in
practice since an ADC-regular-group-specific failure can persist while everything else keeps
running normally, unlike a full main-loop stall. Fixed with the same SW-025 saturating tracker,
computed unconditionally every tick (not gated behind commutated-mode, which would have defeated
the fix), plus a new `BusVoltage_hasEverSucceeded()` latch closing the reviewer's additional
"track whether any sample ever existed" point. Supersedes HW-013's prior framing (retargeted to the
new tick-based budget). **RESOLVED:** SW-033. **PIN REMAPPING: NONE**. Clean full rebuild (46/46
objects); 51/51 host characterization tests pass, including a bug-reproduction case.

## NEW (2026-09-12): Fifth follow-up fix -- encoder recovery still computed elapsed time across an arbitrarily long dropout -- see decisions.md D-FW-2026-09-12-10 / docs/software_issues.md SW-035 [full text, condensed 2026-09-28]

SW-029's own doc comment wrongly claimed dt at the first post-recovery sample was "still the real
elapsed time across the whole gap" -- it isn't, since the underlying raw-cycle subtraction is only
valid modulo 2^32 (the same class of bug as SW-025/SW-033). A dropout longer than ~26.8s wraps into
a false, plausible-looking small dt, producing a spurious velocity estimate. Fixed by reseeding
(dt=0) instead of differentiating whenever any gap was detected since the last update -- this also
naturally prevents the velocity integrator from ingesting a bogus contribution at the recovery
instant (verified against `PositionController_update()`'s actual `dt_s`-gated structure).
**Explicitly NOT decided:** whether a long-enough dropout should invalidate accumulated position and
require an explicit recovery action before `MODE_POSITION` resumes -- a new Owner fault-philosophy
question, same category as SW-008/SW-019/SW-020, logged not invented. **RESOLVED:** SW-035. **PIN
REMAPPING: NONE**. Incremental rebuild clean; 56/56 host tests pass, including a bug-reproduction
case.

## NEW (2026-09-12): Sixth follow-up fix -- ADC recovery failure distinguished internally but never retained/exposed -- see decisions.md D-FW-2026-09-12-11 / docs/software_issues.md SW-036 [full text, condensed 2026-09-28]

SW-030's `BUSVOLTAGE_RESULT_RECOVERY_FAILED` distinction never survived past the single call that
produced it -- `MotorHAL_serviceBusVoltage()` collapses every failure into the same boolean, so a
recovery-itself-failed condition was indistinguishable from an ordinary start failure afterward.
Fixed the observability half (a new `BusVoltage_getLastResult()` retains and exposes the detail,
kept out of `motor_hal.h`'s public API per existing layering). **Explicitly NOT decided:** whether a
persistent failure should escalate to a new latched/explicit-recovery policy, or whether a full ADC
reinit should ever be attempted (needs cross-module coordination with current sensing) -- a new
Owner fault-philosophy question, same category as SW-008/SW-019/SW-020/SW-035, logged not invented.
**RESOLVED (partial):** SW-036. **PIN REMAPPING: NONE**. Incremental rebuild clean; 56/56 host tests
still pass (no new pure logic -- a retained-state accessor).

## NEW (2026-09-03): Firmware design phase open items — for Embedded Firmware Engineer / Motor Controls Engineer, not CKE [summary, resolved 2026-09-28]
Six firmware design items listed 2026-09-03 (D-2026-09-03-06), tracked in full in `firmware_design_kickoff.md`: PWM scheme (UL on PC13), current-sense gain chain,
bus-voltage divider ratio, fault philosophy, CAN task/dispatch, and final current/voltage numbers blocked on KGR-20260830-01/-02.
Later entries below record implementation of several of these; this list was not re-audited item by item in this pass.
Full text: `open_gaps_archive.md`, same heading + [full text, condensed 2026-09-28].
RESOLVED 2026-09-28, D-FW-2026-09-28-04. Evidence: Owner ruling 2026-09-28, Tier 1. Closed as an index; each item points to its own record: (1) PWM scheme resolved, D-2026-09-10-04 (library decision log; not in fw log); (3) bus-voltage divider and (5) CAN dispatch resolved 2026-09-07, this archive, "RESOLVED (2026-09-07): Bus-voltage divider ratio (Section 5 Item 3)..." and "RESOLVED (2026-09-07): CAN task/dispatch architecture (Section 5 Item 5)..."; (2) current-sense gain open in open_gaps.md "UPDATED (2026-09-07): Current-sense gain chain — topology corrected..."; (4) fault philosophy open as D-2026-09-10-03, open_gaps.md "OPEN (2026-09-10): Item 4 sub-decision 2..."; (6) final current/voltage numbers tracked by KGR-20260830-01 (library `00_company/kgrs/`).

## UPDATED (2026-09-07): Current-sense gain chain task explicitly handed off to Embedded Firmware Engineer / Motor Controls Engineer — confirmed unblocked; OPAMP PGA settings queued behind it [summary, resolved 2026-09-28]
Owner tasked the current-sense gain math out (D-2026-09-07-01): compute from actual board resistor values, do not reuse the reference `gain=16`.
Not gated on KGR-20260830-01/02. OPAMP1/2/3 PGA gain settings (left generic per D-2026-09-05-01) queued behind the result.
The STDRIVE101TR gain-equation premise is corrected in the next entry (D-2026-09-07-02).
Full text: `open_gaps_archive.md`, same heading + [full text, condensed 2026-09-28].
RESOLVED 2026-09-28, D-FW-2026-09-28-04. Evidence: Owner ruling 2026-09-28, Tier 1. Superseded by D-2026-09-07-02 (topology: STDRIVE101TR has no current-sense amp; gain stage is OPAMP1/2/3). Gain computed G=16 (D-2026-09-07-05) and applied (D-2026-09-07-06); committed `Core/Src/main.c` lines 647/681/715 `PgaGain = OPAMP_PGA_GAIN_16_OR_MINUS_15` (fw 3debdd1). Residual: gain value still tied to KGR-20260830-01, tracked in the still-open section "UPDATED (2026-09-07): Current-sense gain chain — topology corrected...".

## NEW (2026-09-07): FDCAN1 message filter — CubeMX-side prerequisite (StdFiltersNbr) not yet applied; actual filter is an application-code task, not a CubeMX setting [summary, resolved 2026-09-28]
Recorded 2026-09-07 (D-2026-09-07-09): CubeMX `StdFiltersNbr` needed raising from 0 to 1 (ExtFiltersNbr 0); the real filter is application code.
Pattern to keep: BHL accept-all mask (FilterID1=0, FilterID2=0 to RXFIFO0), per-device filtering in the RX callback, with the deferred CAN task/dispatch work.
Full text: `open_gaps_archive.md`, same heading + [full text, condensed 2026-09-28].
RESOLVED 2026-09-28, D-FW-2026-09-28-04. Evidence: Owner ruling 2026-09-28, Tier 1. Committed code (fw 3debdd1): `Core/Src/can_dispatch.c` lines 62-78 configure the accept-all filter (standard ID, mask, FilterID1=0, FilterID2=0, to RXFIFO0) via `HAL_FDCAN_ConfigFilter()`; `Core/Src/main.c` line 564 `StdFiltersNbr = 1` (D-2026-09-07-10). Library closed its matching item: D-KB-2026-09-28-05.

## NEW (2026-09-07): FDCAN1 has no NVIC interrupt enabled — expected/deferred, not a new defect [summary, resolved 2026-09-28]
Recorded 2026-09-07 (D-2026-09-07-11): no FDCAN IRQ handler and no `HAL_NVIC_EnableIRQ()` in `HAL_FDCAN_MspInit()` in the generated code at that time.
Expected while CAN task/dispatch (kickoff Section 5 Item 5) was deferred; recorded as a fact, not an action item.
Full text: `open_gaps_archive.md`, same heading + [full text, condensed 2026-09-28].
RESOLVED 2026-09-28, D-FW-2026-09-28-04. Evidence: Owner ruling 2026-09-28, Tier 1. Committed code (fw 3debdd1): `Core/Src/stm32g4xx_hal_msp.c` lines 262-263 set priority and enable `FDCAN1_IT0_IRQn`; `Core/Src/stm32g4xx_it.c` line 230 defines `FDCAN1_IT0_IRQHandler()`. Library closed its matching item: D-KB-2026-09-28-05.

## NEW (2026-09-11): Code review pass on the Motor Controls Engineer's FOC implementation -- 5 findings, NONE fixed yet (append-only: this entry records what was found, not a fix) [summary, resolved 2026-09-28]
Code review of the FOC implementation, 2026-09-11, 5 findings, none fixed as of this entry: (1) dead-time=0 reachable; (2) calibration sweep ignores mode changes, persists garbage;
(3) velocity uses fixed nominal dt; (4) anti-windup gate checks integrator sign, not saturation direction; (5) voltage-override modes lack a v_bus clamp.
Findings 2-5 read as Motor Controls Engineer fixes; finding 1 depends on applying the D-2026-09-11-01 dead-time value.
Full text: `open_gaps_archive.md`, same heading + [full text, condensed 2026-09-28].
RESOLVED 2026-09-28, D-FW-2026-09-28-04. Evidence: Owner ruling 2026-09-28, Tier 1. Findings 2-5 fixed: D-FW-2026-09-11-02 to -05. Finding 1 fixed: `Core/Src/main.c` line 869 `sBreakDeadTimeConfig.DeadTime = 32` (D-FW-2026-09-11-06). `CR1.CKD` assumption: Owner waived the separate Embedded Firmware Engineer sign-off flagged in D-FW-2026-09-11-06 and accepted the direct code read, `main.c` line 790 `htim1.Init.ClockDivision = TIM_CLOCKDIVISION_DIV1`, as the confirmation. Residuals: still-open section "NEW (2026-09-11): TIM1 dead-time gap de-escalated..." and HW-005 scope check (Not tested).

## NEW (2026-09-12): Third follow-up fix -- bus-voltage freshness reaccepted a frozen reading after DWT counter wrap -- see decisions.md D-FW-2026-09-12-08 / docs/software_issues.md SW-033 [summary, resolved 2026-09-28]
SW-033 RESOLVED (D-FW-2026-09-12-08): bus-voltage freshness now uses the SW-025 saturating tracker every tick plus a `BusVoltage_hasEverSucceeded()` latch.
Nothing open in this entry beyond bench item HW-013 (retargeted to the tick-based budget). No pin remapped; 51/51 host tests.
Full text: `open_gaps_archive.md`, same heading + [full text, condensed 2026-09-28].
RESOLVED 2026-09-28, D-FW-2026-09-28-04. Evidence: Owner ruling 2026-09-28, Tier 1. `software_issues_index.md`: SW-033 FIXED (D-FW-2026-09-12-08). Only residual is bench item HW-013, which stays open in `hardware_validation_issues.md` (Not tested).

## Library-owned items (hardware, procurement, BOM, next-rev parts; cross-references, not copies) [full text, reformatted 2026-09-28]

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
Reformatted 2026-09-28 to the short cross-ref format (context_budget.md S4 item 6), D-KB-2026-09-28-11; tombstones moved to `open_gaps_tombstones.md`.

## Resolved 2026-10-01 (Owner confirmation, see decisions/2026-10.md D-FW-2026-10-01-01)
- U1 pin 4 ("S1") -- sub-item of "UPDATED (2026-09-03): FDCAN bitrate computed (1 Mbps); CAN_TERM naming cross-reference strengthens (not closes) termination-pin item": Owner confirmed 2026-10-01 that U1 pin 4 ("S1") is the path for the 120 ohm CAN termination resistor (R1). The schematic render shows U1's D pin on CAN_H and its S1 pin on the net shared with R1 (120 ohm) to CAN_L. Related, same day: driving PC14 (`CAN_TERM`, reaching U8 pin 3 via R26) high measured 120 ohm CANH-CANL on board 2, so the termination switch control and polarity are also now bench-confirmed. The rest of the 2026-09-03 section (FDCAN bit rate on a real bus vs. the Jetson side, the CAN-ID sub-item) was not touched by this closure.
- `CAN_TERM` corroborates-not-proves note -- second sub-item of the same 2026-09-03 section, closed 2026-10-01 on bench evidence: the schematic render shows `CAN_TERM` reaching U8 pin 3 (PC14) through R26 (0 ohm); driving PC14 high on board 2 over SWD measured 120 ohm CANH-CANL (Owner meter reading), so PC14 is the termination control and high = terminated; with both boards terminated the two-board CAN run was error-free (D-FW-2026-10-01-01). Not closed by this: the FDCAN 1 Mbps / Jetson-side line (1 Mbps is now seen between two boards, the Jetson `can0` side is untested), and the firmware does not yet drive `CAN_TERM` at boot (boot default is a separate, undecided item).

## Closed 2026-10-09 by the bench series (D-FW-2026-10-09-01..20)

[CLOSED 2026-10-09 by the bench series D-FW-2026-10-09-01..20: verified at 1 Mbps on the two-board loop (D-FW-2026-10-01-01); Jetson-side check stays in the new OPEN list]
## UPDATED (2026-09-03): FDCAN bitrate computed (1 Mbps); CAN_TERM naming cross-reference strengthens (not closes) termination-pin item
Open: reference FDCAN timing computes to 1 Mbps at 160 MHz (D-2026-09-03-04), not yet verified on a real bus; blocks confirming the Jetson-side bitrate.
CAN-ID bit-packing sub-item (D-2026-09-03-02/03) recorded here as unchanged at the time of writing.
Full text: `open_gaps_archive.md`, same heading + [full text, condensed 2026-09-28].


[CLOSED 2026-10-09 by the bench series D-FW-2026-10-09-01..20: current-sense scaling validated against the DMM (D-FW-2026-10-09-02); OPAMP mode/gain work as built]
## UPDATED (2026-09-07): Current-sense gain chain — topology corrected, still not closed; new sub-item: OPAMP Mode likely needs to change from Standalone to PGA
Topology corrected (D-2026-09-07-02): STDRIVE101TR has no current-sense amp; the gain stage is STM32G431 OPAMP1/2/3 with R64/67/80 level shift off shunts R54/55/56.
Open as recorded: (1) CubeMX OPAMP Mode "Standalone" looks inconsistent with the netlist (VINM grounded), PGA mode suggested, Owner makes CubeMX changes;
(2) PGA gain value and ADC-counts-to-amps coefficient blocked on KGR-20260830-01. Optional RM0440 KGR not requested.
Full text: `open_gaps_archive.md`, same heading + [full text, condensed 2026-09-28].


[CLOSED 2026-10-09 by the bench series D-FW-2026-10-09-01..20: OPAMP/PGA selection validated on the bench; KGR-20260830-01 itself stays open in the library]
## UPDATED (2026-09-07): KGR-20260830-01 (motor current rating) — Owner-directed estimate now available; OPAMP PGA gain selection unblocked (still needs bench validation to fully close)
KGR-20260830-01 estimate (D-2026-09-07-04): ~10-15 A continuous / ~25-35 A peak per phase for MAD M6C12 150KV; EXPERIMENTAL, KGR stays Researching.
Unblocks OPAMP PGA gain selection targeting ~30 A full scale (D-2026-09-07-02/03, R64/67/80).
Open: bench thermal test to close the KGR for real once hardware exists.
Full text: `open_gaps_archive.md`, same heading + [full text, condensed 2026-09-28].


[CLOSED 2026-10-09 by the bench series D-FW-2026-10-09-01..20: dead time (-01), PC13 limit (HW-006 pass), AS5600 address, config store all exercised on board 2]
## NEW (2026-09-10): Embedded Firmware Engineer integration pass -- CAN dispatch/current-sense drafts, PWM output stage, AS5600L encoder driver, mode state machine, bus-voltage path, and persistent config storage all now in Core/Src, Core/Inc, compiling cleanly
EFE integration pass (D-2026-09-10-05/06/07): CAN dispatch, PWM output stage, AS5600L driver, mode state machine, bus voltage, config storage in Core/.
Open as recorded: TIM1 DeadTime=0 / BreakState=DISABLE flagged as a shoot-through risk before `MotorHAL_enablePWM()` on hardware (see dead-time entries below);
`CLAUDE.md` cites D-2026-09-10-04 (PC13/14/15 pin-domain limit) but no such decision entry exists; CKE to supply. The pin limit itself is bench item HW-006.
Full text: `open_gaps_archive.md`, same heading + [full text, condensed 2026-09-28].


[CLOSED 2026-10-09 by the bench series D-FW-2026-10-09-01..20: dead time -01, 2 kHz polling -05, pole pairs 14, Kt -03, PI gains -08, calibration constants -01/-19; CAN control targets -16]
## NEW (2026-09-10): Motor Controls Engineer FOC pass -- current/position controllers, commutation math, TIM1 10kHz ISR wiring, flux-angle calibration sequence implemented
MCE FOC pass (D-2026-09-10-08..-13). Closed in-entry: TIM1 ISR branch, TIM1 NVIC priority 2, TIM1/ADC injected start (D-2026-09-10-10), ISR-safe feedback (D-2026-09-10-11), current limit enforced.
Open as recorded: dead time (escalated, D-2026-09-10-13); blocking AS5600L I2C driver, DMA/IRQ driver suggested for EFE (position loop ~1-1.1 kHz vs 2 kHz nominal);
pole pairs 14, PI gains, Kt from the unconfirmed MAD M6C12 profile (D-2026-09-10-09); no writable CAN/SDO control targets yet; calibration constants not bench-validated (D-2026-09-10-12).
Full text: `open_gaps_archive.md`, same heading + [full text, condensed 2026-09-28].


[CLOSED 2026-10-09 by the bench series D-FW-2026-10-09-01..20: dead time decided (-01); scope/BreakState remainder moved to the new OPEN list]
## NEW (2026-09-11): TIM1 dead-time gap de-escalated -- real STDRIVE101TR/STL220N6F7 datasheet timing data found, computed recommendation supplied
Dead-time recommendation (D-2026-09-11-01): `BDTR.DeadTime = 32`, ~200 ns at 160 MHz (assumes default CKD), from datasheet timing; ~70% confidence, not bench-validated.
Still needed as recorded: EFE writes DeadTime/confirms CKD in `MX_TIM1_Init()`; scope check on GHS/GLS; BreakState=DISABLE fault-philosophy question;
actual gate-resistor value vs the FET datasheet's R_G=4.7 ohm test condition. Blocks PWM enable with the gate driver connected. Bench item HW-005.
Full text: `open_gaps_archive.md`, same heading + [full text, condensed 2026-09-28].


[CLOSED 2026-10-09 by the bench series D-FW-2026-10-09-01..20: findings #5/#6/#9 were resolved by later passes (-11, -19: encoder gating, flash refused while energized)]
## NEW/RESOLVED (2026-09-11): independent read-only verification of a separate 16-finding firmware review; 10 findings fixed, 3 skipped pending Owner fault-philosophy input
Verification of a 16-finding review (D-FW-2026-09-11-15): 10 fixed (1-4, 7, 8, 10-15), no pin remapped; TIM1 CH4 PWM1/TRGO fix needs bench scope confirmation.
Skipped pending Owner fault philosophy: #5 energized modes before valid calibration, #6 stale/faulty encoder data ungated, #9 flash erase stalls the 10 kHz loop ~22-24.5 ms;
#16 full fix (bus voltage onto an injected ADC channel) not attempted. Later passes below revisit #5, #6, #9 and #16.
Full text: `open_gaps_archive.md`, same heading + [full text, condensed 2026-09-28].


[CLOSED 2026-10-09 by the bench series D-FW-2026-10-09-01..20: AS5600 address, #5/#6/#9 done; SW-008 and OV/UV carried to the new OPEN list]
## NEW (2026-09-12): Second independent verification pass (11-category Owner checklist) -- 4 confirmed defects fixed, see decisions.md D-FW-2026-09-12-01 for full evidence/rationale
Second pass (D-FW-2026-09-12-01) fixed: AS5600L address 0x36 to 0x40; #5/#6 via calibration_valid + encoder-health gating (Owner asked to double-check); #9 narrowed (CAN flash reject while energized).
Also recorded: bus-voltage ISR read RESOLVED (SW-003, D-FW-2026-09-12-03); current-offset plausibility PARTIALLY RESOLVED (SW-012, threshold is HW-003).
Open: OV/UV response (D-2026-09-10-03); SW-008 mode-transition/fault precedence, Owner to decide which error bits block and what clears them (deferred 2026-09-12; design in `ModeStateMachine_clearError()` doc comment).
Full text: `open_gaps_archive.md`, same heading + [full text, condensed 2026-09-28].


[CLOSED 2026-10-09 by the bench series D-FW-2026-10-09-01..20: SW-001..SW-012 resolved; HW-001..HW-007 statuses updated 2026-10-09]
## NEW (2026-09-12): Third independent verification pass (14-item Owner checklist SW-001..SW-014) -- 10 confirmed defects fixed (partial on 1), 1 already-fixed, 1 no-change-needed, 1 blocked-by-decision -- see decisions.md D-FW-2026-09-12-03
Third pass (D-FW-2026-09-12-03): SW-001..SW-006, SW-009..SW-011 resolved, SW-012 partial; issue tracking moved to software_issues.md / hardware_validation_issues.md by ID.
Open as recorded: SW-008, OV/UV response (D-2026-09-10-03), HW-001..HW-007. No pin remapped; clean build; 26/26 host tests.
Full text: `open_gaps_archive.md`, same heading + [full text, condensed 2026-09-28].


[CLOSED 2026-10-09 by the bench series D-FW-2026-10-09-01..20: SW-015..SW-022 resolved; SW-019/SW-020 Owner questions carried to the new OPEN list]
## NEW (2026-09-12): Fourth independent verification pass (findings A-I + a new HAL_ADC_Stop defect) -- see decisions.md D-FW-2026-09-12-04 / docs/software_issues.md SW-015..SW-022
Fourth pass (D-FW-2026-09-12-04): SW-015..SW-022 resolved (SW-016 HAL_ADC_Stop defect, SW-017 DWT wrap regression, SW-020 reverses SW-007).
Open as recorded: SW-008; Owner decisions on SW-019 `ERROR_POWERSTAGE_ERROR` latching and SW-020 rollback-vs-two-flag; reviewer questions on SW-016 error bit
and bus-voltage rate limiting (defaulted conservatively); HW-001..HW-011. No pin remapped; clean build; 39/39 host tests.
Full text: `open_gaps_archive.md`, same heading + [full text, condensed 2026-09-28].


[CLOSED 2026-10-09 by the bench series D-FW-2026-10-09-01..20: SW-023..SW-030 resolved; HW-014 retune done (-08)]
## NEW (2026-09-12): Fifth independent verification pass (findings 1-8, post commit `2040f10`) -- see decisions.md D-FW-2026-09-12-05 / docs/software_issues.md SW-023..SW-030
Fifth pass (D-FW-2026-09-12-05): SW-023..SW-030 resolved; SW-027 supersedes SW-020's restore; SW-028 scale fix roughly doubles physical loop gain, retune is HW-014.
Open as recorded: SW-008; SW-019 latching policy; SW-020/SW-027 rollback-vs-two-flag Owner question; OV/UV response (D-2026-09-10-03); HW-001..HW-016.
No pin remapped; clean build; 47/47 host tests.
Full text: `open_gaps_archive.md`, same heading + [full text, condensed 2026-09-28].


[CLOSED 2026-10-09 by the bench series D-FW-2026-10-09-01..20: SW-035 resolved; the long-dropout question is answered: HW-015 pass, coast + trip (-11)]
## NEW (2026-09-12): Fifth follow-up fix -- encoder recovery still computed elapsed time across an arbitrarily long dropout -- see decisions.md D-FW-2026-09-12-10 / docs/software_issues.md SW-035
SW-035 RESOLVED (D-FW-2026-09-12-10): encoder recovery reseeds (dt=0) after any gap instead of differentiating across a possibly wrapped interval.
Open Owner question: should a long dropout invalidate accumulated position and require explicit recovery before MODE_POSITION resumes (bench item HW-015).
Full text: `open_gaps_archive.md`, same heading + [full text, condensed 2026-09-28].


[CLOSED 2026-10-09 by the bench series D-FW-2026-10-09-01..20: SW-036 partially fixed; escalation path tested (HW-016); latch/re-init policy carried to the new OPEN list]
## NEW (2026-09-12): Sixth follow-up fix -- ADC recovery failure distinguished internally but never retained/exposed -- see decisions.md D-FW-2026-09-12-11 / docs/software_issues.md SW-036
SW-036 PARTIALLY RESOLVED (D-FW-2026-09-12-11): `BusVoltage_getLastResult()` now retains and exposes the recovery-failed detail.
Open Owner question: escalate a persistent failure to a latched/explicit-recovery policy, or attempt a full ADC reinit (needs current-sense coordination; bench item HW-016).
Full text: `open_gaps_archive.md`, same heading + [full text, condensed 2026-09-28].

[SUPERSEDED 2026-10-09 by the section "OPEN (2026-10-09): bus OV/UV implementation" below]
## OPEN (2026-09-10): Item 4 sub-decision 2 — bus over/undervoltage threshold values and response action
Open, needs Owner: (1) UV/OV threshold voltages for the 6S1P pack (19.2 V min / 25.2 V max, D-2026-09-07-08; divider characterized, D-2026-09-07-21);
(2) response when crossed (hard PWM disable / MODE_DAMPING ramp / flag-only). BHL defines the parameters but never wires the logic (D-2026-09-10-03). Sub-decisions 1 and 3 closed (D-2026-09-10-01/-02).
2026-09-28 Owner ruling (D-FW-2026-09-28-02): OV trip between 25.2 V pack max and 26 V D20 standoff; divider/ADC accuracy matters. Bench item HW-002.
- D-KB-2026-10-02-02 DECIDED in library (thresholds + response) -> lib:decisions/2026-10.md; fw mechanism (D-FW-2026-10-01-01) still at 0, implement. Cross-ref D-KB-2026-10-09-01.
Full text: `open_gaps_archive.md`, same heading + [full text, condensed 2026-09-28].

## RESOLVED 2026-10-21: Watchdog counter phase at closed-loop entry (D-FW-2026-10-10-05) -- fixed by D-FW-2026-10-21-05
- **Original gap:** TIM2 is reset only by PDO_1/2/3 and heartbeat frames and free-runs while idle, so a mode request followed by a pause of up to 1 s before the first PDO can drop to DAMPING (0x40). Streaming hosts are unaffected; a kick at entry would fix it (fault-handling change, Owner review).
- **Resolution:** FIXED and merged into master 6676487 (first window 998 to 1004 ms instead of 72 to 999 ms, 16 trials each on board 2, D-FW-2026-10-21-05); the energized test was not repeated on the merged build.
## RESOLVED 2026-10-21: Backlog item (1) RX-fault reason code (D-FW-2026-10-21-04) and the AS5600 I2C recovery bug (D-FW-2026-10-21-06), full text condensed out of open_gaps.md 2026-10-23
- **Backlog, Owner 2026-10-21 (firmware testing phase, goal: find and fix bugs, D-FW-2026-10-21-02):** (1) **RX-fault reason code and count over SDO**: DONE 2026-10-21, D-FW-2026-10-21-04 (SDO 0x240/0x244/0x248, 17/17 bench cases; reasons 13 and 14 only code-read); original plan: one error bit, ERROR_CAN_RX_FAULT, covers about 19 causes; add a reason enum per setting site (13 in `can_dispatch.c`, 5 in `main.c`), keep the last reason and a count, expose them read-only over SDO (next free IDs after 0x23C), clear them with the Rx-stats reset. Test: inject each fault type with the bench host (short NMT/SDO, unknown or read-only parameter, bad PDO size or NaN, bad FUNC_FLASH argument, unknown function, rejected bus-gain/gear/termination write, non-Standard frame) and check reason and count. The bench trace hook (`hookpatch.py`, can_dispatch.c) is the prototype. (2) Candidates still open above: the DAMPING-entry output release window (HW-005), a code review of the HW-003 calibration checks (ML flag left over from an earlier poll), and the stale `wip/encoder-gap-coast` reference below (no such branch exists locally or on origin). The watchdog counter phase at closed-loop entry is RESOLVED (D-FW-2026-10-21-05, merged 6676487).
- **BUG found 2026-10-21, FIXED and merged into master 4869bef (D-FW-2026-10-21-06):** `AS5600_recoverBus()` stopped clocking at the first SDA-high sample (mid-byte), so a slave cut off by a reset kept holding SDA through the STOP and the bus never recovered; fix = clock a full byte plus the NACK slot, then STOP; old code fails 4 of 6 valid emulated positions, the fix passes all (resume and reset modes). A recovery counter and last result over SDO is still offered.
## RESOLVED 2026-10-24: Cold-start encoder-fault flag (D-FW-2026-10-24-07)
- **Resolution:** FIXED and merged into master 446cfc8 (D-FW-2026-10-24-08, Owner decision): after every cold power-up board 2 reported ERROR_ENCODER_FAULT 0x2000 with a healthy encoder (6 of 6); a healthy encoder now clears it again after 100 clean polls when it was raised in DISABLED/IDLE; the energized trip keeps its evidence. Tested on board 2: 5 cold cycles 15/15 reads error 0, trip evidence kept 3/3. Not tested on hardware: a real dropout while DISABLED/IDLE or while energized (unit tests only).
## RESOLVED 2026-10-24: Rx FIFO wedge after a read failure (D-FW-2026-10-24-10)
- **Resolution:** FIXED and merged into master a6a7ebf (D-FW-2026-10-24-12, Owner decision): a failed Rx read now flushes the queued frames (reason 19) and a main-loop watch drains a FIFO stuck for 5 ms (reason 20). Tested on board 2: forced read failure no longer wedges, Rx interrupt off is drained by the watch (60/60 replies), 10000-frame burst regression clean, energized velocity 0 under bursts with the mode kept and the control interrupt unchanged (D-FW-2026-10-24-13). Residuals opened in open_gaps.md.

## Moved 2026-10-30 (CKE weekly run, D-KB-2026-10-30-01; resolved by D-FW-2026-10-30-03/-04)
- **Config page tear (D-FW-2026-10-28-12, -10-29-01):** a power cut or reset inside the ~22 ms store window can leave the single config page erased (14 of 40 cuts on board 2) or with a half-programmed double word. The board boots on the defaults (gear 1.0, bus gain 1.0, calibration lost, closed loop refused) and SDO 0x24C reports it (1 = no valid record, 2 = and an uncorrectable flash ECC error was read, which used to hang the boot for good: 3 of 54 resets in the program window, fixed 2026-10-29, 0 hangs in 160). The stored calibration is lost, not corrupted: a torn record was never accepted. Owner decision open: a two-page ping-pong record would keep the old record. Stores only happen on a host request (refused while energized) and at the end of a calibration.
- **No stall / locked-rotor detection (found 2026-10-29, not tested because it needs a stalled rotor, outside the envelope):** velocity or position mode against a blocked rotor holds the 5 A limit indefinitely (no I2t, no stall timeout); together with the missing thermal limit above this is the next protection to design before any loaded run. A frozen encoder angle with a valid status would look the same.
- **Two-page config record:** merged 2026-10-30 (D-FW-2026-10-30-04): 300 resets and 40 power cuts in the store window lost nothing. The old single-page loss gap is closed.
