# Test campaign 2026-10-28/29: report (autonomous, Owner unreachable)

Plan and criteria: `docs/test_campaign_2026-10-28.md`. Records: `docs/decisions/2026-10.md` D-FW-2026-10-28-07 to -13, data under `docs/bench_data/`, one-line items appended to the library `fw_inbox.md`. Engineer: Claude Code (Sonnet 5.5). Every confidence figure is in the D-FW entry it belongs to.

## 1. Bugs found and fixed

| Bug | Evidence | Fix (commit) | Neighbour regression |
|---|---|---|---|
| One failed AS5600 I2C poll at speed dropped the commutation projection (tracker and slope cleared): 5.6 to 7.5 A at 40 rad/s, 7.5 to 11.3 A and an overcurrent trip to IDLE (0x100) at 70 rad/s, 48 of 48 trials, on the old and the merged code (D-FW-2026-10-28-08) | forced-failure hook, 10 kHz ring: iq target 0.28 A, measured iq 5.6 A, sample age 12 ticks | keep the tracked state over a failed poll, keep the velocity over a restart without slope up to 20 ms (`edb5a26`, merged `1184398`, tag `known-good-pre-failpoll-fix`) | 48 of 48 forced failures under 1 A, encoder pauses 4/6/9 ms at 70 rad/s 0.56 to 1.59 A, velocity holds as before, 10 min soak equal to the first 10 min of the merged-master soak |
| A power cut in the config store window boots on the defaults silently (D-FW-2026-10-28-12) | 40 cuts, 14 left the page erased, 0 torn records accepted | **diagnostic only**: read-only SDO 0x24C config-defaulted flag (`76d6847`, merged `de6c0ee`, tag `known-good-pre-config-diag`) | erased page: flag 1, closed loop refused 0x8000; valid page: flag 0 |

The commutation-angle tracker (merged by the Owner before the campaign, `6b198f5`) was kept: post-merge soak 32 min per image, 0 events over 3 A in 1094 actions against 91 in 1180 on the old code (D-FW-2026-10-28-07).

## 2. Tests

Pass: soak of the tracker (S1 to S5; **S6 failed on both images**: the 50 us limit was taken from a hook-free figure, the hook build gives 56 us on both; recorded as a mis-specified criterion), host silence while spinning in torque and current mode (-09), FUNC_FLASH while spinning (-10), 40 cold starts (-13).
Fail then pass after the fix: forced I2C poll failures (-08).
Pass with a finding: power cut during a store (-12; no torn record accepted, silent defaults boot, reporting added).
Inconclusive: tick wrap (-11): correct after the wrap, crossing while energized not shown because the forward-jump emulation stops the encoder poll (cause not found).

## 3. Dropped
T-12 board 1 power-cycled while board 2 is energized (standing rule), T-14 stack high-water (no fill pattern in the image), T-16 magnet-missing entry (board 1 motor status unknown), power interruptions under 3 s (relay sketch minimum off time), MODE_CURRENT CAN target path (design decision), flood/malformed frames (done in D-FW-2026-10-09-19 and -24-06). Reasons in D-FW-2026-10-28-13 and the campaign doc section 3.

## 4. Commits for the Owner's review
- `76d6847` **FAULT-POLICY (reporting only)**: SDO 0x24C. No mode, limit or trip behavior changed; it only exposes whether the config defaults are in use. Review whether a latched error bit should follow.
- `edb5a26` control-path change (not fault policy): commutation projection over a failed poll. Reviewed against the existing coast-on-stale (3 ms) and the 10 ms encoder trip, which are untouched.
- Records-only commits: `0d29832`, `3d51c8f`, `40035b0` and the closeout commit.

## 5. Residual risks
- A power cut inside the ~22 ms store window loses the stored calibration (14 of 40 deliberately aimed cuts). A two-page ping-pong record would keep the old record; needs a second flash page and a struct change: Owner decision.
- The failed-poll fix was tested with forced failures of 1 to 3 polls; outages over 3 ms (coast and trip) rely on the older tests; the I2C stuck-bus matrix was not re-run on the final image.
- Tick wrap while energized is not demonstrated; the unexplained poll stop after the forward jump should be looked at by whoever repeats this with a real long soak.
- Rare 3+ A peaks after encoder gaps: not seen in 163 gap steps with the tracker; the tail rate is still not resolved below about 1 in 160.
- Watchdog in current mode only tested at 12 to 20 rad/s.

## 6. What the rig cannot test
Loaded runs, thermal behavior, the exact instant of a power loss, gate-node timing (HW-005), a back-EMF regen (OV cut), brief supply dips under 3 s, a real 49.7-day uptime, board 1's motor path, supply current limit (not readable by software; every entry says it was set by the Owner and not verified).

## 7. State at the end
Both boards flashed with the plain master image (73664 B, md5 of the objcopy binary 2dbf74efdae68b5a7573e1f1cd442a52) and verified with OpenOCD `verify_image` on a halted core (73664 bytes, rc 0). Board 2 config page identical to `docs/bench_data/config_page_backup_board2_2026-10-24.txt` (12 words). Board 1 config page empty (0xFFFFFFFF), identical to its saved copy. Relays opened at the end of the session. **The bench supply current limit must be returned to 0.3 A and the supply switched off by hand: no software can do it.**
