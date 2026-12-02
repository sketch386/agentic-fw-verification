# Session A and B checklist (approved with edits by the Chief Engineer, D-KB-2026-11-02-11)

Source: `docs/run_sheet_owner_session_2026-11-01.md` in the custom-motor-controller-fw repo (sections "Session A checklist: rotor uncoupled" and "Session B additions"), D-FW-2026-11-01-38 and -39. Written 2026-11-02 by Claude Code for the CKE to file into the library Owner sheet. Edited by the Chief Engineer 2026-11-02 (D-KB-2026-11-02-11). Steps 1-4 and 9-12 began as Claude Code's draft from the Chief Engineer's session order (D-KB-2026-11-02-04 and -09); the Owner and the Chief Engineer edit them. Nothing here has been run on the bench.

Scope (Owner decision 2026-11-02, D-KB-2026-11-02-13): no thermal testing, no thermocouples or IR checks, no witness marks across clamp and fixture, no labelled stop ends; the Owner touch check (motor can and printed motor bracket) at each pause, the slip checks (0.10 A reference hold, photos with a ruler, six adapter screws by fingertip with power off) and the time budgets in the stop plan apply. Session B may run before Session A.

Standing conditions for both sessions: nothing clamped, no loaded runs, nothing at the stop; supply 22 V, 1 A limit; bus: stop and review at 25.6 V, no further step at 26.0 V, never above 28.5 V; phase current: the 3 A bench abort applies to Session A free-rotor runs only, in Session B the limits and trips of the step table govern (L 0.5 A gives a 1.0 A trip); Owner at the bench with a hand on the supply; board 2 only. Every power cycle resets the SWD current limit to 5 A and restarts the position count, so every hand map is void after a cycle.

**Emergency override:** on smoke, smell, a crack, tick or grinding, a runaway or unexpected motion, or repeated aborts, cut the supply at once with your hand. The shutdown order below does not apply; do not wait for SAFE TO POWER DOWN. Afterward do not re-power, tell Claude Code, and inspect.
**Safety:** eye protection on; long hair, sleeves and wires clear of the shaft and coupling; hands clear of the flange and tab whenever the board is powered; anyone at the bench is told this; you may say stop at any time.

## Shutdown order (applies to the end of every session)
1. Claude Code stops every script and logger and confirms that no flash store or load is running and the board is quiescent (mode IDLE or DISABLED, no command stream).
2. Claude Code prints `SAFE TO POWER DOWN`.
3. Only after Claude Code has printed `SAFE TO POWER DOWN`, lower the supply current limit to 0.3 A and switch the output off by hand.
4. If `SAFE TO POWER DOWN` has not been printed: wait and ask. Do not cut power mid-store (a power cut inside the ~22 ms config store window left the page erased in 14 of 40 cuts, D-FW-2026-10-28-12).

## Session A: rotor uncoupled (Owner at the bench, hand on the supply)
Before taking anything apart
1. Photograph the whole assembly from two sides and close up the coupling between the motor/rotor and the gearbox input (and the output tab against the stop, with the fixture).
2. Paint-pen clocking marks across every joint that will be opened (for reassembly alignment only): rotor-side coupling to gearbox input, gearbox housing to actuator body, gearbox ring to housing. Let the paint dry. Photograph the marks. No witness marks across the clamp and fixture (Owner decision 2026-11-02).
3. Note the print material and infill if known; photograph. Stop ends are named low end and high end from the hand map; no CW / CCW labels.
4. Shut the board down in the order above and open the relays before removing the coupling. Do not open the gearbox internals (discs, ring pins); open only the joints marked in step 2. If the motor cannot be separated from the gearbox input without opening the cycloid, stop and ask.

Uncoupled session (rotor free; Claude Code runs OB-26 and OB-28, then Owner scope work)
5. Board 2 powered, `sdo_read.py` clean. OB-26 and OB-28 use limit 0.5 A by SWD, SDO 0x254 = 1.000 A. -10 at 20 rad/s and -09 at 30, 40, 50 rad/s use limit 0.8 A, SDO 0x254 reads 1.200 A (trip max(1.0 A floor, 1.5 x 0.8)); the rotor does not start at 0.5 A (D-FW-2026-10-30-17). Speeds above 80 rad/s are not run.
6. OB-26 and OB-28 (Claude Code), then -10 gate nodes, then the -09 bus captures at 30, 40, 50 rad/s (no IR check: no thermal testing). Probes: high-side gate nodes only with the isolated or HV differential probe (100 MHz or more, +-30 V differential, 100 V common mode), never a ground-referenced probe on a switch node. Scope the bus peak single-shot, 30 rad/s first; stop the step-up at 26.0 V; relay cut only with Claude Code ready.

