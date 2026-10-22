# Open Gaps — Custom Motor Controller

> Closed entries moved to `open_gaps_archive.md` on 2026-09-26 (context_budget.md S4). Search either file by ID.

> Tombstones for resolved items (removed after 30 days) are in `open_gaps_tombstones.md` (context_budget.md S4 items 1-2).

## Library-owned items (hardware, procurement, BOM, next-rev parts; cross-references, not copies)

> Paths: `lib:` = `<LIBRARY_ROOT>\04_projects\Custom_Motor_Controller\` (context_budget.md S4 item 6).

> Replaced 2026-09-28 per HumanoidSkillLibrary/02_standards/knowledge_sync.md (D-FW-2026-09-28-01). Library copy is authoritative; these fw copies were byte-identical to it.

- D-KB-2026-09-28-02, D-2026-08-31-06 RESOLVED in library -> lib:open_gaps_archive.md "Procurement pass open items (2026-08-31)"
- D-KB-2026-09-28-02, D-2026-08-31-06, D-2026-08-31-03 RESOLVED in library -> lib:open_gaps_archive.md "Backup BOM pass open items (2026-08-31, update)"
- D-2026-08-31-06 RESOLVED in library -> lib:open_gaps_archive.md "CORRECTED (2026-08-31): AS11P2TLRQ candidate has a pinout mi..."; cites D-2026-08-31-04
- D-2026-08-31-06 RESOLVED in library -> lib:open_gaps_archive.md "UPDATED (2026-08-31): AS11P2TLRQ replacement — NLASB3157MTR2..."; cites D-2026-08-31-05
- D-2026-09-01-03, D-2026-08-31-09 RESOLVED in library -> lib:open_gaps_archive.md "NEW (2026-08-31): Backup BOM extended with 5-board and 10-bo..."; cites D-2026-08-31-07
- D-2026-08-31-09 RESOLVED in library -> lib:open_gaps_archive.md "NEW (2026-08-31): LPS4018-333MRC (L2) replacement candidate ..."; cites D-2026-08-31-08
- D-2026-09-01-03 OPEN in library -> lib:open_gaps.md "UPDATED (2026-09-01): Owner's next-revision plan for obsolet..."

> Added 2026-09-28 (D-FW-2026-09-28-02, Owner ruling A): six more sections replaced; each fw copy was byte-identical to the library original (commit 6a1f76e).

- KGR-20260830-01, KGR-20260830-04 OPEN in library; KGR-20260830-02, KGR-20260830-03 RESOLVED in library (archive); cites D-2026-09-01-03, D-2026-09-01-04 -> lib:open_gaps.md "Formal KGRs (see 00_company/kgrs/)"; authoritative KGR status in 00_company/knowledge_gap_register.md
- Lower-priority items OPEN in library; D-2026-09-01-01 RESOLVED in library (archive) -> lib:open_gaps.md "Lower-priority open items (not filed as full KGRs)"
- No ID; standing note OPEN in library -> lib:open_gaps.md "Relationship to BHL"
- D-2026-09-01-07, D-2026-08-31-05 OPEN in library -> lib:open_gaps.md "NEW (2026-09-01): Firmware port delta — reference Recoil fir..."
- D-2026-09-01-08, D-2026-09-01-07 OPEN in library -> lib:open_gaps.md "UPDATED (2026-09-01): Firmware direction changed to clean-sh..."
- D-2026-09-07-08 OPEN in library (spun off from KGR-20260830-02, RESOLVED) -> lib:open_gaps.md "NEW (2026-09-07): D20 TVS standoff margin now thin (~3.1%), ..."

## NEW (2026-09-05): SPI2/LAN9252 configuration deferred — current phase interfaces over CAN, not EtherCAT
Deferred by Owner: current phase uses CAN (D-2026-09-03-01/05); LAN9252 pins reserved in CubeMX (SPI2 + control GPIOs), no driver planned yet.
Open when LAN9252 work starts: SPI2 /8 (20 MHz) is a CKE placeholder (D-2026-09-05-03; up to 80 MHz if the driver never uses plain READ);
NSSP/NSS/CRC not checked against the LAN9252 datasheet; nothing validated end to end. Blocks nothing in the current CAN phase.
Full text: `open_gaps_archive.md`, same heading + [full text, condensed 2026-09-28].

## OPEN (2026-10-09): live firmware gaps after the bench series (everything else above this line in the old log is closed, see archive and decisions D-FW-2026-10-09-01..20)
- **Bus OV/UV** (library D-KB-2026-10-02-02): IMPLEMENTED (D-FW-2026-10-09-21); board 2 calibrated (gain 0.9842) and OV/UV-warning thresholds checked on a real supply with PWM off (D-FW-2026-10-10-01/-02). Latch, ramp, outputs off, entry refusal and release passed at 20 rad/s on board 2 (D-FW-2026-10-10-04). Open: board 1 gain calibration, the OV regen cut under real regen (needs a sink), and the Owner confirming the engineer's choices (warning 50% limit, 0.2 V hysteresis, 500 ms ramp).
- **Gate-level dead time** (HW-005): scope GHS/GLS before a loaded power-up; BreakState / hardware overcurrent philosophy (STDRIVE101 gives no OC/VDS protection; SW trip D-FW-2026-10-09-12 is the only protection). Owner.
- **Motor current rating** KGR-20260830-01 (library): placeholders 5 A / 0.4 Nm / 7.5 A trip; Owner accepted no-load risk only (library D-KB-2026-10-09-03).
- **Owner fault-policy questions carried over:** SW-008 which error bits block a mode entry; SW-019 `ERROR_POWERSTAGE_ERROR` latching; SW-020/SW-027 rollback vs two-flag; SW-036 latch or full ADC re-init on a persistent ADC failure.
- **CAN:** replies and PDO_2/3 verified only inside the MCU; real-bus and Jetson-side bitrate/host test pending (HW-011/012: Rx counters and a CAN burst host build exist, D-FW-2026-10-10-07; loopback and the two-node bus run passed, D-FW-2026-10-10-08; the flash-store stall drops about 20 ms of frames); no writable SDO parameter yet (which, in which modes); SYNC_EMCY echo ID (`can_dispatch.c`); CAN_TERM boot default; EtherCAT deferred (above).
- **Velocity setpoint limit:** set to 100 rad/s rotor side by the Owner (D-FW-2026-10-09-33), the measured clean ceiling (D-FW-2026-10-09-32); still open: whether the host interface is rotor side or output side (15:1), and a long-duration run at the limit.
- **Interface:** rotor-side vs output-side (15:1) units (Owner); load inertia (library KGR-20260910-01).
- **Improvement, not started:** per-position torque-ripple compensation for the 0.3 to 5 rad/s speed ripple (D-FW-2026-10-09-08); position-mode absolute targets far from zero lose float resolution (not an issue for a joint).
- **Board 1:** U4 rework pending (library); Owner 2026-10-16: inspected, good for tests; race host image until all tests done, then plain. Peak-current criteria use the 3-tick rule (lib D-KB-2026-10-16-02).
- **Absolute joint position (blocks the range-of-motion lock, found 2026-10-09 review):** position_measured is the rotor angle unwrapped from the boot value, so after any power cycle or watchdog reset the zero moves by a multiple of one rotor revolution (24 deg of output at 15:1). Stored position limits or a stored zero are meaningless across a boot. Options: home on a hard stop at each boot (current-limited slow move, then zero = stop + known offset), an absolute encoder on the output side, or a stored multi-turn count (not reliable if the joint moves while unpowered). Needs the Owner's decision before limits are made host-settable and persisted.
- **Motor thermal protection (found 2026-10-09 review):** nothing limits sustained current. Holding a pose against gravity or pushing into a hard stop in position mode runs at the 5 A limit indefinitely (about 8 W in the windings at the measured 0.2285 ohm, no airflow in a gearbox). Needs the continuous rating and thermal time constant (KGR-20260830-01) for an I2t limit; whether the board has any temperature sensing (NTC on the motor or board) is not recorded in this repo: check the netlist, it would make a measured limit possible.
- **Watchdog counter phase at closed-loop entry (D-FW-2026-10-10-05):** TIM2 is reset only by PDO_1/2/3 and heartbeat frames and free-runs while idle, so a mode request followed by a pause of up to 1 s before the first PDO can drop to DAMPING (0x40). Streaming hosts are unaffected; a kick at entry would fix it (fault-handling change, Owner review).
- **Host-settable limits not wired:** torque/velocity/position limits, position offset and gains exist only as compiled values; BHL parameter IDs 0x030 to 0x040 exist in the wire table but no SDO write path (only the bus gain is writable). Needed for the range-of-motion lock, together with persistence in the config store (new struct version) and a rule that they cannot change while energized.
- **Backlog, Owner 2026-10-21 (firmware testing phase, goal: find and fix bugs, D-FW-2026-10-21-02):** (1) **RX-fault reason code and count over SDO**: DONE 2026-10-21, D-FW-2026-10-21-04 (SDO 0x240/0x244/0x248, 17/17 bench cases; reasons 13 and 14 only code-read); original plan: one error bit, ERROR_CAN_RX_FAULT, covers about 19 causes; add a reason enum per setting site (13 in `can_dispatch.c`, 5 in `main.c`), keep the last reason and a count, expose them read-only over SDO (next free IDs after 0x23C), clear them with the Rx-stats reset. Test: inject each fault type with the bench host (short NMT/SDO, unknown or read-only parameter, bad PDO size or NaN, bad FUNC_FLASH argument, unknown function, rejected bus-gain/gear/termination write, non-Standard frame) and check reason and count. The bench trace hook (`hookpatch.py`, can_dispatch.c) is the prototype. (2) Candidates still open above: the watchdog counter phase at closed-loop entry, the DAMPING-entry output release window (HW-005), a code review of the HW-003 calibration checks (ML flag left over from an earlier poll), and the stale `wip/encoder-gap-coast` reference below (no such branch exists locally or on origin).
- **BUG found 2026-10-21, fixed on branch `fix-i2c-recovery` (D-FW-2026-10-21-06):** `AS5600_recoverBus()` stopped clocking at the first SDA-high sample (mid-byte), so a slave cut off by a reset kept holding SDA through the STOP and the bus never recovered; fix = clock a full byte plus the NACK slot, then STOP; old code fails 4 of 6 valid emulated positions, the fix passes all (resume and reset modes). Merge into master awaits the Owner; a recovery counter and last result over SDO is still offered.
- **Watchdog phase at closed-loop entry:** fixed on branch `wdt-phase-at-entry` (first window 998 to 1004 ms instead of 72 to 999 ms, 16 trials each on board 2, D-FW-2026-10-21-05); merge into master awaits the Owner (fault-handling change).
- **Encoder sample gaps (D-FW-2026-10-09-36):** gaps of 2 ms or more at speed drew 5 to 11 A before the coast-on-stale fix (branch wip/encoder-gap-coast, not yet bench verified).
