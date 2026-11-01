# Bench tooling (D-FW-2026-10-09 test series)

Host-emulator tests: an OpenOCD/Tcl script over SWD acts as the CAN host by injecting frames into the real
dispatcher (`t_tx_*` hook), so the shipped control logic runs unchanged. Needs board powered, STLINK-V3SET connected.
The hooks are added to a COPY of the firmware in `$BENCH_WORK`; the repo and the shipped image never contain them.

## Two probes (2026-10-28)
Two ST-LINKs are connected, one per board: `tools/bench/probes.cfg` maps `board1` / `board2` to their serial numbers (default `board2`). `flash.sh [elf] [board]`, `run_tcl.ps1 ... -Board board1|board2|<serial>` and `i2c_stuck_matrix.ps1 -Board ...` choose the probe by serial number; an unknown name is an error. `BENCH_BOARD=board1` sets the default for `flash.sh` in a shell.

## Cold-start soak through the relay board
`powershell -NoProfile -File tools/bench/coldstart.ps1 -Board board2 -Cycles 5 -OffMs 5000 [-Out file.csv]` power-cycles the board with the relays, waits, reads its state with `host_coldstate` over its own probe and writes one CSV row per cycle. It refuses to cycle a board while the other one is energized (shared supply; `-Force` overrides). Leaves the relay failsafe at 10 minutes. Details and wiring: `tools/bench/relay/README.md`.

## Use (Git Bash; PowerShell for step 3)
1. `bash tools/bench/mkhook.sh` : copy Core, patch (`hookpatch.py`), configure on first use, build `$BENCH_WORK/build/*.elf`.
2. `bash tools/bench/flash.sh` : flash that elf (connect under reset, verify). `flash.sh <elf>` flashes any other elf,
   e.g. the plain repo build to restore the shipped image.
3. `powershell -NoProfile -File tools/bench/run_tcl.ps1 <template> [-Arg <seconds>]` : fills `@SYM:name@` from the elf's
   symbols and runs the template. Output lines start with `SOAK`.
Tool paths come from `env.sh` (CubeIDE 2.2.0 plugin dir; override `CUBEIDE_PLUGINS`, `BENCH_WORK`, `BENCH_REPO`).
Foreground tool calls time out at 2 minutes in the agent shell: run long soaks in the background.

