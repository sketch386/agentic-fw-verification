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

