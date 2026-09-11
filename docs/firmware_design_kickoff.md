# Firmware Design Kickoff Brief — Custom Motor Controller

**Re-copied into this repo 2026-09-11** from the library's current version (this repo's copy is a
static snapshot per `02_standards/knowledge_sync.md` — do not edit here; edit
`HumanoidSkillLibrary/04_projects/Custom_Motor_Controller/firmware_design_kickoff.md` and re-copy).
This pass picked up the 2026-09-07/09-10 PWM-resolution notes in Section 7's gate-driver timing
item that this repo's prior copy (frozen 2026-09-03) was missing.

Filed by: Chief Knowledge Engineer, 2026-09-03. This is a consolidation of everything CKE has
verified to date, handed to the Embedded Firmware Engineer and Motor Controls Engineer roles per
Owner's instruction to begin the clean-sheet firmware design phase. Per CKE's own charter
boundary, this document does NOT make architecture or implementation decisions — it packages
sourced evidence and surfaces the decision points that belong to these two roles (and to Owner,
where a design-philosophy call is needed). See decisions.md D-2026-09-03-06 for the phase log
entry, and firmware_port_delta.md for the original pin-by-pin delta analysis this brief draws on.

## 1. Direction (confirmed, see decisions.md D-2026-09-01-08)
Original clean-sheet firmware for this board. FOC (Field-Oriented Control) is the control
algorithm family to use — same *concept* as BHL's Recoil-based firmware — but the code itself is
NOT a port or copy of Recoil. Reference material below (from Recoil's source, Owner-supplied) is
for architectural/protocol grounding only, not for direct reuse.

## 2. Hardware summary (from the board's actual netlist, not the reference board)
- MCU: STM32G431CBU6 (U8, 49-pin QFN)
- Gate driver: STDRIVE101TR (U4) — **6 independent input lines**, not 3 hardware-complementary
  timer channels: UH/VH/WH on U8 pins 30/31/32, UL/VL/WL on U8 pins 2 (**PC13**) /34/18.
- Current sense: shunts R54/R55/R56 (0.003 ohm, KRL6432E-M-R003-F-T1) feed STDRIVE101TR's own
  internal current-sense amps (OUT1/2/3) first; separately, U8's Curr_fdbk1/2/3_OPAmp+/- pins
  (9/11, 13/15, 17/19) appear to also feed the STM32G431's internal opamps — likely a two-stage
  gain chain, not confirmed.
- Bus voltage sense: PA0 (U8 pin 8), divider ratio not yet traced from the schematic.
- Encoder: AS5600L-ASOM (U3), I2C1 SDA/SCL -> U8 pins 45/46.
- CAN: U8 pins 33 (RX) / 47 (TX) -> TCAN330DCNT (U2) transceiver.
- CAN termination: U1 (NLAS5123MUR2G analog SPDT switch, approved sub for obsolete AS11P2TLRQ,
  180-degree rotated placement). U1 pin 3 "CAN_TERM" ties via 0-ohm R26 to U8 pin 3, which the
  netlist itself names "CAN_TERM" — matches the reference firmware's `GPIO_CAN_TERM_Pin` (plain
  push-pull GPIO output, driven low at boot) by name, corroborating (not proving) that this is
  the pin Owner confirmed "will work" (D-2026-09-01-08). U1 pin 4 ("S1") still has no confirmed
  MCU driver in any source on file.
- LAN9252 (SPI EtherCAT PHY signal set on U8, pins 14/22/25-29/38) — explicitly deferred by
  Owner, not in scope for this design pass (D-2026-09-01-08). Pins reserved (not functionally
  wired up) in the CubeMX project as of 2026-09-04 per Owner's forward-looking request — see
  D-2026-09-04-01/02 in decisions.md for the full mapping. The one flagged conflict (PA6, shared
  with OPAMP2_VOUT) is resolved: OPAMP2 (and OPAMP1, same reasoning) don't need an external VOUT
  pin, freeing PA6 for PHY_RST.
- BEMF1/2/3, GPIO_BEMF, STATUS pins — no equivalent anywhere in the reference firmware source;
  purpose unknown, do not assume a function.
- USART2 VCP RX/TX (U8 pins 39/40) — swapped vs. the reference firmware's expectation; known
  fixable via the USART `SWAP` register (Resolved 2026-08-30, see open_gaps.md).
- Power MOSFETs: STL220N6F7 (Q2-Q7, approved sub for backordered STL180N6F7).