## Templates (`templates/`)
| template | arg | what it does |
|---|---|---|
| host_pos | secs | random position targets, silence -> watchdog, recovery |
| host_step | 0 | position steps (list in the file), overshoot / settling / peak current |
| host_tq, host_tq2 | 0 | torque mode with no load: speed limiter (tq2 logs the hold) |
| host_encgap | 0 | encoder poll paused 2..14 ms at 50 and 90 rad/s: mode kept, peak current |
| host_psweep | 0 | pause length 1..9 ms x10 at +-95 rad/s, worst/mean peak current |
| host_gaps | secs | natural encoder sample-gap histogram under CAN load and reversals |
| host_soak100, host_both | secs | +-95 rad/s reversals + random 1..8 ms pauses (rev = no pauses, pause = no reversals) |
| host_cap2 | 0 | 10 kHz capture around the largest current spike (needs `t_cap*`), prints 128 ticks |
| host_partc | secs | 20 rad/s velocity run while the supply is lowered by hand (bus UV warning, latch, ramp, refusal, release); logs ~100 ms rows, aborts on 5 A / 25.4 V / abort.flag |
| host_gear | 0 | host units (D-FW-2026-10-10-05): SDO 0x01C writes (invalid rejected), store, reset, then velocity/position/torque scaling at gear 15 and -15 |
| host_gear_neg, host_gear_rej | 0 | rerun of the negative ratio velocity with a PDO kick before entry; RX-fault flag on a rejected gear write |
| host_term | 0 | CAN termination flag (D-FW-2026-10-10-06): SDO 0x208 writes (invalid rejected), PC14 level, store, reset persistence |
| host_rxstats | secs | read-only: Rx counters and the burst host's sent/done counters after each burst (use -Elf with the burst host build) |
| host_twonode | secs | target side of a two-controller burst test: termination on (RAM), counters cleared, printed after each burst (use -Elf of the shipped build) |
| host_flashstall | secs | same without the termination write (a store would persist it); for the flash-stall host image |
| host_race | trials per gap | target side of the HW-012 race test (D-FW-2026-10-10-09/-11): board 1 runs the `CAN_RACE_HOST` image (`-DCAN_RACE_MODE_FIRST=1` sends the mode request before the store); reads store/mode counters per trial, prints CSV rows with a verdict on the 3-tick peak (`t_ipk3`), aborts on 3 A (3 ticks) / 19.8 V / 25.4 V / dead board. Start it first, then power board 1 (first trial 60 s later). Needs the hook build (`mkhook.sh` patches the counters in) |
| host_wdtphase, host_wdtphase_long | trials | energized watchdog phase at closed-loop entry (D-FW-2026-10-21-05, -10-24-02, -10-24-04): first window after a mode request with no host traffic, should be 998..1004 ms; `_long` adds polls per trial (poll period about 1 ms measured, not 5 ms). Board DISABLED or IDLE and running, 22 V, no reset (hook build) |
| host_encfault_trip | repeats | encoder-fault evidence after the energized trip (D-FW-2026-10-24-08): encoder polls cut for 30 ms at velocity 0, the 0x2000 bit must stay for 3 s in IDLE and clear at the next closed-loop entry (hook build) |
| host_encfault_force | repeats | `t_enc_force_policy` = 2 forces the idle-clear policy input only: set and clear in DISABLED and IDLE, latched when energized (D-FW-2026-10-24-09, hook build) |
| host_busoff_inject, host_busoff_watch | secs | CAN bus-off (D-FW-2026-10-24-11): with CANH shorted to CANL by hand, injects 40 SDO reads and samples PSR/ECR/INIT and `t_busoff_cnt`; the watch template observes the recovery after the short is removed (hook build; no motor current; abort.flag stops it) |
| host_rxfix_energized | max wait s | Rx FIFO fix while energized (D-FW-2026-10-24-13): velocity 0 with SWD heartbeats, board 1 burst host; per burst normal / Rx read forced to fail / Rx interrupt off / normal, control-interrupt time (`t_isr_*`) per window (hook build; abort.flag) |
| host_tickjitter | max wait s | control tick START jitter (D-FW-2026-10-24-14): interval between tick entries (`t_tk_*`, nominal 94.1 us = 16000 cycles, not 100 us), quiet baseline then traffic / Rx read fail / Rx interrupt off / traffic; start it with board 1 powered off, power board 1 on when the baseline row is printed (hook build; abort.flag) |
| host_hbflush | max wait s | real CAN heartbeats across an Rx flush (D-FW-2026-10-24-15): board 1 `CAN_SDO_HB_MS=100` image, no SWD heartbeats; flush 0.5 s, interrupt off 3 s, flush 1.6 s (watchdog), re-entry (hook build; abort.flag) |
| host_rxfix_modes | max wait s | Rx FIFO fix in position / velocity 20 rad/s / torque / current under unlimited bursts, per mode normal / read fail / interrupt off, with tick and interrupt statistics (D-FW-2026-10-24-16; torque and current at host 0.2 did not spin the rotor; hook build; the energized part is wrapped in catch) |
| host_busoff_relay | secs | CAN bus-off with the relay-3 short (D-FW-2026-10-28-02): started by `busoff_relay.ps1 -Phase A/B/C`, which raises short.flag around each relay pulse (the script injects SDO reads while it exists); `energize.flag` = energized velocity 0 kept alive by real heartbeats (board 1 `CAN_SDO_HB_MS` image); rows carry epoch ms; wrapped output lines must be re-joined (hook build) |
| host_sdotbl | 0 | read-only: the SDO host's (board 1) reply table and counters over its probe (`-Board board1 -Elf <host elf>`) |
| host_heavy, host_stop_heavy, host_heavy_counts | secs | heavy frames in the Rx drain (D-FW-2026-10-28-03): `heavy_run.ps1 [-Energize]` observes board 2 (hook build with the handler-time hook `t_hd_*`, `t_dr_*`, `t_wd_n`, `t_fs_*`) while board 1 runs the `-DCAN_SDO_HEAVY=ON` host image (`CAN_SDO_HEAVY_MODE` 0 = SDO writes + FUNC_FLASH + NMT toggling + PDO_2, 1 = steady energized; `CAN_SDO_HEAVY_DELAY_MS`); windows interrupt on / off / on / off; the driver stops board 1's cycle and puts board 2 in IDLE/DISABLED; set `t_tk_nom` to 16000 (the template does) |
| host_spin | 0 | torque and current modes with the rotor spinning (D-FW-2026-10-28-04): torque through injected PDO_3 (host units, rotor = host / 15), current by writing `s_cc.i_q_target` (+44) over SWD (no CAN path), traces of v, iq, torque and the 3-tick peak; aborts on ipk3 3 A, 125 rad/s, bus out of 21.5..25 V; torque steps stop at 85 rad/s (below the 100 rad/s limiter), current steps cut at 60 rad/s (hook build, needs `s_cc`/`s_pc` offsets: 36/44 and 64/68/80) |
| host_speedcap | 0 | phase current at speed (D-FW-2026-10-28-05): torque mode host 0.6 with the capture ring armed at phase-current thresholds 0.9 / 1.4 / 2.0 A (twice), dumps the 128-tick ring per threshold (`SOAK CAP,tag,tick,ia,ib,ic,iq,id,vq,vd,coast,theta_e,vel,iq_t,valid,mech,sample,tick,vbus`), stops at 90 rad/s, aborts on ipk3 3 A (hook build) |
| host_lowvel | 0 | velocity holds at 5/10/20/40/70 rad/s rotor (host x 15), both directions, 2 s each: speed mean/std, iq mean/std, id std, 3-tick peak (D-FW-2026-10-28-06; hook build, aborts on ipk3 3 A) |
| host_reverse | 0 | 9 velocity reversals per step at +-20/40/70 rad/s without waiting for rest, worst 3-tick peak, mode kept (D-FW-2026-10-28-06; hook build) |
| host_spin_lim | 0 | host_spin without the 85 rad/s cap, torque steps only: the speed limiter engages at 100 rad/s (aborts on ipk3 3 A) |
| host_encgap2, host_encgap3 | 0 | encoder poll pauses (t_enc_pause_req) in host units: 2 speeds x 0/2/4/6/9 ms, or 18 trials of 4/6/9 ms at 70 rad/s, 3-tick peak per trial (replaces host_encgap, which predates the gear ratio) |
| host_gapcap, host_gapcap2 | 0 | capture ring around an encoder gap at 70 rad/s (threshold 1.1 / 1.8 A), dumps the ring when frozen |
| host_soak2 | 0 | scripted soak (fixed-seed profile: velocity steps, torque runs, position moves, mode bursts, encoder pauses), histograms per category, speed std at low targets; driven by tools/bench/soak_run.ps1 (D-FW-2026-10-28-07; hook build, aborts on ipk3 3 A, counts over3) |
| host_i2cfail | 0 | forced RAW_ANGLE poll failures (t_enc_fail_n 1/2/3) at 40 and 70 rad/s rotor, 8 trials each, 3-tick peak, speed, error, mode (D-FW-2026-10-28-08; hook build with the as5600.c hook) |
| host_failcap | 0 | capture ring (1.8 A trigger) around a forced poll failure at 40 rad/s (D-FW-2026-10-28-08; hook build) |
| host_wdgspin | 0 | host silence while the rotor spins in torque (host +-0.6/0.3) and current mode (SWD iq), mode change time, error, braking peak; needs board 1 OFF (relay 1) so no real heartbeats arrive (D-FW-2026-10-28-09) |
| host_flashspin | 0 | FUNC_FLASH store (1) and load (2) while spinning in velocity mode at 20/70 rad/s, then in IDLE: error, page words, tick rate (D-FW-2026-10-28-10) |
| host_tickwrap, host_twdiag/2/3, host_twpc, host_twi2c | 0 | tick wrap checks on an image built with HOOK_TICK_OFF=4294954995 (hookpatch.py): hold/entry/watchdog after the wrap, diagnostics of the encoder poll after the forward jump (D-FW-2026-10-28-11) |
| host_cutcheck, t09_powercut.ps1 | 0 | power cut of board 2 around a FUNC_FLASH store: the PowerShell driver (OpenOCD tcl port + relay serial) stages gear 7 and the store, cuts relay 2 at a signed delay, re-powers, host_cutcheck reads the boot state and page and stores gear 15 again (WARNING: that restore writes the RAM config, which is the defaults after an erased-page boot; restore the page from the saved copy afterwards) (D-FW-2026-10-28-12) |
| host_cfgdiag | 0 | config source flag (SDO 0x24C) and closed-loop request, normal page (-Arg 0) or after erasing the page (-Arg 1) (D-FW-2026-10-28-12) |
| host_safe_idle | 0 | emergency: NMT IDLE then DISABLED over SWD and termination off, use after an aborted energized script |
| host_coldstate | 0 | read-only board state, one SOAK STATE row (mode, error words, RX fault, encoder, bus voltage, termination, config word); used by coldstart.ps1 |
| host_entry | max entries | repeated IDLE to velocity-0 entries from an SWD-injected host with the 10 kHz capture ring armed; dumps 128 ticks for 2 normal and up to 2 entries over 1.2 A (hook build) |
| host_noise | repeats | alternates 5 s IDLE and 5 s energized (velocity 0) and prints the raw peak phase current of each window (hook build) |

