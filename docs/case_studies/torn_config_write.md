# Case study: a power cut during a config store

**One line:** a power cut inside the ~22 ms flash-store window could erase the stored motor calibration. The bench found it, the firmware now keeps two pages, and the fix was verified at no load.

All numbers below come from `docs/decisions/2026-10.md` (D-FW-2026-10-28-12, D-FW-2026-10-29-10, D-FW-2026-10-30-04) and the campaign reports. Bench data is in `docs/bench_data/`.

## Setup
Board 2, motor connected but idle (PWM off), 22 V. `tools/bench/t09_powercut.ps1` writes a new gear ratio over SDO, triggers a flash store (FUNC_FLASH), and opens relay 2 (board power) at a signed delay of -30 to +30 ms around the request. The board is then powered up and its stored record is read back. Relay 2 switches board power; it is not an emergency stop.

## What the first campaign found (40 cuts)
| Outcome | Count |
|---|---|
| New record booted (CRC valid) | 24 |
| Old record booted | 1 |
| Valid record with default fields | 1 |
| **Page erased, booted on defaults** | **14** |
| Torn or garbage record accepted | **0** |

The CRC32 and range checks worked: no partly written record was ever loaded. The real problem was different. The single 2 KB page is erased before it is programmed, so a cut between the erase and the program loses the whole record, calibration included. The board then boots on defaults (gear 1.0, bus gain 1.0, calibration invalid) and **closed-loop modes refuse entry**. It fails safe, but silently.

## A flaw in the test itself
The AI agent that ran this recorded a flaw in its own method: the restore step after each trial wrote gear 15 from RAM. After the first erased-page boot, RAM held the defaults, so later trials started from a defaults record. That weakens how the later "old record" cases were classified. It did not affect the 14 erased pages or the zero accepted torn records. The entry kept this note and a stated confidence: 90% (High) that no torn record is accepted, 65% (Moderate) on the 14/40 share, because the cut position inside the store was not measured.

## Step 1: make it visible (reporting only)
A read-only SDO `0x24C` "config defaulted" flag was added, with no change to behavior. The agent did not add a latched error, because that is a fault-policy decision and went to the human owner as a proposal: a two-page record.

## Step 2: second campaign (60 real cuts)
53 complete record, 6 erased page, 1 boundary-torn page. 0 hangs, 0 ECC flags. Same weakness again, measured on a second, larger set of cuts.

## Step 3: the fix
Two pages (63 and 62) with a sequence trailer: the valid record is the one with the highest sequence and a good CRC, so a torn store keeps the old record. Commit `3377950`, merge `3a4cb2b` (D-FW-2026-10-30-04).

Verification at no load: 300 reset-in-store trials and 40 real cuts with nothing lost, the hostile-frame matrix at 397 checks and 0 failures, 20 cold starts, a 2 h soak and a 1 h spin.

## A follow-on bug the fix created
The bench restore procedure wrote page 63 only, so a newer page-62 record overrode it. The documented procedure was corrected (`docs/DEFECT_LOG.md`, D-FW-2026-10-30-09). New storage formats need their tooling updated too.

## Limits
Not covered: a cut during the end-of-sequence store of a calibration run, cuts with the rotor spinning (stores are refused then), board 1, and the exact instant of power loss. Everything here is no-load.
