# Open Gaps — Custom Motor Controller

> Closed entries moved to `open_gaps_archive.md` on 2026-09-26 (context_budget.md S4). Search either file by ID.

## Formal KGRs (see 00_company/kgrs/)
- KGR-20260830-01 (High, OPEN) — target motor/actuator continuous+peak per-phase
  current. Checked BHL knowledge base + BHL's official Motor Characterization docs
  2026-08-30 — neither states a current rating. Genuine gap; only closeable by Owner
  spec or bench characterization once the board arrives.
- KGR-20260830-02 (High, RESEARCHING) — battery pack chemistry/cell count. Owner
  believes 24V nominal, chemistry unconfirmed. Worst plausible case (7S Li-ion,
  ~29.4V full charge) still exceeds D20 TVS's 26V standoff by ~13%. Mitigate with a
  staged bring-up at reduced voltage until confirmed.
- KGR-20260830-03 (Medium-High, **CLOSED** 2026-08-30) — L7986TR abs-max VIN=45V,
  quiescent 2.4mA/20-30uA confirmed from Owner-supplied full ST datasheet. Margin
  concern resolved.
- KGR-20260830-04 (Medium, 2026-09-01) — PCB layout copper pour/thermal vias under
  Q2-Q7 and shunts. Owner supplied Layer 1 (top) and Layer 5 (inner, unmasked copper)
  views plus copper weight (1oz on both layers). Layer 5 reads as a real internal
  copper plane in this area (thermal-relief spoke patterns on the three large
  through-hole pads only make sense against a broad flooded plane), and the Layer-1
  stitching vias line up positionally with it — the "do vias reach a real
  heatsinking plane" question is now resolved (yes). Archived:
  reviews/thermal_layer1_top_Q2-Q7_2026-09-01.png,
  reviews/thermal_layer5_inner_plane_Q2-Q7_2026-09-01.png (see also
  reviews/thermal_via_stitching_Q2-Q7_2026-09-01.png from D-2026-09-01-04). Residual
  open question is no longer "was stitching done" but whether 1oz copper + this via
  density is *sufficient* — which is gated on the still-unknown motor/actuator current
  spec (KGR-20260830-01). Stays Medium; closing step is unchanged: a thermal-camera
  check on Q2-Q7/shunts at first power-up under real load. See
  D-2026-09-01-03/04/05 in decisions.md.

## Lower-priority open items (not filed as full KGRs)
- Upstream BMS/fuse documentation for the daisy-chain power bus — still open.
- AS11P2TLRQ (CAN-termination analog switch, U1) exact datasheet — Owner added
  NLASB3157-D.pdf (ON Semi SPDT CMOS switch) to incoming/, which is NOT the same
  part (different manufacturer/family) but is a same-category cross-reference
  confirming generic SPDT-switch behavior (select pin must not float; standard CMOS
  logic levels). Useful context, not a substitute for the actual AS11P2TLRQ
  datasheet. Still low priority/low risk.
- RM0440 confirmation of this specific STM32G431CBU6 die revision's `nBOOT_SEL`
  default — superseded in practice: Owner confirmed 2026-08-30 that explicit
  option-byte programming at first flash is the plan regardless of default: this
  will be handled procedurally as a mandatory production step rather than resolved
  by further research.
- Murata resonator part-number mismatch (netlist CSTCE vs BOM CSTNE) — still open,
  low priority.
- **RESOLVED (2026-09-01): C25 GRM155R61E105KA12D backorder.** Owner selected and
  purchased Taiyo Yuden MSASU105CB5105MFNA01 in its place (1uF/50V/+-20%/X5R/0402 — same
  capacitance/case/dielectric as the original, better voltage margin, only tolerance
  differs and is low-risk for this part class). In stock at Mouser (13,647) while the
  exact-tolerance sibling part is itself backordered. BOM updated. See D-2026-09-01-01 in
  decisions.md.

## Relationship to BHL
Unchanged from `scope.md` — this remains a candidate design under review, not an
adopted BHL component. See `04_projects/Berkeley_Humanoid_Lite/open_gaps.md` for the
cross-reference.

## Procurement pass open items (2026-08-31)
- AS11P2TLRQ (U1, CAN-termination analog switch) is now confirmed Obsolete at Mouser (ST
  Product Discontinuance Notification). No active same-footprint (DFN-6) replacement located at
  Mouser/Digi-Key/Avnet. Same-function replacements exist only in other footprints (MicroPak-6,
  SC-88-6, SC70-6), each requiring a PCB land-pattern change. **Owner decision needed**: pick a
  replacement package and accept a footprint change, or provide a DFN-6 part CKE hasn't found.
- XT30(2+2)PB-M.G.B (Amass daisy-chain power+CAN connector) is not carried by Mouser, Digi-Key,
  or Avnet. **Owner decision needed**: source through Amass's own channel or a specialty
  connector/hobbyist retailer (outside the three distributors used this pass), or confirm an
  alternate connector family if one is acceptable given the rest of the harness.
- LNJ347W83RA (status LED) replacement added to cart (ams OSRAM LT QH9G-Q2OO-25-2Z4Y) has a
  materially different Vf (2.85V vs. 1.95V) and color (True Green 530nm vs. yellow-green 572nm)
  than the original. Low risk (non-critical indicator, Owner-confirmed 2026-09-01) — Owner
  will find a better-matched replacement themselves; no CKE sourcing action needed. Series-
  resistor value should still be rechecked before assembly regardless of which LED is used.

## Backup BOM pass open items (2026-08-31, update)
- AS11P2TLRQ: a candidate was found this pass — onsemi NLASB3157MTR2G, same 1.2x1.0mm DFN body
  size, In Stock 540,995 (DigiKey Marketplace) — but it is itself EOL (Sep 2023 notice) and its
  On-Resistance is 7Ω max vs. the original's 1.2Ω max (5.8x higher). Package question may be
  resolved; the Ron delta is a new open question. **Owner decision still needed**: accept the
  Ron increase (verify against the actual signal path budget), keep searching, or accept a
  footprint change to one of the other-package options noted in the prior entry.
- XT30(2+2)PB-M.G.B: unchanged, still not carried by Mouser/Digi-Key/Avnet. **Owner decision
  still needed.**
- STL180N6F7 (Q2-Q7, main phase MOSFETs, qty150, $208.50 at risk): now confirmed backordered at
  Digi-Key too, only buyable at 3,000-pc MOQ / 26-week lead direct from ST. The only in-stock
  DigiKey-listed substitute (Toshiba TPH2R306NH,L1Q) is a different package (8SOP, not
  PowerFlat5x6) rated 60A vs. the 120A this design needs. **New, high-priority Owner decision
  needed** — this is the single largest dollar-value line at risk in the entire BOM and has no
  resolvable path within the three authorized distributors.
- STM32G431CBU6 (U8, main MCU): now confirmed 0 stock at Digi-Key as well as Mouser (52-week
  lead, no ETA — global shortage part). Farnell/Newark has the same exact part on order with a
  real ~10-day-lead ETA (~Sep 2026). A same-die, same-pinout in-family alternative
  (STM32G441CBU6) exists per ST's own documentation but only broker-sourced stock was found —
  not a confirmed authorized-distributor path. **Owner decision needed**: approve the Farnell
  order path for the real part, or authorize sourcing the G441 variant through a verified
  broker.

See `Backup_BOM_Motor_Controller_25x.xlsx` in this folder for full line-by-line evidence,
pricing, and distributor links on every item above and on the rest of the 56-line BOM.

## CORRECTED (2026-08-31): AS11P2TLRQ candidate has a pinout mismatch, not just a Ron delta
The NLASB3157MTR2G candidate flagged as "package likely compatible, verify Ron" in the prior
entry is more serious than that framing suggested: this board's netlist confirms VCC and GND
land on swapped pins (pin2/pin5) versus the new part's real datasheet pinout. A blind
pin-1-to-pin-1 substitution is NOT safe. A 180-degree rotated placement may resolve this (pin
functions line up in that orientation per package-convention inference) but is unconfirmed
against AS11P2TLRQ's own physical pin diagram — ST's datasheet could not be located. See
D-2026-08-31-04 in decisions.md for the full pin-by-pin evidence. **Owner/PCB designer decision
still required** before this part is purchased or populated.

## UPDATED (2026-08-31): AS11P2TLRQ replacement — NLASB3157MTR2G has no small-qty buy path
NLASB3157MTR2G (the part approved with a 180-degree rotation note) turns out to be purchasable
only in full-reel multiples (2,570 or 9,000 units) via DigiKey Marketplace resellers — no 25-unit
option exists. Owner chose to hold off and search for a smaller-quantity source rather than buy
a full reel. Candidate found: onsemi NLAS5123MUR2G — real DigiKey small-quantity stock (25pc =
$19.09), better Ron (1 ohm max) than NLASB3157MTR2G, same package. Pinout checked against the
same 180-degree-rotation logic that resolved NLASB3157MTR2G and appears to align correctly, but
the only pinout source available was DigiKey's CAD library (its primary onsemi datasheet is no
longer published) — one evidence tier weaker than the NLASB3157MTR2G finding. See
D-2026-08-31-05 in decisions.md for full detail. **Owner decision still required**: accept
NLAS5123MUR2G on this evidence, request a further physical confirmation first, or proceed with
the NLASB3157MTR2G full-reel purchase instead. Nothing has been added to a cart yet for either
part.