## Host images for the FIRST controller (CMake options, motor disconnected, flash only to board 1)
`-DCAN_BURST_HOST=ON` (PDO_4 bursts, D-FW-2026-10-10-07), `-DCAN_RACE_HOST=ON` (flash-store/mode race, -10-10-09), `-DCAN_SDO_HOST=ON` (D-FW-2026-10-24-05/-06): sends SDO reads of 0x100, 0x240, 0x244, 0x248, 0x01C, 0x208 one at a time and records the replies in `g_sdo_tbl` (count, last value, latency), one outstanding request, no writes, no FUNC_FLASH. `CAN_SDO_POLL=0` sends nothing by itself: write `g_sdo_cmd` over SWD (1 = one Extended-ID data frame 0x18F00000|target, 2 = one Remote frame with the SDO request ID, 3 = one SDO read of list entry `g_sdo_cmd_arg`). `-DCAN_BURST_TERMINATE=1` switches the host's own termination on (RAM only); the target's goes on by writing 1 to `s_can_term_param` over SWD (not stored). One ST-LINK: halt the host after flashing so it stays silent while the probe is on the target; its `CAN_BURST_START_MS` counts from boot, so a power cycle starts it. Board 1 goes back to the plain image afterwards (config page stays blank).

## Relay board (power cycles and the CAN short)
`tools/bench/relay/` (Arduino Uno + 4 Relays Shield): sketch, `relay.ps1` client with a self-test, wiring and first-power checklist in its README.