Full pin-by-pin sourcing for all of the above is in `firmware_port_delta.md`.

## 3. CAN protocol — fully sourced, ready to implement (see decisions.md D-2026-09-03-01/02/03/05)
Owner's decision: keep BHL's CAN protocol, host is an NVIDIA Jetson Orin Nano Super (native
`mttcan` SocketCAN driver, J17 header, confirmed against NVIDIA's own Jetson Linux Developer
Guide).

- **Frame type:** Standard (11-bit) CAN identifier. Classic CAN only (not CAN-FD).
- **Nominal bitrate:** ~1 Mbps (computed from the reference firmware's own FDCAN register
  values; verify against the real bus once hardware is up).
- **CAN ID packing (confirmed from source, `app.c`):**
  `CAN_ID = (FrameFunction << 7) | DeviceID` — 4-bit function code in bits [10:7], device ID in
  bits [6:0] (`DEVICE_CAN_ID` documented range [1,63], 6 bits used of the 7 available).
- **FrameFunction codes (from `motor_controller_conf.h`):** NMT (0b0000), SYNC/EMCY (0b0001),
  TIME (0b0010), Transmit/Receive PDO 1-4 (0b0011-0b1010), Transmit/Receive SDO (0b1011/0b1100),
  FLASH (0b1101), HEARTBEAT (0b1110).
- **Parameter table:** a full `Parameter` enum (0x000-0x140+) addressing device/mode/error state
  and every position-controller, current-controller, powerstage, motor, and encoder value — this
  is the SDO/PDO addressing vocabulary. Full table archived at
  `Sources/Web/BHL/Recoil/motor_controller_conf.h`.
- **Reference dispatch pattern (architecture reference only, not to be copied verbatim):** RX
  frames land in `HAL_FDCAN_RxFifo0Callback` -> dispatched by function code; a periodic PDO
  broadcast (position + velocity, 8 bytes) fires from a timer ISR when enabled. Source:
  `Sources/Web/BHL/Recoil/app.c`.
- **FDCAN1 hardware filter (2026-09-07, D-2026-09-07-09):** CubeMX has no GUI field for filter
  ID/mask content — only a filter-count reservation (`StdFiltersNbr`, needs to go from 0 to 1;
  `ExtFiltersNbr` stays 0). BHL's actual reference (`can.c`/`motor_controller.c`) uses a
  deliberate accept-all mask filter (FilterID1=0, FilterID2=0) and does all per-device/
  per-function filtering in software — a real, working, evidenced pattern worth reusing as-is
  when the CAN dispatch architecture (Item 5 below) is written.

## 4. Reference timing/architecture constants (Recoil's own values — starting reference point
   only, NOT to be assumed correct for this board; Motor Controls Engineer should validate
   against this board's real switching devices and Owner's current spec once KGR-20260830-01
   closes)
- Commutation/current-loop update rate: 10 kHz (TIM1, center-aligned, ARR=3999, REP=3).
- Position-loop update rate: 2 kHz.
- ADC resolution: 12-bit.
- Safety watchdog pattern (reference only): a 1000ms no-host-traffic timeout forces
  `MODE_DAMPING` and sets an `ERROR_WATCHDOG_TIMEOUT` flag. Per the Embedded Firmware Engineer's
  own charter ("does not change safety/fault philosophy without review"), the new design's actual
  fault philosophy is a deliberate design decision requiring review, not a silent reuse of this
  pattern.

## 5. Open architecture/design decisions — for Embedded Firmware Engineer / Motor Controls
   Engineer (and Owner, where noted) to resolve. CKE is not resolving these.
1. **PWM generation scheme.** The gate driver needs 6 independently-driven lines, not 3
   hardware-complementary timer outputs — and UL lands on PC13, a pin with restricted timer
   alternate-function support on many STM32 packages. Needs a datasheet check: does PC13 support
   being driven as a TIM1-complementary output at all, or does dead-time need to be generated in
   firmware/GPIO instead of relying on TIM1's hardware complementary-output feature? This changes
   the PWM init architecture, not just pin numbers. **RESOLVED 2026-09-07, see Section 7 below and
   decisions.md D-2026-09-07-13/-14.** PC13 supports TIM1_CH1N; all 6 gate-driver lines run on
   TIM1's hardware complementary-output feature (PA8/PA9/PA10 = CH1/CH2/CH3 high-side,
   PC13/PA12/PB1 = CH1N/CH2N/CH3N low-side), TIM1 configured CenterAligned1/Period=3999/
   RepetitionCounter=3/CH4=OC-no-output driving TRGO=OC4REF, matching BHL's reference values
   exactly. **New 2026-09-10 (D-2026-09-10-04):** PC13/14/15 are on a separate low-power domain
   limited to 3 mA sink / 2 MHz-at-30pF — very likely fine for a logic-level gate-driver input at
   this board's ~20kHz switching frequency (Moderate confidence, ~70%), but worth a quick check
   against STDRIVE101TR's actual input spec or a bench scope check once boards arrive.