## NEW (2026-08-31): Backup BOM extended with 5-board and 10-board pricing; three new availability risks surfaced
Added Qty5/Qty10 tabs to the Backup BOM workbook per Owner request (5-board total $253.92,
10-board total $407.47, both excluding shipping/tariffs). While re-pricing, three parts showed
new availability changes since the original 25-board pass, worth tracking even though none
block a low-volume order right now: AS5600L-ASOM (U3) is now "Discontinued at DigiKey" with
only 68 units left and no backorders accepted; SMM4F26A-TR (D20) has a manufacturer EOL notice;
LPS4018-333MRC (L2) is now 0-stock/backorder-only at Mouser. See D-2026-08-31-07 in decisions.md.
**Owner decision needed eventually** (not urgent for 5/10-board runs): find replacement sourcing
for AS5600L-ASOM and SMM4F26A-TR before ordering at a volume that would exhaust current stock.

## NEW (2026-08-31): LPS4018-333MRC (L2) replacement candidate found, Owner decision needed before purchase
Vishay/Dale IFSC1515AHER330M01 identified as a strong same-case-size (4x4x1.8mm), spec-meeting
(33uH, matching saturation current, slightly higher max DCR at 486 vs 420 mOhm), significantly
cheaper (~72% lower at 25pc) candidate, cross-checked against both Mouser's live listing and
Vishay's own datasheet electrical table. One gap remains: the exact physical terminal/land
pattern shape could not be confirmed to match Coilcraft's own bracket-style recommended land
pattern for LPS4018 (coilcraft.com is unreachable from this session's network) — Vishay's
datasheet gives simple-rectangle pad dimensions that fit within Coilcraft's footprint envelope
but aren't a proven identical shape. See D-2026-08-31-08 in decisions.md for full detail.
**RESOLVED (2026-08-31):** Owner approved IFSC1515AHER330M01 despite the pad-shape
difference (Owner's own engineering judgment as PCB designer). See D-2026-08-31-09 in
decisions.md. BOM updated; cart top-up for a 10-assembly run in progress.

## UPDATED (2026-09-01): Owner's next-revision plan for obsolete/long-lead-time parts
Owner's stated policy: any part currently flagged obsolete, discontinued, or long-lead-time
(STM32G431CBU6 0-stock/52-week lead, SMM4F26A-TR manufacturer EOL, AS5600L-ASOM discontinued-
at-DigiKey with 68 units remaining, XT30(2+2)PB-M.G.B not carried by any of the three
distributors) will be replaced on the next PCB revision rather than re-sourced for repeat runs
of the current design. This is a design-level decision, not a procurement action — no BOM or
cart changes needed for the current 10-assembly order, which is already placed using the
existing/current-stock parts.

**Specific next-rev decision — U3 AS5600L-ASOM (I2C magnetic rotary encoder, ams OSRAM):**
Owner will switch to an SPI-interface AS5600-family part from the same manufacturer with higher
resolution (e.g. AS5047P/AS5048A-class parts) on the next revision. Note for whenever this rev
is designed: ams OSRAM's SPI angle-sensor parts are commonly TSSOP-14/16 packages, a different
footprint and pin-out from AS5600L-ASOM's 8-SOIC/I2C footprint, and will need the I2C-vs-SPI bus
change carried through firmware as well as layout. Flagging now so it isn't rediscovered as a
surprise at next-rev layout time; no research done yet, no candidate part number selected.

**LED (LNJ347W83RA/LT QH9G-Q2OO-25-2Z4Y):** Owner will find a replacement themselves — see
inline update above. No CKE action.

This does not change anything about the order already placed. See D-2026-09-01-03 in
decisions.md.

## NEW (2026-09-01): Firmware port delta — reference Recoil firmware vs. this board's actual wiring
Owner asked to start adapting BHL's Recoil firmware to this board. CKE cross-referenced the
firmware source against the netlist; full detail in `firmware_port_delta.md`. Three new,
genuinely unresolved items surfaced (not guessed at):
- **CAN termination control path unclear.** U1's select pin ("S1") has no obvious MCU GPIO
  driver visible in the netlist. Needs the schematic drawing or a direct answer on which pin
  (if any) drives it. Relevant to D-2026-08-31-05/06.
- **LAN9252 (SPI EtherCAT PHY) role unconfirmed.** Full SPI+control signal set on U8 with no
  reference-firmware equivalent. May be the previously-flagged off-board J9/J10 module, not
  confirmed — affects whether this is in scope for the firmware port at all.
- **BEMF1/2/3, GPIO_BEMF, STATUS pins — no equivalent in reference firmware.** Grepped the
  entire Recoil source tree for bemf/back-emf/sensorless, zero matches. Purpose unknown.
Also flagged as the highest-consequence item: current-sense scaling (`ADC_OPAMP_CURRENT_
COEFFICIENT`) cannot be carried over from the reference — this board's current-sense chain
looks like two stages (STDRIVE101TR's own amps + the MCU's internal opamps), needs the
STDRIVE101TR datasheet gain equation worked through with this board's actual resistor values
before any current-loop code is trusted. Bus-voltage divider ratio also not yet traced from
the schematic (only the ADC pin, PA0, is confirmed). **Owner/EE decision or evidence needed**
on all of the above before firmware is written for those specific subsystems. See
D-2026-09-01-07 in decisions.md.

## UPDATED (2026-09-01): Firmware direction changed to clean-sheet rewrite; two of the three port-delta items resolved/deferred
Owner's follow-up to the firmware port delta above:
- **CAN termination control path — RESOLVED.** Owner confirmed directly: "CAN-termination
  switch's control pin will work." Tier 1 (Owner self-report), no further pin-level detail
  given. Closes the "which MCU pin drives U1's S1" open question from the delta doc.
- **LAN9252 (SPI EtherCAT PHY) role — DEFERRED, not resolved.** Owner: "Don't worry about the
  LAN9252 for now, that's a project for later." Explicitly out of scope for the current
  firmware work; not a blocker, not closed, just parked.
- **BEMF1/2/3/GPIO_BEMF/STATUS pins — still genuinely unresolved,** unaffected by this update.
- **Framing change:** the "port/adapt Recoil's code" approach from D-2026-09-01-07 is
  superseded. Owner: "let's start from scratch and develop everything from the start for this
  new board... concept wise we should use FOC but the firmware doesn't need to be the same or
  a copy of it... this is a custom board so we can rewrite everything as we see fit." New
  firmware will be an original clean-sheet implementation, FOC (Field-Oriented Control) as the
  control-algorithm family only (matching BHL's own architectural choice), not a derivative of
  Recoil. `firmware_port_delta.md`'s hardware/pin findings remain valid reference material —
  this board's actual wiring didn't change — only the "copy Recoil's code" framing is dropped.
- **New system fact:** the CAN bus on this board communicates with an NVIDIA Jetson (Orin)
  Nano Super, not BHL's documented BeeLink N95 NUC (see
  04_projects/Berkeley_Humanoid_Lite/stack_map.md, Layer 3). Whether the CANOpen-inspired
  protocol BHL documents should carry over to this new host, or is also open for redesign,
  was not stated by Owner — **flagged as an open question**, not assumed either way.
- Owner asked CKE to explain how to use Claude Code (Anthropic's CLI coding agent) together
  with this Cowork session for the actual STM32 embedded development work.
See D-2026-09-01-08 in decisions.md.

## UPDATED (2026-09-03): FDCAN bitrate computed (1 Mbps); CAN_TERM naming cross-reference strengthens (not closes) termination-pin item
Re-read of main.c (confirmed identical to the copy already on file) yielded two new findings by
direct analysis of its FDCAN/clock register values, not new source material: (1) the reference
firmware's FDCAN nominal bitrate computes to exactly 1 Mbps (from NominalPrescaler/TimeSeg
values and the 160MHz SYSCLK, cross-checked against motor_controller_conf.h's own comment) —
useful default for Jetson-side `ip link ... bitrate 1000000`, to be verified against real bus
behavior once hardware is up; (2) the reference firmware's `GPIO_CAN_TERM_Pin` name matches the
netlist's own "CAN_TERM" net name at U8 pin 3, corroborating (not proving) that this is the pin
behind Owner's D-2026-09-01-08 confirmation. U1 pin 4 ("S1") remains unexplained by any source
on file. The CAN-ID bit-packing item (D-2026-09-03-02/03) is UNCHANGED — main.c's `APP_init()`/
`APP_main()` are declared, not defined, in this file; that logic is still not on file. See
D-2026-09-03-04 in decisions.md.

## NEW (2026-09-03): Firmware design phase open items — for Embedded Firmware Engineer / Motor Controls Engineer, not CKE
Tracked in full in `firmware_design_kickoff.md`. Summary list (distinct from CKE's own KGRs
above, though items 6 below overlap with KGR-20260830-01/02):
1. PWM generation scheme given the STDRIVE101TR's 6 independent gate-driver input lines and UL
   landing on PC13 (timer AF capability unconfirmed).
2. Current-sense gain chain — needs the STDRIVE101TR datasheet gain equation (file on hand,
   design/incoming/stdrive101.pdf, not yet read against this question) worked through with the
   actual board resistor values.
3. Bus-voltage divider ratio — not yet traced from the schematic (only the PA0 ADC pin is
   confirmed).
4. Safety/fault philosophy for the new design — a fresh decision, not inherited from any
   reference.
5. CAN task/dispatch architecture — protocol content is fully specified; the C implementation is
   a fresh design.
6. Blocked on KGR-20260830-01 (motor current rating) and KGR-20260830-02 (battery voltage/
   chemistry) for final current-loop and voltage-threshold numbers.
See D-2026-09-03-06 in decisions.md and firmware_design_kickoff.md for full detail.

## NEW (2026-09-05): SPI2/LAN9252 configuration deferred — current phase interfaces over CAN, not EtherCAT
Owner clarified: the current firmware phase uses **CAN bus** as the host interface (per the
existing BHL-carryover CAN protocol work, D-2026-09-03-01/05). The LAN9252 (EtherCAT PHY) is a
later phase — its pins are reserved/mapped in CubeMX (SPI2 + control GPIOs) so nothing else can
claim them, but no driver work is planned yet.

**Revisit when LAN9252 work actually begins:**
- SPI2's Prescaler=/8 (20MHz Baud Rate) is CKE's own conservative placeholder (see
  D-2026-09-05-03 in decisions.md) chosen only to clear a CubeMX invalid-parameter warning at
  the new 160MHz clock — not a value derived from an actual LAN9252 driver's needs. Once a real
  driver exists, this should be reconsidered: up to 80MHz is supported by the LAN9252 if the
  driver commits to only FASTREAD/WRITE/dual/quad instructions and never the plain 30MHz-capped
  READ instruction.
- SPI2's other Advanced Parameters (NSSP Mode, NSS Signal Type=Software, CRC Calculation) were
  not cross-checked against the LAN9252 datasheet this session — only Data Size and Baud Rate
  were verified as wrong and fixed.
- General note: nothing about the LAN9252/SPI2 pin reservations should be treated as validated
  end-to-end (no driver, no EtherCAT stack work, no interrupt handling for LAN9252_nINT) — this
  is intentionally a "claim the pins, decide later" state per the Owner's original instruction.

## UPDATED (2026-09-07): Current-sense gain chain task explicitly handed off to Embedded Firmware Engineer / Motor Controls Engineer — confirmed unblocked; OPAMP PGA settings queued behind it
Item 2 from the 2026-09-03 firmware design phase list (above) is not gated on KGR-20260830-01/02
(those only affect final current-loop/voltage-threshold tuning, not the gain-chain math itself).
Owner has explicitly tasked this out: work `design/incoming/stdrive101.pdf`'s current-sense-amp
gain equation against the actual resistor values in `design/incoming/Motor Driver BOM.xlsx`
(both files confirmed present). Do not reuse the reference firmware's `gain=16` constant without
recomputing. Once resolved, OPAMP1/2/3 PGA gain settings in the CubeMX project (left generic per
D-2026-09-05-01) can be set from the result. See decisions.md D-2026-09-07-01.

## UPDATED (2026-09-07): Current-sense gain chain — topology corrected, still not closed; new sub-item: OPAMP Mode likely needs to change from Standalone to PGA
Per decisions.md D-2026-09-07-02: the earlier assumption of a "STDRIVE101TR gain equation" was
wrong — that IC has no internal current-sense amplifier (its OUT1/2/3 pins are the motor phase
terminals used for BEMF sensing; its only current-related feature is a fixed-threshold
overcurrent comparator, already defeated/unused in this design). The real (and only) gain stage
is the STM32G431's own internal OPAMP1/2/3, fed by an external resistor level-shift network
(R64/67/80 per phase) off the shunt resistors (R54/55/56). This item is now much better
characterized (network transfer function derived from sourced netlist+BOM values) but is
**still open** on two counts:
1. CubeMX's OPAMP1/2/3 Mode is currently "Standalone Internally connected_IO," which appears
   inconsistent with the netlist (no VOUT-to-VINM feedback resistor exists — VINM is grounded).
   The STM32G431 datasheet's PGA gain options (2/4/8/16/32/64 non-inverting) suggest Mode should
   be changed to PGA. Not yet actioned in CubeMX (Owner will make CubeMX changes).
2. The specific PGA gain value and final ADC-counts-to-amps coefficient remain blocked on
   KGR-20260830-01 (motor/actuator current rating, High, still OPEN) — unchanged.
Also flagged, not yet requested: the on-file STM32G431.pdf is the datasheet, not the full
RM0440 reference manual — a KGR for RM0440 would raise confidence on exactly how "Standalone
with no feedback resistor" behaves versus PGA mode, if Owner wants that closed before the Mode
change is committed.

## UPDATED (2026-09-07): KGR-20260830-01 (motor current rating) — Owner-directed estimate now available; OPAMP PGA gain selection unblocked (still needs bench validation to fully close)
Per decisions.md D-2026-09-07-04: ~10-15A continuous / ~25-35A peak per phase, for the MAD
M6C12 150KV motor, triangulated from BHL's own bench test, BHL's deployed firmware ADC scaling
constant, and this board's own shunt/MOSFET thermal ceilings (all three independently land in
a consistent ~20-35A band). This is an EXPERIMENTAL-classified estimate, not a manufacturer
spec — KGR-20260830-01 stays Researching, not Closed. It is now sufficient to proceed with
selecting an OPAMP1/2/3 PGA gain (2/4/8/16/32/64, per D-2026-09-07-02/03) targeting ~30A
full-scale ADC deflection using this board's own resistor network (R64/67/80, D-2026-09-07-02).
Recommend closing the KGR for real via a bench thermal test once hardware is available.

## NEW (2026-09-07): D20 TVS standoff margin now thin (~3.1%), not exceeded — spun off from the now-closed KGR-20260830-02
With the battery confirmed as 6S1P LiPo (max 25.2V at full charge, decisions.md D-2026-09-07-08),
D20 (SMM4F26A, 26V standoff) is no longer exceeded (previous worst-case 7S Li-ion assumption of
29.4V had exceeded it by ~13%), but the remaining margin is only ~3.1% ((26-25.2)/26). This is
thin for a transient-suppressor standoff voltage. Needs Independent Design Reviewer judgment:
accept as-is, or upsize D20 in a future revision. Not a blocker for bring-up at this point, but
should not be silently forgotten either. Separately (not a new item, just re-noted): the bus-
voltage-sense divider's ~34.3V ADC full-scale ceiling is now oversized relative to the actual
25.2V pack max (1.36x headroom) — a minor resolution inefficiency, not a safety concern.

## NEW (2026-09-07): FDCAN1 message filter — CubeMX-side prerequisite (StdFiltersNbr) not yet applied; actual filter is an application-code task, not a CubeMX setting
Per decisions.md D-2026-09-07-09: CubeMX has no field for the filter's actual ID/mask content —
only `StdFiltersNbr`/`ExtFiltersNbr` (currently 0/0), which just reserve filter RAM slot count.
Owner should raise `StdFiltersNbr` to 1 in CubeMX (ExtFiltersNbr stays 0, Standard ID only).
The real filter — BHL's own reference uses a deliberate accept-all mask filter (FilterID1=0,
FilterID2=0, routed to RXFIFO0) with all per-device/per-function filtering done in software in
the RX callback — is application code and belongs with the CAN task/dispatch architecture
(Section 5 Item 5 of firmware_design_kickoff.md), which the Owner has explicitly deferred.
Recorded here so the accept-all pattern isn't reinvented differently when that work starts.

## NEW (2026-09-07): FDCAN1 has no NVIC interrupt enabled — expected/deferred, not a new defect
Per decisions.md D-2026-09-07-11: no FDCAN IRQ handler in `stm32g4xx_it.c`, no
`HAL_NVIC_EnableIRQ()` in `HAL_FDCAN_MspInit()`. Consistent with the CAN task/dispatch
architecture (Section 5 Item 5) being explicitly deferred by the Owner — recorded as a verified
fact of the current generated code so it isn't mistaken for an oversight later, not something
requiring action now.

## OPEN (2026-09-10): Item 4 sub-decision 2 — bus over/undervoltage threshold values and response action
Owner adopted Option A (BHL's exact pattern) for Item 4 sub-decisions 1 (watchdog timeout, see decisions.md
D-2026-09-10-01) and 3 (active fault reporting stays passive, see D-2026-09-10-02, plus a new reserved
FrameFunction placeholder added at Owner's request). Sub-decision 2 (bus over/undervoltage) turned out to have
no BHL precedent to adopt: direct source review (decisions.md D-2026-09-10-03) found BHL defines the
threshold parameters and an ERROR_OVER_VOLTAGE bit but never actually wires up the comparison/response logic
anywhere in the reviewed source. Genuinely open, needs Owner input on:
1. Actual undervoltage/overvoltage threshold voltages for the confirmed 6S1P pack (19.2V min / 25.2V max,
   D-2026-09-07-08), given the bus-voltage divider is now fully characterized (D-2026-09-07-21).
2. What the firmware does when a threshold is crossed (hard PWM disable / MODE_DAMPING ramped shutdown,
   matching the watchdog response for consistency / flag-only with no automatic action).
Not fabricable from BHL source — asked Owner directly in chat 2026-09-10 rather than guessing at
safety-relevant setpoints.

## NEW (2026-09-10): Embedded Firmware Engineer integration pass -- CAN dispatch/current-sense drafts, PWM output stage, AS5600L encoder driver, mode state machine, bus-voltage path, and persistent config storage all now in Core/Src, Core/Inc, compiling cleanly
See decisions.md D-2026-09-10-05/06/07 for full detail. Summary of new open items surfaced by this pass (distinct from the already-open items above):
- **TIM1 DeadTime=0 / BreakState=DISABLE, flagged for Motor Controls Engineer / Owner review before ever calling `MotorHAL_enablePWM()` on real hardware.** `main.c`'s CubeMX-generated `MX_TIM1_Init()` correctly matches the decided Period/RepetitionCounter/CenterAligned1/CH4-TRGO values (D-2026-09-07-14), but its `TIM_BreakDeadTimeConfigTypeDef` was left at CubeMX defaults: `DeadTime = 0`, `BreakState/OSSR/OSSI = DISABLE`. With TIM1's hardware complementary-output feature driving all 6 STDRIVE101TR gate lines directly, zero dead time between a channel's high-side/low-side complementary outputs is a real shoot-through risk. This was never part of the D-2026-09-07-13/-14 decision and has not been assigned a value by anyone. Per the Embedded Firmware Engineer's charter ("flag anything that touches... power-stage assumptions" for the Motor Controls Engineer's input), this is flagged, not fixed -- needs a dead-time value derived from STDRIVE101TR's actual switching characteristics (propagation delay, rise/fall time) before PWM output is ever enabled with the gate driver connected.
- **`docs/decisions.md` D-2026-09-10-04 is referenced by `CLAUDE.md`'s hardware quick-reference section (the PC13/14/15 3mA-sink/2MHz-limited pin domain note) but does not exist anywhere in `decisions.md`.** Not authored by this role (Embedded Firmware Engineer) since the underlying research/citation is CKE's to supply, not something to fabricate. Flagging as a documentation gap for whoever owns that decision log entry to fill in, rather than silently working around the missing citation. The underlying hardware fact itself (PC13/14/15 pin-domain current/speed limit) is still treated in code/comments as needing a bench check once boards arrive, consistent with CLAUDE.md's own framing.

## NEW (2026-09-10): Motor Controls Engineer FOC pass -- current/position controllers, commutation math, TIM1 10kHz ISR wiring, flux-angle calibration sequence implemented
See decisions.md D-2026-09-10-08 through -13 for full detail. Updates/closes some items above, surfaces new ones:
- **TIM1 DeadTime=0 item (above): STILL OPEN, now formally escalated rather than just flagged.** This role searched all of `docs/` for an STDRIVE101TR turn-on/turn-off propagation-delay spec to compute a real DTG value and found none anywhere (D-2026-09-10-13) -- genuinely no BHL/datasheet answer to adopt, same category as the bus over/undervoltage threshold gap below. **Needs Owner input (either a real STDRIVE101TR datasheet timing figure, or a directly-supplied dead-time value) before any bench power-up with the gate driver connected** -- every FOC code path that applies real PWM depends on `MotorHAL_enablePWM()`, which depends on this.
- **`HAL_TIM_PeriodElapsedCallback`'s TIM1 branch is now implemented** (`mode_state_machine.c`, calls `FocController_tick()`) -- closes the item above about extending rather than duplicating this callback.
- **TIM1 NVIC priority is now decided: 2** (numerically lower/more urgent than TIM2's 3 and FDCAN1's 5) -- closes the "not yet cross-checked" placeholder note above. Still only bench-relevant once hardware exists; not verified with a scope/logic analyzer.
- **New finding: TIM1's update interrupt and ADC1/ADC2's injected conversions were never actually STARTED anywhere in the codebase** (no `HAL_TIM_Base_Start_IT(&htim1)`, no `HAL_ADCEx_InjectedStart()` calls existed before this pass) -- the current-sense chain and the 10kHz tick would not have worked even with the ISR callback branch and NVIC priority in place. Fixed in `main.c` (D-2026-09-10-10). Also found and fixed: a `HAL_TIM_Base_MspInit()` TIM1 branch would have been dead code (that callback is never invoked for `htim1` given how `MX_TIM1_Init()` calls `HAL_TIM_PWM_Init()`, not `HAL_TIM_Base_Init()`) -- the NVIC enable was placed in `HAL_TIM_PWM_MspInit()`'s existing TIM1 branch instead, which does fire.
- **New finding: `motor_hal.c`'s original `MotorHAL_getFeedback()` was not actually safe to call from the 10kHz ISR as its own doc comment claimed.** It called `AS5600_update()` (I2C) inline; this board's real I2C1 timing (~103kHz, decoded from `main.c`'s `hi2c1.Init.Timing`) means that call blocks ~800-900us -- 8-9x the entire 10kHz ISR budget. `as5600.h`'s own doc comment had already flagged this as unsafe for ISR use, pre-dating this fix. Resolved (D-2026-09-10-11) by decoupling: `MotorHAL_getFeedback()` no longer touches I2C (ISR-safe now); a new `MotorHAL_pollEncoder()` does the actual I2C read and must only be called from the main loop (now wired into `main.c`'s `while(1)`). **Root cause not fixed (out of Motor Controls Engineer's mandate, driver-layer):** `as5600.c` is fully blocking/polling I2C with no DMA or interrupt-driven transfer -- `reference/BHL_Recoil/encoder.h`'s own doc comment suggests BHL's real (unsupplied) driver streams reads and is much faster. **Flagged as a good follow-up for the Embedded Firmware Engineer:** a DMA- or interrupt-driven AS5600L I2C driver would remove the main-loop-vs-ISR split entirely and let the position loop run closer to its nominal 2kHz rate instead of the ~1-1.1kHz this main-loop-polling architecture can actually achieve.
- **Pole-pairs default changed from 1 to 14** (`motor_hal.c`, `config_store.c`) -- sourced from `reference/BHL_Recoil/motor_profiles.h`'s `MOTORPROFILE_MAD_M6C12_150KV` profile per the same evidence already on file (D-2026-09-07-04), explicitly still NOT a confirmed spec for this board's actual motor (D-2026-09-10-09). Current-loop PI gains and the motor torque constant are derived from the same motor-profile assumption -- if the motor identity is later confirmed wrong, all of these need revisiting together.
- **Current-limit placeholder (`config_store.h`'s `current_limit_placeholder_mA`, 5A) is now actually read and enforced** by `CurrentController.i_limit` (via `FocController_init()`) -- closes the "nothing currently reads/enforces this field" note from D-2026-09-07-07/the config_store entry above. Still the same conservative placeholder, KGR-20260830-01 still open.
- **No writable CAN/SDO parameters exist yet for live control targets** (torque/velocity/position/current setpoints). `foc_controller.h` exposes setter functions (`FocController_setTorqueTarget()` etc.) ready for CAN wiring, and a handful of new READ-ONLY telemetry parameters were added to `main.c`'s SDO table (`PARAM_CURRENT_CONTROLLER_I_Q/D_MEASURED`, `PARAM_POSITION_CONTROLLER_TORQUE/VELOCITY/POSITION_MEASURED` -- new IDs added to `can_dispatch.h`'s `CANDispatch_Parameter` enum, matching BHL's numeric IDs exactly), but target-SETTING was deliberately left unwired this pass, matching `can_dispatch.c`'s own stated reason for leaving `FUNC_RECEIVE_PDO_2`/`_PDO_3` unimplemented (needs Item 4 fault-philosophy coordination first, since a PDO/SDO write sets a live control target). **Needs coordination with the Embedded Firmware Engineer** to wire actual host control once that's ready.
- **Calibration sequence implemented** (`foc_controller.c`'s `runCalibrationSequence()`, D-2026-09-10-12), triggered non-blocking from `mode_state_machine.c`'s `MODE_CALIBRATION` case, serviced blocking from `main.c`'s main loop. Deliberately does NOT build BHL's per-LUT-entry cogging-compensation table (RAM/complexity tradeoff, see decisions.md) -- only a single scalar flux offset. All numeric constants (target current, voltage ramp step, sweep step count/delay, bail-out fraction) are this role's own conservative first-cut choices, NOT bench-validated.
- **Build state confirmed (this pass):** `cmake --preset Debug && cmake --build --preset Debug` succeeds cleanly (zero warnings, `-Wall` enabled) from a full reconfigure+rebuild, including all new modules (`foc_math`, `current_controller`, `position_controller`, `foc_controller`). RAM usage 3512B/32KB (10.7%), FLASH 54788B/126KB (42.5%). Nothing in this pass has been tested on real hardware -- compiled-but-unverified-on-hardware, same as every other pass to date.

## NEW (2026-09-11): TIM1 dead-time gap de-escalated -- real STDRIVE101TR/STL220N6F7 datasheet timing data found, computed recommendation supplied
See decisions.md D-2026-09-11-01 for full detail. This is a status update to the "TIM1 DeadTime=0 item" entries above (2026-09-10, both the Embedded Firmware Engineer's original flag and the Motor Controls Engineer's D-2026-09-10-13 escalation) -- those entries are left as-is (append-only convention); this replaces their "no evidence exists anywhere" conclusion.
- **What changed:** D-2026-09-10-13's exhaustive grep was scoped to this repo's own `docs/*.md` files and correctly found nothing there -- it never opened the two manufacturer PDF datasheets already sitting in `design/incoming/` (`stdrive101.pdf`, `STL220N6F7.pdf`), which a markdown-only text search cannot see into. Reading both directly surfaced real switching-timing tables.
- **Confirmed:** this board's TIM1-complementary-PWM-into-6-independent-INHx/INLx-pins wiring means DT/MODE is grounded, the STDRIVE101TR's own internal dead-time generator is disabled, and dead time genuinely must come from `BDTR.DTG` in firmware -- same conclusion as before, now confirmed against the datasheet's own pin-mode description rather than inferred.
- **Recommended value:** `BDTR.DeadTime = 32` (~200 ns at this board's 160 MHz TIM1 clock, assuming default `CR1.CKD` -- needs Embedded Firmware Engineer confirmation), derived from real driver propagation-delay (max 120 ns) and MOSFET switching-time (typ-only, 68+35=103 ns turn-off / 41+45=86 ns turn-on) figures, roughly 2x the bare-minimum 97 ns calculated value to cover the FET data being Typ-only (no datasheet max) and this board's actual gate-resistor value being unconfirmed. Moderate-High confidence (~70%), NOT bench-validated.
- **Still needed:** (1) Embedded Firmware Engineer to actually write `DeadTime`/confirm `CKD` into `MX_TIM1_Init()`'s `sBreakDeadTimeConfig` in `main.c` -- not done by this entry, which supplies the number/derivation only; (2) a scope check across each half-bridge's GHS/GLS nodes once boards exist, before trusting this at full bus voltage/current; (3) `BreakState=TIM_BREAK_DISABLE` remains a separate, still-untouched fault-philosophy question; (4) the board's actual gate-resistor value, to validate against the FET datasheet's R_G=4.7Ω test condition.

## NEW (2026-09-11): Code review pass on the Motor Controls Engineer's FOC implementation -- 5 findings, NONE fixed yet (append-only: this entry records what was found, not a fix)
Ran `/code-review` against the working-tree diff covering `foc_math.c`, `current_controller.c`, `position_controller.c`, `foc_controller.c`, and the supporting wiring changes (`main.c`, `mode_state_machine.c`, `motor_hal.c/.h`, `stm32g4xx_hal_msp.c`, `stm32g4xx_it.c`, `can_dispatch.h`) from the 2026-09-10 Motor Controls Engineer FOC pass (item above). Ranked most-severe first:
1. **Dead-time=0 is now actually reachable, not just latent.** This diff is the first code that calls `MotorHAL_enablePWM()` while driving real commutated voltage (`runCalibrationSequence()` and `FocController_tick()` in closed-loop modes). Cross-reference: the dead-time value itself was de-escalated with a real recommendation in the entry directly above this one (`BDTR.DeadTime = 32`, ~200ns) -- that fix is still unapplied to `main.c` as of this entry, so the hazard this finding describes is still live.
2. **`foc_controller.c`'s `runCalibrationSequence()` (~line 146) never re-checks `ModeStateMachine_getMode()` during its multi-second blocking sweep.** A host-issued mode change mid-calibration (e.g. NMT to `MODE_IDLE`) disables PWM out from under the still-running sweep via the FDCAN ISR, but the sweep keeps running against a now-coasting rotor and unconditionally persists the resulting garbage `flux_offset`/`pole_pairs` to flash via `ConfigStore_save()` at the end, with no error flagged.
3. **`foc_controller.c`'s decimated position/velocity loop (~line 308) divides the position delta by a fixed nominal dt, not the encoder's real (slower, variable, ~1-1.1kHz) main-loop-polled refresh rate.** When a sample is stale, velocity reads near-zero despite real motion; when a fresh sample lands late, velocity reads roughly 2x too high that tick -- feeds spurious `torque_setpoint` spikes into `MODE_VELOCITY`/`MODE_POSITION`.
4. **Anti-windup gate in `current_controller.c` (~line 101) and the duplicated pattern in `position_controller.c` (~line 146) compares the new error's sign against the integrator's own sign, not against the actual output-saturation direction.** Can fail to halt integration in the specific case (proportional term dominating, opposite sign, output already saturated) that clamped-integration anti-windup exists to catch.
5. **Voltage-override debug modes (`MODE_VQD_OVERRIDE`/`MODE_VALPHABETA_OVERRIDE`/`MODE_VABC_OVERRIDE`, `foc_controller.c` ~line 333) apply host-settable voltage targets with no v_bus-derived magnitude clamp**, unlike the closed-loop current controller's `v_bus/sqrt(3)` limit -- an out-of-range target silently distorts the output waveform (post the final duty clamp) instead of being bounded predictably.
None of these have been fixed as of this entry. Not yet assigned to a role -- findings 2-5 read as Motor Controls Engineer fixes (their own modules); finding 1 is cross-cutting (depends on the Embedded Firmware Engineer applying the already-computed dead-time fix from the entry above).

## NEW/RESOLVED (2026-09-11): independent read-only verification of a separate 16-finding firmware review; 10 findings fixed, 3 skipped pending Owner fault-philosophy input
Owner requested an independent, read-only re-verification (not accept-on-faith) of 16 findings from
a firmware review covering `main.c`, the HAL implementation, the linker script, and RM0440/the
STM32G431 datasheet as authoritative hardware references -- then, in a follow-up, asked for only
the findings fixable without Owner input or real-hardware bench testing to actually be fixed. See
decisions.md D-FW-2026-09-11-15 for the full verification trace (primary-source citations,
BHL cross-checks, exact code locations) and fix rationale for each of the 10 below.

**Fixed (10):**
1. **OPAMP1-3 never enabled** -- `HAL_OPAMP_Start()` added (was configured via `HAL_OPAMP_Init()`
   only; confirmed via HAL source that `OPAMP_CSR_OPAMPxEN` is set only in `_Start()`).
2. **TIM1 CH4 `TIM_OCMODE_TIMING` ("Frozen") likely didn't drive TRGO** -- changed to
   `TIM_OCMODE_PWM1`, confirmed via RM0440's own OC1M description and a direct comparison against
   `reference/BHL_Recoil/main.c`'s CH4 config (BHL uses PWM1, never Frozen, for this same channel --
   this repo's own D-2026-09-07-14 "matches BHL exactly" claim was wrong for this one field). **NO
   PIN TOUCHED** -- CC4E (channel output enable) was and remains 0, so CH4 still has no physical pin
   regardless of OCMode; only the internal TRGO-source signal (`oc4ref`) behavior changes. **Needs
   bench confirmation** (scope/logic-analyzer on TRGO or the ADC injected-conversion-complete flag)
   once hardware exists.
3. **VOPAMP ADC sampling time (62.5ns) below datasheet minimum (200ns)** -- raised to
   `ADC_SAMPLETIME_12CYCLES_5` (312.5ns) for all 3 VOPAMP channels. Confirmed via STM32G431.pdf
   Table 74's `TS_OPAMP_VOUT` spec. Note: BHL uses the same original (too-short) setting -- inherited,
   not introduced here.
4. **ADC1/2 never calibrated** -- `HAL_ADCEx_Calibration_Start()` added for both, before
   `HAL_ADCEx_InjectedStart()` (RM0440: calibration requires ADEN=0).
7. **Flux-offset calibration incorrectly arithmetic-averaged wrapped angles** -- replaced with a
   proper circular mean (`atan2f` of summed cos/sin components), which doesn't collapse toward the
   wrong answer when the true offset is near the +-pi wrap boundary the way a plain wrapped-scalar
   average does.
8. **`ModeStateMachine_setMode()` reentrancy race (CAN/watchdog mode-transition race)** -- entire
   function body wrapped in a PRIMASK-save/restore critical section, closing a broader race than the
   earlier `s_mode`-ordering fix addressed (a watchdog-triggered emergency stop could previously be
   silently undone by a preempted-and-resumed CAN-triggered mode change).
10. **Foreground test-and-clear of flash-request flags could lose a request** -- each flag is now
    taken via an atomic (PRIMASK-protected) read-and-clear.
11. **Config store lacked torn-write/semantic protection** -- `reserved0` repurposed as a CRC32 over
    the payload fields (struct size unchanged), checked alongside magic/version on load; added
    range/finite checks for `device_id`/`pole_pairs`/`flux_offset_rad`/`watchdog_timeout_ms` as
    defense-in-depth. (`bus_under/overvoltage_threshold_v` and `current_limit_placeholder_mA`
    deliberately NOT range-checked -- neither is read/enforced anywhere yet, nothing to validate
    against.)
12. **Watchdog timeout arithmetic could underflow/overflow** -- clamped to `[10,60000]` ms in both
    `configureWatchdogTimer()` and `ModeStateMachine_setWatchdogTimeoutMs()`, independent of what any
    caller (including the now-also-fixed ConfigStore path) validated.
13. **Ignored HAL return values** -- `main.c`'s boot-time `HAL_ADCEx_InjectedStart`/
    `HAL_TIM_Base_Start_IT(&htim1)` now route to `Error_Handler()`; `mode_state_machine.c`'s
    `HAL_TIM_Base_Init`/`Start_IT(&htim2)` now set `ERROR_INITIALIZATION_ERROR`.
14. **CAN TX error handling** -- `HAL_FDCAN_AddMessageToTxFifoQ()`'s return is now checked, setting
    a new `CAN_ERROR_TX_FAULT` bit on failure. (RX-side length/DLC validation was independently
    reviewed and found to already be reasonably thorough -- not the "incomplete" framing the
    original finding implied. SDO-write value-range validation still has no reachable path to
    protect, since no `s_param_table` entry is writable yet -- not scaffolded prematurely.)
15. **Interrupt masking didn't preserve caller's PRIMASK** -- **this was a gap in code this same
    role added earlier in this session**, not legacy code. `bus_voltage.c`'s `BusVoltage_read()` and
    `mode_state_machine.c`'s `ModeStateMachine_setErrorBits()` both converted from bare
    `__disable_irq()`/`__enable_irq()` to `__get_PRIMASK()`/`__set_PRIMASK()` save/restore; the new
    critical sections added for findings 8 and 10 above used the correct pattern from the start.

**Skipped, per Owner instruction to fix only what doesn't need Owner input or bench testing:**
5. **Energized modes enterable before valid calibration** and 6. **control/calibration can use
   stale/faulty encoder data ungated** -- both need a fault-philosophy decision (hard block vs. soft
   warning vs. other), same category as the still-open bus over/undervoltage item above.
9. **Flash erase can suspend the 10kHz loop ~22-24.47ms with no mode gate** -- confirmed broader
   than originally scoped (host-triggerable at any time via `FUNC_FLASH`, not just calibration's own
   save) -- the mode-gating policy itself (refuse/defer/queue) is a fault-philosophy decision.
16's full architectural fix (bus-voltage onto an injected ADC channel, matching current-sense's
   pattern) is a bigger CubeMX-touching change, also not attempted this pass -- the PRIMASK part of
   16 (finding 15) IS fixed, reducing but not eliminating the underlying jitter source.

**PIN REMAPPING: NONE.** Confirmed and stated explicitly for every one of the 10 fixes above (see
decisions.md D-FW-2026-09-11-15's own per-finding "No pin touched" notes) -- no internal or external
pin was remapped, reassigned, or newly driven by any of this pass's changes.

`cmake --build --preset Debug` verified clean (zero warnings) after each fix, plus one final full
from-scratch `rm -rf build && cmake --preset Debug && cmake --build --preset Debug` (46/46 objects)
at the end of the pass.

## NEW (2026-09-12): Second independent verification pass (11-category Owner checklist) -- 4 confirmed defects fixed, see decisions.md D-FW-2026-09-12-01 for full evidence/rationale

**RESOLVED this pass:**
1. **AS5600L I2C address was the plain-AS5600 default (0x36), not AS5600L's actual default (0x40)**
   -- confirmed against the primary AS5600L datasheet found on disk (not previously available in
   this session). Every I2C transaction to the encoder would have NAK'd on real hardware; this is
   the most severe defect found across both verification passes. **Fixed:** `AS5600_I2C_ADDR` now
   `(0x40U << 1)`. Register map/byte-order/STATUS-bit-position claims independently re-confirmed
   correct against the same datasheet (only the address was wrong).
2. **Above open items 5 & 6, re-examined and now judged mechanically closable without new
   fault-philosophy input** (see decisions.md D-FW-2026-09-12-01 item 2's own "Note to Owner" --
   flagging that this reopens something previously marked skipped, please double-check the
   judgment): `ConfigStore_Data` gained a `calibration_valid` flag (set only on a genuinely complete,
   non-aborted, non-failed `runCalibrationSequence()`), and `MotorHAL_isEncoderHealthy()` was added
   (thin wrapper over the existing `s_encoder.fault` signal, no new threshold). `mode_state_machine.c`
   now refuses entry into POSITION/VELOCITY/TORQUE/CURRENT/VQD_OVERRIDE/VALPHABETA_OVERRIDE/
   VABC_OVERRIDE unless both are true, setting a new `ERROR_NOT_READY` bit otherwise. MODE_DAMPING is
   deliberately NOT gated (it's the safe fallback target; gating it risks the opposite failure).
   `runCalibrationSequence()` itself also gained 3 encoder-health checks (before the sweep starts,
   and once per sample in each direction) so a magnet dropout mid-sweep now fails the calibration
   (`ERROR_CALIBRATION_ERROR`, discard results, restore prior flux offset) instead of silently
   persisting a bogus flux_offset.
3. **Above open item 9, re-examined and narrowed to what's mechanically fixable now**: the
   CAN-triggered flash paths specifically (`CANDispatch_onFlashStoreRequested`/
   `onFlashLoadRequested`) now refuse to touch flash while `ModeStateMachine_isEnergized()` (new
   accessor, true for every mode except DISABLED/IDLE/DEBUG) and set a new `ERROR_FLASH_FAULT` bit
   instead -- REJECT policy chosen over defer/queue as the smallest, most bounded option. Does NOT
   touch `ConfigStore_save()`/`load()` themselves, so `runCalibrationSequence()`'s own
   end-of-sequence save is unaffected. `ConfigStore_save()` also now surfaces a `HAL_FLASH_Lock()`
   failure it previously discarded.

**STILL OPEN, unchanged or newly named this pass:**
- Bus over/undervoltage response (D-2026-09-10-03) -- unchanged, still needs Owner threshold/response
  decision.
- **Mode-transition/fault precedence** (finding #7 of this pass's checklist): the "a blocking fault
  takes precedence over every ordinary mode request, ordinary commands must not re-enable PWM"
  invariant is NOT enforced -- e.g. a CAN command can re-enter a closed-loop mode immediately after a
  watchdog-forced MODE_DAMPING, without the host ever clearing `ERROR_WATCHDOG_TIMEOUT`. This matches
  BHL's own adopted mechanism (D-2026-09-10-01) and this project's settled passive-fault-reporting
  decision (D-2026-09-10-02) exactly -- changing it would be a genuinely NEW fault-response-philosophy
  decision (unlike items 1-3 above), not a mechanical gap-closure. Needs Owner input: should any
  error bits be "blocking" (refuse ordinary mode changes until explicitly cleared), and if so which
  ones, and what clears them?
- ~~**Bus-voltage read inside the 10kHz ISR...**~~ **RESOLVED 2026-09-12, see decisions.md
  D-FW-2026-09-12-03 (SW-003) / docs/software_issues.md.** The transaction was moved to a
  main-loop-only `BusVoltage_service()`; the ISR now only reads a cached value. No CubeMX
  ADC-channel-grouping change needed after all -- the fix didn't require moving V_BUS onto the
  injected group, just moving WHEN the existing regular-group transaction runs.
- ~~**Current-offset calibration results are accepted unconditionally**...~~ **PARTIALLY RESOLVED
  2026-09-12, see decisions.md D-FW-2026-09-12-03 (SW-012) / docs/software_issues.md.**
  Exact-degeneracy, stuck-encoder, and NaN/Inf checks added (no threshold invented). A real
  numeric plausibility/coherence threshold against the gain chain's nominal bias is still open --
  logged as HW-003 in the new `docs/hardware_validation_issues.md`, needs bench noise data.
- **NEW top open item (2026-09-12): Mode-transition/fault precedence, formalized as SW-008.** Same
  substance as the "Mode-transition/fault precedence" item above (still unresolved, still needs
  Owner input) -- raised directly with the user during the 2026-09-12 pass; the user explicitly
  chose to defer again rather than authorize a minimal version. A ready-to-implement design is now
  documented in `mode_state_machine.h`'s `ModeStateMachine_clearError()` doc comment.

**PIN REMAPPING: NONE.** Confirmed for all 4 fixes above (decisions.md D-FW-2026-09-12-01's own
per-item "No pin touched" notes) -- item 1 changes an I2C wire-protocol address, not a pin; items 2-4
are pure software/state-machine logic.

## NEW (2026-09-12): Third independent verification pass (14-item Owner checklist SW-001..SW-014) -- 10 confirmed defects fixed (partial on 1), 1 already-fixed, 1 no-change-needed, 1 blocked-by-decision -- see decisions.md D-FW-2026-09-12-03

Full per-issue evidence, disposition, and verification now lives in two new dedicated logs rather
than this file's own inline format: **`docs/software_issues.md`** (SW-001..SW-014, all confirmed
software defects, dispositions, files changed) and **`docs/hardware_validation_issues.md`**
(HW-001..HW-007, everything needing real hardware -- final current rating, bus over/undervoltage
thresholds, calibration coherence threshold, phase order, dead-time, PC13 pin domain, DWT-under-
real-debug-probe). Future passes should update those two logs by issue ID rather than adding new
prose sections here.

**RESOLVED this pass:** SW-001 (per-boot current-offset readiness), SW-002 (continuous encoder
fault response in the tick), SW-003 (bus-voltage ISR polling, see above), SW-004 (encoder sample
coherence), SW-005 (encoder timestamp resolution, DWT microseconds), SW-006 (flash-during-
calibration PWM ordering), SW-009 (PWM enable/disable return values), SW-010 (CAN init sequencing),
SW-011 (current-limit structural validation), SW-012 partial (calibration-result degeneracy
checks, see above).

**STILL OPEN:** SW-008 (blocking-fault precedence -- see the top item above), bus
over/undervoltage response (D-2026-09-10-03, unchanged), HW-001 through HW-007 in the new
hardware-validation log.

**PIN REMAPPING: NONE.** Confirmed for every fix this pass (decisions.md D-FW-2026-09-12-03's own
summary) -- all pure software logic in hand-written `Core/Src`/`Core/Inc` files, plus edits
confined to pre-existing `USER CODE` markers in `main.c`. No `.ioc`/CubeMX-generated file touched.

Clean reconfigure + full rebuild (`cmake --preset Debug` then `cmake --build --preset Debug`)
verified: zero warnings, zero errors. New host-executable characterization tests
(`tests/test_pure_logic.c`, MSVC `cl.exe`): 26/26 pass.

## NEW (2026-09-12): Fourth independent verification pass (findings A-I + a new HAL_ADC_Stop defect) -- see decisions.md D-FW-2026-09-12-04 / docs/software_issues.md SW-015..SW-022

Independent senior-reviewer re-examination of the previous two passes' own work (bus-voltage
servicing, the DWT timestamp, calibration persistence, CAN RX handling) rather than new ground --
found and fixed a real regression from the immediately-prior pass (SW-017, DWT microsecond
wraparound) and a more severe pre-existing defect uncovered while verifying finding A's own stated
precondition (SW-016, `HAL_ADC_Stop()` could abort phase-current sensing / disable ADC1 --
predates both prior passes). Full details in `docs/software_issues.md`'s SW-015 through SW-022 and
`docs/hardware_validation_issues.md`'s HW-008 through HW-011 (plus updates to HW-003/HW-007) --
future passes should keep updating those two logs by ID rather than this file.

**RESOLVED this pass:** SW-015 (bus-voltage PRIMASK removed), SW-016 (HAL_ADC_Stop
injected-group/ADC1-disable defect), SW-017 (DWT wraparound regression from the prior pass),
SW-018 (encoder sample staleness, health/freshness kept separate), SW-019 (PWM-disable-failure
before flash write), SW-020 (calibration_valid rollback on save failure -- **reverses the prior
pass's SW-007 "no change" disposition**, see that entry's note), SW-021 (current-offset validity,
ADC-rail + injected-liveness proof), SW-022 (CAN RX failure reporting, redundant re-arm removed,
bounded FIFO drain added).

**STILL OPEN:** SW-008 (blocking-fault precedence, unchanged, still deferred), two Owner
decisions (SW-019's `ERROR_POWERSTAGE_ERROR` latching policy, SW-020's rollback-vs-two-flag
tradeoff), two reviewer questions with no response yet (SW-016's error-bit choice and
bus-voltage rate-limiting, both defaulted conservatively), HW-001 through HW-011 in the
hardware-validation log.

**PIN REMAPPING: NONE.** Confirmed for every fix this pass (decisions.md D-FW-2026-09-12-04's own
summary) -- all pure software logic (register-level HAL/LL calls, critical-section removal,
return-value checks, state-flag corrections) in hand-written `Core/Src`/`Core/Inc` files, plus
`main.c` edits confined to pre-existing `USER CODE` markers. No `.ioc`/CubeMX-generated file
touched.

Clean reconfigure + full rebuild (`cmake --preset Debug` then `cmake --build --preset Debug
--clean-first`) verified: 46/46 objects, zero warnings, zero errors. Host-executable
characterization tests (`tests/test_pure_logic.c`, MSVC `cl.exe`): 39/39 pass, including a new
case that reproduces the SW-017 bug directly to demonstrate the regression was real.

## NEW (2026-09-12): Fifth independent verification pass (findings 1-8, post commit `2040f10`) -- see decisions.md D-FW-2026-09-12-05 / docs/software_issues.md SW-023..SW-030

Follow-up independent-reviewer pass, 8 new findings, all 8 confirmed real defects and fixed. One
fix (SW-027) supersedes the previous pass's SW-020 "restore prior value" mechanism after tracing a
case (re-calibration of an already-valid unit) where restoring the flag vouched for live data that
was never actually persisted -- see SW-020's own entry for the superseding note. One fix (SW-028)
corrects a voltage/duty scale-factor bug that, while a byte-for-byte port of BHL's own reference
formula, was internally inconsistent with this codebase's own unity-gain inverse-Clarke and
`v_limit` convention -- this roughly doubles the real, physical loop-gain relationship the existing
(already-flagged-as-conservative) control gains were implicitly tuned against, logged as HW-014 for
bench retuning before further use. Full details in `docs/software_issues.md`'s SW-023 through
SW-030 and `docs/hardware_validation_issues.md`'s HW-012 through HW-016 -- future passes should
keep updating those two logs by ID rather than this file.

**RESOLVED this pass:** SW-023 (voltage applied after current-offset cal failure), SW-024 (flash
op / CAN mode-change check-then-act race, new atomic inhibit), SW-025 (encoder freshness
wraparound at `FocController_tick()`'s output gate, new wrap-immune tracker -- intentionally scoped,
`mode_state_machine.c`'s entry gate unchanged, see that entry), SW-026 (bus-voltage acquisition
failure now gates commutated output the same way encoder staleness does), SW-027 (calibration_valid
save-failure handling, supersedes SW-020's restore mechanism), SW-028 (voltage-to-duty conversion
scale-factor fix), SW-029 (position/velocity controller state now gated on encoder readiness, not
just final PWM output), SW-030 (ADC recovery-failure now diagnostically distinct from an ordinary
timeout).

**STILL OPEN:** SW-008 (blocking-fault precedence, unchanged), SW-019's `ERROR_POWERSTAGE_ERROR`
latching policy (unchanged), SW-020/SW-027's rollback-vs-two-flag tradeoff (SW-027 tightened the
default, the underlying Owner question is unchanged), bus over/undervoltage response
(D-2026-09-10-03, unchanged), HW-001 through HW-016 in the hardware-validation log.

**PIN REMAPPING: NONE.** Confirmed for every fix this pass (decisions.md D-FW-2026-09-12-05's own
summary) -- all pure software logic (critical-section additions, return-value checks, a new pure
helper function, a corrected arithmetic formula, a reordered guard condition) in hand-written
`Core/Src`/`Core/Inc` files. No `main.c` changes were needed this pass; no `.ioc`/CubeMX-generated
file touched.

Incremental rebuild (`cmake --build --preset Debug`, on top of the fourth pass's clean reconfigure)
verified: 46/46 objects, zero warnings, zero errors. Host-executable characterization tests
(`tests/test_pure_logic.c`, MSVC `cl.exe`): 47/47 pass, including bug-reproduction cases for
findings 3 and 6 demonstrating the old behavior was genuinely wrong, not just asserted fixed.

## NEW (2026-09-12): Third follow-up fix -- bus-voltage freshness reaccepted a frozen reading after DWT counter wrap -- see decisions.md D-FW-2026-09-12-08 / docs/software_issues.md SW-033

SW-026's bus-voltage freshness check used the same plain age arithmetic SW-025 had already proven
periodic for the encoder (frozen readings read "fresh" again every ~26.8s DWT wrap) -- reachable in
practice since an ADC-regular-group-specific failure can persist while everything else keeps
running normally, unlike a full main-loop stall. Fixed with the same SW-025 saturating tracker,
computed unconditionally every tick (not gated behind commutated-mode, which would have defeated
the fix), plus a new `BusVoltage_hasEverSucceeded()` latch closing the reviewer's additional
"track whether any sample ever existed" point. Supersedes HW-013's prior framing (retargeted to the
new tick-based budget). **RESOLVED:** SW-033. **PIN REMAPPING: NONE**. Clean full rebuild (46/46
objects); 51/51 host characterization tests pass, including a bug-reproduction case.

## NEW (2026-09-12): Fifth follow-up fix -- encoder recovery still computed elapsed time across an arbitrarily long dropout -- see decisions.md D-FW-2026-09-12-10 / docs/software_issues.md SW-035

SW-029's own doc comment wrongly claimed dt at the first post-recovery sample was "still the real
elapsed time across the whole gap" -- it isn't, since the underlying raw-cycle subtraction is only
valid modulo 2^32 (the same class of bug as SW-025/SW-033). A dropout longer than ~26.8s wraps into
a false, plausible-looking small dt, producing a spurious velocity estimate. Fixed by reseeding
(dt=0) instead of differentiating whenever any gap was detected since the last update -- this also
naturally prevents the velocity integrator from ingesting a bogus contribution at the recovery
instant (verified against `PositionController_update()`'s actual `dt_s`-gated structure).
**Explicitly NOT decided:** whether a long-enough dropout should invalidate accumulated position and
require an explicit recovery action before `MODE_POSITION` resumes -- a new Owner fault-philosophy
question, same category as SW-008/SW-019/SW-020, logged not invented. **RESOLVED:** SW-035. **PIN
REMAPPING: NONE**. Incremental rebuild clean; 56/56 host tests pass, including a bug-reproduction
case.

## NEW (2026-09-12): Sixth follow-up fix -- ADC recovery failure distinguished internally but never retained/exposed -- see decisions.md D-FW-2026-09-12-11 / docs/software_issues.md SW-036

SW-030's `BUSVOLTAGE_RESULT_RECOVERY_FAILED` distinction never survived past the single call that
produced it -- `MotorHAL_serviceBusVoltage()` collapses every failure into the same boolean, so a
recovery-itself-failed condition was indistinguishable from an ordinary start failure afterward.
Fixed the observability half (a new `BusVoltage_getLastResult()` retains and exposes the detail,
kept out of `motor_hal.h`'s public API per existing layering). **Explicitly NOT decided:** whether a
persistent failure should escalate to a new latched/explicit-recovery policy, or whether a full ADC
reinit should ever be attempted (needs cross-module coordination with current sensing) -- a new
Owner fault-philosophy question, same category as SW-008/SW-019/SW-020/SW-035, logged not invented.
**RESOLVED (partial):** SW-036. **PIN REMAPPING: NONE**. Incremental rebuild clean; 56/56 host tests
still pass (no new pure logic -- a retained-state accessor).

## Tombstones (context_budget.md S4, remove after 30 days)

- D-2026-09-03-05 RESOLVED 2026-09-27, see archive (UPDATED (2026-09-03): CAN protocol carryover decided; new open item — CAN ID bit-packing not yet confirmed)
- D-2026-09-03-05 RESOLVED 2026-09-27, see archive (UPDATED (2026-09-03): CAN ID bit-packing — partially resolved by can.c)
- D-2026-09-03-05 RESOLVED 2026-09-27, see archive (UPDATED (2026-09-03): can.h supplied — interface confirmed, bit-packing item unchanged)
- D-2026-09-07-12 RESOLVED 2026-09-27, see archive (NEW (2026-09-07): Current-sense signal path has no ADC consumer — OPAMP1/2/3 gain chain (this session's wor...)
- D-2026-09-07-14 RESOLVED 2026-09-27, see archive (NEW (2026-09-07): TIM1 has no real PWM period/trigger configured, blocks the new ADC injected-conversion sy...)
- D-FW-2026-09-11-07 RESOLVED 2026-09-27, see archive (NEW/RESOLVED (2026-09-11): `/code-review medium` follow-up pass on the just-committed FOC fix set -- 2 find...)
- D-FW-2026-09-11-08 RESOLVED 2026-09-27, see archive (NEW/RESOLVED (2026-09-11): `/code-review high` follow-up pass -- 2 more findings, both fixed same-session)
- D-FW-2026-09-11-09 RESOLVED 2026-09-27, see archive (NEW/RESOLVED (2026-09-11): `/code-review xhigh` follow-up pass -- `ERROR_ENCODER_FAULT` wired (passive repo...)
- D-FW-2026-09-11-12 RESOLVED 2026-09-27, see archive (NEW (2026-09-11): `/code-review xhigh` (multi-agent sweep) -- 15 findings, 2 fixed (independently verified ...)
- SW-031 RESOLVED 2026-09-27, see archive (NEW (2026-09-12): Follow-up fix -- `MODE_DAMPING` bypassed the SW-024 flash-operation inhibit -- see decisi...)
- SW-032 RESOLVED 2026-09-27, see archive (NEW (2026-09-12): Second follow-up fix -- calibration's own flash save never acquired the SW-024 reservatio...)
- SW-034 RESOLVED 2026-09-27, see archive (NEW (2026-09-12): Fourth follow-up fix -- calibration used unchecked/unrefreshed bus voltage at startup and...)
- SW-037 RESOLVED 2026-09-27, see archive (NEW (2026-09-12): Seventh follow-up fix -- calibration could reserve flash after a different calibration se...)
- SW-038 RESOLVED 2026-09-27, see archive (NEW (2026-09-12): Eighth follow-up fix -- controller resets ran after the flash inhibit was released, racin...)
- SW-039 RESOLVED 2026-09-27, see archive (NEW (2026-09-12): Ninth follow-up fix -- calibration held energized, unmonitored 100-500 ms settling interv...)
- SW-040 RESOLVED 2026-09-27, see archive (NEW (2026-09-12): Tenth follow-up fix -- encoder recovery avoided the false delta but resumed control using...)
- SW-041 RESOLVED 2026-09-27, see archive (NEW (2026-09-12): Eleventh follow-up fix -- ADC recovery-failure history was overwritten by the next start ...)
- SW-042 RESOLVED 2026-09-27, see archive (NEW (2026-09-12): Twelfth follow-up fix -- normal repeated encoder samples interrupted position/velocity ou...)
- SW-043 RESOLVED 2026-09-27, see archive (NEW (2026-09-12): Thirteenth follow-up fix -- encoder loss did not immediately invalidate the velocity-read...)
- SW-044 RESOLVED 2026-09-27, see archive (NEW (2026-09-12): Fourteenth follow-up fix -- a failed pre-sweep settling check could still start the forwa...)
- SW-045 RESOLVED 2026-09-27, see archive (NEW (2026-09-12): Fifteenth follow-up fix -- superseded calibration could still change the replacement sess...)
- SW-046 RESOLVED 2026-09-27, see archive (NEW (2026-09-13): Sixteenth follow-up fix -- rejected calibration completion could leave the temporary zero...)
- SW-047 RESOLVED 2026-09-27, see archive (NEW (2026-09-13): Seventeenth follow-up fix -- controller voltage limit did not account for the final duty ...)
- SW-048 RESOLVED 2026-09-27, see archive (NEW (2026-09-13): Eighteenth follow-up fix -- replacement calibration inherited temporary parameters from t...)
- SW-049 RESOLVED 2026-09-27, see archive (NEW (2026-09-13): Nineteenth follow-up fix -- closed-loop operation could begin before cancelled calibratio...)
- SW-050 RESOLVED 2026-09-27, see archive (NEW (2026-09-13): Twentieth follow-up fix -- failed calibration could still force a replacement session int...)
- SW-051 RESOLVED 2026-09-27, see archive (NEW (2026-09-13): Twenty-first follow-up fix -- the corrected voltage limit still did not protect raw ABC o...)
- SW-052, SW-053 RESOLVED 2026-09-27, see archive (NEW (2026-09-13): Twenty-second and twenty-third follow-up fixes -- a cancelled calibration could begin ove...)