## Hooks (`hookpatch.py`)
`t_enc_force_policy` (motor_hal.c, 6th file): N polls report a fault to the encoder-fault policy only. `t_busoff_cnt` (can_dispatch.c, 7th file): service passes that found PSR.BO set. `t_isr_max_cyc`, `t_isr_n`, `t_isr_sum_cyc_lo/hi` (mode_state_machine.c, 3rd file): DWT cycles around `FocController_tick()` in the TIM1 callback (divide by 170 for us). `t_tk_min/max/n/sum_lo/sum_hi/nom/gt2..gt50` (mode_state_machine.c, 3rd file): DWT cycles between consecutive entries of the TIM1 update callback and counts of intervals away from `t_tk_nom` (write 16000 first; reset min to 0xFFFFFFFF, the rest to 0). `mkhook.sh` passes both files. The SDO host also takes `-DCAN_SDO_HB_MS=<ms>` (a FUNC_HEARTBEAT sender). A halted board does not stay halted when the probe disconnects: a host image keeps running (its START delay counts from the reset); power board 1 off to keep it silent.
`t_tx_*` frame injection; `t_enc_pause_req` (ms) skips encoder polls; `t_gap_*` sample-gap histogram; `t_ipk` peak phase
current (write 0 to reset); `t_cap*` capture ring (16 floats per tick: ia ib ic iq id vq vd coasting theta_e vel iq_target
vel_valid mech_angle sample_us24 tick_us24 vbus).