2. **Current-sense scaling.** **PARTIALLY RESOLVED 2026-09-07, see decisions.md
   D-2026-09-07-02 — topology corrected, final number still blocked.** The original premise (a
   "STDRIVE101TR gain equation") was wrong: STDRIVE101TR has no internal current-sense
   amplifier — OUT1/2/3 are the motor phase terminals (used for BEMF sensing via R61/62/63),
   and its only current-related feature (an overcurrent comparator) is already defeated/unused.
   The real gain stage is the STM32G431's own internal OPAMP1/2/3, fed by an external resistor
   level-shift network (R64=22k/R67=1.5k/R80=2.2k per phase, all BOM-confirmed 1%) off the
   shunts (R54/55/56, 0.003 ohm). Network transfer function derived and sourced. Still open:
   (a) CubeMX's OPAMP Mode is currently "Standalone Internally connected_IO," which looks
   inconsistent with the netlist (VINM is grounded, no VOUT feedback resistor exists) — the
   STM32G431 datasheet's PGA gain list (2/4/8/16/32/64) suggests Mode should change to PGA;
   not yet actioned. (b) The specific gain value and final ADC-counts-to-amps coefficient
   remain blocked on KGR-20260830-01 (motor current rating, still OPEN). OPAMP1/2/3 gain
   settings (Section 7) stay queued behind this. **2026-09-07 addendum (D-2026-09-07-03):**
   BHL/Recoil's actual `MX_OPAMP1/2/3_Init()` code was pulled as a reference template — it uses
   `OPAMP_PGA_MODE` with `PgaConnect = OPAMP_PGA_CONNECT_INVERTINGINPUT_IO0_BIAS` (VINM used as
   a bias input, matching our board's VINM-grounded wiring) and `PgaGain = OPAMP_PGA_GAIN_16...`
   (gain=16). This corroborates the Mode/PgaConnect choice for our project but NOT the gain
   value itself, which is BHL-board-specific and still not portable to ours. **2026-09-07
   addendum 2 (D-2026-09-07-04):** KGR-20260830-01 now has an Owner-directed ESTIMATE (~10-15A
   continuous / ~25-35A peak per phase, EXPERIMENTAL classification, not a verified spec) —
   sufficient to select a specific PGA gain (target ~30A full-scale ADC deflection) and finish
   this item's math, though the KGR itself stays open pending bench validation. **CLOSED at the
   CubeMX-configuration level 2026-09-07, see D-2026-09-07-06:** Owner applied Mode = "PGA
   Internally connected_IO0_BIAS", Gain = 16 to OPAMP1/2/3 (OPAMP1 screenshot-verified,
   OPAMP2/3 by Owner self-report). Overall confidence stays Low-Moderate (~35%), inherited from
   the still-EXPERIMENTAL current estimate (KGR-20260830-01, not Closed) — revisit the gain
   value if a real bench thermal test later shows peak current materially different from ~30A. **2026-09-07 addendum 3 (D-2026-09-07-11):** a review of the generated `main.c`/`.ioc` found this gain chain currently has **no ADC consumer** — ADC1 has no injected channels and ADC2 is not enabled as a peripheral at all, so none of OPAMP1/2/3's outputs can be read by firmware yet. BHL's working reference pattern (ADC1 injected rank1=VOPAMP1, ADC2 injected rank1=VOPAMP2/rank2=VOPAMP3_ADC2, both T1_TRGO-triggered) is recorded as the template to follow. This item is not fully closeable until that ADC configuration is added — see open_gaps.md. **CLOSED at the CubeMX-configuration level 2026-09-07, see D-2026-09-07-12:** ADC2 enabled; injected-conversion groups added to ADC1 (Vopamp1) and ADC2 (Vopamp2, Vopamp3), both Timer 1 TRGO-triggered on the rising edge, matching BHL's pattern, with the existing bus-voltage regular conversion on ADC1 preserved. Code regenerated clean.
