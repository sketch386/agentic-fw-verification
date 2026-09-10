# Section 5 Item 4 — Safety/fault philosophy: options for Owner review (NOT a decision)

Written overnight 2026-09-07/08 by Claude (Cowork), while progressing the CAN dispatch draft in
this folder. This is deliberately an options memo, not a decision — per the Embedded Firmware
Engineer's own charter boundary ("does not change safety/fault philosophy without review") and
the Owner's own framing of Item 4 in `firmware_design_kickoff.md` ("New design decision, not
inherited"), this is not something to decide unilaterally overnight. Purpose: let Owner make this
call in a few minutes from a clear menu, instead of from a blank page.

Three sub-decisions actually block real code, based on what today's CAN dispatch work (D-2026-09-07-15
through -21) already surfaced:

## 1. Watchdog timeout behavior
BHL's reference (`motor_controller_conf.h`/`app.c`): a 1000ms no-host-CAN-traffic timeout forces
`MODE_DAMPING` (a benign/safe motor state, not necessarily coast or full disable) and sets an
`ERROR_WATCHDOG_TIMEOUT` flag. The `can_dispatch.c` draft in this folder deliberately does NOT
wire up a watchdog reset on `FUNC_HEARTBEAT` (or any other frame), leaving it a documented no-op,
because this is exactly this sub-decision.
- **Option A:** adopt BHL's exact pattern (1000ms, forces a defined safe mode, sets an error flag).
- **Option B:** different timeout value or different safe-state target, if this board's power
  stage or actuator use case calls for something else.
- **Option C:** no host-liveness watchdog at all (not recommended without a stated reason — this
  is the mechanism that stops the motor if the Jetson crashes or the CAN bus drops mid-motion).

## 2. Bus over/undervoltage response
Now fully computable with real numbers (D-2026-09-07-21, bus-voltage divider) and the confirmed
battery (D-2026-09-07-08, 6S1P LiPo, 19.2V min / 25.2V max full-charge):
- ADC full-scale = ~34.3V (oversized relative to the pack, ~1.36x headroom — not a safety issue,
  just coarser resolution than strictly needed).
- What threshold values, and what the firmware DOES when they're crossed (hard PWM disable? a
  ramped/damped shutdown like BHL's `MODE_DAMPING`? just a flag with no automatic action, human-
  monitored only?) is this sub-decision. Also relevant: D-2026-09-07-08 flagged the D20 TVS margin
  as thin (~3.1%) — if Owner/Independent Design Reviewer end up upsizing D20 on a future revision,
  that doesn't change this firmware decision, but is adjacent context worth having in view.

## 3. Active fault reporting over CAN (explicitly deferred from D-2026-09-07-17)
Today's dispatch work only decided that a malformed/unrecognized CAN frame sets an internal error
bit (`CAN_ERROR_RX_FAULT` in this draft). It deliberately did NOT decide whether any fault
condition — CAN-level or otherwise (watchdog timeout, overvoltage, undervoltage, overcurrent if/
when that's added) — should:
- **Option A:** stay purely passive (matches BHL — the host must poll `PARAM_ERROR` via SDO to
  ever find out anything went wrong; nothing is pushed proactively).
- **Option B:** ride along in the existing periodic PDO_4-style telemetry broadcast (extends the
  current SDO-poll-only decision from D-2026-09-07-19, which was scoped to current-sense
  specifically, not fault status in general).
- **Option C:** a dedicated new frame type / FrameFunction for fault reporting (real protocol
  extension, biggest scope, most host-side design work).

## What's already decided and does NOT need to be revisited here
Per D-2026-09-07-17: an unrecognized CAN FrameFunction sets the module-local error flag
(`CAN_ERROR_RX_FAULT`) — that's implemented in `can_dispatch.c` already and doesn't depend on
Item 4. What Item 4 actually decides is what a *wider* system error state does in response to any
fault (this one included) — mode transitions, whether it's ever reported proactively, etc.

## Recommendation, offered for consideration only (not adopted in the draft code)
Matching BHL's Option A pattern for sub-decisions 1 and 3 (proven, working, low scope) while
setting sub-decision 2's actual threshold numbers from this board's own confirmed values (not
BHL's, which are for a different pack) seems like the lowest-risk starting point, revisable later
— but this is Owner's call per the charter, not something adopted unilaterally in the code above.
