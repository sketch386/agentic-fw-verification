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
