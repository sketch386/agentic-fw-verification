# Gap-hunt campaign 2026-10-29: report (autonomous, Owner unreachable)

Plan: `docs/test_campaign_2026-10-29.md`. Records: `docs/decisions/2026-10.md` D-FW-2026-10-29-01 to -09, data under `docs/bench_data/t2026-10-29-*`, one-line items appended to the library `fw_inbox.md`. Engineer: Claude Code (Sonnet 5.5). Every confidence figure is in the D-FW entry it belongs to. Supply: 22 V, 1 A limit (set by the Owner, not readable by software).

## 1. Bugs found and fixed (all five merged to master, each with a tag `known-good-pre-*` on the commit before the merge)

| Bug | Evidence | Fix (commit, merge) | Neighbour regression |
|---|---|---|---|
| A reset or power cut inside the config-page programming window leaves a half-programmed double word; reading it raises an uncorrectable flash ECC NMI and `NMI_Handler` halts before the IWDG starts: **the board hung at every boot until reflashed** (D-FW-2026-10-29-01) | 3 permanent hangs in 54 resets 0..30 ms after a FUNC_FLASH store, ECCR = 0x8001F818 (T-2026-10-29-01) | NMI tolerated for config-page addresses, defaults used, SDO 0x24C = 2; **FAULT-POLICY** (`c9e6a1c`, merge `6803f4c`, tag `known-good-pre-config-ecc`) | 160 resets after: 0 hangs, 5 ECC events handled, recovery by a store verified; hostile-frame matrix; 100 relay cuts without an ECC event |
| A mode request between CURRENT / TORQUE / VELOCITY / POSITION while the rotor turns restarted the current PI from 0 V, a short circuit of the windings: **6.49 A 3-tick peak at 72 rad/s** (D-FW-2026-10-29-03) | `host_transitions`: 1.7 A at 20 rad/s, 2.6-2.9 A at 30 rad/s, 6.49 A at 72 rad/s | PI state kept across closed-loop to closed-loop requests (`053b6fa`, merge `26a0603`, tag `known-good-pre-mode-continuity`) | 0.32-0.65 A at 20-72 rad/s; 1318-action mode storm <= 0.88 A; 10, 12 and 30 min soaks |
| `MODE_CALIBRATION` had no source check; requested while spinning it ran and shorted the windings: **3.99 A at 30 rad/s** (D-FW-2026-10-29-04) | `host_calspin`: no offset bias at 10 rad/s, 3.99 A at 30 rad/s | accepted only from DISABLED / IDLE / DEBUG, else IDLE + ERROR_INVALID_MODE; **FAULT-POLICY** (`3c0c547`, merge `37cb4ed`, tag `known-good-pre-cal-source`) | refused at 10 and 30 rad/s (0.23 A), calibration from IDLE passes (resultant 0.824), hostile matrix 397/0 |
| Phase-current ADC samples were never checked for freshness: an ADC stopped for 23 ms at standstill gave **6.11 A with no trip and no error** (the 7.5 A trip reads the same frozen values) (D-FW-2026-10-29-05) | `host_adcstop` (JADSTP) | per-tick JEOS check: 2 stale ticks coast, 4 trip to IDLE with ERROR_CURRENT_SENSE_FAULT 0x200000; **FAULT-POLICY** (`19b2b9d`, merge `6403524`, tag `known-good-pre-current-stale`) | 0.21-0.32 A on every window; 12 min and 30 min soaks 0 trips; calibration, hostile matrix, boot offset measurement |
| `serviceCurrentOffsets()` retry deadline was a signed compare against a boot-time deadline: after 2^31 ms of uptime a failed re-calibration could not be retried (D-FW-2026-10-29-08) | reproduced with a tick jump (still invalid after 4 s) | unsigned elapsed time (`dd8a7c7`, merge `6e7c9a4`, tag `known-good-pre-offsets-retry`) | offsets valid on the fixed image, all later regressions |