After the session, before reassembly
7. Shutdown order above (limit to 0.3 A and off by hand only after `SAFE TO POWER DOWN`).
8. Power-cycle note: any end map made earlier is void.

Restore checks after reassembly
9. Realign every clocking mark (paint lines continuous across each joint); compare with the photographs from step 2. Fasteners present and tightened as before; coupling seated.
10. With power OFF, rotate the output by hand through the travel: smooth, no new play or roughness against the photographs and your earlier feel, the tab reaches both stops, no cracks or whitening at the tab root, pin holes and brass inserts; press the clamp, fixture and tab by hand and check the clamp bolts: nothing moved.
11. Photograph the reassembled unit.
12. Claude Code (not the Owner) runs the one power-on check with the output at mid-travel and hands off: `sdo_read.py` mode 0, error 0, SDO 0x24C = 0; log nothing else. Then apply the shutdown order. Run nothing until Session B. The reassembly and this power cycle void every earlier map and breakaway result.

## Session B additions: coupled actuator (held until the Chief Engineer releases each part)
Order: fresh hand map -> breakaway pulse ladder -> limit back (no power cycle) -> -00 rungs. No second hand map (D-KB-2026-11-02-11).
- Hand map (board DISABLED; push to each end slowly with light force, no impact, hold 2 s, then stop pushing; keep thermocouple wires clear of the tab path; leave the output at rest in the middle and do not touch it afterwards). The ladder refuses to start without this map: usable, ended at rest, same power session, start within 5 deg output of the mid-point and at least 25 deg output from either extreme.
- Ladder (`ladder.py`, gate `release_ladder.txt`; Owner places the output by hand at mid-travel and steps away): 30 ms pulses at 0.35 / 0.50 / 0.65 A with live limits 0.5 / 0.75 / 1.0 A (SDO 0x254 must read 1.000 / 1.125 / 1.500 A before each rung), both directions alternating, at least 2 per direction. Motion = angle 100 ms after the pulse minus before, 0.1 deg output (17 counts) in the pulse direction, evaluated on the second and later pulses of a same-direction series. Stops: a single pulse above 1.0 deg output, net drift above 3 deg, any error, 0x254 mismatch, `stop.flag`. If 0.65 A shows no motion it stops and the Chief Engineer decides.
- After the ladder: `setlimit.cfg.tmpl -Arg 50` (limit back to 0.5 A, no power cycle). No second hand map: the position count is continuous within one power session. The -00 start check (OB-36) replaces "within 0.57 deg of the map's last position": (a) same power session as the map (no reboot, no 0x40, SDO 0x254 and limit as expected); (b) live angle within 5 deg output of the map mid-point and at least 25 deg from either extreme; (c) live angle minus (map rest angle plus the ladder's logged net displacement) within 2 deg output (about 340 counts). Fail on (a) or (b); on (c) refuse and ask the Owner whether the output was touched. A second hand map only after a reboot, a 0x40 error, or a failure of (a) or (b).
- -00 rungs (`freetravel.py --rung a|b|c`, gate `release_T00.txt`; rung c also `release_rung_c.txt`, i.e. -10 passed): a L 0.5 A / mean level 0.35 A / 0x254 1.000 A, b 0.75 / 0.50 / 1.125 A, c 1.0 / 0.65 / 1.500 A; peak ramp 1.0 rad/s (cap 1.5); instant iq guard on 8 consecutive logger rows (about 26 ms). An abort without motion (under 17 counts = 0.1 deg output) is a result; the Chief Engineer decides the next rung.
- After any 0x40 error or reboot: the board needs a power cycle and a fresh hand map; map void, no restart without the Owner and a CE entry.
- Shutdown: the order at the top of this file.
