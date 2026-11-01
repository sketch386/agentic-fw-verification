# Run sheet: Owner scope session A (-10 gate nodes, -09 bus peaks) and the -11 / -12 clamped runs

2026-11-01, D-FW-2026-11-01-17 and -18 (OB-08, OB-09). Image: plain master `5831c44` (sha256 of the 76096 B bin `d1274278e64f6266b5844a466e942258903b67056e5ffe80aa1bd14e9bd48408`), board 2, FET STL220N6F7 (Owner 2026-11-01), supply 22 V, current limit 1 A, board 1 OFF, nothing clamped in session A. Stop rules and limits are the Chief Engineer's (D-KB-2026-11-01-03, -05); this sheet adds no limit.

## Setup (once, from `tools/bench`)
```bash
bash mkplain.sh                                   # plain image -> $BENCH_WORK/plain/build/...elf (hash printed above)
bash flash.sh "$BENCH_WORK/plain/build/custom-motor-controller-fw.elf" board2
powershell -NoProfile -File relay/relay.ps1 timeout 600000   # re-arm before every run: the relay board opens relays 1 and 2 after 600 s
```
Every `run_tcl.ps1` call takes `-Elf <that elf>`: without it the symbol addresses come from the hook build and the templates abort with "symbol map does not match" (a wrong map writes into the wrong RAM). Read the supply display: 22.0 V, limit 1 A. Python from `tools/bench/host`.

## Session A, step 1: -10 gate nodes (D-KB-2026-11-01-03 limits)
Probes: high side isolated or HV differential (100 MHz or more, +-30 V differential, 100 V common mode, CMRR 60 dB at 100 MHz), gate pin to switch node after the 33 ohm; low side 10x passive, spring ground. Scope 1 GS/s or more, record 50 us or more with 20 us pre-trigger, single shot. Channels: CH1 phase A high-side Vgs, CH2 phase A low-side Vgs, CH3/CH4 phase B the same (repeat for C).
Trigger: falling edge of the phase A high-side Vgs through 2 V (the first switching edge after the event). The DAMPING dip is on the low side: trigger on the falling edge of the phase A low-side Vgs through 2 V if the high side does not toggle.

| capture | command (CAN side; you arm the scope, then press Enter) | repeats |
|---|---|---|
| dead time in normal PWM, at rest | `python s10_s09_session.py damp rest request --n 1` (capture the PWM before pressing Enter, the event is after it) | 1 per phase |
| DAMPING entry by mode request, at rest | `python s10_s09_session.py damp rest request --n 5` | 5 |
| DAMPING entry by host silence, at rest | `python s10_s09_session.py damp rest silence --n 5` (1.6 s of silence, the 1 s watchdog fires) | 5 |
| at 20 rad/s: first `powershell -NoProfile -File run_tcl.ps1 setlimit.cfg.tmpl -Arg 80 -Elf <elf>` (0.8 A), afterwards `-Arg 500` | `python s10_s09_session.py damp spin request --n 5` and `... damp spin silence --n 5` | 5 + 5 |

Pass (approved): dead time 0.85 to 1.15 us (50 % to 50 % of the gate swing); no half-bridge overlap (both Vgs above 2 V) ever; minimum Vth-to-Vth gap 0.3 us; DAMPING low-side dip at most 13.5 us; no high-side gate above 2 V Vgs ever. **Abort -10 on the first overlap.** Each event is logged in `s1009_damp_*.csv` with the epoch_ms and the mode read back (2 = DAMPING; after a silence the error word reads 0x40, which is expected).

## Session A, step 2: -09 bus peak at the cut (30, then 40, then 50 rad/s, 3 trials each)
Scope at the board bus terminals (not the ADC, which is uncertain by about 0.45 V), single shot, trigger falling edge through 21 V, pre-trigger 20 %, record 1 s, 1 MS/s or better; read the maximum after the cut. Command: `python s10_s09_session.py cut --speed all --n 3` (or `--speed 30`, then 40, then 50). The script spins up, holds 1.5 s, asks you to arm, opens relay 2, powers up after 3.5 s, checks the boot (mode, error, defaults flag, config record unchanged) and asks for the scope peak (V).
Rules built into the script: stop and review at 25.6 V or more; no step-up at 26.0 V or more; never above 28.5 V; 30 to 40 rad/s only if the 30 rad/s worst peak is below 24.6 V, 40 to 50 only if the 40 rad/s worst peak is at or below 24.6 V (worst of 3). **72 rad/s is not run** (needs -10 passed and the 50 rad/s worst peak at or below 24.0 V). Results: `s1009_cut_*.csv`.