## 2. Tests that passed without a change

- T-02 hostile and odd host frames (SDO values, shapes, IDs, NMT 0..255, FUNC_FLASH and host silence in all seven energized modes, non-finite and short PDOs): 397 checks, 0 failures, repeated on three images (D-FW-2026-10-29-02).
- T-06 random mode storm with the rotor turning, 90 s, 1318 actions; T-07 power cut while spinning, 6 of 6 clean boots at 10 and 30 rad/s (D-FW-2026-10-29-06).
- T-08 long holds: 20 min velocity 0 and 7 min position hold, iq drift < 0.004 A, phase-offset drift 0.02 A (D-FW-2026-10-29-07).
- Final regression on the merged image: 60 real power cuts in the store window (0 hangs), forced I2C poll failures <= 0.70 A, 30 min combined soak (1020 actions, 0 trips, 0 events over 3 A, max 2.44 A), I2C stuck-bus matrix 16/16 (D-FW-2026-10-29-09).

## 3. Dropped or not planned (reasons in the plan doc section 3)
Loaded runs, thermal, HW-005, OV regen under real regen, supply-current readout; frozen encoder angle / stall (would draw the 5 A limit for seconds, outside the 1 A envelope; recorded as a gap in open_gaps); hostile config records with a valid CRC (SWD access needed, CRC32 and range checks stand); calibration-end store under power cut (same class as T-01); stack high-water (no fill pattern).

## 4. Commits for the Owner's review
- **FAULT-POLICY:** `c9e6a1c` (NMI tolerance, new SDO 0x24C value 2), `3c0c547` (calibration source rule; DAMPING is excluded on purpose, see D-FW-2026-10-29-04), `19b2b9d` (new trip condition and error bit 0x200000; the thresholds 2 and 4 ticks are the engineer's choice).
- Control path, not fault policy: `053b6fa` (PI continuity on closed-loop requests; the one-tick neutral-duty blip in `ModeStateMachine_setMode()` remains), `dd8a7c7` (plain bug fix; that commit also carries the records, CLAUDE.md and open_gaps updates).
- Records, data and bench tooling: the other commits of the campaign.

## 5. Residual risks and open items
- A real power cut can still lose the stored calibration (single page; 7 of 60 cuts left the defaults, 14 of 40 in the first campaign): the two-page record is the Owner's decision from D-FW-2026-10-28-12.
- No stall / locked-rotor detection and no thermal limit: the next protections to design before any loaded run (open_gaps).
- DAMPING and the override modes with zero setpoints are a neutral-duty short (1.0-2.4 A at 20-30 rad/s, about 1.1 A at 95 rad/s); the transition test above 72 rad/s and at the torque limit was not run.
- The ADC guard is tested with JADSTP, not with a real ADC fault, and the readiness gate does not look at the stale count (a dead ADC is caught within 4 ticks of entry).
- The 49.7-day uptime and the unexplained encoder poll stop under the first campaign's 2^32 - 12 s jump are still open (the offset-retry deadline found by the audit is fixed).

## 6. What the rig cannot test
Loaded runs, thermal behavior, the exact instant of a power loss (relay), gate-node timing (HW-005), real regen, a real ADC or encoder hardware fault, board 1's motor path, the supply current limit (every entry says it was set by the Owner and not verified).

## 7. State at the end
Master and origin/master identical, tag `campaign-2026-10-29-final`. Both boards flashed with the plain master image (74256 B) and verified with OpenOCD `verify_image` on a halted core (74256 bytes, rc 0). Board 2 config page identical to `docs/bench_data/config_page_backup_board2_2026-10-24.txt` (12 words); board 1 page blank (0xFFFFFFFF), as saved. Board 1 still reads ERROR_ENCODER_FAULT 0x2000 at every cold start (STATUS 0x13, known). All four relays open ("OK all off"). **The bench supply current limit must be returned to 0.3 A and the supply switched off by hand: no software can do it.**
