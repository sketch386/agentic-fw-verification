# BHL Recoil reference firmware — read-only reference, not part of this build

## What this is
Source from `T-K-233/Recoil-Motor-Controller-BESC` (github.com/T-K-233/Recoil-Motor-Controller-BESC),
the firmware this board's CAN protocol was deliberately modeled on. MIT licensed — see `LICENSE`
in this folder (fetched from the upstream repo 2026-09-10; keep it alongside this code per the
license's own terms if any of it is copied or closely adapted).

**This is the exact copy pasted into the org's knowledge base by the Owner on 2026-09-03**, not a
fresh clone of the current upstream repo. Every citation in `docs/decisions.md` and
`docs/firmware_design_kickoff.md` that quotes a specific line or function from this source refers
to THIS snapshot. If you need to check against current upstream, do that separately — don't
assume this folder tracks it.

## Do not build this
Nothing in this folder is added to the CMake/CubeIDE build. It exists for the Embedded Firmware
Engineer and Motor Controls Engineer to read while writing this board's own (clean-sheet, per
`CLAUDE.md`) implementation, per the Embedded Firmware Engineer's own charter: informed by, not
copied from.

## How this board's firmware relates to it
Per Owner decision (`docs/decisions.md` D-2026-09-03-01 through -05): **the CAN wire protocol is
kept as-is** (FrameFunction codes, Parameter table IDs, `CAN_ID = (FrameFunction << 7) | DeviceID`
packing) — that part of this reference is authoritative for this board too. The C
*implementation* underneath that protocol is a fresh design — see `docs/firmware_design_kickoff.md`
Section 5 for the dispatch-architecture walkthrough (D-2026-09-07-15 through -19, D-2026-09-10-01/02)
and where this board's `can_dispatch.c`/`.h` draft (in the knowledge base, not yet in this repo)
deliberately diverges from what's in `motor_controller.c` here, with each divergence cited.

Everything else in this reference (FOC math, current/position controllers, encoder handling) is
background only — no decision has been made yet about how closely this board's control loops will
follow it. Don't assume a constant, gain, or threshold here is correct for this board without
checking `docs/firmware_design_kickoff.md` first; several are explicitly flagged there as
unconfirmed for this hardware (this board's shunt values, gate driver, and battery pack all differ
from whatever board this reference firmware originally targeted).