3. **Bus-voltage divider ratio.** **RESOLVED 2026-09-07, see decisions.md D-2026-09-07-21.**
   Independently re-verified directly against `Motor Driver.NET`: R68 (169k) ties bus voltage to
   the PA0/BUSV node, R76 (18k) ties that node to GND. `V_PA0 = V_BUS × 18/187`; full-scale ADC
   (3.3V) = ~34.3V bus. Combined with the battery pack confirmed in D-2026-09-07-08 (6S1P LiPo,
   19.2-25.2V), the ADC scaling math is now fully known. **Not resolved by this item:** what the
   firmware actually does with an over/undervoltage reading — that is Section 5 Item 4 below,
   still open.
4. **Safety/fault philosophy.** New design decision, not inherited — what triggers what fault
   response, what the watchdog timeout should be, what "safe state" means for this board's
   specific power stage. Requires review per the Embedded Firmware Engineer's own charter.
   **PARTIALLY RESOLVED 2026-09-10.** Owner reviewed the options memo
   (`firmware_drafts/2026-09-07_can_dispatch/PENDING_OWNER_DECISION_item4_fault_philosophy.md`) and
   adopted Option A for two of the three sub-decisions: (1) watchdog timeout — BHL's exact
   mechanism, more precisely characterized after a deeper source read than the options memo had
   (see decisions.md D-2026-09-10-01 — a dedicated free-running hardware timer kicked by
   heartbeat AND PDO-write traffic, not heartbeat alone); (3) active fault reporting — stays
   passive/SDO-poll-only (D-2026-09-10-02), with a new reserved `FUNC_FAULT_REPORT` FrameFunction
   placeholder added to the protocol for future use at Owner's request (the LAST unused 4-bit
   FrameFunction code). Sub-decision (2), bus over/undervoltage response, turned out to have NO
   BHL precedent to adopt — direct source review found the threshold parameters and error bit
   exist in BHL's code but the actual comparison/response logic is never implemented anywhere
   (D-2026-09-10-03) — so this piece **stays OPEN**, see open_gaps.md; needs Owner's actual
   threshold numbers and response action.