## Gotchas learned
- `i2c_stuck_matrix.ps1 -Elf <hook elf> [-Mode resume|reset] [-Ks 0..7]`: emulates an AS5600 cut off mid-read (CPU halted, bit-banged START + 0x81 + ACK, k clocks, left holding SDA low), then lets the firmware find the stuck bus (resume) or boots into it (reset) and judges fault == 0 and bus traffic after 5 s. Old recovery: fails for k = 0, 2, 3, 5; fixed recovery: passes all stuck cases (D-FW-2026-10-21-06). The bus is also hung by hand-clock recovery scripts in the session notes; to free it by hand: halt, I2C1 off, PB7/PB8 open-drain, clock SCL until SDA is high, STOP, restore.
- Never run `verify_image` on a RUNNING target: OpenOCD's CRC helper uploads code to the start of RAM (0x20000000, where the firmware's .data lives, for example `s_bus_gain_param` at 0x2000002c), fails with "not halted (start target algo)" and falls back to a byte compare, but the firmware reads the clobbered value in between and reports ERROR_CAN_RX_FAULT (0x400, a rejected bus-gain write). Use `halt`, `verify_image`, `resume` (or rely on `flash.sh`, which already verifies with STM32CubeProgrammer `-v`). D-FW-2026-10-21-03.
- Never kill an OpenOCD that is mid-transfer: the ST-LINK can wedge until the USB cable is replugged.
- A debugger halt in the middle of an I2C transaction creates spurious encoder faults; use no-halt reads.
- The OpenOCD Tcl has no sqrt/pow/fmod; floats are decoded with the `f32`/`f2bits` procs in the templates.
- Velocity readings from SWD-timed windows are not reliable overshoot figures.

## Saleae Logic 2 (Logic Pro 16) from Claude Code
- Logic 2 has an experimental MCP server (Settings, MCP Server toggle, `http://127.0.0.1:10530/mcp`). It has no authentication and answers with `Access-Control-Allow-Origin: *`, and its tools start captures and export files to a directory named in the request: keep it OFF and switch it on only for a capture session. It is not registered as an MCP server in Claude Code; Claude Code calls it over HTTP (JSON-RPC `tools/call`: `get_devices`, `start_capture`, `wait_capture`, `export_raw_data_csv` / `export_raw_data_binary`) while it is on.
- CAN lines idle at about 1.83 V (3.3 V transceiver), at the default 3.3 V digital threshold: capture analog channels (differential = CANH - CANL) or lower the threshold, a digital capture of the bus chatters (D-FW-2026-10-20-01). Single-ended probes show about 1.6 V common-mode noise; use short grounds.
- Keep raw exports out of the repo (an analog capture at 12.5 MS/s is about 400 MB); commit summaries only. Binary analog export: 48-byte header, then float32 samples.

## USB-CAN host (2026-10-30)
An isolated CANable-2.0-type adapter (slcan, VID 16D0 PID 117E, COM6) is the CAN host: `pip install python-can`; `python tools/bench/host/sdo_read.py COM6 [param_hex ...]` reads SDOs (request 0x601 / reply 0x581), `sdo_rate.py COM6 1000` measures reply loss and round trip. Power board 2 with `relay.ps1 timeout 600000; relay.ps1 on board2` first, board 1 off.

## Session kit and clamped-run scripts (D-FW-2026-11-01-17, -18)
Full commands, order and stop rules: `docs/run_sheet_owner_session_2026-11-01.md`. `mkplain.sh` builds the plain image; `run_tcl.ps1` takes symbol addresses from `-Elf` (default: the HOOK build), so pass the flashed image's elf. Templates `runlog` (passive SWD logger), `setlimit` (current limit by SWD, 0.5 A for -11), `host_hold035`, `host_stallinject` (needs the `t_vi_*` hook in `hookpatch.py`), `host_torquetrip`, `host_stallparams`, `host_oclimit`, `host_ocovershoot`, `host_stillvel`. Host scripts in `host/`: `run1112.py` (step0, hold11, stall12, `--dry`), `analyze_run.py`, `s10_s09_session.py` (-10 DAMPING captures, -09 cuts), `t_ob04_sdo.py`.