## Session A, step 3: -03 touch check
After a 30 s CAN short (`powershell -NoProfile -File relay/relay.ps1 short 30000`), IR reading of the TCAN330 top right after release, ambient recorded. Stop if the case top reads above 60 C or more than 20 C over ambient. The 60 s step is not run (the relay sketch limit is 30 s).

## -11 clamped soak (only after the Chief Engineer's dated release; Owner at the bench, single 10 min run, not unattended)
Prepare, do not power: fixture, clamp, winding thermocouple with a logger that writes a CSV (last numeric field = deg C). Supply 22 V, limit at or below 1 A, constant-current mode. All commands from `tools/bench/host`; `$E` = the plain elf.
1. Limit 0.5 A: `powershell -NoProfile -File ../run_tcl.ps1 setlimit.cfg.tmpl -Arg 50 -Elf $E` (prints `SOAK LIM,set=0.500,...,s_cc_i_limit=0.500`; the setting lasts until a reset or power cycle). The firmware has no host path for the limit, so this SWD write is part of the sequence.
2. Step 0, rotor clamped, zero demand, 60 s, once in VELOCITY and once in CURRENT: start the logger first (`powershell -NoProfile -File ../run_tcl.ps1 runlog.cfg.tmpl -Arg 66 -Elf $E > step0_vel.out`), then within 6 s `python run1112.py step0 velocity --secs 60` (and `current`). Judge: `python analyze_run.py step0 step0_vel.out --mode velocity` (writes `step0_result.json`). Pass: peak at most 2 counts (1.395 rad/s) and no 3-count sample (2.09 rad/s or more); the RMS, the 2-count samples and the mode are printed. The count rests on the rotor position (dry runs on a free rotor: 98 % zero counts at one rest position, 27 to 31 % one-count at another), so clamp first, then measure.
3. Hold 0.35 A (70 % of the 0.5 A limit): MODE_TORQUE over CAN, PDO_3 host torque 0.4305 Nm (iq = 0.4305 / (15 x 0.082) = 0.350 A, confirmed on the board with the encoder frozen: target 0.3500, measured 0.344 to 0.347 A, no stall count). Put the release entry ID in `release_T11.txt`, start `runlog.cfg.tmpl -Arg 620` with `-Elf $E` redirected to a file, then `python run1112.py hold11 --limit-file hold11_runlog.out --temp-file <thermocouple csv>`. It logs the phase currents, iq, velocity, bus, errors, trip threshold and temperature every 200 ms to `run_hold11_*.csv`. `touch stop.flag` stops it (NMT IDLE). Abort rules in the script: error word, mode change, bus outside 21.5 to 25 V, phase current above 1.2 A on 3 polls, winding 60 C or +20 C over the start. Judge: `python analyze_run.py hold11 run_hold11_*.csv` (10 s window means of iq within 10 % of 0.350 A, no error, temperature rise recorded not judged).

## -12 (held until decided after the -11 temperature data)
`release_T12.txt` must exist. Arm A (demand 0.46 A = 92 % of the limit, TORQUE host 0.5658): `python run1112.py stall12 --arm A --trials 3 --between -1` (waits for you between trials: the winding must be back at its start temperature). Arm B: POSITION hold with the target offset by `--pos-offset 0.2` host rad. Arm C: `--arm C --cycles 3 --cooldown <s from the Chief Engineer>`: after each IDLE trip the host asks for the mode again at once. Pass (proposed): trip at 1.0 to 1.3 s from the demand, mode IDLE, error 0x400000, phase currents after the trip under 0.3 A. If there is no trip, the script opens relay 2 at 2.0 s (the host-side power cut). Align with the SWD log by epoch_ms: `python analyze_run.py rl <runlog out>` prints the stall counter timeline.

## Dry-run results already on file (free rotor, nothing clamped; `docs/bench_data/t2026-11-01-ob08_*`)
Step 0 at zero demand: VELOCITY peak 1.183 rad/s, 2 samples at 2 counts, none at 3; CURRENT peak 0.700, none at 2. Hold and stall scripts at zero demand (`--dry`): logging and timing path run, no trip (none expected), refuse without the release file.