5. **CAN task/dispatch architecture.** The protocol *content* is fully specified (Section 3
   above) — the actual C implementation (how RX frames get parsed and routed, how SDO
   read/write requests are serviced, task/interrupt structure) is a fresh design, informed by but
   not copied from the reference dispatch pattern. **RESOLVED at the design-decision level,
   2026-09-07, see decisions.md D-2026-09-07-15 through -19** (design walkthrough, no firmware code
   written — actual implementation happens in a separate local Claude Code session against the
   firmware git repo, per Owner's framing). Five sub-decisions, each sourced against BHL's actual
   dispatch code (`motor_controller.c`, `can.c`, `powerstage.c`) and flagged as parity-with-BHL or
   a deliberate improvement:
   (1) hardware FDCAN filter stays accept-all (`FilterID1=0, FilterID2=0`), matching BHL exactly;
   device-ID/broadcast addressing and FrameFunction dispatch (a flat switch, not a function-pointer
   table) both stay in software. Considered and deferred spending the one available filter slot
   (`StdFiltersNbr=1`) on hardware device-ID filtering to reduce ISR load on the 10kHz-loop MCU — not
   cleanly achievable alongside broadcast support with only one filter slot, and no measured
   bus-loading data exists yet to justify it; revisit only with real bench evidence.
   (2) SDO read/write stays wire-compatible with BHL (same `ccs` encoding, same numeric parameter
   IDs) but is implemented via an explicit parameter lookup table keyed by those IDs, **not** BHL's
   raw struct-byte-offset dereference — closes a real type-safety/bounds gap at zero protocol-
   compatibility cost. Flagged as a deliberate improvement over BHL, per Owner's standing
   instruction to flag and adopt better methods rather than match BHL feature-for-feature.
   (3) an unrecognized FrameFunction value now sets the same error flag as a malformed
   known-function frame (BHL's code leaves this case completely silent — a real gap, fixed here).
   Whether any fault condition should generate an active CAN response (vs. only being visible via
   SDO poll of the error parameter) is explicitly deferred to Item 4 (safety/fault philosophy) below,
   not decided as a side effect of this item.
   (4) dispatch runs directly in the FDCAN ISR for every FrameFunction except `FUNC_FLASH`, which
   defers the actual flash store/load to the main loop. **CONFIRMED with Tier-1 evidence 2026-09-07,
   see decisions.md D-2026-09-07-20** (Owner supplied RM0440 directly): STM32G431 is Category 2,
   single-bank flash only (no read-while-write capability under any configuration), and RM0440's own
   Category-2 chapter states plainly that "any attempt to read the flash memory stalls the bus"
   during a program/erase operation. The on-file STM32G431.pdf's own Table 46 gives real numbers:
   page erase 22.02-24.47 ms, mass erase 22.13-24.6 ms. Since code executes by being read from
   flash, this means a flash store/load triggered synchronously in the CAN ISR would freeze the
   entire MCU, including the 10kHz current loop, for that whole duration — roughly 220-245 missed
   current-loop ticks per page erase. The decision to defer `FUNC_FLASH` to the main loop
   (unchanged from Part 4's original call) is now on confirmed evidentiary footing, not a flagged
   inference.
   (5) current-sense values need no new protocol work — the existing Parameter table already
   reserves IDs for phase/FOC current, so the parameter lookup table (part 2) just needs to point
   those IDs at whatever state the current-sense code populates. Sourced from BHL's actual
   `PowerStage_updatePhaseCurrent`/`powerstage.c`: injected ADC channels are read by direct polling
   (`HAL_ADCEx_InjectedGetValue`) inside the same 10kHz TIM1 ISR that runs the FOC loop, with **no**
   separate ADC injected-conversion-complete interrupt — this closes the NVIC question left open in
   Section 9/11 below. A one-time per-channel zero-current offset calibration (matching BHL's
   10-sample/100ms approach) will be needed before applying this board's own derived scaling
   coefficient. Current-sense telemetry stays SDO-poll-only for now, matching BHL — no proactive
   broadcast added; can be revisited later as a scoped protocol addition if a monitoring need
   emerges.
6. **Two prerequisite KGRs block final tuning regardless of code architecture:**
   KGR-20260830-01 (motor/actuator current rating, High, OPEN) and KGR-20260830-02 (battery
   chemistry/voltage, High, RESEARCHING) — see open_gaps.md. Current-loop limits and
   over/undervoltage thresholds can't be finalized without real numbers here.

## 6. Where this work actually happens
This document lives in the knowledge library for reference and evidence-tracking. The actual
code (writing, building, flashing, and debugging against real hardware via the STLINK-V3SET) is
a Claude Code (Anthropic's CLI coding agent) workflow running locally on Owner's machine against
a new firmware git repository — see `claude_code_setup/README.md` in this folder for setup
steps. CKE continues to own the knowledge base, evidence discipline, and this project's
decision/gap tracking; it does not write firmware code.

## 7. CubeMX .ioc project — configuration findings (2026-09-04, CKE)
A CubeMX project targeting the exact part **STM32G431CBU6** (not a dev board) was created and
generated with the **CMake** toolchain into `~/source/custom-motor-controller-fw` (Owner's
machine), configuring FDCAN1, I2C1, TIM1 (6-line gate PWM), ADC1, and OPAMP1/2/3 per the pin
mapping in Sections above. All physical-pin-to-GPIO assignments were cross-checked against the
STM32G431 datasheet's UFQFPN48 pinout table (Figure 7, extracted via `pdftotext -layout`), not
recalled from memory. Findings that resolve or refine open items from Section 5:

- **Resolves Open Item 1 (PWM generation scheme).** Confirmed empirically in CubeMX (its own
  peripheral/AF tables, not a memorized pinout): **PC13 does support hardware TIM1_CH1N**
  (complementary output) on this part/package. CubeMX auto-assigns PC13 = TIM1_CH1N with no
  conflict. All 6 gate-driver lines (PA8/PA9/PA10 high-side CH1/CH2/CH3, PC13/PA12/PB1 low-side
  CH1N/CH2N/CH3N) are driven by TIM1's hardware complementary-output feature — **no
  firmware/GPIO-generated dead-time workaround is needed**. This still needs real-hardware
  scope verification once boards arrive, but the architecture question (HW complementary vs.
  firmware-bit-banged 6-line drive) is settled. **Still open, found 2026-09-07 (D-2026-09-07-13):** the pin/AF-capability question is settled, but TIM1's actual PWM period/frequency, counting mode, and trigger-generation scheme (needed for the new ADC injected-conversion sync, Section 9) were never configured — `main.c` still has generic CubeMX defaults (up-counting, Period=65535, MasterOutputTrigger=TIM_TRGO_RESET, no CH4). BHL's working reference (CenterAligned1, Period=3999, CH4 pulse=3998 driving OC4REF as TRGO) is recorded as the pattern to follow, but the actual switching-frequency choice is this item's remaining open half, for the Embedded Firmware Engineer / Motor Controls Engineer to decide. **RESOLVED 2026-09-07, see D-2026-09-07-14:** Owner applied CenterAligned1 counting, Period=3999, RepetitionCounter=3, Channel4=Output Compare No Output (Pulse=3998, no physical pin, avoiding the PA11/FDCAN1_RX conflict), TRGO=Output Compare (OC4REF), matching BHL's values exactly. Open Item 1 is now fully closed.
- **New discrepancy found: debug UART is USART3, not USART2.** The doc and reference firmware
  call the VCP debug UART "USART2" (RX/TX on pins 39/40). On actual STM32G431CBU6 silicon those
  physical pins (PC10/PC11) belong to the **USART3** peripheral, not USART2. This is a
  naming/identity mismatch, not a pin-number error — the physical pins in the doc are correct.
  Firmware should initialize `USART3`, and any reused reference-firmware code referencing
  `USART2` registers/handles for this link needs updating accordingly.
- **New discrepancy found: OPAMP2 pin polarity is reversed vs. the doc's informal +/- labeling.**
  Pin numbers 13/15 are correct, but on real silicon **VINM = PA5 (pin 13), VINP = PA7 (pin
  15)** — the reverse of what the doc's netlist "+/-" shorthand implied. Only the polarity
  *label* is affected; no rewiring or pin change is implied. Flagging so the current-sense gain
  math in Open Item 2 uses the correct sign convention.
- **New package limitation found: OPAMP3 cannot use CubeMX's "Standalone" mode on the
  UFQFPN48 package.** The 48-pin package does not bond out OPAMP3's external VOUT pin (verified
  against the datasheet's package/pin table), so fully-external "Standalone" mode is
  structurally unavailable — CubeMX silently reverts any attempt to enable it back to
  "Disable." The working configuration is CubeMX's **"standalone Internally connected_IO"**
  mode, which routes OPAMP3's output internally to ADC2 instead of an external pin. This still
  lands VINP/VINM on the doc's specified pins (PB0/PB2, pins 17/19), so no netlist change is
  needed — this only affects which CubeMX mode setting to use, and firmware should expect
  OPAMP3's output to be read via ADC2's internally-connected channel rather than an external
  VOUT pin.
- **Deliberately left unresolved / not fabricated in this session**, per CKE charter:
  - ~~Clock Configuration (SYSCLK/PLL) was left at CubeMX defaults (16 MHz via HSI, no PLL).~~
    **RESOLVED 2026-09-05, see decisions.md D-2026-09-05-02.** Rather than inventing a clock
    tree, CubeMX's RCC was set to match BHL/Recoil's reference `SystemClock_Config()` exactly
    (HSI + PLL, PLLM=/1 PLLN=20 PLLP=/2 PLLQ=/2 PLLR=/2, SYSCLK/HCLK/PCLK1/PCLK2 = 160MHz,
    Voltage Scale 1 Boost, Flash Latency 4WS). HSE (the board's real 8MHz crystal on PF0/PF1) is
    left Disabled, matching BHL's own choice not to use it — flagged as an open observation, not
    yet independently justified for this board.
  - ~~FDCAN1 bit-timing (prescaler, sync jump width, seg1/seg2) was left at CubeMX defaults.~~
    **RESOLVED 2026-09-05, see decisions.md D-2026-09-05-04.** Set to match BHL/Recoil exactly
    (NominalPrescaler=16, NominalTimeSeg1=7, NominalTimeSeg2=2, ClockDivider=DIV1) — CubeMX
    confirms this computes to exactly 1,000,000 bit/s off the now-matching 160MHz PCLK1,
    resolving Section 3's "not yet finalized" flag on the ~1 Mbps target. Filters
    (StdFiltersNbr/ExtFiltersNbr) are still 0 — not addressed by this fix.
  - OPAMP1/2/3 gain/PGA settings were left generic (no PGA gain value set) — this is Open Item 2
    (current-sense scaling), still blocked on the STDRIVE101TR gain-equation analysis, and was
    not guessed at here. **Update 2026-09-07 (decisions.md D-2026-09-07-02):** this is now
    understood more precisely — the CubeMX Mode field itself ("Standalone Internally
    connected_IO") likely needs to change to a PGA mode, since the netlist shows no VOUT-to-VINM
    feedback resistor (VINM is grounded), which is inconsistent with true Standalone operation.
    The gain value itself is still blocked as stated above.
- The CAN_TERM GPIO (PC13... — pin 3, PC14 per netlist) was labeled `CAN_TERM` (uppercase, to
  match the reference firmware's `GPIO_CAN_TERM_Pin` naming convention) and configured as
  push-pull output, initial level Low, per the doc's stated default.

Confidence: high on all pin/peripheral assignments above (cross-verified pin-by-pin against the
extracted datasheet table); of the four "left unresolved" items above, two (Clock Configuration,
FDCAN1 bit-timing) are now resolved per the strikethrough notes above, and two (OPAMP gain/PGA,
LAN9252/SPI2 — the latter explicitly deferred to a later EtherCAT phase per open_gaps.md
2026-09-05) remain open for the named roles.

## 8. Update (2026-09-05, CKE) — reserved-pin sweep, clock match, SPI2 fix, FDCAN1 bit-timing
Since the 2026-09-04 findings above, a full session of CubeMX work closed out most of Section 5/7's
open items. Summary (full evidence in decisions.md D-2026-09-05-01 through 04):
- All remaining reserved pins assigned and verified (PA6=LAN9252_RST, PA4=BEMF1, PC4=BEMF2,
  PB11=BEMF3, PB5=GPIO_BEMF, PB6=STATUS, PB3=SWO_DEBUG); PA2 confirmed still free.
- OPAMP3 found mid-sweep in a disabled state (root cause: inferred, not confirmed, likely a
  transient misclick during earlier pin work) and restored to "standalone Internally
  connected_IO" mode, matching OPAMP2's working pattern.
- PG10 (shared with NRST in this package) and PF0/PF1 (HSE crystal pins) reviewed — no
  configuration needed/HSE intentionally left Disabled (see Clock Configuration note above).
- RCC/clock tree and FDCAN1 bit-timing both now match BHL/Recoil's reference exactly (see
  strikethrough notes above).
- SPI2 (LAN9252 interface) had broken CubeMX defaults (Data Size=4 Bits, Prescaler=/2 →
  invalid 80MHz baud at the new 160MHz APB1 clock) that surfaced as a code-generation warning
  after the clock change; fixed per the LAN9252 datasheet (Data Size→8 Bits, Prescaler→/8 =
  20MHz — this specific value is CKE's own recommendation, not a datasheet-specified number).
  **This work is deferred**: per the Owner's 2026-09-05 clarification, the current phase
  interfaces over CAN bus, not EtherCAT/LAN9252 — see open_gaps.md "SPI2/LAN9252 configuration
  deferred" for what to revisit when that phase starts.
- Code regenerated cleanly (zero warnings) after each fix.
- ~~Explicitly not done: review of the generated `.c`/`.h` source files~~ **DONE 2026-09-07, see Section 9 below.** OPAMP1/2/3 gain/PGA values were resolved in the interim (Section 5 Item 2); FDCAN1 filter configuration (StdFiltersNbr/ExtFiltersNbr) partially resolved (StdFiltersNbr=1 applied, D-2026-09-07-10) — the actual filter content is still an application-code task, not yet written.


## 9. Update (2026-09-07, CKE) — code review of generated `.c`/`.h` files (Owner request: "let's review the .c and .h files")

Reviewed `main.c`, `main.h`, `stm32g4xx_it.c`/`.h`, `stm32g4xx_hal_msp.c`, `stm32g4xx_hal_conf.h`,
and the `.ioc` file directly (Tier 1, project's own generated code — full detail in decisions.md
D-2026-09-07-11). Two findings, neither yet actioned:

1. **Current-sense signal path has no ADC consumer (significant).** ADC1 has one regular
   channel only (bus voltage, PA0), no injected channels; ADC2 is not enabled as a peripheral at
   all (confirmed via the `.ioc`'s 12-peripheral `Mcu.IP` list). Since OPAMP1's output only
   reaches ADC1 and OPAMP2/OPAMP3's only reach ADC2, none of the three PGA outputs configured in
   Section 5 Item 2 can currently be read by firmware. Cross-checked against BHL/Recoil's actual
   working `MX_ADC1_Init()`/`MX_ADC2_Init()` (read in full, not grepped): both ADCs use an
   **injected** conversion group triggered by `ADC_EXTERNALTRIGINJEC_T1_TRGO` (PWM-synced, not
   free-running) — ADC1 rank1=`VOPAMP1`; ADC2 rank1=`VOPAMP2`, rank2=`VOPAMP3_ADC2`. This is the
   template to follow when this gap is closed. **CLOSED at the CubeMX-configuration level 2026-09-07, see D-2026-09-07-12:** ADC2 enabled; injected-conversion groups added to ADC1 (Vopamp1, 1 conversion) and ADC2 (Vopamp2 rank 1, Vopamp3 rank 2), all Timer 1 TRGO-triggered on the rising edge, matching BHL's pattern exactly. Existing ADC1 regular bus-voltage conversion (Channel 1 / PA0) preserved after catching and correcting one CubeMX auto-default error mid-process (it initially swapped the regular channel to Vopamp1 instead of adding Vopamp1 only to the injected group). Code regenerated clean. Still open: whether the injected-conversion-complete interrupt needs NVIC enabling is an application-code decision, deferred with the current-sense read logic.
2. **No FDCAN1 NVIC interrupt enabled (minor, expected).** No IRQ handler in `stm32g4xx_it.c`,
   no `HAL_NVIC_EnableIRQ()` in `HAL_FDCAN_MspInit()`. Consistent with the CAN task/dispatch
   architecture (Section 5 Item 5) being explicitly deferred — recorded as a verified fact, not
   a new problem.

All other reviewed files (`main.h` pin defines, `stm32g4xx_hal_conf.h` module-enable list,
`stm32g4xx_it.h`, remaining `HAL_MspInit` functions) matched every prior decision this session
with no anomalies.

**Confidence:** Very High (~95%) on Finding 1 (direct read of both the project's own code and
BHL's working reference, not inferred); High (~85%) on Finding 2 (same direct-read basis).


## 10. Update (2026-09-07, CKE) — second code-review pass (Owner request: "review the .c and .h files again. Verify they are correct.")

Re-read main.c, main.h, the .ioc, and stm32g4xx_hal_msp.c freshly regenerated after Section 9's
ADC fix (decisions.md D-2026-09-07-12). Everything from every prior decision this session
checked out exactly: ADC1 regular bus-voltage channel intact, ADC1/ADC2 injected channels
correctly assigned to VOPAMP1/2/3, OPAMP1-3 gain=16/PGA mode, FDCAN1 bit-timing and
StdFiltersNbr=1, SPI2 8-bit/Prescaler-8, no drift anywhere.

One new, real finding (full detail in D-2026-09-07-13): **TIM1 has no actual PWM period or
trigger-generation scheme configured.** main.c's MX_TIM1_Init() is still at generic CubeMX
defaults (up-counting, Period=65535, MasterOutputTrigger=TIM_TRGO_RESET, no CH4), so the ADC
injected-conversion trigger just wired up in Section 9 has nothing periodic to fire from as
things stand. BHL's actual working TIM1 config (center-aligned counting, Period=3999, a
dedicated CH4 at pulse=3998 whose OC4REF drives TRGO once per PWM period) is recorded as the
template. This is the unresolved half of Open Item 1 (Section 5) — the pin-capability
question was settled 2026-09-04, but the switching-frequency/trigger-scheme decision itself was
never made, and blocks the current-sense chain from actually sampling in sync with the PWM until
it is.

Confidence: Very High that this is a real discrepancy from BHL's sourced, working code.
Moderate-High (not bench-verified) on the specific claim that TIM_TRGO_RESET won't produce a
usable periodic trigger under this project's current master/slave configuration.


## 11. Update (2026-09-07, CKE) — TIM1 reconfigured to match BHL, closing Open Item 1 and the Section 10 finding

Per decisions.md D-2026-09-07-14: TIM1 now uses Center Aligned mode1 counting, Period=3999,
RepetitionCounter=3, Channel4 set to Output Compare No Output (Pulse=3998, internal OC4REF only,
deliberately not routed to a pin since PA11, its only AF option on this package, is already
FDCAN1_RX), and Trigger Event Selection TRGO=Output Compare (OC4REF). This matches BHL's actual
working values exactly, reproducing the same ~10kHz PWM/current-sample rate on this board's
identical 160MHz TIM1 clock.

This closes both the Section 10 finding and the remaining half of Section 5 Open Item 1. The
full current-sense signal chain built across this session, OPAMP1/2/3 PGA gain (Section 5 Item
2), ADC1/ADC2 injected conversion groups (Section 9), and now TIM1's PWM-synced trigger, is
internally consistent end to end at the CubeMX-configuration level. What remains is entirely
application code: reading the injected data registers, applying the current-scaling
coefficient, deciding polled vs. interrupt-driven access, and validating against a real bench
current measurement once hardware exists (KGR-20260830-01 stays open, EXPERIMENTAL).
