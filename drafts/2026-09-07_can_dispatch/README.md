# CAN dispatch draft — 2026-09-07 overnight pass, updated 2026-09-10

## Status: SUPERSEDED as of 2026-09-11. Integrated into `Core/Src/can_dispatch.c`/`Core/Inc/
can_dispatch.h` on 2026-09-10 by the Embedded Firmware Engineer (functional logic unchanged from
this draft per that integration's own header comment). **This folder's code is not the live
implementation any more** -- see the integrated files for current behavior. Kept here for the
design walkthrough/decision trail below, still accurate as history.

### Original draft status (superseded, kept for context)
DRAFT. Not compiled, not bench-tested, not reviewed by Owner.

Written autonomously overnight (2026-09-07 into 2026-09-08) by Claude (Cowork), continuing from
the CAN dispatch architecture design walkthrough completed earlier the same day with Owner
(`decisions.md` D-2026-09-07-15 through -21). Updated 2026-09-10 after Owner reviewed the Item 4
options memo below and adopted Option A for sub-decisions 1 (watchdog) and 3 (active fault
reporting), plus requested a reserved FrameFunction placeholder for future fault reporting — see
`decisions.md` D-2026-09-10-01/02/03. This session is NOT connected to the actual firmware git
repository (`<FW_REPO_ROOT>`) — a folder-access request
was attempted and blocked by this session's own auto-mode safeguard. These files therefore live
here, in the knowledge library, for hand-off — they are NOT integrated into the real
CubeMX-generated project and have never been compiled against it (syntax-checked only, against a
hand-written HAL stub, not the real HAL/CMSIS headers).

## Item 4 status as of 2026-09-10
- **Sub-decision 1 (watchdog timeout): DECIDED.** Option A, BHL's own mechanism, now more
  precisely characterized than the original options memo (D-2026-09-10-01). Implemented in
  `can_dispatch.c`/`.h` as a new hook, `CANDispatch_onHostTrafficReceived()`, called from
  `FUNC_HEARTBEAT` and `FUNC_RECEIVE_PDO_1`. The hook is a no-op stub here — the actual hardware
  timer and timeout-response logic belong to a module that doesn't exist yet in this draft.
- **Sub-decision 2 (bus over/undervoltage): STILL OPEN.** No BHL pattern exists to adopt — see
  D-2026-09-10-03. Needs Owner's actual threshold numbers and response action.
- **Sub-decision 3 (active fault reporting): DECIDED.** Stays passive (SDO poll only, matches
  D-2026-09-07-19, no code change needed). A new reserved `FUNC_FAULT_REPORT` FrameFunction was
  added to the protocol (`can_dispatch.h`) at Owner's request — placeholder only, not implemented,
  and it consumes the last unused 4-bit FrameFunction code (D-2026-09-10-02).

## What's in this folder and why

- **can_dispatch.h / can_dispatch.c** — full implementation of Section 5 Item 5 exactly as decided
  today: accept-all hardware filter, software device-ID/broadcast/FrameFunction dispatch, SDO
  read/write via an explicit parameter lookup table, unrecognized-frame error flagging, FUNC_FLASH
  deferred to a main-loop service call. Every design choice is commented with its decisions.md
  citation.
- **current_sense.h / current_sense.c** — injected-ADC polling read, per-channel zero-offset
  calibration, and this board's own (not BHL's) derived scaling coefficient, matching
  D-2026-09-07-19's decision to tie current-sense into the existing SDO parameter IDs.
- **integration_example.c** — illustrates how the two modules above wire into the real
  `HAL_FDCAN_RxFifo0Callback`, the TIM1 10kHz periodic callback, and the main loop. This is a
  sketch, not real firmware — the controller-state struct, mode state machine, and calibration
  sequence it references don't exist yet.
- **PENDING_OWNER_DECISION_item4_fault_philosophy.md** — an options memo for Section 5 Item 4
  (safety/fault philosophy), NOT a decision. Per the Embedded Firmware Engineer's own charter
  boundary, this genuinely requires Owner review and was not decided unilaterally overnight.

## What is deliberately NOT here, and why

This is a CAN dispatch module, not a complete motor controller firmware. Not attempted tonight,
because none of it had a design walkthrough the way Section 5 Item 5 did today, and inventing all
of it unilaterally overnight would mean making dozens of undiscussed engineering calls on a
safety-relevant power stage:
- FOC current/velocity/position control loops
- Encoder driver / flux-angle calibration
- PWM commutation and the calibration sequence
- Mode state machine and safe-state transitions (blocked on Item 4)
- Persistent config storage (the actual body of `CANDispatch_onFlashStoreRequested`/
  `onFlashLoadRequested`, left as stubs)
- The rest of BHL's `Parameter` table beyond the handful of IDs wired up in
  `integration_example.c` (device ID, error, phase currents)

## Before this touches real hardware

1. Get Item 4 (fault philosophy) decided — see the options memo above.
2. Move these files into the real firmware repo and get them compiling against the actual
   CubeMX-generated project (this session couldn't reach that repo).
3. Verify the current-sense phase-to-channel mapping and sign convention against the actual
   schematic/motor wiring — both are flagged as unverified placeholders in `current_sense.c`.
4. Verify FDCAN1's NVIC interrupt priority is set below TIM1's, per the reasoning in
   D-2026-09-07-18 — not yet done anywhere, not verified against BHL's own configuration either.
5. Full review against `decisions.md` D-2026-09-07-15 through -21 line by line — this README and
   the inline comments summarize those decisions but are not a substitute for reading them.
6. Bench validation. No amount of code review substitutes for this, and nothing here should be
   flashed to a board that can spin a motor without it.
