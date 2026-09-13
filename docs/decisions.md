# Decisions — Custom Motor Controller

## D-2026-08-30-01 — Project opened; Owner-authorized CKE Phase 2 external access
Owner requested import and organization-wide review of a custom motor controller
design (schematic PDF, netlist, BOM) and, in the same request, authorized CKE
Phase 2 external research access (Charter Section 6) for this and future tasks.
Logged in `01_roles/Chief_Knowledge_Engineer.md` and `00_company/org_chart.md`.
No other role's access changes under this grant.

Owner also flagged this design as a candidate for BHL actuator use (not yet
decided) and supplied a Tier-1 correction: the schematic note referencing R4
should reference R5.

Files not yet received. No design review performed yet.

## D-2026-08-30-02 — Design package received; first Design Review Report completed
Owner delivered the design package (schematic PDF, netlist, BOM, and 9 supporting
datasheets) into `design/incoming/`. CKE staged and extracted all files; Independent
Design Reviewer, Electrical/Power Engineer, Motor Controls Engineer, and Embedded
Firmware Engineer each completed a full review pass. CKE used the Owner's Phase 2
external-access grant to fetch and confirm three items beyond the originally-supplied
files: the AS5600L-ASOM-specific datasheet (resolving the DIR-pin question below with
primary-source confidence), the L7986TR's operating input-voltage range, and
STM32G4 `nBOOT_SEL`/BOOT0 default-state behavior (confirmed to vary by silicon
revision via ST's own community forum).

Full report filed at
`04_projects/Custom_Motor_Controller/reviews/Design_Review_Report_2026-08-30.md`.

**R4/R5 resolution (applying the Owner's 2026-08-30 correction):** the schematic note
should read "R5 is not populated," not "R4." Per the AS5600L-ASOM datasheet (DIR pin:
no internal pull, GND=clockwise/VDD=counterclockwise), the corrected intended build
state is **R4 populated, R5 DNP → DIR pulled to +3.3V → counterclockwise-increasing
convention**. The assembly BOM (line 30) currently lists R2/R4/R5 all as populated with
no DNP marking and needs a line-item correction to match this intent before assembly.

**Hardware revision traceability (Configuration Management):** schematic title-block
literal text reads revision "A" on every sheet while a separate banner reads "REV F";
sheet-count fields are non-sequential (2/4, 4/4, 5/4, 6/4). This inconsistency is
flagged in the report as a documentation item for the Owner to resolve before this
package is used as a controlled manufacturing record. Working reference for this
review: designer/engineer L.Rodriguez, dated 8/8/2026, files as received 2026-08-30.

**Top immediate findings (see report for full detail and confidence scores):**
STDRIVE101 hardware fault-protection (CP/SCREF/nFAULT) is fully defeated by wiring;
STM32G431 PB8/BOOT0 is hard-pulled to 3.3V via the I2C bus (bootloader-forcing risk);
debug-header VCP RX/TX lines are wired reversed relative to pin capability (likely
fixable via USART SWAP); D20 TVS standoff margin and L7986TR input margin are both thin
pending confirmed battery chemistry (KGR-20260830-02); no input fuse/reverse-polarity
protection is present.

4 KGRs filed (KGR-20260830-01 through -04, see `knowledge_gap_register.md`). Several
lower-priority open items (upstream BMS/fuse docs, AS11P2TLRQ datasheet, RM0440
silicon-specific nBOOT_SEL confirmation, resonator part-number mismatch) logged in
`open_gaps.md` rather than as full KGRs.

This review does not authorize energized/full-bus-voltage testing — see report's
Immediate Issues before first power-up.

## D-2026-08-30-03 — Owner responses to Design Review Report; updated bring-up confidence assessment
Owner responded to all Immediate Issues and open questions from the 2026-08-30 report:

- **KGR-20260830-01 (target current spec):** Owner asked CKE to check BHL files/test
  data instead of supplying a number directly. Checked `03_knowledge/electrical/
  MotorDrives_ESC_Actuators.md`, `03_knowledge/controls/FOC_Current_Loop_BHL.md`,
  `04_projects/Berkeley_Humanoid_Lite/{project_target_record,stack_map}.md`, and
  `05_records/{tests,failures}/` (both empty) — no continuous/peak current rating
  found anywhere in the org's knowledge base (explicitly flagged as an existing gap
  by prior work). Also fetched BHL's own official "Motor Characterization" docs page
  externally — gives phase resistance/inductance/Kt/KV/pole-pairs for the M6C12 and
  5010 motor variants but **no current rating either**. KGR-20260830-01 stays open;
  this is a genuine gap, not fabricable from any available source.
- **KGR-20260830-02 (battery chemistry):** Owner believes 24V nominal, chemistry
  unconfirmed. BHL files/docs also don't document a battery spec. Bounds the D20 TVS
  margin question to a narrower, less severe range than the original worst-case
  (34.3V ADC-ceiling) framing implied: worst plausible chemistry consistent with "24V
  nominal" is 7S Li-ion (~29.4V full charge), which still exceeds D20's 26V standoff
  by ~13% — real but bounded risk. Recommend staged bring-up at reduced voltage until
  chemistry is confirmed. KGR stays open (Researching).
- **KGR-20260830-03 (L7986TR):** Owner supplied the full ST datasheet. **Closed** —
  abs max VIN=45V (vs 38V op-range top used in the original estimate), quiescent
  2.4mA/20-30uA. Margin concern resolved. See KGR-20260830-03.md for full detail.
- **KGR-20260830-04 (PCB layout):** Owner states thermal was considered during
  layout. Logged as a Tier-1 Owner statement (credited, not independently verified —
  no layout files reviewed; fab already ordered). KGR stays open.
- **STDRIVE101 hardware protection (CP/SCREF/nFAULT):** Owner confirms this is an
  **intentional, risk-accepted design choice** for this revision — shunt-based
  software/ADC current sensing will be the fault-detection path; STDRIVE101's own
  comparator/desat/nFAULT hardware protection is planned for the next board
  revision. No longer an open question; logged as an accepted risk requiring a
  conservative (current-limited, ramped) firmware bring-up procedure in the absence
  of a hardware backstop.
- **PB8/BOOT0 vs I2C1_SCL:** Owner asked for confirmation the fix is firmware-
  configurable. Confirmed: `nBOOT_SEL`/`nSWBOOT0` option-byte programming (via
  STM32CubeProgrammer or equivalent) is a standard, well-documented STM32G4
  mechanism for moving boot-mode selection off the physical BOOT0 pin. This should be
  made an explicit, mandatory first-flash production step (not left to any assumed
  default, which CKE's 2026-08-30 research confirmed varies by silicon revision).
  Even in the worst case (chip boots to System Bootloader every time before this is
  set), this is **not a bricking risk** — SWD access via J1 is independent of BOOT0
  pin sampling and can reprogram the option bytes regardless of current boot mode.
- **VCP RX/TX swap:** Owner asked for confirmation this is firmware-configurable and
  flagged needing Embedded Firmware Engineer help to implement. Confirmed: PC10 and
  PC11 are both alternate-function pins of the same candidate peripherals (USART3 or
  UART4), so the STM32 USART hardware `SWAP` bit (`USARTx_CR2.SWAP`) should cleanly
  exchange TX/RX between them with no hardware rework — this is a firmware
  implementation task for the Embedded Firmware Engineer, tracked as a follow-up, and
  does not block bring-up since the primary SWD interface (programming/debug) is
  unaffected and correct.
- **Sheet numbering/revision, JP1-3, 24LC014:** Owner will fix documentation, confirmed
  JP1/JP2/JP3 are deliberately DNP by default, and disregarded the EEPROM question.
  All closed, no further action from CKE/reviewers.

**Updated overall bring-up confidence: see the CKE's response to the Owner in-chat,
2026-08-30, for the full reasoning and pre-power-up checklist.** Summary: ~80-85%
(High) confidence of successful, safe bring-up *conditional on* (1) correcting BOM
line 30 (R4 populated/R5 DNP) before assembly, (2) explicitly programming
`nBOOT_SEL` at first flash rather than assuming a default, and (3) a staged/
conservative power-up procedure (reduced bus voltage first, current-limited bench
supply, oscilloscope on phase nodes before full pack voltage/current). Without those
three items addressed, confidence drops to roughly 45-55% (Moderate) for a
first-try clean bring-up. No finding in this pass indicates a fundamental design
flaw that would prevent the board from ultimately being brought up successfully —
remaining risk is concentrated in first-power-on procedure and margin
verification (current spec, layout thermal), not in a wiring/schematic defect.

## D-2026-08-31-01 — 25-unit procurement pass (Mouser primary, Digi-Key fallback)

**Context:** Owner authorized CKE (Phase 2 external access, standing grant) to build purchasing
carts for a 25-board production run of the corrected BOM (R2+R4 populated per D-2026-08-30-02/03,
R5 not ordered), sourcing from Mouser first, then Digi-Key, then Avnet for anything unavailable,
and to find drop-in replacements for obsolete/unavailable parts without changing checkout/payment
(per Charter Section 6/9 — CKE may add to cart, may not complete a purchase).

**BOM prepared:** 56 line items, quantities scaled ×25 boards (3,250 total pieces across all
lines before substitutions), built from `Design_Review_Report_2026-08-30.md` findings plus the
Owner's Turn-3 responses. Full detail retained in the ingest log.

**Mouser results (Mouser account BOM tool, "FORTE"):** 51 exact matches, 5 near matches
(packaging/tape-reel suffix or Mouser catalog cross-reference only — same die, verify on receipt:
TCAN330DCNT, SMM4F26A→SMM4F26A-TR, LPS4018-333→LPS4018-333MRC, GRM155R71C103KA01D cross-ref SKU,
C0402C562K1RACAUTO mfr field shows KEMET not Yageo Group — likely a BOM data-entry mismatch, not
a real part discrepancy), 3 no-match, 3 matched-but-not-orderable (all three: Obsolete). All 50
orderable/matched lines were added to the Mouser cart at 25-board quantity.

**Obsolete parts resolved with same-spec drop-in replacements (added to Mouser cart):**
- GRM188R71E105KA12D (Murata, 1uF/25V/X7R/10%/0603) → **GCM188R71E105KA64D** (Murata), identical
  electrical/case spec, AEC-Q200, In Stock (748k+). Qty 75.
  Note: Mouser's own product page "SUGGESTED REPLACEMENT" link for the obsolete part pointed to
  GCM1555C1H100FA6D, which is actually a 10pF C0G part — a clear data error, not followed. The
  replacement selected here was independently parametrically verified (1uF/25V/X7R/0603 match).
- GRM31CR61E226KE15L (Murata, 22uF/25V/1206) → **GRT31CR61E226KE01L** (Murata), same
  value/voltage/case (1206)/tolerance, X5R, In Stock (13.7k). Qty 25.
  Caution: this replacement is itself flagged **NRND** (Not Recommended for New Designs) by
  Mouser — usable for this build but should not be assumed available for a future re-spin.

**Obsolete parts NOT resolved — flagged for Owner decision, nothing substituted into cart:**
- **AS11P2TLRQ** (ST, DFN-6, CAN-termination SPDT analog switch, U1) — confirmed Obsolete
  (ST Product Discontinuance Notification on file). No active DFN-6-footprint replacement found.
  Same-function 3157-family SPDT switch candidates exist (onsemi NC7SB3157L6X — MicroPak-6 package,
  itself carries an EOL notice; onsemi NLVASB3157DFT2G — SC-88-6 package, itself EOL; TI/Diodes/
  Vishay SC70-6-family parts e.g. FSA4157P6X, PI5A3157CEX) but **all require a PCB footprint
  change** — none match DFN-6. This is the same part flagged low-priority/low-risk in
  `open_gaps.md`; a footprint change is a layout decision for the Owner, not something the CKE
  will pick silently.
- **XT30(2+2)PB-M.G.B** (Amass, daisy-chain power+CAN connector) — no match at Mouser; confirmed
  **not carried by Digi-Key or Avnet at all** (Amass brand absent from both catalogs). This is a
  connector-family/harness-wide decision (any substitute must also match whatever connects to it
  elsewhere in the Owner's build), so no cross-brand substitute was attempted. Needs sourcing
  through Amass's own distribution or a specialty/hobbyist retailer — outside the three
  distributors named in this task.

**Cosmetic-spec substitution (added to Mouser cart, flagged for Owner sign-off):**
- LNJ347W83RA (Panasonic, 0402 yellow-green LED, 572nm, Vf 1.95V, If 5mA) — confirmed Obsolete.
  Best in-stock 0402 match: **ams OSRAM LT QH9G-Q2OO-25-2Z4Y**, same 0402 package and 5mA If, but
  **530nm "True Green" (more saturated) vs. the original 572nm yellow-green, and Vf 2.85V vs.
  1.95V** (~0.9V higher). If this LED is driven through a fixed series resistor sized for the
  original Vf, brightness/current will shift — Owner should confirm the series-resistor value
  still gives acceptable current, or treat as a don't-care if this is just a non-critical status
  indicator. Qty 25.

**Digi-Key results:** NPPN051BFCN-RC (Sullins, 5-pos 2mm header) showed "No Match" in the Mouser
BOM tool, but is the Owner's exact original part number, Active, in stock at Digi-Key (9,184
units, DK# S5751-05-ND) — no substitution needed, added to a separate Digi-Key cart at qty 50.

**Avnet:** checked for the Amass connector only (the one item Digi-Key also lacked); not carried.
Not otherwise used this pass since Mouser + Digi-Key covered everything else.

**Cart status (ready for Owner review/checkout — CKE did not initiate checkout or enter any
payment information, per Charter Section 9):**
- Mouser cart: 53 line items, Merchandise $1,046.91 + est. tariff $67.83 = $1,132.23 subtotal
  (before shipping/backorder resolution — several lines are backordered but orderable now).
- Digi-Key cart: 1 line item (NPPN051BFCN-RC ×50), $32.10 + est. shipping $8.49 = $40.59.
- Unresolved (0 lines in any cart): AS11P2TLRQ, XT30(2+2)PB-M.G.B — both require an Owner
  decision before they can be sourced (see above).

**Confidence:** High on all like-for-like substitutions and the Digi-Key resolution (Tier 1/2
evidence — live distributor stock/lifecycle data, manufacturer discontinuance notices, and
datasheet-level parametric matches, cross-checked directly on each distributor's site). The two
unresolved items are correctly left open rather than guessed — neither has a same-footprint /
same-channel resolution available from the three authorized distributors.

## D-2026-08-31-02 — Backup BOM: backorder resolution + cost-reduction pass

**Context:** Owner directed CKE to (1) list all backordered lines from the 25-board procurement
carts, (2) check Digi-Key for each and specifically confirm/deny whether AS5600L-AWLM (WLP) is a
valid drop-in for AS5600L-ASOM (SOIC8), (3) for every line with extended cost over $10, search for
lower-cost same-footprint/same-spec drop-ins, and (4) deliver a "Backup BOM" spreadsheet (original
part, replacement part, distributor link) with the goal of reducing total BOM cost. Deliverable:
`Backup_BOM_Motor_Controller_25x.xlsx` (this folder), all 56 BOM line items, delivered to Owner.

**AS5600L-AWLM vs AS5600L-ASOM — Owner's question answered (evidence: Digi-Key product pages):**
AS5600L-ASOM Package/Case = "8-SOIC (0.154in), Gull Wing" — leaded, matches this board's footprint.
AS5600L-AWLM Package/Case = "15-UFBGA, WLCSP" — wafer-level chip-scale, solder balls on the die.
**These are NOT interchangeable** — WLCSP requires a completely different land pattern/mounting
process from a leaded SOIC-8. Owner's instinct to double-check was correct; do not substitute.
Bonus: AS5600L-ASOM itself (the correct SOIC-8 part) is In-Stock:79 at DigiKey, $2.2632/unit
(qty25=$56.58) — cheaper than Mouser's backordered $3.14/unit ($78.50). Pure vendor-switch
resolves both the backorder and the cost on this line.

**Backorders identified (8 lines, live Mouser cart check) — resolution status:**
- GRM155R61A106ME11D (10uF/10V/X5R/0402) — no exact-PN stock anywhere found; resolved via
  Cal-Chip GMC04X5R106M10NT (DigiKey, In Stock 68,969, parametrically verified same spec).
  Costs slightly more per unit but solves availability.
- C0402C562K1RACAUTO (5600pF/100V/X7R/0402 AEC-Q200) — **exact same PN in stock at DigiKey**
  (9,222 units). No substitution risk.
- C3216X7R1H106K160AC (10uF/50V/X7R/1206) — backordered at BOTH Mouser and DigiKey, and
  DigiKey's own listed substitute is also 0 stock. Resolved via TDK CNA5L1X7R1H106K160AE
  (Mouser, In Stock 42,896, AEC-Q200 flex-termination variant, exact spec match).
- VLMS1500-GS08 (0402 red LED) — **exact same PN in stock at DigiKey**. No substitution risk.
- CRCW040222R0JNED (22R 0402 resistor) — **exact same PN in stock at DigiKey** (11,153 units).
  No substitution risk.
- STL180N6F7 (MOSFET N-CH 60V 120A PowerFlat5x6, qty150, $208.50) — **UNRESOLVED.** Not in
  stock at DigiKey either; only buyable direct at 3,000-pc manufacturer MOQ, 26-week lead
  ($3,164.70 total — not viable for a 150-pc need). DigiKey's two listed substitutes: AON6162
  is also 0 stock; TPH2R306NH,L1Q (Toshiba) is in stock but is an 8SOP package (not PowerFlat
  5x6) rated only 60A continuous vs. this design's 120A requirement — not a safe drop-in without
  a layout change and current-derating review. Largest single dollar-risk line in the whole BOM.
  **OWNER DECISION REQUIRED.**
- AS5600L-ASOM — resolved, see above.
- L7986TR (2A buck reg, VFDFPN10) — **exact same PN in stock at DigiKey** (7,477 units),
  essentially the same price ($43.48 vs $43.50). No substitution risk.

**Cost-reduction pass (16 lines with extended cost >$10 at 25-board qty) — verified savings found:**
- PSR100KTQFL3L00 (3mOhm/1%/3W/2512 shunt) → Susumu KRL6432E-M-R003-F-T1 (Mouser, In Stock 998,
  same case/tolerance/power/AEC-Q200) — saves $33.22.
- C0402C151F5GACTU (150pF/50V/C0G/1%/0402) → KYOCERA AVX 04025A151FAT2A (Mouser, In Stock
  25,062, exact tolerance match) — saves $20.12.
- AS5600L-ASOM → DigiKey vendor-switch (see above) — saves $21.92, also fixes backorder.
- TCAN330DCNT (CAN transceiver) → same exact PN, cheaper at Arrow Electronics ($2.09 vs
  Mouser's $2.56/unit) — saves $11.75.
- L7986TR → DigiKey vendor-switch (see above) — negligible savings (~$0.02), fixes backorder.
- **Net verified savings across all repriced lines: $79.59** (see Summary tab in the
  spreadsheet for the live-formula total).
- No qualifying cheaper same-spec alternative was found for: C2012X5R1V156M125AC (largest $
  line in the BOM, $122.15 — 15uF/35V/0805/X5R is at the edge of current MLCC technology),
  GRT31CR61E226KE01L (already-substituted NRND 22uF cap — no non-NRND AEC-Q200 alternative
  exists), BAT30KFILM, SMM4F26A(-TR), FTSH-107-01-L-DV-K, NPPN051BFCN-RC, LPS4018-333MRC,
  STDRIVE101TR. Each was checked against 2-4 candidate cross-references and rejected on
  package, current/voltage rating, tolerance, or qualification grounds — full evidence trail
  in the spreadsheet's Notes column, not summarized here.

**Two open gaps from the prior pass — new candidates found this pass (not yet actioned):**
- **AS11P2TLRQ** (obsolete SPDT analog switch, U1) — DigiKey lists an "Upgrade"-classified
  substitute, onsemi NLASB3157MTR2G, 6-WFDFN 1.2x1.0mm package (same body size as the
  original's 6-UFDFN 1.2x1.0mm), In Stock 540,995 via DigiKey Marketplace, $0.12/unit. Caveats:
  this candidate itself carries its own EOL notice (Sep 2023) and its max On-Resistance is 7Ω
  vs. the original's 1.2Ω (5.8x higher) — an electrical spec change, not just a footprint swap.
  **OWNER SIGN-OFF REQUIRED** before substituting; verify Ron is acceptable for the actual
  signal path this switch sits in.
- **STM32G431CBU6** (main MCU) — confirmed 0 stock at Mouser (no match, as before) AND now also
  0 stock at DigiKey (52-week lead, no ETA — global shortage part). Farnell/Newark shows the
  same exact part on order with a real near-term ETA (~Sep 2026, ~10-day lead) at ~$5.20/unit.
  A pin-compatible in-family alternative, STM32G441CBU6 (same die/pinout per ST's own
  documentation, adds an unused AES engine), was also identified but only broker/aggregator
  stock was found for it — not a confirmed authorized-distributor source, so not recommended
  without supply-chain verification. **OWNER DECISION REQUIRED** — recommend pursuing the
  Farnell path for the real part number first.

**Still fully unresolved, no distributor found (unchanged from prior pass):**
- XT30(2+2)PB-M.G.B (Amass connector) — confirmed absent from Mouser, DigiKey, and Avnet.
  Needs sourcing outside the three authorized distributors. **OWNER DECISION REQUIRED.**

**Bottom line:** current cart subtotal (priced lines only) $964.73. Net savings on already-priced
lines: $79.59. Completing the two open MCU/switch gaps adds ~$133.00 in previously-unpriced cost
(not a real increase — those parts were never actually costed before). Projected total once every
recommended action is taken: ~$1,018.14, still pending Owner sign-off on the 4 flagged items above
plus the still-unresolved XT30 connector.

**Confidence:** High on all vendor-switch and cross-reference substitutions — every stock/price
figure and every package/spec claim was verified live against the distributor's own product page
(Tier 1/2 evidence), not inferred from part-number pattern-matching. Nothing was added to the live
Mouser/DigiKey carts during this pass; all findings are reference-only until the Owner approves
specific line changes. CKE did not initiate checkout or enter payment information.

## D-2026-08-31-03 — STL220N6F7 confirmed as STL180N6F7 replacement (Owner-sourced)

**Context:** Owner supplied the STL220N6F7 datasheet (design/incoming/STL220N6F7.pdf) and asked
CKE to evaluate it as a drop-in for STL180N6F7 (Q2-Q7), the highest dollar-risk backorder flagged
in D-2026-08-31-02 (backordered at Mouser AND DigiKey, only buyable at 3,000-pc MOQ direct).

**Verification (datasheet-to-datasheet, both pulled from the project's own incoming folder, plus
live DigiKey stock/spec check):**

| Parameter | STL180N6F7 (DS12377 Rev2, Dec 2018) | STL220N6F7 (DS10089 Rev6, Mar 2023) |
|---|---|---|
| Package | PowerFLAT 5x6 (8-PowerVDFN) | PowerFLAT 5x6 (8-PowerVDFN) — **same** |
| Pinout | D: pins 5-8, G: pin 4, S: pins 1-3 | D: pins 5-8, G: pin 4, S: pins 1-3 — **identical** |
| VDS | 60 V | 60 V — same |
| ID continuous @ Tc=25°C | 120 A | 120 A — same |
| IDM pulsed | 480 A | 480 A — same |
| RDS(on) max | 2.4 mΩ | 1.4 mΩ — **better** (lower conduction loss) |
| Ptot @ Tc=25°C | 166 W | 187 W — **better** |
| Tj range | -55 to 175°C | -55 to 175°C — same |
| Gate charge (Qg) | lower (per ST datasheet) | 100 nC — slightly higher; minor, worth a quick check against STDRIVE101TR's drive-current budget but unlikely to matter at this design's switching frequency |

Same package, same pinout, meets or exceeds every rated electrical spec — a genuine drop-in, not
just a same-family part number. **Confirmed In-Stock: 6,026 units at DigiKey** (Cut Tape/Digi-Reel,
497-STL220N6F7CT-ND), no 3,000-pc MOQ problem. Est. price at 150-pc qty ≈ $234.26 (100-pc break
shown, $1.5617/unit; confirm exact 150-pc tier at cart) vs. the original's backordered $208.50 —
about $25.76 more, but this is now actually buyable, resolving the single largest dollar-risk
open item in the BOM.

**Action:** `Backup_BOM_Motor_Controller_25x.xlsx` updated — Q2-Q7 row now shows STL220N6F7 as the
resolved replacement with full evidence in the Notes column. Not yet added to the live Mouser/
DigiKey cart pending Owner go-ahead. Recommend Owner do a quick sanity check that STDRIVE101TR's
gate-drive current is adequate for the slightly higher Qg before ordering, then approve.

**Confidence:** High — both manufacturer datasheets cross-checked line-by-line plus live DigiKey
stock/attribute confirmation (Tier 1 evidence). This closes the highest-priority open item from
D-2026-08-31-02.

## D-2026-08-31-04 — AS11P2TLRQ / NLASB3157MTR2G: pinout mismatch found (corrects D-2026-08-31-02)

**Context:** Owner was open to buying NLASB3157MTR2G (the AS11P2TLRQ candidate flagged in
D-2026-08-31-02) and asked CKE to confirm the pinout and check for spec issues before committing.
The prior entry only compared package body size (both 6-pin, 1.2x1.0mm DFN) and flagged an
On-Resistance delta as the open question. That was insufficient rigor — a full pin-by-pin check
was not done at the time. This entry corrects that.

**Pinout verification (2 independent sources, cross-checked):**
- This board's own netlist (`design/incoming/Motor Driver.NET`) shows U1/AS11P2TLRQ's real
  connections: pin1=CAN_H, **pin2=+3.3V (VCC)**, pin3=CAN_TERM, pin4=S1, **pin5=GND**,
  pin6=unused (NetU1_6). Footprint called out as `son6p40_120x100x55l35x20` (SON-6/DFN6,
  0.40mm pitch, 1.20x1.00x0.55mm body) — confirms this is a CAN-bus termination-resistor
  enable switch: common (CAN_H) switches to S1 (a termination resistor) when CAN_TERM is
  asserted; the second throw (S2) is not used in this design.
- A secondary datasheet mirror (omo-ic.com) independently lists the same pin assignment
  (D=1, VCC=2, SEL=3, S1=4, GND=5, S2=6) — corroborates the netlist.
- NLASB3157MTR2G's own onsemi datasheet (`design/incoming/NLASB3157-D.pdf`, Figure 1, top
  view) shows: pin1=B1, **pin2=GND**, pin3=B0, pin4=A(common), **pin5=VCC**, pin6=Select.

**Finding: pin2 and pin5 are swapped between the two parts.** A naive pin-1-to-pin-1 substitution
would put this board's +3.3V rail on what the new part expects as its GND pin, and true GND on
what it expects as VCC. **Do not populate this part as a blind substitution** — that is a real
risk of part damage and/or an uncontrolled fault on the CAN_H net, not a cosmetic issue.

**Possible path forward (not yet confirmed):** both parts use the same generic "3 pins per side"
DFN6/SOT23-6 body convention. Mapping pin-by-pin suggests a **180°-rotated placement** would
align every function correctly (common↔common, VCC↔VCC, GND↔GND, SEL↔Select, S1↔B1, unused↔B0).
This is inferred from the pin-list match, not confirmed against AS11P2TLRQ's actual physical pin
diagram — ST's primary datasheet for this part could not be located (searched extensively; the
part's Obsolete status may mean ST pulled it). **Before committing to a rotated placement, get
AS11P2TLRQ's physical pin diagram from a primary source (ST directly, or pull the actual XY
footprint coordinates from the Ultra Librarian CAD package referenced on its distributor pages)
and have the PCB designer verify the rotation in the layout tool** — this is a layout change, not
a BOM-line swap.

**Electrical, corrected:** at this board's actual 3.3V rail, AS11P2TLRQ's Ron is ~1.2-2.0Ω
(typ/max); NLASB3157MTR2G's Ron at the closest tested voltage (VCC=3.0V) is 4.0Ω typ / 9.0Ω max
— higher than the flat "1.2Ω vs 7.0Ω" figure quoted in the prior entry (which compared mismatched
test conditions). In series with what appears to be a ~120Ω CAN termination resistor, this is a
roughly 5-8% impedance deviation — likely within typical CAN termination tolerance but not
verified against this system's actual noise/reflection budget.

**Action:** Backup BOM spreadsheet U1 row updated with the corrected finding and reclassified
amber (candidate exists, verification required) rather than treated as a near-ready swap.
NOT added to any live cart. **OWNER/PCB DESIGNER DECISION REQUIRED** before purchase: confirm the
physical pin diagram and rotation, or select a different candidate part.

**Confidence:** High on the mismatch finding itself (2 independent pin-number sources for
AS11P2TLRQ, 1 primary-datasheet source for NLASB3157MTR2G, all consistent). Medium on the
180°-rotation-fixes-it hypothesis — plausible from package convention, not yet verified against
AS11P2TLRQ's own physical diagram.

## D-2026-08-31-05 — AS11P2TLRQ replacement: NLASB3157MTR2G has no small-quantity buy path; NLAS5123MUR2G identified and pinout-checked as an alternative

**Context:** Owner approved NLASB3157MTR2G (from D-2026-08-31-04) with a 180-degree-rotation
install note and directed CKE to add it to the order as an approved part.

**Blocker found:** NLASB3157MTR2G is Obsolete with 0 first-party DigiKey stock. It is only
available through DigiKey Marketplace resellers (Flip Electronics, Rochester Electronics LLC),
and both enforce full-reel-multiple purchase quantities only — 2,570 units (Rochester) or 9,000
units (Flip), no cut-tape/small-quantity option. Confirmed live in the DigiKey cart UI: entering
qty=25 against the Rochester listing returns the error "Quantity entered must be a multiple of
2570." There is no way to buy the 25 units this build needs.

Rather than silently place a full-reel order or report "added as approved" while nothing
purchasable was actually added, CKE surfaced the three real options to the Owner (buy the
2,570-unit reel as spare stock / buy the 9,000-unit reel / hold off and search for a
smaller-quantity source). **Owner selected: hold off, search for a smaller-quantity source
first.**

**Alternative found: onsemi NLAS5123MUR2G** — DigiKey's own listed "Similar"-tier substitute for
AS11P2TLRQ. Genuine first-party DigiKey stock (13,073 units), normal cut-tape pricing with no
MOQ-multiple restriction (25pc = $19.09), same 6-UDFN (1.2x1.0mm) body size, and a **better**
Ron match to the original AS11P2TLRQ (1 ohm max) than NLASB3157MTR2G (7 ohm max) — closer to
AS11P2TLRQ's own 1.2 ohm max.

**Pinout verification, evidence tier weaker than D-2026-08-31-04:** NLAS5123's primary onsemi
datasheet could not be retrieved — extensive search (onsemi.com direct download, onsemi's own
doc-search tool, Wayback Machine, LCSC/alldatasheet/digchip mirrors, and direct curl attempts
from both the cloud workspace and the Owner's PC) all failed; the part is fully EOL/Last-Time-Buy
and onsemi appears to have pulled the PDF from circulation. Fell back to **DigiKey's own Ultra
Librarian EDA/CAD Symbol page** (Tier 2 — DigiKey-hosted CAD library data, not the primary
manufacturer PDF): pin1=NO, pin2=GND, pin3=NC, pin4=COM, pin5=VCC, pin6=IN.

Cross-checked against this board's netlist ground truth for U1 (pin1=D/common, pin2=VCC,
pin3=SEL, pin4=S1, pin5=GND, pin6=unused): a naive same-orientation placement mismatches on
every pin (VCC lands on the candidate's GND pin and vice versa — the same failure pattern found
for NLASB3157MTR2G). Applying the identical 180-degree-rotation mapping used in D-2026-08-31-04
(physical pad N aligns with candidate pin N+3, mod 6) aligns every function correctly:
common<->COM, VCC<->VCC, SEL<->IN, S1<->NO, GND<->GND, unused<->NC.

**Tangential check:** DigiKey lists FSA5157L6X as NLAS5123MUR2G's own "MFR Recommended"
substitute (In Stock 25,051, $0.46/unit, Ron 360mOhm). Its package is called out as "6-MicroPak"
— a different (WLCSP-type) body from the 1.2x1.0mm DFN6 footprint this board uses, so it is not
a same-footprint drop-in. Not pursued further; noted for completeness only.

**Recommendation:** NLAS5123MUR2G solves the procurement blocker and has a better Ron match than
NLASB3157MTR2G, but its pinout evidence rests on one source (DigiKey's CAD library) rather than
a primary manufacturer datasheet. Three paths forward: (a) accept NLAS5123MUR2G on the CAD-library
pinout evidence — the physical package matches and the 180-degree-rotation pattern is now
consistent across two independently-sourced onsemi candidates; (b) get one more physical
confirmation (PCB designer/Owner probes actual pads, or a land-pattern/footprint PDF cross-check)
before committing; or (c) proceed with the NLASB3157MTR2G full-reel purchase (2,570 units,
$308.40 via Rochester) and treat the surplus as spares.

**Action:** Nothing added to any cart. Spreadsheet not updated to "Approved to order." **OWNER
DECISION REQUIRED** before purchase or spreadsheet approval status changes.

**Confidence:** High on the MOQ blocker (confirmed live in the DigiKey cart UI) and on
NLAS5123MUR2G's stock/pricing (live DigiKey product page). Medium on the pinout-compatible-via-
rotation finding — same inference pattern as D-2026-08-31-04, but with weaker source
corroboration (one CAD-library source vs. that entry's primary datasheet).

## D-2026-08-31-06 — AS11P2TLRQ replacement APPROVED and ordered: NLAS5123MUR2G, confirmed with primary datasheets (supersedes the "Owner decision required" status of D-2026-08-31-05)

**Context:** Owner supplied two primary datasheets to the incoming folder: `AS11P2TLR.pdf` (ST's
own datasheet for AS11P2TLRQ's non-Q, non-obsolete sibling — this is the actual production
datasheet CKE could not locate anywhere online for D-2026-08-31-04) and `NLAS5123.PDF` (onsemi's
own datasheet for the D-2026-08-31-05 candidate, also unfindable online). Both close the
evidence-tier gaps flagged in the prior two entries.

**AS11P2TLR.pdf (ST DocID026034 Rev2, Nov 2017) confirms the netlist exactly** — Table 2, Pin
descriptions: pin1=D (common channels), pin2=VCC, pin3=SEL, pin4=S1, pin5=GND, pin6=S2. This
matches this board's netlist (Motor Driver.NET) and the earlier third-party mirror
(omo-ic.com) with zero discrepancy across all three independent sources. AS11P2TLRQ's
pinout is now Tier-1-confirmed beyond doubt.

**NLAS5123.PDF (onsemi NLAS5123/D Rev.4, Nov 2010) confirms the DigiKey Ultra Librarian CAD
data exactly** — Pin Assignments diagram (top view): pin1=NO, pin2=GND, pin3=NC, pin4=COM,
pin5=VCC, pin6=IN. Identical to the CAD-library pinout used in D-2026-08-31-05. The evidence-tier
caveat in that entry is resolved: this is now a primary-source-confirmed pinout, not a
single-source CAD inference.

**Final pin-by-pin check (naive vs. rotated), both parts now primary-source-confirmed:**
- Naive (0°) placement: every pin mismatches (pad1/D vs pin1/NO, pad2/VCC vs pin2/GND, pad3/SEL
  vs pin3/NC, pad4/S1 vs pin4/COM, pad5/GND vs pin5/VCC, pad6/unused vs pin6/IN) — same failure
  pattern as NLASB3157MTR2G. Do not place at 0°.
- 180°-rotated placement (pad N <-> candidate pin N+3, mod 6): pad1(D/common)<->pin4(COM),
  pad2(VCC)<->pin5(VCC), pad3(SEL)<->pin6(IN), pad4(S1)<->pin1(NO), pad5(GND)<->pin2(GND),
  pad6(unused/S2)<->pin3(NC). **Every function aligns.**
- Truth-table cross-check (new this pass): AS11P2TLR's SEL HIGH connects S1 to common D.
  NLAS5123's IN HIGH connects NO to COM. Since pad3(SEL) maps to pin6(IN) and pad4(S1) maps to
  pin1(NO) under the rotation, both parts assert their rotated-equivalent switch closed on the
  same HIGH control level — the board's CAN_TERM enable logic behaves identically after the
  substitution, not just the pin wiring.
- Electrical: AS11P2TLR's own DC table gives RON at VCC=3.0V (closest to this board's 3.3V rail)
  = 1.2 ohm typ / 1.5 ohm max (25C). NLAS5123's own DC table gives RON at VCC=2.7V = 1.7/2.0 ohm
  typ/max, improving to 1.0/1.2 ohm typ/max at VCC=4.5V — interpolated at 3.3V, roughly 1.5-1.7
  ohm max. Close match, and far better than NLASB3157MTR2G's 4.0/9.0 ohm at 3.0V.

**Action taken:** Backup BOM spreadsheet U1 row updated — status "Original obsolete — NLAS5123MUR2G
APPROVED, install ROTATED 180 degrees", row recolored green (resolved), full evidence and the
180-degree installation note written into the row's Notes cell for assembly. Recalculated clean
(0 formula errors). Delivered to Owner and committed to the project folder.
**25 units of NLAS5123MUR2G (DigiKey DK# 488-NLAS5123MUR2GCT-ND, Cut Tape, $0.7636/unit,
$19.09 extended) added to the live DigiKey cart.** Cart verified afterward: contains this line
plus the pre-existing NPPN051BFCN-RC (J9/J10 connector) line only — no stray NLASB3157MTR2G
reel-quantity item was left in the cart from the earlier abandoned attempt. **Cart NOT checked
out** — no payment or order-submission action taken, per standing Charter rule.

**Confidence:** High. Both parts' pinouts are now confirmed against their own manufacturer
primary datasheets (not mirrors or CAD-library inference), cross-checked against this board's
own netlist, with a matching control-logic polarity check and a comparable Ron figure at the
board's actual operating voltage. This closes the AS11P2TLRQ obsolescence gap first raised in
D-2026-08-31-02.

## D-2026-08-31-07 — Backup BOM extended to 5-board and 10-board low-volume run pricing

**Context:** Owner requested two additional pricing scenarios on top of the 25-board Backup BOM:
a 5-board run and a 10-board run, as new tabs in the same workbook, with total cost for each.
Owner also confirmed they already have STM32G431CBU6 (U8) and the Amass XT30(2+2)PB-M.G.B
connector (J2,J3) on hand — both carried at $0 cost on the new tabs, quantity shown for
completeness only.

**Methodology:** Per-line piece quantity scales directly from qty-per-board (BOM qty at 25
boards / 25), which are all clean integers. Unit pricing does NOT scale linearly — distributor
price-break tiers mean a 5- or 10-board order often falls into a materially higher-priced tier
than the 25-board quantity did. Rather than reuse the 25-board unit prices (which would
understate true cost), each of the 21 lines with an extended cost above ~$5 at the 25-board tier
(the BOM's dollar-material lines: MOSFETs, sensor IC, switch IC, MCU driver, shunt resistors,
connectors, and several capacitor/diode substitutions) was re-priced live against the actual
distributor page, pulling the full price-break table and selecting the correct tier for the real
qty5/qty10 piece count. The remaining ~35 low-dollar commodity passives (generic 0402/0603
resistors and small caps, each under ~$3 extended even at 25 boards) were NOT re-verified this
pass — their last-verified 25-board unit price is carried forward as a working estimate, flagged
amber on both new tabs with a note to confirm at cart before ordering. This is a disclosed,
scoped-effort tradeoff, not a guess: the low-dollar lines' absolute exposure to a tier-price
miss is small (a few dollars total across all of them), while the 21 re-verified lines carry
the overwhelming majority of the BOM's dollar value.

**Note on U2 TCAN330DCNT:** Arrow.com (the distributor used for this line's approved
replacement in the 25-board BOM) is not reachable from this browsing session. Mouser pricing
was substituted for the qty5/qty10 tiers (same part number, Mouser was already the "current"
distributor on this line before the Arrow switch) — flagged in the workbook's Distributor
column.

**New risks surfaced while re-pricing (not previously flagged, none block a 5- or 10-board
order but all worth Owner awareness):**
- AS5600L-ASOM (U3): DigiKey now lists this exact SKU as "Discontinued at DigiKey." Stock has
  dropped from 79 units (originally recorded) to 68, and DigiKey is not accepting backorders on
  it. 68 units covers a 5- or 10-piece need many times over, but this line will need a new
  source before any run near or above that stock level.
- SMM4F26A-TR (D20): manufacturer issued a Product Discontinuation Notification (dated
  2025-07-25) since the original pass. 11,718 units still in stock at Mouser; the original BOM
  note already flagged this DO-222AA package as single-source with no drop-in second source.
- LPS4018-333MRC (L2): now shows 0 in-stock at Mouser, backorder-only (on-order stock expected
  9/10/2026 and 11/9/2026). Still purchasable on backorder at the quoted price; was in-stock at
  the time of the original 25-board pass.

**Results:**
- 5-board run total: **$253.92**
- 10-board run total: **$407.47**
- Neither total includes shipping or tariffs. DigiKey's live cart quoted ~$8.49 ground shipping
  this pass; several Mouser lines carry an 8-38% tariff-on-checkout depending on part, not
  reflected in these totals — both scale less favorably at low order volume than at 25 boards.

**Action:** Added "Qty5 BOM" and "Qty10 BOM" tabs to Backup_BOM_Motor_Controller_25x.xlsx,
formatted consistently with the existing workbook (color-coded by pricing basis: green =
live-verified tier price, amber = carried-forward estimate, grey = Owner-supplied/$0), plus a
new Summary section with cross-sheet total formulas. Recalculated clean (0 formula errors, 200
total formulas). Delivered to Owner and committed to the project folder. No cart or purchase
action was requested or taken for either quantity scenario.

## D-2026-08-31-08 — LPS4018-333MRC (L2) replacement candidate identified: Vishay/Dale IFSC1515AHER330M01 — Owner decision requested before purchase

**Context:** D-2026-08-31-07 flagged LPS4018-333MRC (L2, 33uH shielded power inductor) as newly
0-stock/backorder-only at Mouser. Owner asked: "Find a drop in replacement for LPS4018-333MRC."

**Netlist ground truth (Motor Driver.NET, ~line 301):** L2's footprint is explicitly named
`ind_Coilcraft-LPS4018` — a Coilcraft-specific land pattern reference, not a generic body-size
callout. Pin 1 -> NetD7_C (cathode of Schottky diode D7); Pin 2 -> +3.3V. Simple 2-terminal,
non-polarized inductor — no rotation/orientation risk of the kind seen on the U1 switch, since
either pad accepts either terminal. Position in the netlist (adjacent to D7 and ahead of phase
MOSFET Q2) indicates a low-current auxiliary/boost node, consistent with the part's modest
current rating — not a high-current buck inductor.

**Original part, confirmed Tier 1 (Coilcraft Document 435-1/435-2, Rev 02/23/22, pulled directly
off Coilcraft's own PDF via the Mouser-hosted datasheet mirror, live in-browser):**
- Body: 4.0 x 4.0 mm footprint, <1.8 mm tall
- LPS4018-333MR_ row: 33uH +/-20%, DCR max 0.420 ohm (420 mOhm), SRF typ 20 MHz, Isat(30% drop)
  0.68 A, Irms 0.55 A (20C rise) / 0.68 A (40C rise) — matches the BOM's existing recorded specs
  exactly.
- Coilcraft's own "Recommended Land Pattern" (Document 435-2, page 2): a bracket/castellated
  2-pad shape (not a plain rectangle) — overall outer span 0.173in/4.40mm x 0.153in/3.89mm,
  inner pad-to-pad gap 0.129in/3.28mm, notch detail 0.105in/2.66mm x 0.059in/1.50mm. Since the
  netlist ties L2 to this exact footprint name, the copper already fabricated on this board is
  presumed to be this bracket-shaped pattern.

**Candidate: Vishay/Dale IFSC1515AHER330M01** — identified via live Mouser parametric search
(33uH, Shielded power inductors, https://www.mouser.com/c/passive-components/inductors-chokes-coils/power-inductors-smd/?inductance=33+uH&shielding=Shielded),
confirmed on its Mouser product page and cross-checked against a hosted copy of Vishay's own
IFSC-1515AH-01 series datasheet (electrical table, "330" code row):
- Package/case code: "1515 (4040 metric)" = 4.0mm(L) x 4.0mm(W) x 1.8mm(H) — exact match to the
  original's body envelope.
- 33.0uH +/-20% (exact match). DCR typ 405 mOhm / max 486 mOhm (vs original's max 420 mOhm — a
  modest ~16% increase, acceptable for this low-current auxiliary node). Heat rating/max DC
  current 900 mA (exceeds original). Saturation current 680 mA — an exact match to the
  original's Isat(30% drop) of 0.68A. Operating temp -55C to +125C.
- Land pattern per Vishay's datasheet: two plain rectangular pads, ~3.8mm x 3.8mm each, 3.8mm
  center-to-center pitch — a DIFFERENT pad *shape* than Coilcraft's bracket/castellated
  recommended pattern, though both sit within essentially the same ~4mm x 4mm footprint
  envelope (Coilcraft's own recommended pattern is in fact the larger of the two, at 4.40 x
  3.89mm outer span vs Vishay's 3.8 x 3.8mm simple rectangles).
- Pricing/stock (Mouser, live): 25pc $0.298 (vs original's $1.08 at 25pc — ~72% cheaper),
  In-Stock 7,574 units, no discontinuation/EOL flag found. Mouser's listing carries the note "A
  tariff of 40% may be applied if shipping to the United States" — same category of caveat
  already flagged on other Mouser lines in the Qty5/Qty10 pass.

**Residual evidence gap — why this is NOT being auto-approved like the U1 substitution:**
Coilcraft's own website (coilcraft.com) is unreachable from this session's network (egress
blocked), and Vishay's datasheet mirror gave pad *dimensions* but not a drawing of the actual
physical terminal/termination style (e.g., whether it is a simple flat-bottom pad, a
wraparound/J-lead, or a castellated end-cap like Coilcraft's own construction appears to be).
The existing board footprint was fabricated to Coilcraft's bracket-shaped land pattern. High
confidence this is a sound mechanical fit — same case-code family (1515/4040 metric is a
cross-manufacturer standard for this size class), same 2-terminal non-polarized topology,
Vishay's simple rectangular land sits comfortably within the larger area Coilcraft's own
bracket pattern already occupies — but this is not a pixel-for-pixel land-pattern match
confirmed the way the U1 switch substitution was. Per the evidence-based-substitution
requirement, this is flagged for Owner sign-off rather than silently approved.

**Action taken:** Research only. Nothing added to cart. BOM not yet updated. Awaiting Owner
decision: (a) approve IFSC1515AHER330M01 on this evidence and proceed to update the BOM/cart,
(b) request further physical confirmation (e.g., Owner review of Vishay's full datasheet PDF
directly, or a component sample) before approving, or (c) hold and accept the LPS4018-333MRC
backorder lead time instead (on-order stock expected 9/10/2026 and 11/9/2026 per the prior
pass's Mouser data).

## D-2026-08-31-09 — LPS4018-333MRC (L2) replacement APPROVED by Owner: Vishay/Dale IFSC1515AHER330M01

**Owner decision:** Owner supplied both primary datasheets to the incoming folder (Coilcraft
`lps4018.pdf` and Vishay `ifsc-1515ah-01.pdf`, Vishay doc revision 13-Aug-2026) and explicitly
approved the substitution: "Even though the pad shapes are different the IFSC1515AHER330M01
will still fit." This resolves the residual land-pattern-shape gap flagged in D-2026-08-31-08 —
approval rests on the Owner's own engineering judgment as PCB designer, not on a pixel-matched
CAD footprint comparison.

**Cross-check against the Owner-supplied primary datasheets (Tier 1, both sides):**
- Original LPS4018-333MR_ (Coilcraft Doc 435-1): 33uH +/-20%, DCR max 0.420 ohm, SRF typ 20MHz,
  Isat(30% drop) 0.68A, Irms 0.55A (20C rise) / **0.80A (40C rise)**. Note: the 40C-rise Irms
  figure is corrected here to 0.80A — D-2026-08-31-08 carried 0.68A, misread off a compressed
  browser screenshot of a mirrored copy; the Owner-supplied primary PDF's extracted text
  confirms 0.80A. Does not change the substitution conclusion.
- Candidate IFSC1515AHER330M01 (Vishay Doc Number 34295, Rev 13-Aug-2026): 33.0uH +/-20%
  (exact match), DCR typ 405 mOhm / max 486 mOhm (vs original max 420 mOhm, ~16% higher),
  Heat rating current IDC 0.90A (exceeds original's 0.80A Irms), Saturation current ISAT 0.70A
  (exceeds original's 0.68A). Body 4.0 x 4.0 x 1.8mm (exact match). Operating temp -55C to
  +125C.
- Vishay's datasheet dimensional drawing gives simple flat-bottom terminal pads (terminal width
  0.118in/3.0mm +/-0.35mm, set in 0.043in/1.1mm +/-0.35mm from each body edge) rather than
  Coilcraft's bracket/castellated wraparound terminal — confirms the pad-shape difference the
  Owner already reviewed and accepted.

**Action taken:**
- BOM update (build_backup_bom.py, build_qty5_10_tabs.py) and workbook rebuild — see this
  session's task log.
- Owner separately requested carts be built for a 10-assembly production run across all BOM
  lines (Owner already logged into DigiKey and Mouser). CKE has standing authority (Charter
  Sec. 6/9, reconfirmed explicitly by Owner this pass) to add items to cart on any distributor
  site needed but never to complete checkout or enter payment/credential information. Owner
  will authorize and execute the purchase personally once carts are ready.

## D-2026-08-31-10 — 10-assembly production carts built (DigiKey + Mouser), not checked out

**Context:** Per Owner instruction this pass ("add all components needed to build 10
assemblies... I will make the purchase once all carts are ready... CKE has authority to enter
any website as needed but cannot make purchases without my authorization"), CKE built out both
distributor carts to cover a 10-assembly production run of the Custom Motor Controller board,
using `compute_10x_order.py` (qty = qty-per-board x 10) as the authoritative target-quantity
reference, cross-referenced against the post-D-2026-08-31-09 BOM (56 line items; L2 now
IFSC1515AHER330M01).

**DigiKey cart — 9/9 lines confirmed, not checked out:**
GMC04X5R106M10NT x20, C0402C562K1RACAUTO x10, VLMS1500-GS08 x10, NPPN051BFCN-RC x20 (already
present in cart from an earlier pass at qty50, exceeded target, no action needed),
STL220N6F7 x60, CRCW040222R0JNED x10, NLAS5123MUR2G x10 (already present at qty25, exceeded
target, no action needed), AS5600L-ASOM x10, L7986TR x10. Two lines required fallback to direct
product-page Add-to-Cart after DigiKey's Bulk Add tool returned "Duplicate manufacturer part"
(GMC04X5R106M10NT, L7986TR); the rest resolved via Bulk Add + the packaging-disambiguation
"View Options" modal (Cut Tape at exact target qty, pre-selected by default in every case).
Cart total: Subtotal $206.64, Shipping (est., UPS/FedEx Ground) $8.49, Estimated Tariff $31.58
(largest single component: STL220N6F7 at $25.23 on 60 units), **Total $246.71**.

**Mouser cart — 45/45 lines confirmed, not checked out:**
Built via Mouser's "Price & Availability Assistant" spreadsheet-upload bulk tool (uploaded a
CSV of Mfr Part Number + qty-for-10-boards for all 45 Mouser-sourced lines, mapped columns,
selected all 45 matched rows, used "Buy selected items" to move them into the live cart — this
action adds to cart only; it does not submit payment or place an order, confirmed by landing on
the ordinary Shopping Cart page with Checkout not clicked). All 45 Mfr. Part Numbers matched
exactly with no substitutions by Mouser's own matching engine, including the new L2
IFSC1515AHER330M01 x10 ($0.341/unit, consistent with the Backup BOM's recorded qty10 tier
price). Cart total: Merchandise $225.18, Shipping (est., UPS Ground) $10.29, Estimated Tariff
$25.93, **Subtotal $261.40**.

**New finding — GRM155R61E105KA12D (C25, 1uF/25V 0402 cap, Murata) is backordered at
Mouser:** cart shows 0 ships now / 10 backordered at the qty10 target. Mouser's cart UI flags
"There are backordered items in your cart. You will be able to make additional selections in
checkout." This is a fresh, unresolved gap — filed to `open_gaps.md`; no substitute has been
researched yet. Does not block the rest of the cart from being ready.

**Stale-cart lines identified and deliberately excluded (not imported):** A pre-existing Mouser
"Saved/Shared Cart" ("Cart:8/30/2026 18:10:53", 52 items, apparently the original 25-board BOM
cart) was discovered during this pass. It was NOT used as a shortcut because it carries stale
data: (1) LPS4018-333MRC x25 — the obsolete inductor superseded by this decision; (2)
STL180N6F7 x150 — an old MOSFET part number already superseded by STL220N6F7 in an earlier BOM
revision; (3) AS5600L-ASOM listed under manufacturer "Infineon" at $3.14/unit (Mouser No.
985-AS5600L-ASOM) — inconsistent with the live BOM's ams OSRAM-manufactured, DigiKey-sourced
part at $2.2632-$2.469, raising an unresolved question of whether that specific Mouser listing
is even the correct part. None of these three lines were carried into the live cart. The fresh
45-line CSV build was used instead specifically to avoid importing them and to hold to the
Owner's stated qty-for-10 target (the saved cart's quantities were all qty-per-board x25,
2.5x more than authorized for this run).

**Action taken:** Both carts built and left in "ready to purchase, not checked out" state, per
Owner's explicit instruction #3/#4 this pass. No checkout, payment, or credential action taken
on either site. Combined total across both distributors (excluding Owner-supplied J2/J3, U8):
**$246.71 (DigiKey) + $261.40 (Mouser) = $508.11**, plus DigiKey's own backorder-none / Mouser's
single C25 backorder noted above. Reported to Owner for purchase authorization this session.

## D-2026-09-01-01 — GRM155R61E105KA12D (C25) replacement APPROVED and purchased by Owner: Taiyo Yuden MSASU105CB5105MFNA01

**Owner decision:** Following the C25 backorder flagged in D-2026-08-31-10 (0.20$/10 backordered
at Mouser during the 10-assembly cart build, filed to open_gaps.md), Owner selected and
purchased Taiyo Yuden MSASU105CB5105MFNA01 in its place, then asked CKE for a second opinion
on the substitution before logging it. CKE reviewed the choice against the original part's
live-verified Mouser spec (Murata GRM155R61E105KA12D: 1uF, 25V, +/-10%, X5R, 0402) and confirmed
it live at Mouser before recommending approval.

**Cross-check (Tier 1/2, live distributor spec data — Newark, DigiKey, and Mouser listings):**
- Candidate MSASU105CB5105MFNA01 (Taiyo Yuden, MSAS series): 1uF (exact match), 50V rating
  (exceeds original's 25V — better margin, not a downgrade), X5R dielectric (exact match),
  0402/1005-metric case, 1.0 x 0.5 x 0.5mm (exact match), standard termination, -55C to +85C
  operating range, Cut Tape/Reel/MouseReel packaging.
- Only non-matching spec: tolerance +/-20% ("M" suffix) vs original's +/-10%. Assessed as
  low-risk for a 1uF X5R decoupling-class part: X5R's own DC-bias and temperature capacitance
  variation already exceeds the +/-10-vs-20% nameplate difference in practice, and 1uF/0402
  values in this application are decoupling/bulk-bypass, not precision timing or filtering
  (which would use a tighter-tolerance C0G/NP0 dielectric instead).
- Corroborating stock signal: live-checked Mouser 2026-09-01 — the chosen +/-20% part
  (963-MSASU105CB5105MF) shows 13,647 In Stock + 60,000 On Order at $0.109/unit (qty 10-99
  break). The exact-tolerance +/-10% sibling, MSASU105CB5105KFNA01 (963-MSASU105CB5105KF), is
  itself showing "Expected 11/19/2026" — the same shortage pattern as the original part — so
  Owner's choice is the variant that is actually buyable today, not an arbitrary loosening of
  spec.
- Price impact: negligible. $0.109/unit (qty10) vs original's backordered $0.02/unit — about
  $0.89 more on the qty10 line, $1.20 more on the qty25 line. Not material to either BOM total.

**Action taken:** Owner had already purchased the part directly (outside the cart-build
workflow) before this decision was filed. Backup BOM updated (`Backup_BOM_Motor_Controller_25x.xlsx`
row C25: mpn/mfr/price/link updated to MSASU105CB5105MFNA01/Taiyo Yuden/$0.109/Mouser; Qty5 BOM
and Qty10 BOM tabs updated with live pricing tiers) and recalculated clean (0 errors, 200
formulas). New totals: Qty5 $250.221 (was $249.021), Qty10 $399.866 (was $398.976). Delivered
and committed to the project folder. `open_gaps.md`'s C25 backorder item is resolved below.
Per Owner: parts will be accepted into inventory on receipt, at which point on-hand quantities
will be logged separately (not yet done — no inventory-tracking action taken this pass).

## D-2026-09-01-02 — 10-assembly production order PLACED by Owner (DigiKey + Mouser)

**Owner statement:** "Ok I ordered all the parts for 10 assemblies." Owner has personally
completed checkout on both distributor carts built under D-2026-08-31-10 (DigiKey $246.71,
Mouser $261.40 as last verified by CKE, Mouser cart adjusted by Owner at checkout to swap the
backordered C25 line for MSASU105CB5105MFNA01 per D-2026-09-01-01). CKE did not access either
distributor's checkout flow, enter payment or shipping information, or place any order — per
Charter Sec. 6/9, checkout/payment remained exclusively the Owner's action throughout, as
reconfirmed explicitly by the Owner at the start of this cart-building task.

**Action taken:** No file or cart changes required — CKE is not tracking distributor order
confirmation numbers, shipment tracking, or invoices (Owner has not shared these; not part of
CKE's remit unless Owner asks). Per the Owner's earlier statement this pass, parts will be
accepted into inventory on arrival and logged as on-hand stock at that time — a separate,
not-yet-started task. Order-placed status noted here for the project record; no other document
changes needed.

## D-2026-09-01-03 — Owner responses to open-issues review: thermal mitigation, next-rev sourcing plan, LED

**Owner statements (in response to CKE's open-issues summary):**
1. "I added via stitching for thermal here" — re: KGR-20260830-04 (copper pour/thermal vias
   under Q2-Q7 and shunts). Owner's own layout action on their own board, Tier 1 self-report.
2. "For the supply chain gaps, I plan on replacing any obsolete or long lead time part on my
   next revision." — general policy covering STM32G431CBU6, SMM4F26A-TR, AS5600L-ASOM, and
   XT30(2+2)PB-M.G.B.
3. "AS5600 manufacture makes a SPI version with higher resolution so I'll be going with that on
   my next revision." — specific next-rev decision for U3.
4. "The LED is very low risk so I'll find a replacement." — re: LNJ347W83RA/LT QH9G-Q2OO-25-2Z4Y
   Vf/color mismatch.

**CKE assessment:**
- KGR-20260830-04: downgraded High -> Medium. Credited as Tier 1 (Owner's own statement about
  their own layout), but not independently verified — this project folder has no gerbers/CAD
  files on file for CKE to check via placement/copper density directly. Recommended a
  thermal-camera check on Q2-Q7/shunts during first power-up bring-up as the real closing
  verification step.
- Items 2-4 are next-revision design decisions, not procurement actions against the current
  56-line BOM or the order already placed. No BOM, cart, or pricing changes made this pass.
  Flagged one forward-looking note for whenever next-rev layout starts: ams OSRAM's SPI
  angle-sensor parts (AS5047P/AS5048A-class) are typically TSSOP-14/16, a different footprint
  and interface (SPI vs I2C) from AS5600L-ASOM's 8-SOIC/I2C — will need a firmware bus change
  alongside the layout change. No candidate part number researched or selected yet.

**Action taken:** `open_gaps.md` updated — KGR-20260830-04 downgraded, LED item marked
Owner-owned, new dated entry added for the next-revision sourcing plan. No BOM/cart/decisions
affecting the current 10-assembly order (already placed under D-2026-09-01-02).

## D-2026-09-01-04 — KGR-20260830-04: Owner supplied a layout screenshot of Q2-Q7 thermal via stitching

**Evidence supplied:** Owner pasted a top-copper PCB layout screenshot showing the Q2-Q7
MOSFET region (the six STL220N6F7 PowerFlat5x6 phase MOSFETs), the three current-sense shunt
resistors (R54/R55/R56, KRL6432E-M-R003-F-T1, labeled VSHUNT_1/2/3), and the surrounding copper
pour. Archived to `reviews/thermal_via_stitching_Q2-Q7_2026-09-01.png` for the permanent
record.

**CKE visual assessment:**
- Via stitching is clearly present and real — plated through-hole vias are visible scattered
  through the copper pour around and between Q2-Q7 and the shunt resistors, not just a bare
  unstitched pour. This upgrades the evidence tier from D-2026-09-01-03's Owner verbal
  statement alone to a direct visual confirmation.
- The vias appear to sit in the field copper around/between the devices rather than as a dense
  grid punched directly through each MOSFET's exposed thermal/drain pad footprint itself (the
  highest-thermal-performance placement for a PowerFlat-style exposed-pad part). This may
  simply be an artifact of the viewing angle/zoom (components would obscure in-pad vias once
  mounted), so this is a caveat, not a finding of a defect.
- What this single top-copper image cannot confirm: total layer count, copper weight, whether
  the vias land on a real heatsinking plane on an inner or bottom layer (vs. just stitching to
  another signal layer), or whether any in-pad vias are tented/plugged (needed to prevent
  solder wicking during reflow if vias sit under the exposed pad directly). None of these are
  visible from a photo — they require the actual gerbers/stackup, which are not in this project
  folder.

**Disposition:** KGR-20260830-04 stays at Medium (not further downgraded/closed on this
evidence alone) — the photo is good corroborating evidence that real thermal design effort was
applied, but the actual performance question can only be closed by measurement. Recommendation
unchanged from D-2026-09-01-03: a thermal-camera check on Q2-Q7 and the shunts during first
power-up bring-up, under real load, is the step that actually closes this KGR.

**Action taken:** Screenshot archived to reviews/. No BOM, cart, or open_gaps.md status change
beyond what D-2026-09-01-03 already recorded (KGR stays Medium).

## D-2026-09-01-05 — KGR-20260830-04: Layer 1 + Layer 5 views confirm via stitching lands on a real inner plane; 1oz/1oz copper noted

**Evidence supplied:** Owner provided a top-layer (Layer 1) footprint view and an inner-layer
(Layer 5, unmasked internal copper) view of the same Q2-Q7/shunt region, and stated 1oz copper
on both layers. Archived to `reviews/thermal_layer1_top_Q2-Q7_2026-09-01.png` and
`reviews/thermal_layer5_inner_plane_Q2-Q7_2026-09-01.png`.

**CKE visual assessment:**
- Layer 5 answers the open question from D-2026-09-01-04 directly: it is not just a stitched
  signal layer, it reads as a broad internal copper plane. The three large through-hole pads
  near the board edge (visible in the original Layer-1-area photo) show pinwheel/spoke thermal-
  relief patterns on Layer 5 — that pattern only exists when a pad needs to be relieved from a
  large surrounding copper pour for solderability, which is itself confirmation that Layer 5 is
  a substantial flooded plane in this area, not isolated copper. The scattered small via holes
  on Layer 5 line up positionally with the Q2-Q7/shunt cluster on Layer 1, i.e. the top-layer
  stitching vias do land on this plane. This closes the specific "do the vias reach a real
  heatsinking layer" caveat raised in D-2026-09-01-04 — yes.
- Copper weight: 1oz (35um) on both Layer 1 and Layer 5. This is a reasonable, common choice
  and not a defect, but it is on the lighter side for aggressive thermal spreading/high-current
  planes (2oz+ is common on dedicated power/thermal layers in higher-current designs). Whether
  1oz is *sufficient* here is fundamentally gated on the still-open motor/actuator current
  spec (KGR-20260830-01) — CKE cannot assess adequacy without knowing the actual per-phase
  operating current this board needs to sustain.
- Still not visible from any layer-view image: via tenting/plugging under any in-pad vias
  (a fab-process/solder-mask detail), and the full layer stackup beyond Layers 1 and 5.

**Disposition:** The "was via stitching to a real plane actually done" question is now well-
evidenced and effectively resolved — this is no longer the residual uncertainty. What remains
open is whether the resulting thermal path is *sufficient*, which depends on the current spec
(KGR-20260830-01) and is only conclusively answered by the thermal-camera check at first
power-up already recommended. KGR-20260830-04 stays at Medium, now explicitly cross-referenced
to KGR-20260830-01 rather than to "was stitching done at all."

**Action taken:** Two additional screenshots archived to reviews/. open_gaps.md updated to
reflect the resolved sub-question and the explicit KGR-01 cross-reference.

## D-2026-09-01-06 — Owner purchased STLINK-V3SET (SWD debug/programming probe)

**Owner statement:** "I also ordered STLINK-V3SET." Purchase made directly by Owner, outside
the CKE cart-building workflow (this is a reusable tool, not a per-board BOM consumable, so it
was never part of the 56-line Custom Motor Controller BOM or the 10-assembly cart build).

**Context:** ST-Link V3SET is ST's own SWD/JTAG debug and programming probe — the correct tool
for both initial programming and debug of the STM32G431CBU6 (U8) on this board. Directly
relevant to a standing procedural item already on record: option-byte programming of
`nBOOT_SEL` at first flash is a mandatory production step (per the 2026-08-30 PB8/BOOT0 vs
I2C1_SCL resolution in open_gaps.md) — this probe is what performs that step, along with normal
firmware flashing/debug across the 10-assembly run.

**Action taken:** Logged for the project record only. No BOM, cart, or open_gaps.md change —
this is a tooling purchase, not a component substitution or new risk.

## D-2026-09-01-07 — Firmware port delta analysis: Recoil reference firmware vs. Custom Motor Controller

**Owner instruction:** "The original BHL STM32 firmware will not work with this custom motor
controller so let's get the team working on the changes to the original source code to get
this board working."

**CKE scope note:** Per CKE's own charter (`01_roles/Chief_Knowledge_Engineer.md`), CKE does
not make product architecture decisions — this pass is the evidence-gathering/delta analysis
that hands off to Embedded Firmware Engineer / Motor Controls Engineer, per those roles'
mandates in `01_roles/`.

**Work done:** Cross-referenced the Recoil reference firmware (`Sources/Web/BHL/Recoil/*`,
targets B-G431B-ESC1) against this board's actual netlist (`design/incoming/Motor Driver.NET`)
pin-by-pin for U8 (STM32G431) and U4 (STDRIVE101TR). Full findings filed to a new document:
`firmware_port_delta.md`. Summary:
- Portable as-is (pin remap only): encoder I2C1, FDCAN1 peripheral choice, PWM loop-rate math,
  the already-known VCP RX/TX USART SWAP fix.
- Real architecture differences needing engineering work: gate driver is 6 independent MCU
  lines (not 3 complementary timer channels) with UL routed to PC13 (needs a timer/AF
  capability check on that pin); current sensing looks like a two-stage chain (STDRIVE101TR's
  own internal current-sense amps feeding the STM32G431's internal opamps) rather than the
  reference's single-stage design — `ADC_OPAMP_CURRENT_COEFFICIENT` cannot be carried over
  and must be recalculated once the STDRIVE101TR gain equation and this board's actual R34/
  R38/etc. resistor values are worked through; bus voltage sense pin (PA0) is confirmed but
  the divider ratio isn't yet traced from the schematic.
- Genuinely unresolved, flagged rather than guessed: the CAN-termination switch's actual
  control-pin source (U1 pin "S1" has no obvious MCU GPIO driver found in the netlist); the
  LAN9252/SPI EtherCAT signal set's role (may be an off-board module per the original design
  review's "theory," not confirmed); BEMF1/2/3 + GPIO_BEMF + STATUS pins, which have zero
  equivalent anywhere in the reference firmware source (grepped, no matches).

**Action taken:** Filed `firmware_port_delta.md` to the project folder; delivered to Owner.
Recommended next step (not yet started): resolve the CAN_TERM/S1 control path and the
bus-voltage-divider resistor identities from the actual schematic drawing, and work out the
STDRIVE101TR current-sense gain equation against the BOM's resistor values, before any
control/driver code is written for those specific subsystems. Awaiting Owner direction on
whether to proceed to drafting firmware changes for the well-understood subsystems now while
those items stay open, or hold all code until they're resolved.

## D-2026-09-01-08 — Firmware direction changed: clean-sheet rewrite (FOC concept only, not a Recoil port); CAN-termination pin confirmed by Owner; LAN9252 deferred

**Owner statements:**
1. "CAN-termination switch's control pin will work." — resolves the D-2026-09-01-07 open item
   (U1's "S1" pin, no obvious MCU GPIO driver found in the netlist). Owner's own confirmation,
   Tier 1, no further detail given on which pin/why.
2. "Don't worry about the LAN9252 for now, that's a project for later." — defers that open
   item; explicitly out of scope for the firmware work starting now.
3. "Let's start from scratch and develop everything from the start for this new board... We
   must follow the same FOC operation as BHL uses. This means concept wise we should use FOC
   but the firmware doesn't need to be the same or a copy of it... this is a custom board so we
   can rewrite everything as we see fit." — supersedes the D-2026-09-01-07 "port Recoil"
   framing. New direction: original firmware, FOC as the control algorithm family (matching
   BHL's own architectural choice per stack_map.md), not a derivative/port of the Recoil
   codebase. The `firmware_port_delta.md` pin/peripheral findings from D-2026-09-01-07 remain
   valid as hardware reference (this board's actual wiring didn't change), but the "adapt
   Recoil's code" framing is dropped.
4. "The CAN bus will communicate with a NVIDIA Jetson Nano Super." — new system fact: this
   board's CAN host is NOT BHL's documented BeeLink N95 NUC (see
   04_projects/Berkeley_Humanoid_Lite/stack_map.md, Layer 3) — it's an NVIDIA Jetson Orin Nano
   Super dev kit. Whether the CAN protocol/frame structure stays CANOpen-inspired (matching
   BHL's documented protocol) or is also open for redesign given the new host was not stated —
   flagged as a question back to Owner, not assumed either way.
5. Owner asked CKE to explain how to use Claude Code (Anthropic's CLI coding agent product) for
   STM32 embedded firmware development, since this is where real code work will happen.

**Action taken:** Logged the direction change and the two resolutions. No firmware code written
yet this pass — CKE responded with the requested Claude Code/embedded-workflow guidance and
raised the CAN protocol reuse-vs-redesign question before scaffolding any new firmware project
structure.

## D-2026-09-03-01 — CAN protocol decision: keep BHL's protocol, target NVIDIA Jetson Orin Nano Super

**Owner statement:** "let's try to keep the CAN protocol and make it work with the Jetson Orin
Nano" — resolves the open question flagged in D-2026-09-01-08 (whether the CANOpen-inspired
protocol should carry over to the new Jetson host or be redesigned). Decision: carry it over.

**CKE research/evidence gathered this pass:**
1. **Jetson Orin Nano Super native CAN support (Tier 1, NVIDIA official Jetson Linux Developer
   Guide, docs.nvidia.com/jetson/archives/r36.2/DeveloperGuide/HR/ControllerAreaNetworkCan.html):**
   one native CAN controller (NVIDIA "TTCAN" block, `mttcan` SocketCAN driver), exposed on the
   J17 header as raw CAN_RX/CAN_TX pins (needs an external transceiver to reach a physical bus —
   already handled on our board's end via U2 TCAN330DCNT). Supports standard + extended frames,
   10 kbps-1 Mbps classic bitrates, and CAN-FD up to 15 Mbps data rate if ever needed. Comes up
   as a normal Linux SocketCAN `can0` interface (`ip link set can0 up type can bitrate <rate>
   ...`). Practical implication: SocketCAN is the same interface model regardless of x86 (BHL's
   BeeLink NUC) vs. this Jetson host, so any BHL host-side CAN handling code should port with a
   device-name/bitrate change, not a rewrite.
2. **Re-extracted the actual protocol spec, not from memory** — re-read
   `Sources/Web/BHL/Recoil/motor_controller_conf.h` in full (Tier 1, Owner-provided source,
   provenance note already on file). This is the concrete "BHL CAN protocol" to preserve:
   - `FrameFunction` enum (4-bit function code, CANopen-style): NMT, SYNC/EMCY, TIME, 4x
     Transmit/Receive PDO pairs, Transmit/Receive SDO, FLASH, HEARTBEAT.
   - `DEVICE_CAN_ID` — a per-device node ID in range [1, 63] (6 bits).
   - A full `Parameter` ID table (0x000-0x140+) covering device/mode/error state, position
     controller, current controller, powerstage, motor, and encoder parameter groups — this is
     the SDO/PDO addressing vocabulary the host uses to read/write each motor controller.
   - **Not confirmed this pass:** the exact bit-packing of FrameFunction + DeviceID into the
     11-bit standard CAN identifier. Grepped `main.c` (also on file) for the packing logic —
     not present there; it must live in a CAN driver/comms source file CKE does not have on
     file yet. Standard CANopen convention (function code in the high bits, node ID in the low
     bits of the COB-ID) is the likely scheme given the enum values and 6-bit ID range, but this
     is an inference, not sourced — **do not hard-code an assumed bit-packing into new firmware
     without confirming it**, either from the actual Recoil CAN driver source (if Owner can
     supply it) or by Owner/EE decision to define the packing fresh (still "the same protocol"
     in spirit — same function codes, same parameter table — even if the bit-packing is
     formalized rather than reverse-engineered).

**Action taken:** Logged this decision. No firmware code written. Next step is for Owner/
Embedded Firmware Engineer to either supply the Recoil CAN driver source (to confirm exact COB-
ID packing) or make an explicit call on the packing scheme for the new firmware. Everything else
needed to start (function codes, parameter table, node ID range, Jetson-side interface model) is
now on file with Tier 1 evidence.

## D-2026-09-03-02 — Owner supplied can.c: confirms Standard ID + Classic CAN, but ID bit-packing formula still not located

**Owner supplied:** `can.c` ("Generic CAN driver library", Recoil firmware, verbatim paste in
chat). Archived to `Sources/Web/BHL/Recoil/can.c` with provenance note.

**What this file confirms (Tier 1, direct source read):**
- The driver is a thin wrapper over the STM32G4 FDCAN HAL (`HAL_FDCAN_*`) — `CAN_init` sets up
  one mask-based RX filter, `CAN_getRxFrame`/`CAN_putTxFrame` move a generic `CAN_Frame` struct
  (`id`, `id_type`, `frame_type`, `size`, `data[]`) to/from the FDCAN peripheral.
- `CAN_init`'s filter hardcodes `FDCAN_STANDARD_ID` — regardless of what `CAN_ID_EXTENDED`
  support exists elsewhere in the struct, the actual RX filter this firmware installs only
  accepts Standard (11-bit) identifiers. Consistent with `DEVICE_CAN_ID` (6 bits) +
  `FrameFunction` (4 bits) = 10 bits fitting inside an 11-bit standard ID.
  **This resolves the "Standard vs Extended ID" question in favor of Standard.**
- `CAN_putTxFrame` hardcodes `tx_header.FDFormat = FDCAN_CLASSIC_CAN` and
  `BitRateSwitch = FDCAN_BRS_OFF` — despite using the FDCAN peripheral, this firmware transmits
  **Classic CAN frames only, not CAN-FD**. Relevant to the Jetson Orin Nano Super target: no
  CAN-FD support is actually required for protocol compatibility (classic CAN is within the
  Jetson's native `mttcan` capability, confirmed D-2026-09-03-01).

**What this file does NOT resolve:** the actual bit-packing of `FrameFunction` + `DEVICE_CAN_ID`
into `CAN_Frame.id` is not in this file — `id` is treated as an opaque `uint32_t` already
assembled by the caller before `CAN_putTxFrame` is invoked (and parsed by the caller after
`CAN_getRxFrame`, not here). That assembly/parsing logic lives in a higher-layer source file
(something that builds `CAN_Frame` objects from `Mode`/`Parameter`/`FrameFunction` — a
comms/protocol task file, not yet supplied) that CKE does not have on file. **The open item
from D-2026-09-03-01 is only partially closed**: Standard ID and Classic CAN are now confirmed;
the exact packing formula (e.g., `(function << 6) | device_id`, or some other arrangement)
remains unconfirmed and should not be assumed in new firmware without either that source file or
an explicit Owner/EE decision to define the packing.

**Action taken:** Archived can.c. No firmware code written. Asked Owner whether a higher-layer
comms/protocol source file exists to supply next.

## D-2026-09-03-03 — Owner supplied can.h: confirms driver interface/types, no new resolution on ID bit-packing

**Owner supplied:** `can.h`, the header counterpart to `can.c` (D-2026-09-03-02). Archived to
`Sources/Web/BHL/Recoil/can.h` with provenance note.

**What this confirms:** the `CAN_Frame` struct layout (`id` as opaque `uint32_t`, `id_type`,
`frame_type`, `size`, `data[8]`) and the `CAN_IDType`/`CAN_FrameType` enums match exactly what
`can.c`'s implementation already implied — no surprises, straightforward generic driver
interface. `CAN_init`'s `id_filter`/`id_mask` parameters are plain `uint32_t`, confirming (as
already inferred) that filter construction is the caller's responsibility, not this layer's.

**Does not resolve:** same gap as D-2026-09-03-02 — this is purely the driver interface
(HAL-facing), not the protocol layer. It contains no reference to `FrameFunction`,
`DEVICE_CAN_ID`, or `Parameter` (the CANopen-style protocol types from
`motor_controller_conf.h`), so it cannot and does not answer how those get packed into
`CAN_Frame.id`. That logic is confirmed to live in a still-unsupplied higher layer (whatever
code constructs a `CAN_Frame` before calling `CAN_putTxFrame`, and parses one after
`CAN_getRxFrame`).

**Action taken:** Archived can.h. No firmware code written. Open item unchanged from
D-2026-09-03-02 — CKE told Owner plainly that this file, while genuine and useful for interface
completeness, does not close the bit-packing question, and asked whether a comms/protocol-layer
source file exists to supply next.

## D-2026-09-03-04 — main.c re-supplied (identical, already on file); two new findings from its FDCAN register values

**Owner supplied:** `main.c`. CKE diffed it byte-for-byte against the copy already archived at
`Sources/Web/BHL/Recoil/main.c` (read earlier this session, 970 lines including CKE's provenance
note) — content is identical; nothing new to file. No re-archive needed.

**New analysis performed on this re-read (Tier 1, computed from the file's own register values):**

1. **FDCAN nominal bitrate = 1 Mbps, computed from `MX_FDCAN1_Init`'s register values.**
   `NominalPrescaler=16`, `NominalTimeSeg1=7`, `NominalTimeSeg2=2` (+1 implicit sync segment =
   10 time quanta/bit), `ClockDivider=FDCAN_CLOCK_DIV1`. `SystemClock_Config` (same file) drives
   SYSCLK to 160 MHz (HSI 16MHz -> PLLM DIV1 -> PLLN x20 = 320MHz VCO -> PLLR DIV2 = 160MHz),
   independently cross-checked against `motor_controller_conf.h`'s own comment ("SYS_CLK / TIM_ARR
   / TIM_REPTITION = 160 MHz / 4000 / 4 = 10 kHz") — two independent sources agree on 160MHz.
   `SystemClock_Config` contains no explicit `HAL_RCCEx_PeriphCLKConfig` override for FDCAN, so
   CKE assumes the STM32G4 reset default (FDCAN kernel clock = PCLK1); with
   `APB1CLKDivider=DIV1`, PCLK1 = 160MHz. Bit time = Prescaler x TQ / Clock = 16 x 10 / 160e6 =
   1us -> exactly 1 Mbps. This is a standard motor-CAN bus rate, which corroborates the default-
   clock-source assumption even though the explicit peripheral-clock-select call wasn't present
   in the file to confirm it directly. **Actionable for Jetson bring-up:**
   `ip link set can0 up type can bitrate 1000000` is the likely correct value once the physical
   bus is confirmed to run at this rate (should still be verified against actual bus behavior
   once hardware is up, not treated as unconditionally final).
2. **GPIO_CAN_TERM_Pin identifier name matches the netlist's own net name at U8 pin 3.**
   `firmware_port_delta.md`'s unresolved CAN-termination item noted the netlist's own net name
   at U8 pin 3 is "CAN_TERM" (tied via 0-ohm R26 to U1 pin 3). This main.c independently confirms
   the reference firmware names its corresponding GPIO `GPIO_CAN_TERM_Pin`, configured as a plain
   push-pull output, driven LOW at boot. Two independently-named sources (hardware netlist net
   name, firmware GPIO identifier) agreeing on "CAN_TERM" is corroborating evidence (not proof)
   that this is the pin Owner meant in D-2026-09-01-08 ("CAN-termination switch's control pin
   will work"). **This does not explain U1 pin 4 ("S1")** — still no sourced evidence of what
   drives that pin; may be internal to the analog switch's own logic, or a separate net not yet
   traced. That part of the item stays open.

**Action taken:** No new file archived (duplicate content). Logged the bitrate calculation and
the naming cross-reference. Neither finding resolves the still-open CAN-ID bit-packing question
(D-2026-09-03-02/03) — `APP_init()`/`APP_main()`, where that logic would live, are declared but
not defined in this file. Asked Owner whether a source file implementing those functions exists.

## D-2026-09-03-05 — RESOLVED: CAN ID bit-packing formula found — CAN_ID = (FrameFunction << 7) | DeviceID

**Owner supplied:** `app.h` and `app.c` (the application glue layer that calls `MotorController_*`
and builds/dispatches `CAN_Frame`s). Archived to `Sources/Web/BHL/Recoil/app.h` and `app.c` with
provenance notes.

**This closes the open item from D-2026-09-03-01/02/03/04.** In `app.c`'s TIM8 period-elapsed
handler (periodic telemetry broadcast), the outgoing frame identifier is built as:

    tx_frame.id = (FUNC_TRANSMIT_PDO_4 << 7) | controller.device_id;

**Confirmed formula: `CAN_ID = (FrameFunction << 7) | DeviceID`** — 4-bit function code in bits
[10:7], device ID in bits [6:0] (7 bits of room, even though `DEVICE_CAN_ID` is documented/
constrained to [1,63] — 6 bits used, 1 bit of headroom by design), all fitting inside the 11-bit
Standard ID already confirmed in `can.c`. This is the standard CANopen COB-ID convention
(function code high, node ID low) — the inference in D-2026-09-03-01 turns out correct, now
sourced rather than assumed. **New firmware can now implement this exactly**, closing the last
unresolved piece of "keep BHL's CAN protocol."

**Other confirmed architecture notes from this pass (context, not new open items):**
- `HAL_FDCAN_RxFifo0Callback` -> `CAN_getRxFrame` -> `MotorController_handleCANMessage` — all
  protocol dispatch (SDO param read/write, NMT, mode changes) lives in `motor_controller.c`
  (referenced via `motor_controller.h` in `app.h`'s includes; not yet supplied — optional
  reference only, not a blocker, since the packing formula itself is now confirmed and Owner's
  direction is to write new FOC/control-loop code from scratch regardless).
- TIM1 period-elapsed -> `MotorController_update` (10kHz current-loop tick, matches
  `COMMUTATION_FREQ`). TIM2 period-elapsed -> 1000ms safety watchdog -> forces `MODE_DAMPING` +
  `ERROR_WATCHDOG_TIMEOUT` if no host traffic. TIM8 period-elapsed -> periodic PDO_4 telemetry
  broadcast (position + velocity, 8 bytes) when `fast_frame_frequency != 0`. These are
  architecture patterns for the Motor Controls/Embedded Firmware Engineers to consider for the
  new design, not CKE decisions.

**Action taken:** Archived both files. Logged full resolution of the CAN protocol bit-packing
question. This closes the last open item blocking a complete, sourced CAN protocol spec for the
new clean-sheet firmware (function codes + parameter table + node ID range + Standard ID +
Classic CAN + 1 Mbps + packing formula — all now Tier 1 confirmed). Handing off to Embedded
Firmware Engineer / Motor Controls Engineer per CKE's charter boundary (CKE does not make
architecture/implementation decisions).

## D-2026-09-03-06 — Claude Code setup delivered; firmware design phase begins (Embedded Firmware Engineer / Motor Controls Engineer)

**Owner request:** step-by-step Claude Code setup for the team, then begin the next phase
bringing in the Embedded Firmware Engineer and Motor Controls Engineer roles.

**Delivered:**
1. **Claude Code setup kit** at `04_projects/Custom_Motor_Controller/claude_code_setup/`:
   `README.md` (install/init/setup steps for Claude Code on Owner's Windows machine, researched
   against current Claude Code documentation), `CLAUDE.md` (compact project-context file for the
   new firmware repo), and `agents/embedded-firmware-engineer.md` +
   `agents/motor-controls-engineer.md` (Claude Code subagent definitions whose mandates are
   adapted directly from this project's own `01_roles/Embedded_Firmware_Engineer.md` and
   `01_roles/Motor_Controls_Engineer.md` charter files — same "does not" boundaries carried
   over, e.g. neither subagent independently accesses external information, matching the org
   charter's KGR-routing-through-CKE pattern). These are templates for Owner to copy into a new
   local git repository; Claude Code itself runs on Owner's machine, outside this session.
2. **`firmware_design_kickoff.md`** — a consolidated, fully-sourced handoff brief for the
   Embedded Firmware Engineer / Motor Controls Engineer: hardware pin mapping (from
   `firmware_port_delta.md`), the complete CAN protocol spec (D-2026-09-03-01/02/03/05),
   reference-only timing constants with an explicit "verify, don't assume" caveat, and an
   itemized list of six open architecture decisions (PWM generation scheme given the 6-line gate
   driver and PC13 question; current-sense gain chain; bus-voltage divider ratio; safety/fault
   philosophy; CAN dispatch architecture; the two still-open KGRs blocking final tuning
   numbers). Per CKE's charter boundary, this brief does not resolve those six items — it hands
   them to the roles who own that mandate.

**Action taken:** Logged this as the start of the firmware design phase. No firmware code
written by CKE (out of mandate). Next actual design/code work happens either in a future Owner
session invoking the Embedded Firmware Engineer/Motor Controls Engineer roles directly, or in
Owner's local Claude Code session using the subagents delivered above — CKE continues owning
knowledge base/evidence tracking for whatever comes back from either.

## D-2026-09-03-07 — Build system chosen: STM32CubeIDE built-in (managed build)

**Owner decision:** use STM32CubeIDE's built-in build system (Eclipse CDT managed build) rather
than a standalone CMake + arm-none-eabi-gcc setup, for the new firmware repo
(`custom-motor-controller-fw`, created this pass at
`<FW_REPO_ROOT>`, git initialized, Claude Code context
files copied in per D-2026-09-03-06's setup kit).

**Implication:** CLAUDE.md's "Build & flash" section (currently placeholder `TODO`s) can't be
filled in with real commands until an actual STM32CubeIDE project exists inside the repo — the
managed-build headless CLI command needs a real project/build-config name, which doesn't exist
yet. Next step (in progress, not a CKE action — this is Owner + local Claude Code territory):
create the STM32CubeIDE project targeting STM32G431CBU6, located inside the git repo so it's
tracked, matching the pin mapping already documented in `firmware_design_kickoff.md`.

**Action taken:** Logged the choice. No CLAUDE.md edit yet (waiting on real project/config
names). This is being tracked here for continuity, not because CKE is doing the CubeIDE/Claude
Code work itself.

## D-2026-09-04-01 — LAN9252 (EtherCAT PHY) pins mapped in CubeMX, unconfigured/reserved; one real conflict flagged (PA6); found a conflicting build-system decision on file

**Owner statement:** "I know I mentioned not to worry about the LAN9252, but let's go ahead and
map the pins on the STM32 so we can account for them now. We can comment this code out until we
need it. It's forward thinking for future implementation." This does not reopen
D-2026-09-01-08's deferral of LAN9252 *functional* bring-up — it only asks for the pins to be
reserved in the `.ioc` now so later work doesn't collide with them.

**What was done (CKE, in the CubeMX GUI, not firmware code):** Using the exact per-pin signal
table already on file in `design/incoming/Motor Driver.NET` (lines 642-666: pins
14/22/25/26/27/28/29/38 = PHY_RST/PHY_nINT/PHY_nCS/PHY_SCK/PHY_MISO/PHY_MOSI/PHY_SYNC0/PHY_SYNC1)
cross-referenced against the verified datasheet pin table, mapped:
- **PB13/PB14/PB15 (pins 26/27/28) → SPI2 hardware peripheral** (Full-Duplex Master, SCK/MISO/
  MOSI). These are STM32G431's standard SPI2 AF pins — the schematic's own pin choice makes it
  unambiguous this was designed for the hardware SPI2 block, not bit-banged GPIO.
- **PB12 (pin 25, PHY_nCS) → GPIO_Output**, software-controlled chip-select (not SPI2's hardware
  NSS), default level **High** (deselected) — a config choice, not a datasheet fact, flagged as
  such.
- **PB10 (pin 22, PHY_nINT) → GPIO_Input**, plain (no EXTI/interrupt enabled, no NVIC wired up).
- **PC6 (pin 29, PHY_SYNC0) and PA15 (pin 38, PHY_SYNC1) → GPIO_Input**, plain, same reasoning.
- All four given User Labels (LAN9252_nCS / LAN9252_nINT / LAN9252_SYNC0 / LAN9252_SYNC1).
Deliberately left as plain reserved GPIO rather than wiring up EXTI/interrupts or any actual
SPI transaction code — this is the ".ioc-level" equivalent of "commented out until needed": the
pins are claimed so nothing else can be assigned there, clock/GPIO init is generated (inert —
no runtime behavior), but no LAN9252 driver/EtherCAT stack logic exists yet. That real driver
code, when it's written, is Embedded Firmware Engineer / local Claude Code territory per
Section 6, not CKE's.

**Also fixed while here:** `SYS > Debug` was set to **Disable** (no SWD/JTAG pins reserved at
all) — left over from however the project was started. Changed to **Serial Wire** (2-pin SWDIO/
SWCLK on PA13/PA14 only), the near-universal safe default for STM32 designs. Flagging this
because Debug=Disable plus a first flash can leave a board unrecoverable without BOOT0 hardware
strapping — directly related to the `nBOOT_SEL` first-flash risk already noted in this project's
design-review action items. This did not conflict with the LAN9252 mapping (Serial Wire only
claims PA13/PA14; PA15 stayed free for PHY_SYNC1).

**Conflict found, NOT resolved — needs Owner/EE decision:** PA6 (pin 14) is PHY_RST in the
netlist, but PA6 is already committed as **OPAMP2's external VOUT pin** (the active
current-sense signal for one of the three phases, configured and in use — not deferred). The
Design_Review_Report_2026-08-30.md (line 64) already flagged this exact pin-sharing at 80%
confidence ("OPAMP1/2/3 VOUT pins are repurposed for other functions — floating/PHY_RST/
TIM1_CH3N") without resolving it. CKE did not assign PA6 to anything LAN9252-related in CubeMX
and is not guessing how an analog op-amp output and a digital PHY reset line coexist on one
net (time-multiplexed by firmware? a series/pull arrangement on the PCB? something else?) —
this needs the schematic and an EE call before any firmware drives that pin for LAN9252 reset.

**Corroborating finding (refines, doesn't reverse, a 2026-09-04 earlier finding this same
session):** the design review's same line 64 also names "TIM1_CH3N" as one of the three
repurposed OPAMP VOUT pins. TIM1_CH3N is PB1 — the same physical pin already identified as
OPAMP3's "would-be" Standalone-mode VOUT pin. This suggests OPAMP3's Standalone mode wasn't
just unavailable because of a UFQFPN48 package bonding limit (this session's earlier, weaker
hypothesis) — it may more precisely be because this board's schematic deliberately routes that
pin to TIM1_CH3N instead, which would make "standalone Internally connected_IO" mode correct
for a design reason, not only a package-limitation workaround. Both explanations lead to the
same correct CubeMX configuration already in place; this only refines the "why," and is noted
here rather than silently rewritten into the earlier finding.

**Unrelated but significant — found while reading this file, not something CKE was asked to
check today:** `D-2026-09-03-07` (below) records the Owner choosing **STM32CubeIDE's built-in
managed build** over a standalone CMake setup for this same repo. That is the opposite of the
toolchain this Cowork session was directed to use today ("generating with CMake selected as the
toolchain") — and CMake is what was actually generated (this pass and the initial `.ioc`
generation earlier). CKE has not reconciled these and is not silently picking one: flagging both
so Owner can say which one is current. If STM32CubeIDE's managed build is what should actually
be in the repo, the `.ioc`'s Project Manager > Toolchain/IDE setting needs to be changed from
CMake to STM32CubeIDE and the project regenerated.

**Action taken:** Pins mapped and labeled in the `.ioc`, code regenerated (same location,
`<FW_REPO_ROOT>`). Debug port fixed to Serial Wire.
PA6/PHY_RST conflict and the CMake/STM32CubeIDE toolchain discrepancy both delivered to Owner
as open items, not resolved unilaterally.

## D-2026-09-04-02 — RESOLVED: toolchain is CMake (supersedes D-2026-09-03-07); PA6/OPAMP2 conflict resolved by Owner; full pin sweep against exact netlist

**Owner statement (direct, in response to D-2026-09-04-01's flagged conflict):** "so PA6
doesn't need to be configured for the output of the opamp2. The output isn't needed since it
doesn't drive anything externally. The inputs are needed for the shunt measurement that's used
in the code we're going to write later. Also we're going to use CMake, update the decision."

**Toolchain — RESOLVED:** CMake is confirmed as current. `D-2026-09-03-07` ("Owner decision: use
STM32CubeIDE's built-in build system... rather than a standalone CMake setup") is superseded by
this statement — CKE does not know why the two conflicted (different session, changed mind, or
an error in one of the logs) and is not guessing; noting the supersession here rather than
editing D-2026-09-03-07's own text, so both statements stay on record. No `.ioc` change needed
(Toolchain/IDE was already set to CMake, per Owner's original instruction this session).

**PA6/OPAMP2 — RESOLVED:** OPAMP2's VOUT does not need an external pin — only VINP/VINM
(current-shunt inputs) are used by the eventual firmware. Same reasoning independently confirmed
for **OPAMP1**: this session pulled the exact KiCad netlist for U8 (`design/incoming/Motor
Driver.NET`, lines 628-678 — the full, authoritative 49-pin table, superseding the
partial/summarized pin lists used earlier) and pin 10 (PA2, OPAMP1's Standalone-mode VOUT pin)
is an anonymous, unnamed net (`NetU8_10`) — not tied to anything — matching Owner's own
independently-stated "unused pins: PA2, PB4, and PC15" list. So OPAMP1 gets the same fix as
OPAMP2 for the same underlying reason (Owner did not separately request the OPAMP1 change; CKE
inferred it from the confirmed-unused PA2 fact and is flagging that inference here rather than
treating it as a direct instruction).

**Action taken in CubeMX:** OPAMP1 and OPAMP2 both changed from "Standalone" (external VOUT
pin) to "standalone Internally connected_IO" mode (VOUT routed internally to their respective
ADC channels, no external pin claimed) — same mode already in use for OPAMP3, now applied
uniformly across all three current-sense channels for a consistent reason (none of the three
op-amp outputs are read by anything outside the MCU on this board). This frees **PA2** (fully
unused, confirmed) and **PA6** (now available for PHY_RST as originally intended by the
netlist). PA6 → PHY_RST assignment and the remaining reserved-pin sweep below were interrupted
mid-session by the Windows machine's screen lock (inactivity timeout) before they could be
completed in the CubeMX GUI — **not yet done as of this entry**, picking back up once the
machine is unlocked.

**Full-netlist pin sweep (exact text from Motor Driver.NET, not summarized/approximate):**
verified every one of U8's 49 pins against the authoritative datasheet pin table. Confirms (no
change needed): CAN_TERM=PC14 (pin 3, via 0-ohm R26 — the doc's original citation was correct;
an in-session visual read of the schematic image briefly cast doubt on this, resolved by going
back to the netlist text), I2C1 SDA=PB7/SCL=PB8 (pin 45/46 — also briefly doubted from the image
read, also confirmed correct by netlist), FDCAN1 RX=PA11/TX=PB9 (pins 33/47, matching the
original doc), USART3 pins 39/40 net names are VCP_RX(PC10)/VCP_TX(PC11) — read from the
connector/bridge-chip's perspective, so VCP_RX (what the bridge receives) = the MCU's TX pin and
vice versa; this is naming perspective only and confirms, not contradicts, the existing
PC10=USART3_TX/PC11=USART3_RX configuration. Also newly confirms WL=PB1 (TIM1_CH3N) as an exact
netlist fact (not an inference) — strengthens D-2026-09-04-01's corroborating note about why
OPAMP3 can't use external Standalone mode: PB1 is unambiguously WL/TIM1_CH3N, not available as
OPAMP3's VOUT pin, independent of any package-bonding question.

**Newly identified, real net names, not yet configured in CubeMX (all confirmed unused/reserved
per doc's existing "purpose unknown, do not assume a function" stance on this family of
signals):** PA4=BEMF1 (pin 12), PC4=BEMF2 (pin 16), PB11=BEMF3 (pin 24), PB5=GPIO_BEMF (pin 43),
PB6=STATUS (pin 44), PB3=SWO(DEBUG) (pin 41, likely a debug-trace broadout, not required for
basic Serial-Wire debugging which only needs PA13/PA14). Plan (not yet executed — see above):
reserve each as GPIO_Input, no pull, with a User Label matching its net name, same convention
used for the LAN9252 SYNC/nINT pins — claims the pin without assuming a function, consistent
with the doc's own instruction not to guess at BEMF/STATUS purpose.

**Confirmed genuinely unused/no-connect (matches Owner's own list exactly):** PA2 (pin 10, freed
by this entry's OPAMP1 fix), PB4 (pin 42, anonymous net `NetU8_42`), PC15 (pin 4, anonymous net
`NetU8_4` — LSE oscillator pin, unused since this board's crystal Y2/R27 is on PF0/PF1 for HSE,
not PC14/PC15 for LSE). PG10/NRST (pin 7) is the dedicated hardware reset pin — not a
configurable GPIO, which is why it doesn't appear as "configured" in the .ioc; no action needed.

**Action still needed next session/resumption:** in CubeMX — assign PA6 = PHY_RST (GPIO_Output;
default level not yet decided, leaning toward Low/asserted-reset as the conservative default
until firmware explicitly releases it, but this is a config choice CKE will flag, not a
datasheet fact); add the six reserved-pin labels above; regenerate code; verify Unused GPIOs
count drops correctly. Also should re-verify PA2 shows as fully free (Reset_State) after the
OPAMP1 mode change, not left in some half-configured state.

## D-2026-09-05-01 — Reserved-pin sweep completed (LAN9252_RST + six BEMF/STATUS/SWO reservations); OPAMP3 found disabled mid-sweep and fixed; two transient misconfigurations caught and corrected; code regenerated

**Context:** resuming directly from D-2026-09-04-02's "action still needed" list, after a
Windows screen-lock interruption. All work done live in the CubeMX GUI via computer-use
automation, with the Owner completing the final OPAMP3/PB0 fix manually after CKE's automation
repeatedly mis-clicked a very small context menu (documented below).

**Pin assignments completed this session (GPIO_Input, no pull, unless noted):**
- PA6 = **LAN9252_RST** (GPIO_Output, default level Low/asserted-reset, per D-2026-09-04-02's
  stated preference) — now possible because OPAMP2's VOUT no longer claims this pin (mode fix
  already logged in D-2026-09-04-02; this session only re-verified it survived the screen-lock
  interruption intact, then added the GPIO_Output config and label).
- PA4 = **BEMF1** (pin 12)
- PC4 = **BEMF2** (pin 16)
- PB11 = **BEMF3** (pin 24)
- PB5 = **GPIO_BEMF** (pin 43)
- PB6 = **STATUS** (pin 44)
- PB3 = **SWO_DEBUG** (pin 41) — label sanitized from the netlist's literal net name
  `SWO(DEBUG)`, which contains characters (parentheses) not legal in a CubeMX User
  Label/C identifier. This is a naming-convention substitution only, not a functional
  assumption about the pin.

All six reservations use CubeMX's GPIO_Input/no-pull/User-Label pattern already established for
the LAN9252 SYNC/nINT pins — claims the pin and documents its net name without assuming a
function, consistent with the project doc's standing "purpose unknown, do not assume" stance on
this signal family.

**OPAMP3 found in "Disable" mode — not part of the planned work, discovered and fixed this
session:** while doing a final full-pinout review before code regeneration, CKE noticed OPAMP3's
Mode dropdown read "Disable" and its VINP pin (PB0) had reverted to `COMP4_INP` instead of
`OPAMP3_VINP`. Best available explanation (not directly observed, inferred from the sequence of
tool actions in this session's own history): during the PB11-troubleshooting misclicks logged in
the prior segment's summary, a corrective click intended to restore PB0 to `OPAMP3_VINP`
inadvertently interacted with OPAMP3's Mode/pin state in a way that left the peripheral disabled
rather than in the "standalone Internally connected_IO" mode used by OPAMP1 and OPAMP2. CKE is
flagging this as an inference, not a confirmed root cause — the exact mechanism was not
captured.

**Fix applied:** set OPAMP3 Mode to **"standalone Internally connected_IO"** (same mode as
OPAMP1/OPAMP2, and for the same reason: PB1, OPAMP3's Standalone-mode VOUT pin, is committed to
TIM1_CH3N per the netlist-confirmed WL=PB1 fact in D-2026-09-04-02, so VOUT must be routed
internally rather than brought out externally). Confirmed via the GPIO Settings table under
OPAMP3: PB0 = `OPAMP3_VINP`, PB2 = `OPAMP3_VINM0`. OPAMP3's tree icon shows a yellow warning
triangle ("Partly disabled conflict with: TIM1 Channel3 PWM Generation CH3/CH3N or/and PB10
mapped with GPIO_Input") rather than a green checkmark — CKE assesses this as an expected,
benign status message (not a functional defect): it is CubeMX reporting that the pins which
would carry OPAMP3's VOUT in full Standalone mode are in use elsewhere, which is exactly the
intended outcome of choosing the internally-connected variant. OPAMP2 shows the identical
yellow-triangle status for the same reason (its own VOUT pin, PA6, is now LAN9252_RST), while
OPAMP1 shows green only because nothing has yet claimed its freed VOUT pin (PA2). This
green/yellow difference is flagged here as an observation, not verified against ST documentation
in this session — if the Owner wants to confirm "partly disabled conflict" truly has no
functional effect on the generated init code, that would need a check of the generated
`MX_OPAMP3_Init()` output against OPAMP1/OPAMP2's, which was not done this session.

**Two transient misconfigurations this session (caught before code generation, logged per the
doc's evidence-discipline norms even though corrected):**
1. PC4 was briefly set to `USART1_TX` instead of `GPIO_Input` (context-menu row miscalculation).
   Caught immediately via the diagram label and Unused-GPIOs counter; corrected to `GPIO_Input`
   before the BEMF2 label was applied.
2. PB0 cycled through `COMP4_INP` → `OPAMP3_VINP_SEC` → back to `COMP4_INP` several times while
   CKE's automation tried and repeatedly missed the correct `OPAMP3_VINP` row in PB0's
   context menu (a ~13px-tall list where `OPAMP3_VINP` and `OPAMP3_VINP_SEC` sit on adjacent
   rows). CKE was not able to reliably hit the correct row via computer-use pixel coordinates
   after many attempts and handed off precise written instructions; **the Owner performed the
   final correct click** (PB0 → `OPAMP3_VINP`) and the OPAMP3 Mode change manually. Logged here
   for transparency about where automation reliability broke down.

**Verified, no change needed:** PA2 confirmed still free/Reset_State (no label, gray on
diagram) — final re-check requested in D-2026-09-04-02 is now complete.

**Code regenerated:** CubeMX "GENERATE CODE" run successfully, output confirmed at
`<FW_REPO_ROOT>`, project language C, CMake toolchain
(per D-2026-09-04-02). This is the first code generation to include every change from this
entry and D-2026-09-04-02 (OPAMP1/OPAMP2/OPAMP3 mode fixes, PA6=LAN9252_RST, all six BEMF/
STATUS/SWO reservations) — the on-disk project was stale with respect to these changes until
this run.

**Not done this session, still open:** no review of the actual generated `.c`/`.h` files (e.g.
`MX_GPIO_Init`, `MX_OPAMP3_Init`) to confirm they reflect the intended configuration — this
entry documents the CubeMX GUI state and the regeneration event only, not a code-level
verification.

## D-2026-09-05-02 — RCC/clock: PG10-NRST and PF0/PF1-HSE reviewed; decision to follow BHL/Recoil's exact clock tree (HSI+PLL, HSE unused) rather than the board's populated 8MHz crystal

**Owner question:** whether PG10 (wired to J1 pin 12, the JTAG connector) and PF0/PF1 (wired to
an 8MHz external crystal per the netlist, per D-2026-09-04-02's PC15/LSE note) need any CubeMX
configuration.

**PG10 — RESOLVED, no action needed.** Opened PG10's context menu directly on the CubeMX pinout
diagram: this package (UFQFPN48) labels the pin itself **"PG10-NRST"** — PG10's GPIO function is
not broken out separately in this pin count; the pin is physically NRST only. Its current state
is "Reset_State," which for this pin *is* the NRST function. This already satisfies the JTAG
connector's reset line with zero configuration required.

**PF0/PF1 — checked RCC, found High Speed Clock (HSE) = Disable** (pins unconfigured,
Reset_State, on the diagram — clock tree currently running on internal HSI by default, not the
board's populated 8MHz crystal). Owner asked to check what the BHL/Recoil reference firmware
does here and follow it rather than deciding independently.

**Read directly from the archived source** (`Sources/Web/BHL/Recoil/main.c`,
`SystemClock_Config()`, lines 168-208 — Tier 1, exact register values, not the D-2026-09-03-04
summary of the same file):
```
RCC_OscInitStruct.OscillatorType = RCC_OSCILLATORTYPE_HSI;
RCC_OscInitStruct.HSIState = RCC_HSI_ON;
RCC_OscInitStruct.PLL.PLLState = RCC_PLL_ON;
RCC_OscInitStruct.PLL.PLLSource = RCC_PLLSOURCE_HSI;
RCC_OscInitStruct.PLL.PLLM = RCC_PLLM_DIV1;
RCC_OscInitStruct.PLL.PLLN = 20;
RCC_OscInitStruct.PLL.PLLP = RCC_PLLP_DIV2;
RCC_OscInitStruct.PLL.PLLQ = RCC_PLLQ_DIV2;
RCC_OscInitStruct.PLL.PLLR = RCC_PLLR_DIV2;
HAL_PWREx_ControlVoltageScaling(PWR_REGULATOR_VOLTAGE_SCALE1_BOOST);
RCC_ClkInitStruct.SYSCLKSource = RCC_SYSCLKSOURCE_PLLCLK;
AHBCLKDivider = /1, APB1CLKDivider = /1, APB2CLKDivider = /1;
HAL_RCC_ClockConfig(..., FLASH_LATENCY_4);
```
**Finding: BHL/Recoil does not use HSE/the external crystal at all.** PLL source is HSI
(internal 16MHz), M=/1 -> 16MHz into PLL, N=x20 -> 320MHz VCO, R=/2 -> **SYSCLK = 160MHz**
(P=/2 and Q=/2 also produce 320/2=160MHz on their respective outputs, likely feeding ADC/other
peripheral clock trees — not traced further this entry). Voltage Scale 1 Boost mode and Flash
Latency 4WS are required/used at this frequency. This 160MHz figure is the same value already
cross-corroborated in D-2026-09-03-04 from two independent sources (this same
`SystemClock_Config` and `motor_controller_conf.h`'s comment) — this entry adds the exact PLL
register values behind that number, read fresh from source rather than re-citing the summary.

**Decision (Owner-directed): follow BHL/Recoil's clock tree exactly.** HSE stays **Disable**;
PF0/PF1 remain unconfigured (Reset_State) — no change from their current state. **Flagging an
open observation, not resolved this entry:** the board has a real, populated 8MHz crystal (Y2)
wired to PF0/PF1 per the netlist, but the reference firmware this project is basing its clock
config on never uses it. CKE does not have evidence for why the crystal is populated if unused
by design (could be an unused provision carried over from a reference design, a future/alternate
clock-source option, or something else) — not guessing at which; noting it as an open question
rather than silently ignoring the discrepancy.

**Action taken in CubeMX (RCC / Clock Configuration):** PLL Source = HSI, PLLM = /1, PLLN = 20,
PLLP = /2, PLLQ = /2, PLLR = /2, SYSCLK Source = PLLCLK, AHB/APB1/APB2 prescalers = /1, Voltage
Regulator = Scale 1 (Boost mode), confirmed Flash Latency auto-computes to 4 WS — matching
`SystemClock_Config()` above value-for-value. Code not yet regenerated after this change as of
this entry (see next action).

## D-2026-09-05-03 — SPI2 (LAN9252) invalid parameters found and fixed against LAN9252 datasheet; clock config regenerated clean

**Context:** after applying D-2026-09-05-02's clock change (SYSCLK/HCLK/PCLK1/PCLK2 all 16MHz ->
160MHz), CubeMX's "GENERATE CODE" produced a warning: "Main Config: These peripherals still
have some not configured or wrong parameter values: [SPI2]". CKE did not click through the
warning — investigated first.

**Root cause:** SPI2 (reserved for the LAN9252's host interface, pins mapped in an earlier
session per the LAN9252 pin-mapping decision) had been left in what appears to be an
unconfigured CubeMX default state rather than a deliberately-chosen configuration: **Data
Size = 4 Bits** (not a valid/sensible width for any real protocol) and **Prescaler = /2**,
which combined with APB1 now at 160MHz produced a **Baud Rate of 80.0 MBit/s** — CubeMX flagged
this as invalid. This was likely already questionable before this session's clock change (APB1
was 16MHz previously, so the same /2 prescaler would have given 8MHz, which may or may not have
been intentional — CKE has no record of anyone deliberately setting these SPI2 values, so is not
asserting they were "broken by" the clock change versus "already wrong and previously masked by
a low clock").

**Verified against source (`design/incoming/LAN9252.pdf`, Section 10, pages 102-103, Tier 1 —
read directly from the datasheet PDF, not summarized from memory):**
- "All instructions, addresses and data are transferred with the most-significant bit (msb)...
  first. Addresses are transferred with the most-significant byte (MSB) first." — confirms
  byte-oriented (8-bit) transfers, not 4-bit.
- "The SPI interface supports up to a 80MHz input clock. Normal (non-high speed) reads
  instructions are limited to 30 MHz." — the plain READ instruction (03h) is capped at 30MHz;
  only FASTREAD/WRITE and the dual/quad variants support up to the full 80MHz.

**Fix applied (Owner made the change in CubeMX after CKE's proposal):** Data Size: 4 Bits ->
**8 Bits**. Prescaler: /2 -> **/8**, giving Baud Rate = 160MHz / 8 = **20.0 MBit/s** — chosen by
CKE as a conservative value that stays under the 30MHz plain-READ ceiling with margin, since no
LAN9252 driver exists yet to guarantee only FASTREAD/WRITE instructions would be used. **This
specific prescaler choice is CKE's own recommendation, not a value sourced from the datasheet,
BHL, or the schematic** — flagging it as such per the doc's evidence-discipline norms; a future
driver could safely increase it (down to /2 for 80MHz) if it commits to only using FASTREAD/
WRITE/dual/quad instructions and never plain READ. CPOL=Low/CPHA=1 Edge (SPI Mode 0) left
unchanged — the datasheet's own timing figures (Figure10-1, 10-2) show the instruction diagrams
for both "SCK (active low)" and "SCK (active high)" conventions, suggesting the client tolerates
either clock idle polarity; not independently verified beyond that observation.

**Result:** SPI2 shows a green checkmark (no warning) in the CubeMX peripheral tree. "GENERATE
CODE" re-run with zero warnings — first clean generation including the D-2026-09-05-02 clock
change and this SPI2 fix together. Output confirmed at
`<FW_REPO_ROOT>`.

**Not done this session:** no review of whether SPI2's other Advanced Parameters (NSSP Mode =
Enabled, NSS Signal Type = Software, CRC Calculation = Disabled) are appropriate for the LAN9252
— these were not flagged as invalid by CubeMX and were not cross-checked against the datasheet
this entry; Hardware NSS Signal is Disabled (software-controlled LAN9252_nCS via the GPIO
reservation already in place), which is at least consistent with the existing pin plan.

## D-2026-09-05-04 — FDCAN1 bit-timing set to match BHL/Recoil reference; exact 1 Mbps confirmed at 160MHz PCLK1

**Context:** Following D-2026-09-05-02 (RCC/clock now matches BHL exactly, PCLK1 = 160MHz),
FDCAN1's bit-timing parameters were the next open item flagged in firmware_design_kickoff.md
Section 7 as "deliberately left unresolved." User selected "FDCAN1 bit-timing fix" as the next
step to close out.

**Source evidence (re-verified directly from source this entry, not from the prior summary in
D-2026-09-03-04):** `Sources/Web/BHL/Recoil/main.c`, `MX_FDCAN1_Init()` (line 379), read via
`grep`/`sed` this entry:
```
hfdcan1.Init.ClockDivider = FDCAN_CLOCK_DIV1;
hfdcan1.Init.FrameFormat = FDCAN_FRAME_CLASSIC;
hfdcan1.Init.Mode = FDCAN_MODE_NORMAL;
hfdcan1.Init.AutoRetransmission = DISABLE;
hfdcan1.Init.TransmitPause = DISABLE;
hfdcan1.Init.ProtocolException = DISABLE;
hfdcan1.Init.NominalPrescaler = 16;
hfdcan1.Init.NominalSyncJumpWidth = 1;
hfdcan1.Init.NominalTimeSeg1 = 7;
hfdcan1.Init.NominalTimeSeg2 = 2;
hfdcan1.Init.DataPrescaler = 1;
hfdcan1.Init.DataSyncJumpWidth = 1;
hfdcan1.Init.DataTimeSeg1 = 1;
hfdcan1.Init.DataTimeSeg2 = 1;
hfdcan1.Init.StdFiltersNbr = 0;
hfdcan1.Init.ExtFiltersNbr = 0;
hfdcan1.Init.TxFifoQueueMode = FDCAN_TX_FIFO_OPERATION;
```
Also confirmed by grep: BHL's `main.c` contains no `RCC_PeriphCLKInitTypeDef`/`FDCANSEL`
override for the FDCAN kernel clock source — it relies on the HAL/CubeMX default, which on
this CubeMX project's RCC configuration is PCLK1.

**CubeMX state found before this entry:** FDCAN1 was already Activated with most Basic
Parameters matching BHL by coincidence/default (Clock Divider = Divide kernel clock by 1,
Frame Format = Classic mode, Mode = Normal mode, Auto/Transmit Pause/Protocol Exception =
Disable, Nominal Sync Jump Width = 1, Data Prescaler/Sync Jump Width/Time Seg1/Time Seg2 = 1,
Std/Ext Filters Nbr = 0, Tx Fifo Queue Mode = FIFO mode) and Nominal Prescaler already = 16.
However, Nominal Time Seg1 = 1 and Nominal Time Seg2 = 1 (CubeMX defaults), giving a computed
Nominal Baud Rate of 3,333,333 bit/s — confirming the FDCAN kernel clock feeding this
calculation is 160MHz (3,333,333 x 16 x 3 = 160,000,000), consistent with PCLK1 = 160MHz from
D-2026-09-05-02.

**Change made:** Set Nominal Time Seg1 = 7 and Nominal Time Seg2 = 2 (matching BHL exactly).
CubeMX recomputed Nominal Time for one Bit = 1000 ns and Nominal Baud Rate = 1,000,000 bit/s —
exactly 1 Mbps, matching the project's CAN bus target and BHL's reference bit timing exactly,
off the now-matching 160MHz PCLK1.

**Code generation:** Regenerated successfully with zero warnings ("The Code is successfully
generated under: <FW_REPO_ROOT>").

**Not done this entry (flagged as open):** No review of FDCAN1 NVIC Settings, DMA Settings,
GPIO Settings tabs, or of the standard/extended filter configuration (StdFiltersNbr/
ExtFiltersNbr are both 0 — no filters defined yet, meaning no messages will be accepted until
at least one filter or a global "accept all" fallback is configured in application code later).
No review of the actual generated `.c`/`.h` files. Per D-2026-09-05-03/open_gaps.md, SPI2/LAN9252
work remains deferred to a later phase and was not touched this entry.

## D-2026-09-07-01 — Task handoff: current-sense gain chain analysis and OPAMP PGA settings assigned to Embedded Firmware Engineer / Motor Controls Engineer

**Owner's tasking (verbatim intent):** "Current-sense gain chain — needs the STDRIVE101TR
datasheet's gain equation worked through with actual resistor values (Open Item 2, unblocked,
just needs the reading/math done). OPAMP1/2/3 PGA gain settings — blocked on that same
current-sense analysis."

**CKE action:** Per charter, CKE is not performing this analysis (Section 5 of
firmware_design_kickoff.md already scopes Open Item 2 to the Embedded Firmware Engineer /
Motor Controls Engineer role, not CKE). This entry formalizes the handoff and confirms the
resources needed are on hand, without doing the engineering itself:

- **Resources confirmed present** (existence only, contents not analyzed this entry):
  `design/incoming/stdrive101.pdf` (STDRIVE101TR datasheet) and
  `design/incoming/Motor Driver BOM.xlsx` (has the actual R34/R38/etc. resistor designators
  and values referenced in Section 5 Item 2).
- **Task 1 — Current-sense gain chain (unblocked, ready to start):** Work the STDRIVE101TR
  current-sense-amplifier gain equation using the real resistor values from the BOM (not the
  reference firmware's `gain=16` constant — D-2026-09-03 already flagged that value as
  not-to-be-carried-over without recomputing). Determine whether it is a two-stage gain chain
  and derive the actual ADC-counts-to-amps coefficient.
- **Task 2 — OPAMP1/2/3 PGA gain settings (blocked on Task 1):** Once Task 1's gain chain is
  known, set the CubeMX OPAMP1/2/3 PGA gain values accordingly. This is the same item flagged
  in D-2026-09-05-01/firmware_design_kickoff.md Section 7 as left generic pending this analysis.
- **Not done by CKE this entry:** the datasheet gain-equation reading, the BOM resistor
  lookup, and the resulting math — these are the assigned engineer's work, not CKE's, per the
  charter's separation of documentation/coordination from engineering judgment calls.

open_gaps.md and firmware_design_kickoff.md Section 5 updated in the same pass to reflect this
handoff and its unblocked status.

## D-2026-09-07-02 — Current-sense signal chain corrected: STDRIVE101TR has NO internal current-sense amplifier; real gain stage is STM32G431 internal OPAMP1/2/3, which must be in PGA mode (not the currently-configured Standalone mode) — final gain value still blocked

**Role:** Acting as Embedded Firmware Engineer / Motor Controls Engineer per the task handed off
in D-2026-09-07-01. Per charter Section 5/6, no external research was used — this entry relies
entirely on datasheets and project files already in the knowledge base.

**Premise of the assigned task was wrong and is corrected here, not silently.** The task as
tasked assumed "the STDRIVE101TR datasheet's current-sense-amp gain equation" exists. It does
not. Reading `design/incoming/stdrive101.pdf` (STDRIVE101, DS13472 Rev 2) directly:

- The datasheet's title is "Triple half-bridge gate driver" — a gate driver only.
- Pin table (pins 15/19/23): OUT1/OUT2/OUT3 are explicitly described as **"Half-bridge N
  high-side (floating) common voltage"** — i.e., the actual motor phase terminals (where the
  motor connects), not current-sense amplifier outputs.
- Section 5.7 "Overcurrent comparator" (page 22): "The STDRIVE101 embeds a **comparator**
  suitable for overcurrent detection of the power stage through a shunt resistor. When the
  input voltage at CP pin is higher than internal reference voltage (VREF), the device enters
  into a protection state: all gate driver outputs are forced low..." This is a single fixed-
  threshold comparator (VREF = 470-525mV per the electrical table) feeding hardware shutdown,
  with no linear output and no "gain" of any kind. Figure 21 (typical application) shows three
  RSNS resistors summed through a "Signal conditioning" block into one CP pin — this is the
  full extent of STDRIVE101's current-sensing feature, and it was already established in an
  earlier decision as **intentionally defeated/unused** in this design (see line ~86-88 of this
  file: "shunt-based software/ADC current sensing will be the fault-detection path"). There is
  no other current-related circuitry in this part.

**Corrected signal chain, from `design/incoming/Motor Driver.NET` (Tier-1 project evidence,
cross-checked against `design/incoming/Motor Driver BOM.xlsx`):**
- OUT1/OUT2/OUT3 (the real phase nodes) connect through R61/R62/R63 (10k) to BEMF1/BEMF2/BEMF3
  — this is a back-EMF sensing divider, unrelated to current measurement. Explains why these
  signals have no equivalent in the current-sense discussion.
- Current sensing is entirely a **single external analog stage feeding the STM32G431's own
  internal OPAMP1/2/3** — the STDRIVE101TR is not in this signal path at all:
  - Shunts: R54/R55/R56, each 0.003 ohm, 1%, 3W, 2512 (BOM: ROHM PSR100KTQFL3L00), one per
    phase, low-side to GND, producing "Vshunt_n +" nodes.
  - Level-shift/summing network at each OPAMPn's VINP (netlist net `Curr_fdbkn_OPAmp+`):
    R64/R65/R66 = 22k (1%, BOM: Vishay CRCW040222K0FKED) to +3.3V; R67/R69/R70 = 1.5k (1%,
    BOM: Vishay CRCW04021K50FKED) to the corresponding Vshunt_n+ node; R80/R81/R82 = 2.2k (1%,
    BOM: Vishay CRCW04022K20FKED) to GND. All three converge at the OPAMPn VINP pin.
  - OPAMPn's VINM pin (`Curr_fdbkn_OPAmp-`) is tied directly to GND through a populated 0-ohm
    jumper (JP1/JP2/JP3, "Short"). **There is no resistor from any OPAMP's VOUT back to its
    VINM anywhere in the netlist.**

**Resistor network transfer function (Millman's theorem on the three resistors at VINP,
computed this entry from the BOM-confirmed values above):**
```
V_VINP(I) = [3.3V/R64 + (I x Rshunt)/R67] / [1/R64 + 1/R67 + 1/R80]
          = 0.1286 V  +  0.001714 V/A  x  I          (per phase, before any OPAMP gain)
```
Example (illustrative only, not a design current rating): at I = ±40A, V_VINP swings ~0.060V to
~0.197V around the 0.129V bias — a ~137mV total swing, a small fraction of the ADC's usable
0-3.3V range on its own.

**Engineering finding — the currently-configured CubeMX OPAMP mode appears to be wrong for
this wiring.** OPAMP1/2/3 are presently configured as **"Standalone Internally connected_IO"**
(per D-2026-09-04-01/02/D-2026-09-05-01). Per the STM32G431 datasheet Section 3.22 ("Operational
amplifier (OPAMP)"): "The STM32G431x6/x8/xB devices embed three operational amplifiers with
**external or internal follower routing and PGA capability**... PGA with a non-inverting gain
ranging of 2, 4, 8, 16, 32 or 64 or inverting gain ranging of -1, -3, -7, -15, -31 or -63."
Standalone mode's gain is set entirely by an external feedback resistor from VOUT back to VINM
— that resistor does not exist in this netlist (VINM is simply grounded). Without it, Standalone
mode has no defined closed-loop gain. The wiring found here — VINM grounded, a small raw signal
at VINP needing real amplification to use the ADC's range — matches **PGA mode** (internal
gain, VINM pin left grounded because it is not being used for the optional external-filtering
variant of PGA mode), not Standalone mode. **Recommendation (CKE-style flag, not yet actioned):**
change OPAMP1/2/3's CubeMX Mode from "Standalone Internally connected_IO" to a PGA-mode
equivalent that keeps VOUT internally routed to the ADC (should not disturb the earlier
PA2/PA6/PB1 freed-pin decisions, which were about VOUT pin routing, not gain mode). Owner has
stated they will make the actual CubeMX changes.

**What is still blocked and NOT fabricated here:** the specific PGA gain value (2/4/8/16/32/64)
and the resulting final ADC-counts-to-amps coefficient. Both depend on the motor/actuator's
actual peak current rating, which is **KGR-20260830-01 (High, OPEN)** — unchanged status, this
entry does not resolve it. The G=16 example above (~40A) is illustrative of the method only, not
a proposed design value.

**Confidence:** High (90%+) on the corrected circuit topology — based on the STDRIVE101TR pin
table/Section 5.7 (Tier 2, on-file datasheet) and the actual netlist + BOM cross-check (Tier 1,
project evidence), both unambiguous. Confidence on the Standalone-vs-PGA mode recommendation:
Moderate-High (~75%) — well-supported by the STM32G431 datasheet's OPAMP description and the
absence of any VOUT-to-VINM feedback resistor in the netlist, but the on-file STM32G431.pdf is
the datasheet, not the full RM0440 reference manual, so the exact register-level behavior of
"Standalone with no feedback resistor" (does it truly leave gain undefined, or does CubeMX's
"Internally connected_IO" variant impose some other internal default?) has not been verified
against the reference manual, which is not currently in the knowledge base. No confidence
assigned to any specific gain value — that is an unmade design decision, not a finding.

**Not done this entry:** no CubeMX changes made (Owner's explicit request to do that part
themselves); no KGR-20260830-01 resolution attempted; no request for the RM0440 reference
manual filed yet (would strengthen the mode-selection confidence above — worth a KGR if Owner
wants that gap closed before committing to the Mode change).

open_gaps.md and firmware_design_kickoff.md Section 5/7 updated in the same pass.

## D-2026-09-07-03 — BHL/Recoil's actual OPAMP1/2/3 init code pulled as reference: confirms PGA mode + bias-connect pattern recommended in D-2026-09-07-02; gain=16 constant is BHL's own board value, not carried over

**Owner instruction:** "go back to the BHL embedded code and see if you can find the gain they
used, let's reference this code in the future to build from it."

**Source (re-read directly, verbatim):** `Sources/Web/BHL/Recoil/main.c`, `MX_OPAMP1_Init()`
(line 470; OPAMP2/OPAMP3 at lines 504/538 are byte-for-byte identical except instance/handle):
```
hopamp1.Instance = OPAMP1;
hopamp1.Init.PowerMode = OPAMP_POWERMODE_NORMALSPEED;
hopamp1.Init.Mode = OPAMP_PGA_MODE;
hopamp1.Init.NonInvertingInput = OPAMP_NONINVERTINGINPUT_IO0;
hopamp1.Init.InternalOutput = ENABLE;
hopamp1.Init.TimerControlledMuxmode = OPAMP_TIMERCONTROLLEDMUXMODE_DISABLE;
hopamp1.Init.PgaConnect = OPAMP_PGA_CONNECT_INVERTINGINPUT_IO0_BIAS;
hopamp1.Init.PgaGain = OPAMP_PGA_GAIN_16_OR_MINUS_15;
hopamp1.Init.UserTrimming = OPAMP_TRIMMING_FACTORY;
```

**This corroborates D-2026-09-07-02's Mode-change recommendation with real, working reference
code, not just datasheet inference:**
- `Mode = OPAMP_PGA_MODE` — BHL uses PGA mode, not Standalone. Directly supports the
  recommendation to change our project's OPAMP1/2/3 Mode away from "Standalone Internally
  connected_IO."
- `InternalOutput = ENABLE` — this is the HAL field behind CubeMX's "Internally connected_IO"
  checkbox/variant. BHL also routes VOUT internally to the ADC rather than an external pin —
  same choice already made in our project, for a different reason (our VOUT pins are claimed by
  LAN9252_RST/TIM1_CH3N; BHL's own reason not confirmed, not needed for this reference).
- `PgaConnect = OPAMP_PGA_CONNECT_INVERTINGINPUT_IO0_BIAS` — this is the specific PGA sub-mode
  where the inverting input pin (IO0, our VINM/`Curr_fdbkn_OPAmp-`) is used as a **bias** input
  rather than for external filtering. This matches our board's wiring almost exactly: our VINM
  is tied to a fixed level (GND, via JP1/2/3) rather than floating or filtered — i.e., our board
  is already wired the way this PGA sub-mode expects a bias-connected VINM to be wired. This is
  the strongest evidence yet that PGA mode (specifically this "inverting input as bias" variant)
  is the correct Mode/PgaConnect pair for our project, not just PGA mode in the abstract.
- `PgaGain = OPAMP_PGA_GAIN_16_OR_MINUS_15` — gain = 16 (non-inverting, since PgaConnect selects
  the non-inverting/bias variant, not the inverting-gain variant). This is the exact HAL enum
  behind the "gain=16" constant already flagged as not-portable in D-2026-09-01-07 and
  firmware_design_kickoff.md Section 5 Item 2.
- `UserTrimming = OPAMP_TRIMMING_FACTORY` — uses ST factory-trimmed offset calibration, not a
  user calibration routine. Worth carrying forward as a default unless a reason emerges not to.

**Not carried over, and still correctly not carried over:** the numeric gain value 16 itself.
BHL's board has its own (unknown to us, not traced) shunt and resistor-network values feeding
its OPAMPs — 16 is only correct for whatever signal level their specific hardware presents. Our
board's resistor network (R64/67/80, derived in D-2026-09-07-02) is different from theirs by
construction (different resistor values, possibly different shunt value), so our correct gain
is still an independent calculation, still blocked on KGR-20260830-01 (motor current rating).
**Reference value, not a design value.**

**How this will be used going forward (per Owner's stated intent):** this exact init-struct
pattern (Mode/NonInvertingInput/InternalOutput/PgaConnect/UserTrimming fields, with PgaGain to
be substituted once our own value is derived) is the architectural template for our project's
own `MX_OPAMP1/2/3_Init()` functions when firmware is written, rather than reinventing the
struct fields from scratch. Confidence in reusing the *structure* (not the gain number): High
(~85%) — it's real, working reference code targeting the same MCU family (STM32G431/B-G431B
family) doing the same job (PGA-mode current-sense amplification with a grounded/biased VINM),
which is exactly our use case.

**Not done this entry:** no CubeMX changes (Owner's own task); no attempt to derive BHL's own
shunt/resistor values to sanity-check their gain=16 choice (out of scope — their hardware isn't
ours); KGR-20260830-01 remains open and unresolved.

## D-2026-09-07-04 — KGR-20260830-01 (motor current rating): Owner-directed estimate produced from BHL motor-characterization docs + BHL firmware constants + our own hardware ceiling — ESTIMATE, not a verified spec, KGR stays open pending bench validation

**Owner instruction:** "we need to get the hardware engineer and motor control engineer to
complete this task of the motor current rating. Here's a link that might help with this...
Use what I provided here to estimate this value so we can move forward."
Link supplied: https://berkeley-humanoid-lite.gitbook.io/docs/in-depth-contents/motor-characterization
(Owner-directed fetch, Charter Section 5/6 Phase 1 — not independent research.)

**Re-confirmed: this page still does not state a current rating.** Fetched fresh this entry.
Content: phase resistance/inductance, torque constant (Kτ), speed constant (KV), pole pairs
(14), gear ratio (15:1) for MAD M6C12 (150KV) and MAD 5010 (110/140/310KV) motors. No
continuous or peak current figure anywhere on the page. This matches the identical finding
already on record from D-2026-08-30-03 (same page, checked once before) — the page itself
cannot resolve this KGR by itself, exactly as previously concluded. Per Owner's instruction,
an estimate was built by triangulating this data against other sourced evidence instead.

**Which motor:** `Sources/Web/BHL/Recoil/motor_controller_conf.h` has only one motor profile
un-commented: `#define MOTORPROFILE_MAD_M6C12_150KV` (the 5010 variants are present but
commented out). This is CKE's best available evidence for "which motor," not a confirmation
that this specific board drives that specific joint — flagging the distinction, not glossing
over it.

**Three independent sourced data points triangulated (all Tier 1/2, none fabricated):**
1. **BHL's own characterization bench test (gitbook + firmware profile, two independent
   measurements of the same motor):** phase resistance 0.1886 ohm (gitbook) vs. 0.1379 ohm
   (firmware `motor_profiles.h`, presumably a later/refined measurement) for MAD M6C12 150KV.
   Their own phase-identification test procedure states: "power supply set to 1.00V and
   current limit to 10.0A" — i.e., BHL ran 10A through this exact motor's windings during
   bench testing without reported damage. This is a real, demonstrated-safe current, not a
   rated continuous figure (test duration is short, seconds-to-tens-of-seconds for a
   resistance measurement) but a legitimate lower-bound data point.
2. **BHL's own deployed firmware current-sense scaling (Tier 1, from
   `motor_controller_conf.h`):** `ADC_OPAMP_CURRENT_COEFFICIENT = (ADC_READING_COEFFICIENT /
   16.f) / 0.003f` with `ADC_READING_COEFFICIENT = 3.3f/4096` — i.e., BHL's own board uses the
   **same 0.003 ohm shunt value as our board** and the same PGA gain of 16 already found in
   D-2026-09-07-03. Computed this entry: this scaling saturates the ADC (at a nominal
   half-scale swing of +/-2048 counts around a mid-scale bias) at **+/-34.4A**. A current-sense
   circuit is normally sized with the full-scale point at or somewhat above the real expected
   peak current, so this is a reasoned (not exact) upper-bound anchor on BHL's own actuator's
   peak phase current, sourced directly from their working, deployed firmware constant.
3. **Our own board's hardware ceiling (already on file in KGR-20260830-01.md from the original
   2026-08-30 review, re-used here as a cross-check, not re-derived):** shunts R54-56 hit their
   3W rated dissipation at ~31.6A; STL180N6F7 phase MOSFETs' PCB-mount (no heatsink) continuous
   rating is 32A at 25C board temp, dropping to 20A at 100C. Both land in a ~20-32A per-phase
   band — i.e., **regardless of what the motor could theoretically take, our own board's
   hardware caps safe continuous operation at roughly 20-32A per phase.**

**Estimate (Owner-directed, explicitly an estimate, not a datasheet/verified spec):**
- **Continuous per-phase current: ~10-15A.** Anchored on the 10A bench-demonstrated-safe
  current (data point 1) as a floor; I^2R loss at 10A with R=0.1379-0.1886 ohm is only
  ~13.8-18.9W per phase, a modest and clearly sustainable dissipation for a 50-60mm-class
  outrunner of this type, suggesting some headroom above 10A is plausible, but no sourced data
  point confirms a specific number above 10A, so the range is kept modest and close to the one
  real demonstrated value.
- **Peak per-phase current: ~25-35A**, bounded above by BHL's own ADC full-scale ceiling
  (~34.4A, data point 2) and consistent with our own board's ~20-32A hardware ceiling (data
  point 3) — the two independent ceilings agree closely, which increases confidence in this
  upper bound specifically.
- These figures are for the **MAD M6C12 150KV motor**, assuming (not confirmed) that is the
  actuator this board is intended to drive.

**Confidence (per Charter Section 18):** Low-Moderate (~35-40%) on the specific numeric
range. The peak-current upper bound (~30-35A) is Moderate confidence, since two independent
sourced ceilings (BHL's ADC full-scale and our own component thermal limits) agree closely.
The continuous-current figure (~10-15A) is Low confidence — it rests on a single demonstrated
data point (10A, short-duration, not a thermal-equilibrium test) plus a plausibility argument
(I^2R headroom), not a manufacturer rating or a real thermal-equilibrium test. This is
triangulated engineering estimation (Tier 1/2 inputs, CKE/Motor-Controls-Engineer inference on
top), not new Tier 1/2 evidence of the target itself — treat accordingly.

**KGR-20260830-01 disposition:** status updated to "Researching — Owner-directed estimate
provided 2026-09-07 (~10-15A continuous / ~25-35A peak per phase for MAD M6C12 150KV,
Low-Moderate confidence); still not formally Closed." Recommend closing it for real only after
a controlled bench thermal test (run the actual motor at candidate continuous currents,
measure winding/case temperature rise to steady state) once hardware is available — this
would convert an estimate into Tier 1 project evidence per the Knowledge Source Hierarchy.
This unblocks moving forward (per Owner's explicit intent) on the OPAMP PGA gain selection
from D-2026-09-07-02/03 using ~30A as the design target for full-scale ADC deflection, while
leaving the door open to revise once real test data exists.

**Not done this entry:** no CubeMX changes; no MAD Components datasheet was found/fetched
directly (only BHL's own secondary characterization of it) — a KGR could be filed for the
manufacturer's own datasheet if Owner wants a stronger source than BHL's bench measurements.

00_company/kgrs/KGR-20260830-01.md and 00_company/knowledge_gap_register.md updated in the
same pass to reflect this disposition.

## D-2026-09-07-05 — OPAMP1/2/3 PGA gain recommendation computed: G=16, using the D-2026-09-07-04 current estimate against the D-2026-09-07-02 resistor network — closes out the D-2026-09-07-01 task handoff (pending Owner's CubeMX change and real bench validation)

**Now that KGR-20260830-01 has an estimate (D-2026-09-07-04, ~25-35A peak per phase), the
resistor-network transfer function derived in D-2026-09-07-02 can be evaluated against it.**
Using V_VINP(I) = 0.1286V + 0.0017143 V/A x I (per phase, before OPAMP gain), and testing the
STM32G431's available non-inverting PGA gains (2/4/8/16/32/64 per the datasheet, D-2026-09-07-02)
against a 30A design target (middle of the ~25-35A peak estimate) and the 0-3.3V ADC rail:

| PGA Gain | Vout at +30A | Vout at -30A | Fits in 0-3.3V? |
|---|---|---|---|
| 8  | 1.440V | 0.617V | Yes, but under-uses the range (low resolution) |
| **16** | **2.880V** | **1.234V** | **Yes — good use of range, ~13% headroom before clipping at +30A** |
| 32 | 5.760V | 2.469V | No — clips above ~+14.8A, far below the 30A target |

**Recommendation: PGA Gain = 16 (`OPAMP_PGA_GAIN_16_OR_MINUS_15` in HAL terms).** This is the
same numeric gain BHL/Recoil uses (D-2026-09-07-03) — coincidental, not because the two
resistor networks match (they don't: BHL's own network is unknown/untraced, ours is
R64=22k/R67=1.5k/R80=2.2k per D-2026-09-07-02) — it simply comes out of independently working
our own board's numbers against our own estimate. Flagging the coincidence rather than
implying it as corroboration of correctness.

**This closes out the D-2026-09-07-01 task handoff's Task 2 (OPAMP PGA gain settings)** with a
specific number, though every input feeding it should be re-stated plainly: the Mode/PgaConnect
recommendation (D-2026-09-07-02/03) has not been independently verified against the full
STM32G4 reference manual (RM0440, not in the knowledge base), and the current estimate itself
(D-2026-09-07-04) is EXPERIMENTAL-classified, not bench-validated. **Confidence: Low-Moderate
(~35%)** — inherits the weaker of its inputs' confidence levels, per Charter Section 18 (gain
selection cannot exceed the confidence of the current estimate it's based on).

**Action:** Owner to set OPAMP1/2/3 Mode to PGA (per D-2026-09-07-02/03) and PgaGain to 16 in
CubeMX, per Owner's stated preference to make CubeMX changes directly. Not done by CKE this
entry.

**Recommend revisiting this gain value** once KGR-20260830-01 is closed with real bench data
(per D-2026-09-07-04's recommended thermal test) — if the real peak current differs materially
from the ~30A estimate used here, a different gain (8 or 32) may fit better.

## D-2026-09-07-06 — OPAMP1/2/3 applied in CubeMX: Mode = "PGA Internally connected_IO0_BIAS", Gain = 16 — closes the D-2026-09-07-01 task handoff

**Owner action (Tier 1 self-report, not independently screenshot-verified this entry beyond
OPAMP1):** Owner applied the recommended configuration to all three OPAMPs in CubeMX and
reported "done." OPAMP1's exact resulting parameter set was screenshot-confirmed in this
session before OPAMP2/3 were applied (Mode = "PGA Internally connected_IO0_BIAS", PGA Gain =
"16 or -15" [effective +16, non-inverting, since the signal enters via VINP], Power Mode =
Normal, User Trimming = Disable [factory trim], Switching On Inverting/Non-Inverting Inputs =
Disable) — matching BHL's reference struct field-for-field per D-2026-09-07-03/05. OPAMP2 and
OPAMP3 were reported applied identically but not independently re-screenshotted; flagging this
distinction rather than implying equal verification across all three.

**Verbatim CubeMX Mode dropdown, for the record** (screenshotted by Owner this session, full
option list, useful if this needs revisiting): PGA Connected-INVERTINGINPUT_IO0_BIAS-DAC3_OUT1-
INP (greyed out); PGA Internally Connected; PGA internally connected_IO; Follower Internally
Connected; PGA Internally connected_IO0_BIAS (**selected**); PGA Internally
connected_IO0_IO1_BIAS; PGA_Connected-INVERTINGINPUT_IO0_BIAS-DAC_OUT1-INP_Output_internal
(greyed out); PGA Connected.

**Code regeneration:** Owner reported "done" without a specific pass/fail statement on the
Generate Code step or a warnings screenshot this entry — not independently confirmed clean.
**Recommend Owner explicitly regenerate and confirm zero warnings** (same as the FDCAN1/SPI2/
clock passes) before treating this as fully closed at the firmware-generation level; flagging
as unconfirmed rather than assuming it based on "done."

**This closes the D-2026-09-07-01 task handoff** (current-sense gain chain analysis + OPAMP
PGA settings) at the CubeMX-configuration level, with the following items explicitly still
open and unaffected by this entry:
- KGR-20260830-01 (motor current rating) remains Researching, not Closed — the Gain=16 choice
  is built on the ~25-35A EXPERIMENTAL estimate from D-2026-09-07-04, not a bench-validated
  number. If real testing later shows peak current is materially different from ~30A, this
  gain should be revisited per D-2026-09-07-05's closing note.
- The Standalone-vs-PGA mode question's confidence ceiling (Moderate-High, ~75%, per
  D-2026-09-07-02) is unchanged — the on-file STM32G431.pdf is the datasheet, not the full
  RM0440 reference manual, so register-level behavior wasn't independently verified beyond
  what the datasheet states and what BHL's own working reference code demonstrates.
- No review yet of the actual generated `.c`/`.h` files for correctness (standing open item
  since D-2026-09-05-01).

**Confidence in this entry's own record-keeping:** High that OPAMP1 is configured as stated
(screenshot-verified). Moderate that OPAMP2/OPAMP3 match (Owner self-report, same action
repeated three times, not independently re-verified per-peripheral).

firmware_design_kickoff.md Section 5 Item 2 updated to reflect closure at this level.

## D-2026-09-07-07 — Code generation confirmed clean after OPAMP1/2/3 PGA change (closes the open item flagged in D-2026-09-07-06)

**Owner statement:** "yes I generated the code and it passed" — confirms Generate Code
completed with no warnings after applying Mode = "PGA Internally connected_IO0_BIAS" / Gain =
16 to OPAMP1, OPAMP2, and OPAMP3. This resolves the one item D-2026-09-07-06 flagged as
unconfirmed (Tier 1 Owner self-report, not independently screenshot-verified this entry, same
evidentiary basis as the OPAMP2/OPAMP3 application itself).

**Status of the D-2026-09-07-01 task handoff:** fully closed at the CubeMX-configuration and
code-generation level. Remaining open items are unchanged from D-2026-09-07-06 and are
independent of this confirmation: KGR-20260830-01 (motor current rating, still Researching/
EXPERIMENTAL, not Closed); the Standalone-vs-PGA mode confidence ceiling (~75%, RM0440 not in
knowledge base); no review yet of the generated `.c`/`.h` files; SPI2/LAN9252 deferred to the
EtherCAT phase.

## D-2026-09-07-08 — KGR-20260830-02 (battery chemistry/cell count): Owner-supplied battery confirmed as 6S1P LiPo; D20 TVS margin re-assessed from "exceeded" to "thin but positive"

**Owner instruction:** "you mentioned batteries a few time[s]. This is the link to the
batteries I plan on using," supplying an Amazon link. The Amazon page itself could not be
fetched (robots.txt disallows it — did not attempt to bypass this per policy). Identified the
exact product via web search instead and fetched the manufacturer's own product page
(zeeebattery.com) for the specs, per Owner-directed acquisition (Charter Section 5/6 Phase 1).

**Product identified:** Zeee 6S LiPo Battery, 5000mAh, 120C, EC5 connector (2-pack).
Manufacturer-stated specs (zeeebattery.com):
- Chemistry: **LiPo** (lithium polymer) — resolves the chemistry half of this KGR.
- Cell configuration: **6S1P** (6 cells in series) — resolves the cell-count half.
- Nominal voltage: 22.8V (as stated by manufacturer; note standard LiPo nominal is usually
  3.7V/cell x 6 = 22.2V — the manufacturer's own page states 22.8V, a minor, common labeling
  variance across LiPo vendors, not treated as a discrepancy worth chasing further).
- Safety-rated voltage window (manufacturer's own stated limits, not a generic LiPo assumption):
  **max 4.2V/cell -> 25.2V full pack**, **min 3.2V/cell -> 19.2V pack** ("Don't over charge
  exceed 4.2V and don't over discharge below 3.2V").
- Capacity 5000mAh, discharge rating 120C (implies a very high continuous-current capability
  for this pack alone, 600A per the C-rating math — far beyond anything this board's own
  power stage would draw; not a constraint on this design).

**D20 TVS margin re-assessed (D20 = SMM4F26A, 26V standoff, per KGR-20260830-02.md's original
figures):** Previously bounded to a worst-case "7S Li-ion, ~29.4V" scenario, which **exceeded**
D20's 26V standoff by ~13% (D-2026-08-30-03). With the actual confirmed pack (6S1P LiPo, max
25.2V at full charge): **25.2V is now below the 26V standoff — margin is positive but thin,
about 3.1%** ((26-25.2)/26). This is a real improvement (no longer an exceeded rating) but
3.1% is still a tight design margin for a transient-suppressor standoff voltage — flagging
this as "thin, not comfortable," not as fully resolved with headroom. Independent Design
Reviewer should weigh in on whether 3.1% is acceptable for this application or whether D20
should be upsized in a future revision.

**L7986TR 3.3V regulator:** confirmed abs-max VIN = 45V (KGR-20260830-03, already Closed). Pack
max of 25.2V leaves ~44% margin — comfortable, no concern.

**Bus-voltage-sense divider (R68=169k/R76=18k, ~34.3V ADC full-scale ceiling, per
KGR-20260830-02.md's original figures):** now oversized relative to the actual 25.2V pack
max (34.3/25.2 ~ 1.36x headroom) — not a safety issue, just means the ADC's usable resolution
for bus-voltage sensing is coarser than it needed to be for this specific pack. Noted as a
minor design-efficiency observation for a future revision, not an action item for this one.

**KGR-20260830-02 disposition:** updated to **Closed** — chemistry and cell count are now
Owner-confirmed (Tier 1) via a real, specific, purchased-intent product with manufacturer-
published specs (Tier 2). The residual D20 margin question (3.1%, thin) is carried forward as
a new, separate, lower-priority open item rather than left buried inside a now-closed KGR.

**Confidence:** High that this identifies the actual chemistry/cell-count/voltage-window (Tier
1 Owner intent + Tier 2 manufacturer datasheet-equivalent product page, mutually consistent
with the Owner's original "~24V nominal" belief). Not independently verified: whether this
exact SKU is the final purchase (Owner said "plan on using," not "purchased/received") — if
the actual battery on hand differs, re-open this KGR rather than assuming continuity.

**Not done this entry:** no design change to D20; no Independent Design Reviewer sign-off on
the 3.1% margin question — flagged, not resolved. 00_company/kgrs/KGR-20260830-02.md and
00_company/knowledge_gap_register.md updated in the same pass. open_gaps.md updated with the
new D20-margin follow-up item.

## D-2026-09-07-09 — FDCAN1 message filters: corrected scope (this is not a CubeMX GUI task) + BHL's actual real filter config pulled as reference (accept-all, HW filter + SW dispatch)

**Owner instruction:** "let's work on the FDCAN" -> clarified via question to mean "FDCAN
message filters" specifically (not the CAN task/dispatch architecture, which the Owner
explicitly deferred, matching Section 5 Item 5's scope boundary).

**Scope correction, flagged before sending the Owner to click around CubeMX for something
that isn't there:** CubeMX's Pinout & Configuration UI for FDCAN1 does not expose the actual
filter contents (ID value, mask, match action) anywhere. `StdFiltersNbr`/`ExtFiltersNbr`
(currently 0/0, flagged open since D-2026-09-05-04) only reserve filter RAM slot COUNT in the
generated `MX_FDCAN1_Init()` — they do not create a working filter by themselves. The actual
filter (which IDs to accept, mask logic, FIFO routing) is set by an application-code call to
`HAL_FDCAN_ConfigFilter()`, written by hand after peripheral init, same as any FDCAN interrupt
activation. This is a firmware task, not a CubeMX configuration task.

**BHL's actual, real, deployed filter configuration (Tier 1, from `Sources/Web/BHL/Recoil/
can.c` and `motor_controller.c`):**
```
// can.c, CAN_init():
filter_config.IdType = FDCAN_STANDARD_ID;
filter_config.FilterIndex = 0;
filter_config.FilterType = FDCAN_FILTER_MASK;
filter_config.FilterConfig = FDCAN_FILTER_TO_RXFIFO0;
filter_config.FilterID1 = id_filter;   // passed in
filter_config.FilterID2 = id_mask;     // passed in
HAL_FDCAN_ConfigFilter(hfdcan, &filter_config);
HAL_FDCAN_Start(hfdcan);
HAL_FDCAN_ActivateNotification(hfdcan, FDCAN_IT_RX_FIFO0_NEW_MESSAGE, 0);

// motor_controller.c, actual call site:
// status |= CAN_init(&hfdcan1, controller->device_id, 0b11111);   <- commented out, NOT used
status |= CAN_init(&hfdcan1, 0, 0);                                 <- ACTIVE
```
With a mask-type FDCAN filter, a frame matches when `(RxID & mask) == (FilterID1 & mask)`. With
`id_mask = 0`, every bit is "don't care" — **this is a deliberate accept-all filter**: every
Standard-ID frame on the bus lands in RXFIFO0, regardless of FrameFunction or DeviceID. The
commented-out alternative (`device_id`, mask `0b11111`) would have filtered by the low 5 bits
of the ID, but is disabled in the actual shipped code. **Per-device/per-function filtering is
therefore done entirely in software**, inside `HAL_FDCAN_RxFifo0Callback` (`app.c`), which
dispatches by FrameFunction after the fact — consistent with Section 3's existing note that
this dispatch pattern is "architecture reference only, not to be copied verbatim," but the
accept-all-in-hardware choice itself is a real, working, evidenced design pattern worth reusing
as-is (simpler, and this board is a single node responding to one master, same as BHL's use
case).

**What is and isn't done as a result of this entry:**
- CubeMX: `StdFiltersNbr` should be raised from 0 to 1 (reserves the one filter slot the future
  `HAL_FDCAN_ConfigFilter()` call will need — FilterIndex=0 requires at least 1 reserved).
  **Not yet done — Owner to apply.** `ExtFiltersNbr` stays 0 (Standard ID only, per Section 3).
- The actual `HAL_FDCAN_ConfigFilter(..., FilterID1=0, FilterID2=0)` call, matching BHL's
  accept-all pattern, is application code — **explicitly not written this entry**, since it
  belongs with the CAN task/dispatch architecture (Section 5 Item 5) that the Owner has
  deferred, not with today's CubeMX pass. Recorded here so it isn't reinvented differently
  later.

**Confidence:** High that this correctly describes BHL's actual filter behavior (verbatim
source, unambiguous HAL semantics for mask=0). Moderate-High that accept-all-in-hardware is the
right choice to carry forward for this board (same single-master/single-node CAN topology as
BHL's use case, per Section 3), though this is CKE's own recommendation, not yet an Owner or
Embedded Firmware Engineer decision.

## D-2026-09-07-10 — StdFiltersNbr=1 applied in CubeMX, code regenerated clean — closes the CubeMX-side prerequisite from D-2026-09-07-09

**Owner statement:** "I changed Std Filter Nbr = 1 now and I generated the code and it
passed." Confirms the one available CubeMX-side action from D-2026-09-07-09 is applied:
FDCAN1 `StdFiltersNbr` raised from 0 to 1 (ExtFiltersNbr unchanged at 0, Standard ID only per
Section 3), and code generation completed with no reported warnings.

**Status:** the CubeMX-side prerequisite for FDCAN1 filtering is done. The actual filter
(`HAL_FDCAN_ConfigFilter()` call, accept-all pattern per BHL's `can.c`, FilterID1=0/
FilterID2=0) remains an application-code task, explicitly deferred with the rest of the CAN
task/dispatch architecture (Section 5 Item 5) — unchanged by this entry, not started.

**Confidence:** High (Tier 1 Owner self-report, single concrete field change, low ambiguity —
consistent with the pattern of prior confirmed CubeMX passes this session).

## D-2026-09-07-11 — Code review of generated `.c`/`.h` files: current-sense signal path has no ADC consumer; FDCAN1 has no NVIC interrupt enabled

**Owner request:** "let's review the .c and .h files." Reviewed the actual CubeMX-generated
source at `custom-motor-controller-fw/Core/Src/main.c`, `Core/Inc/main.h`,
`Core/Src/stm32g4xx_it.c`, `Core/Src/stm32g4xx_hal_msp.c`, `Core/Inc/stm32g4xx_it.h`,
`Core/Inc/stm32g4xx_hal_conf.h`, and `custom-motor-controller-fw.ioc` (Tier 1, project's own
generated code, read directly — not summarized from memory).

**Finding 1 (significant) — the OPAMP1/2/3 gain chain configured in D-2026-09-07-02 through -07
has no ADC channel reading its output; ADC2 does not exist in this project at all.**

- `MX_ADC1_Init()` in `main.c` configures exactly one **regular** channel:
  `sConfig.Channel = ADC_CHANNEL_1;` (PA0, bus voltage). No injected channels, no
  `ADC_InjectionConfTypeDef` usage anywhere in the function.
- The `.ioc` file's peripheral list is `Mcu.IPNb=12`: ADC1, FDCAN1, I2C1, NVIC, OPAMP1, OPAMP2,
  OPAMP3, RCC, SPI2, SYS, TIM1, USART3. **There is no ADC2** — no `MX_ADC2_Init()` function, no
  `hadc2` handle, anywhere in `main.c` or the `.ioc`.
- Per STM32G431 architecture, OPAMP1's internal output is only reachable by ADC1, and OPAMP2/
  OPAMP3's internal outputs are only reachable by ADC2. With no ADC2 peripheral enabled and no
  injected channels on ADC1, **none of the three PGA outputs configured this session have any
  path into the digital domain** — the analog gain chain is correctly built, but firmware as
  currently generated cannot read any phase current.
- **Cross-checked against BHL's actual, working reference implementation** (Tier 1,
  `Sources/Web/BHL/Recoil/main.c`, read in full this entry — not grepped):
  - `MX_ADC1_Init()`: injected group, 3 conversions, triggered by `ADC_EXTERNALTRIGINJEC_T1_TRGO`
    (rising edge) — i.e., synced to the PWM timer, not free-running. Rank 1 =
    `ADC_CHANNEL_VOPAMP1`, rank 2 = `ADC_CHANNEL_1`, rank 3 = `ADC_CHANNEL_11`. No separate
    regular-group conversion is used for anything in this file.
  - `MX_ADC2_Init()`: injected group, 2 conversions, same `T1_TRGO` trigger. Rank 1 =
    `ADC_CHANNEL_VOPAMP2`, rank 2 = `ADC_CHANNEL_VOPAMP3_ADC2`.
  - This confirms the expected mapping (OPAMP1→ADC1, OPAMP2/OPAMP3→ADC2) with an exact,
    working, PWM-synced injected-conversion pattern to build from — not a guess.

**Finding 2 (minor, likely intentional) — no FDCAN1 NVIC interrupt is enabled.**

- `stm32g4xx_it.c`: the `/* USER CODE BEGIN 1 */ ... END 1 */` block (where CubeMX places
  peripheral IRQ handlers) is empty — no `FDCAN1_IT0_IRQHandler` or similar.
- `stm32g4xx_hal_msp.c`: `HAL_FDCAN_MspInit()` configures the clock source
  (`RCC_FDCANCLKSOURCE_PCLK1`) and GPIO AF9 pin mux for PA11/PB9, but contains no
  `HAL_NVIC_EnableIRQ()` call for any FDCAN interrupt line.
- This is consistent with the CAN dispatch architecture (Section 5 Item 5) being explicitly
  deferred by the Owner (D-2026-09-07-09) — recorded here as a verified fact of the current
  generated code, not a new problem, so it isn't rediscovered later as a surprise.

**Other files reviewed, no anomalies found:** `main.h` (all GPIO `#define`s match every pin
reservation made this session, no discrepancies), `stm32g4xx_hal_conf.h` (module-enable list
matches the project's actual peripheral set — ADC/FDCAN/I2C/OPAMP/SPI/TIM/UART — nothing
unexpected enabled or missing), `stm32g4xx_it.h` (standard prototypes only), remaining
`HAL_MspInit` functions for ADC/I2C/OPAMP/SPI/TIM/UART in `stm32g4xx_hal_msp.c` (GPIO AF
assignments all match expected pin mappings, no anomalies).

**What is and isn't done as a result of this entry:** Nothing changed in CubeMX or code by this
entry — this is a review/finding, not a fix. The fix (enable ADC2; add an injected-conversion
group on ADC1 for OPAMP1's output and on ADC2 for OPAMP2/OPAMP3's outputs, triggered from TIM1
so sampling is synced to the PWM, following BHL's proven pattern above) is a CubeMX task the
Owner has indicated they prefer to do themselves — offered as the next step, not yet started.

**Confidence:** Very High (~95%) on Finding 1's factual claims — read directly from both the
project's own generated code and the `.ioc` file, cross-checked against BHL's real working
firmware line-by-line, not inferred. High (~85%) on Finding 2 — same direct-read basis, and
explicitly flagged as expected/deferred rather than a defect.

## D-2026-09-07-12 — ADC2 enabled and injected-conversion groups added to ADC1/ADC2, closing the current-sense ADC gap from D-2026-09-07-11

**Owner statement:** "generated and pass." Confirms the CubeMX fix for Finding 1 of
D-2026-09-07-11 is applied and code generation completed clean.

**What was changed, screenshot-verified step by step:**
- ADC2 peripheral enabled. VOPAMP2 Channel and VOPAMP3 Channel checked.
- ADC2 Regular Conversion Mode: left Disabled (no regular group on ADC2, matching BHL).
- ADC2 Injected Conversion Mode: Enabled, 2 conversions. Rank 1 = Channel Vopamp2, Rank 2 =
  Channel Vopamp3, both 2.5 Cycles sampling time, no offset. External Trigger Source = Timer 1
  Trigger Out event, External Trigger Conversion Edge = Rising edge.
- ADC1: existing Regular Conversion Mode left untouched (Rank 1 = Channel 1 / PA0 bus voltage,
  1 conversion, software-triggered) after an initial CubeMX default swap incorrectly replaced it
  with Channel Vopamp1, caught and corrected before code generation.
- ADC1 Injected Conversion Mode: Enabled, 1 conversion. Rank 1 = Channel Vopamp1, 2.5 Cycles
  sampling time, no offset. Same trigger source/edge as ADC2 (Timer 1 Trigger Out event, rising
  edge).
- This matches BHL's actual working `MX_ADC1_Init()`/`MX_ADC2_Init()` pattern cited in
  D-2026-09-07-11 (PWM-synced injected conversions via T1_TRGO) for all three OPAMP outputs,
  while preserving this board's existing bus-voltage regular conversion, which BHL's board
  doesn't have in the same form.

**What is still not done:** whether the ADC1/ADC2 injected-conversion-complete interrupt needs
enabling in NVIC Settings (for an interrupt-driven read callback) versus being polled, is an
application-code/architecture decision, not addressed by this entry — deferred to whenever the
current-sense read logic is actually written, same status as the CAN dispatch architecture
(Section 5 Item 5). No NVIC changes were made for ADC in this entry.

**Confidence:** Very High (~95%) — every field change was screenshot-verified against BHL's
actual sourced code before being applied, including catching and correcting one CubeMX
auto-default error (Regular group channel swap) mid-process. Code generation confirmed clean by
Owner self-report (Tier 1).

## D-2026-09-07-13 — Second code review pass finds a real gap: TIM1 has no PWM period/trigger configured, so the new ADC injected-conversion sync (D-2026-09-07-12) has nothing to trigger on

**Owner request:** "review the .c and .h files again. Verify they are correct." Re-read
`main.c`, `main.h`, `custom-motor-controller-fw.ioc`, and `stm32g4xx_hal_msp.c` freshly
regenerated after D-2026-09-07-12, plus `stm32g4xx_it.c` (unchanged, no new handlers). ADC1/
ADC2/OPAMP1-3/FDCAN1/SPI2/I2C1/USART3/GPIO all confirmed exactly as intended (bus-voltage
regular channel intact, VOPAMP1/2/3 injected channels correctly assigned, T1_TRGO rising-edge
trigger selected on both ADCs, StdFiltersNbr=1, PGA gain=16, SPI2 8-bit/Prescaler-8 all present,
no drift from any prior decision this session).

**New finding, not previously caught:** `MX_TIM1_Init()` in `main.c` still has:
```
htim1.Init.CounterMode = TIM_COUNTERMODE_UP;
htim1.Init.Period = 65535;
...
sMasterConfig.MasterOutputTrigger = TIM_TRGO_RESET;
```
Only CH1/CH2/CH3 are configured (the 3 gate-driver PWM phases); there is no CH4 configuration
at all. **Cross-checked against BHL/Recoil's actual working `MX_TIM1_Init()`** (Tier 1, read in
full this entry, not grepped):
```
htim1.Init.CounterMode = TIM_COUNTERMODE_CENTERALIGNED1;
htim1.Init.Period = 3999;
...
sMasterConfig.MasterOutputTrigger = TIM_TRGO_OC4REF;
...
sConfigOC.Pulse = 3998;   // on TIM_CHANNEL_4, dedicated purely to generate the ADC trigger point
```
BHL uses center-aligned PWM with a dedicated 4th output-compare channel (CH4, pulse=3998, one
count before the top of a 3999-count period) whose OC4REF signal is selected as TIM1's TRGO
source — this fires the ADC injected conversions once per PWM period, right at the point where
all three low-side switches are simultaneously on (the standard noise-immune current-sampling
technique). This project's TIM1 is still at CubeMX's generic defaults (`TIM_TRGO_RESET`, which
only pulses on a counter-reset/UG event, not periodically during normal PWM running, and with no
slave-mode reset source configured here `MasterSlaveMode = DISABLE`, may not pulse at all once
PWM is running) and up-counting with `Period = 65535` (no real switching-frequency decision
made). **Consequence: the ADC1/ADC2 injected-conversion trigger wired up in D-2026-09-07-12
currently has no periodic, PWM-synced event to fire from.** The analog gain chain (OPAMP,
D-2026-09-07-06) and the ADC injected-group configuration (D-2026-09-07-12) are both correct in
isolation, but the sampling won't actually happen in sync with the PWM as intended until TIM1
itself is configured with a real period/frequency and a CH4-based (or equivalent) trigger.

**Why this wasn't caught in D-2026-09-07-11/12:** those entries reviewed the ADC1/ADC2 and OPAMP
init code specifically; TIM1's own configuration was last touched only for the Section 5 Item 1
question ("does PC13 support hardware TIM1_CH1N complementary output") on 2026-09-04, which
resolved the pin-capability question but never addressed PWM period/frequency or trigger
generation — that part of Item 1 was left open and wasn't re-examined until this full-file
re-review.

**What is and isn't done as a result of this entry:** Nothing changed in CubeMX or code — this
is a review finding. This is a real PWM-architecture decision (switching frequency, center- vs
edge-aligned counting, trigger-generation scheme), which per Section 5 belongs to the Embedded
Firmware Engineer / Motor Controls Engineer, not CKE, though mirroring BHL's proven working
values (Period=3999, CenterAligned1, OC4REF via CH4 pulse=3998) is a reasonable starting point
given this is the same MCU at the same 160MHz TIM1 clock, so it would reproduce the exact ~10kHz
PWM/ADC-sync frequency BHL runs at.

**Confidence:** Very High (~95%) that this is a genuine discrepancy from BHL's working,
sourced pattern (direct code comparison, not inferred). Moderate-High (~70%) on the specific
consequence claim (that TRGO_RESET won't produce the needed periodic trigger) — this follows
from standard TIMx_CR2.MMS/slave-mode semantics as documented in ST's reference manual, but has
not been bench-verified on real hardware, and CKE has not independently re-derived it against
RM0440 this entry (STM32G431.pdf, the datasheet, does not cover TRGO/slave-mode semantics in
enough depth; a KGR for RM0440 access would raise this to Verified if the Owner wants that).

## D-2026-09-07-14 — TIM1 reconfigured to match BHL's PWM/trigger scheme exactly, closes D-2026-09-07-13's gap

**Owner statement:** "generated and passed." Confirms the CubeMX fix for D-2026-09-07-13 is
applied and code generation completed clean.

**What was changed, screenshot-verified step by step:**
- Counter Mode: Up to Center Aligned mode1.
- Counter Period (AutoReload Register): 65535 to 3999.
- Repetition Counter (RCR): 0 to 3.
- Channel4: Disable to **Output Compare No Output** (generates the internal OC4REF signal
  without routing to a physical pin, deliberately chosen over "Output Compare CH4"/"PWM
  Generation CH4" since TIM1_CH4's only AF-capable pin on this UFQFPN48 package, PA11, is
  already committed to FDCAN1_RX on this board's netlist).
- Output Compare No Output Channel 4: Pulse = 3998.
- Trigger Event Selection TRGO: Reset (UG bit) to Output Compare (OC4REF).

This now matches BHL/Recoil's actual working `MX_TIM1_Init()` (Tier 1, cited in
D-2026-09-07-13) on every value that determines the PWM period and the ADC-injected trigger
timing: CenterAligned1 counting, Period=3999, RepetitionCounter=3, OC4REF-driven TRGO at
Pulse=3998 (one count before the top of the count, the standard all-low-side-on sampling
point). Since TIM1's clock is 160MHz on this board same as BHL's, this reproduces BHL's same
~10kHz PWM/current-sample rate exactly, not just the same register values in isolation.

**Net effect on this session's current-sense work:** the three pieces built across
D-2026-09-07-02/03/06/07 (OPAMP1/2/3 PGA gain chain), D-2026-09-07-11/12 (ADC1/ADC2 injected
conversion groups reading those PGA outputs), and this entry (TIM1 generating the PWM-synced
trigger those ADC conversions fire on) now form a complete, internally-consistent signal chain
from shunt resistor to a digitally-readable, PWM-synced ADC value, matching BHL's proven
pattern at every stage. What remains is entirely application code (reading
`hadc1.Instance->JDR1` / `hadc2.Instance->JDR1`/`JDR2` or the equivalent HAL injected-read
calls, applying `ADC_OPAMP_CURRENT_COEFFICIENT`-style scaling, and deciding polled vs.
interrupt-driven access per the still-open NVIC question from D-2026-09-07-12) plus the not-yet-
bench-validated current rating (KGR-20260830-01).

**Confidence:** Very High (~95%) — every field matched BHL's sourced, working values directly,
including catching the CH4/PA11 pin-conflict risk before it was created rather than after. Code
generation confirmed clean by Owner self-report (Tier 1).

## D-2026-09-07-15 — CAN dispatch architecture (Section 5 Item 5), Part 1/5: hardware filter stays accept-all; all device-ID/broadcast addressing and FrameFunction dispatch stay in software, replicating BHL's pattern exactly

**Role:** Acting as Embedded Firmware Engineer / Motor Controls Engineer, per Owner's request to work
through the CAN task/dispatch architecture (Section 5 Item 5 of `firmware_design_kickoff.md`) as a
design walkthrough, deliberately separate from writing firmware source (that happens in a later,
separate local Claude Code session against the firmware git repo, not here).

**Context:** With `StdFiltersNbr=1` already applied (D-2026-09-07-10), one hardware FDCAN filter slot
is available. BHL's actual reference code (`can.c`/`motor_controller.c`, both on file) ships with that
one filter set wide open (`CAN_init(&hfdcan1, 0, 0)` — `FilterID1=0, FilterID2=0`, mask type, routed to
RXFIFO0), and does all device-ID and broadcast addressing plus FrameFunction dispatch in software,
inside `HAL_FDCAN_RxFifo0Callback`. A commented-out alternative in the same source
(`CAN_init(&hfdcan1, controller->device_id, 0b11111)`, which would filter by device ID in hardware) is
present but disabled in BHL's shipped code — evidence that BHL considered and rejected hardware
device-ID filtering, not just defaulted to accept-all by omission.

**Question posed to Owner:** given this board's MCU also runs a 10kHz FOC current loop (jitter-
sensitive), and a multi-actuator bus means most frames on the wire aren't addressed to any given
node, should we spend the one available hardware filter slot on device-ID matching (frames for other
actuators get silently dropped by the FDCAN peripheral, never reaching the ISR) instead of BHL's
accept-all pattern?

**Finding, not fabricated as a clean option:** a single hardware mask filter cannot cleanly express
"accept my device ID OR the broadcast ID (0)" in one shot — 0 and a nonzero device ID don't generally
share a bit pattern that one mask/don't-care structure can carve out without also admitting other
IDs. One filter slot can cleanly do "only my device ID, across any function" but loses the ID-level
broadcast case (used by at least SYNC/EMCY per the FrameFunction enum) without a second filter or a
software fallback anyway.

**Decision (Owner-agreed):** replicate BHL's pattern exactly for the new firmware — hardware filter
stays accept-all (`FilterID1=0, FilterID2=0`), device-ID match (including device ID 0 = broadcast)
and FrameFunction dispatch (a flat `switch` on the 4-bit FrameFunction, inline per case, not a
function-pointer table — matching BHL's actual shape, not a table-driven redesign) both happen in
software in the RX callback, same as BHL. The hardware-filter-by-device-ID alternative was not
rejected as wrong, only deferred: it is not achievable as a single clean filter alongside broadcast
support with only one slot, and there is no measured bus-loading data yet (actuator count, real
traffic rate) to justify the added complexity over a proven working pattern. Revisit only if bench
testing on real hardware shows the current loop's timing is measurably disturbed by CAN interrupt
load — at that point a second filter slot or a tighter single-ID filter (accepting the loss of
ID-level broadcast, if nothing this board needs actually depends on it) would be the targeted fix,
backed by real data rather than a speculative optimization made today.

**Confidence:** Moderate-High (~70%) — a sound, conservative engineering call (reuse a proven pattern
over an unproven optimization, per Charter Section 28), but not proven against real bus-loading
numbers, which do not exist yet for this board/bus.

**Not yet decided this pass (Section 5 Item 5 remains open, to be closed incrementally as each part
is resolved):** SDO-style read/write semantics, handling of an unrecognized or malformed frame,
whether dispatch runs entirely in the ISR or defers to a main-loop queue, and how the newly-available
current-sense ADC values (D-2026-09-07-14) tie into the CAN telemetry path. `firmware_design_kickoff.md`
Section 5 Item 5 will be updated once the full item is closed, consistent with how Items 1 and 2 were
closed with a consolidated summary after their own multi-entry decision sequences.

## D-2026-09-07-16 — CAN dispatch architecture (Section 5 Item 5), Part 2/5: SDO read/write kept protocol-compatible with BHL, but implemented via an explicit parameter lookup table instead of BHL's raw struct-byte-offset dereference

**Role:** Acting as Embedded Firmware Engineer / Motor Controls Engineer, continuing the Section 5
Item 5 design walkthrough begun in D-2026-09-07-15.

**Context:** BHL's actual `MotorController_handleSDO()` (`motor_controller.c`, on file) uses the top 3
bits of the command byte as the CANopen "client command specifier" (`ccs`: 1=write/"download",
2=read/"upload"), and uses the 16-bit `parameter_id` field **directly as a byte offset into the live
`MotorController` struct** (`*((uint32_t *)((uint8_t *)controller + parameter_id))`), bounded only by
`parameter_id < sizeof(MotorController)`. This is why the existing `Parameter` enum values
(`motor_controller_conf.h`, e.g. `PARAM_MODE = 0x010`, `PARAM_CURRENT_CONTROLLER_I_Q_MEASURED =
0x0C0`) are struct byte offsets, not arbitrary IDs. No type checking, no whitelist of which fields are
externally read/writable — any in-range offset can be read or overwritten by a CAN frame.

**Decision (Owner-agreed):** keep the wire protocol identical to BHL's (same `ccs`-in-top-bits
encoding, same numeric parameter IDs from the existing enum — this is still "the same CAN protocol"
from the host's point of view), but implement the read/write dispatch via an **explicit lookup
keyed by the same parameter ID values**, mapping each ID to the specific field it addresses, rather
than computing a raw pointer offset into our own control struct. This decouples our internal struct
layout from the wire protocol (we can lay out `MotorController`-equivalent state however makes sense
for the new firmware without silently breaking parameter IDs) and lets an out-of-range/unrecognized
parameter ID be explicitly rejected rather than blindly computing a pointer into live memory. Since
SDO traffic is asynchronous/host-driven (not part of the 10kHz current-loop path), the added
indirection has no meaningful runtime cost.

**Owner's standing instruction for the rest of this design pass (and future ones referencing BHL):**
BHL's code is reference material to build from, not a template to match feature-for-feature. Where a
better method is identified against BHL's actual pattern, flag it as an improvement and adopt it,
rather than defaulting to parity with BHL for its own sake. This entry and D-2026-09-07-15 are both
examples of that: Part 1 kept parity with BHL (accept-all filter) because no evidence supported
deviating yet; this Part 2 deviates from BHL's implementation (lookup table vs. raw offset) because
a concrete, low-cost improvement was identified.

**Confidence:** High (~85%) — preserves full wire compatibility with the already-sourced protocol
while closing a real type-safety/bounds gap in BHL's approach; standard embedded pattern, not novel.

**Not yet decided:** handling of an unrecognized or malformed frame (Section 5 Item 5 part 3), ISR-
vs-main-loop-queue placement (part 4), and the current-sense-to-CAN telemetry tie-in (part 5).

## D-2026-09-07-17 — CAN dispatch architecture (Section 5 Item 5), Part 3/5: unrecognized FrameFunction values will set the same error flag as a malformed known-function frame; active fault reporting over CAN deferred to Item 4 (safety/fault philosophy)

**Role:** Acting as Embedded Firmware Engineer / Motor Controls Engineer, continuing the Section 5
Item 5 design walkthrough (D-2026-09-07-15/16).

**Finding, sourced from `motor_controller.c`:** BHL's dispatch treats two failure modes differently.
A malformed frame within a *recognized* FrameFunction (e.g. zero-length NMT/SDO frame) sets
`controller->error |= ERROR_CAN_RX_FAULT` via an explicit `if (!rx_frame->size) {...}` check. A frame
whose FrameFunction value isn't in the enum at all has no matching `switch` case and no `default:`
— `tx_frame.size` stays at its initialized 0 and the function returns having done nothing,
**without setting any error flag**. Today, in BHL's own code, a fully unrecognized function code
(bus noise, a reserved/future code, a host bug) is indistinguishable from a frame that was correctly
parsed and determined to need no response — it leaves no trace.

**Decision (Owner-agreed):** add a `default:` case to the FrameFunction switch that sets the same
`ERROR_CAN_RX_FAULT`-equivalent flag as the malformed-known-function path, so an unrecognized
function code is no longer silent. This is a deviation from BHL's literal behavior, flagged as an
improvement per Owner's standing instruction (this session, following D-2026-09-07-16): BHL is
reference material to build from, not a spec to match feature-for-feature, and deviations should be
called out with reasoning rather than defaulting to parity for its own sake.

**Explicitly deferred, not decided here:** whether any fault condition (malformed-frame or
unrecognized-function) should generate an active response frame back to the host (a NAK/error
reply), versus only being visible if the host later polls the error parameter via SDO. BHL's
protocol has no such response type sourced anywhere. This would be a real protocol extension, not
just a dispatch-code detail, and it overlaps with Section 5 Item 4 (safety/fault philosophy), which
Owner has flagged as its own separate, not-yet-made decision requiring review per the Embedded
Firmware Engineer's charter boundary. Deliberately not decided as a side effect of this dispatch
conversation.

**Confidence:** High (~85%) on the Case-B fix itself (unambiguous gap, zero downside, doesn't touch
the wire protocol). No confidence assigned to the deferred active-fault-reporting question since no
decision was made on it.

**Not yet decided:** ISR-vs-main-loop-queue placement (Section 5 Item 5 part 4), current-sense-to-
CAN telemetry tie-in (part 5).

## D-2026-09-07-18 — CAN dispatch architecture (Section 5 Item 5), Part 4/5: dispatch stays in the FDCAN ISR for everything except FUNC_FLASH, which is deferred to the main loop; flash-stall-during-execution concern flagged as needing RM0440 verification, not yet Tier-1 confirmed

**Role:** Acting as Embedded Firmware Engineer / Motor Controls Engineer, continuing the Section 5
Item 5 design walkthrough (D-2026-09-07-15/16/17).

**Sourced fact:** BHL's `HAL_FDCAN_RxFifo0Callback` calls `MotorController_handleCANMessage`
directly, entirely in interrupt context — NMT, SDO, PDO target writes, and `FUNC_FLASH`
(`MotorController_storeConfig`/`loadConfig`, called synchronously) all run in the FDCAN ISR, no
queue or deferral mechanism anywhere in the sourced code.

**Concern raised, Moderate confidence, NOT Tier-1 confirmed this entry:** STM32G4 Category-2 parts
(believed to include the G431) use single-bank flash, meaning code execution stalls MCU-wide during
a flash erase/program operation (no code fetch from the bank being written), independent of
interrupt priority. A page erase is typically tens of milliseconds. If accurate, triggering a flash
store/load synchronously inside the CAN ISR (as BHL's code does) would freeze the entire MCU,
including the 10kHz current loop, for the duration of the erase — a real safety-relevant risk while
the motor may be under active current control, not a style concern. This claim is **general STM32G4
architecture knowledge, not sourced from the on-file STM32G431 datasheet or the RM0440 reference
manual** (RM0440 is not currently in the knowledge base, per firmware_design_kickoff.md Section 7/10).
**Recommend a Knowledge Gap Request to CKE for RM0440 access (or the specific flash-controller
section) to confirm single-bank architecture and actual erase/program timing for this exact part
before this is treated as a closed technical fact** — filed as a recommendation here, not yet
submitted as a formal KGR by this entry.

**Decision (Owner-agreed), conditional on the above:** dispatch stays in the FDCAN ISR for every
FrameFunction except `FUNC_FLASH`. For `FUNC_FLASH`, the ISR sets a pending store/load request
flag only; the actual flash operation executes later in the main loop (`APP_main`-equivalent),
away from time-critical/interrupt context. All other functions (NMT, SDO read/write, PDO 1-4,
SYNC/EMCY, HEARTBEAT) keep BHL's direct-ISR-dispatch pattern — each is a bounded handful of
memory reads/writes with no stall risk identified. FDCAN1's NVIC priority should be set numerically
lower than TIM1's update-interrupt priority (standard nested-interrupt practice, allowing the
current loop to preempt CAN handling) — **not yet verified whether BHL's own source sets this
explicitly; to be checked before implementation, not assumed.**

**Confidence:** Moderate-High (~65%) on the overall decision — the flash-deferral logic holds
regardless of the exact stall mechanism (deferring an operation that's unbounded-relative-to-a-
10kHz-loop out of the ISR is sound regardless), but the specific single-bank-stall claim motivating
it is unconfirmed against a primary source this entry, per Charter Section 18 (confidence may not
exceed the strength of the highest applicable evidence tier for the claim).

**Not yet decided:** current-sense-to-CAN telemetry tie-in (Section 5 Item 5 part 5, final part).

## D-2026-09-07-19 — CAN dispatch architecture (Section 5 Item 5), Part 5/5 (final): current-sense tie-in requires no new protocol work; closes the outstanding ADC injected-conversion-complete NVIC question with real sourced evidence; current stays SDO-poll-only, no proactive PDO broadcast — Section 5 Item 5 is now fully resolved at the design-decision level

**Role:** Acting as Embedded Firmware Engineer / Motor Controls Engineer, closing the Section 5 Item
5 design walkthrough (D-2026-09-07-15/16/17/18).

**Finding:** the existing `Parameter` table (fixed protocol content, Section 3) already reserves IDs
for phase/FOC-frame current (`PARAM_CURRENT_CONTROLLER_I_A/B/C_MEASURED`,
`I_Q/I_D_MEASURED`, etc.). Combined with the parameter-lookup-table SDO design from D-2026-09-07-16,
tying current-sense into CAN requires no new protocol surface — it only requires that our
current-sense code populate the state variables the lookup table already points those existing IDs
at.

**Sourced this entry (`Sources/Web/BHL/Recoil/powerstage.c`, `PowerStage_updatePhaseCurrent`/
`PowerStage_calibratePhaseCurrentOffset`, read directly):** BHL reads its injected ADC channels via
direct polling (`HAL_ADCEx_InjectedGetValue`), called at the top of `MotorController_update` — i.e.
inside the same TIM1 10kHz periodic ISR that runs the whole FOC loop — with no separate ADC
injected-conversion-complete interrupt anywhere in the source. **This closes the open NVIC question
raised in D-2026-09-07-12 and repeated in D-2026-09-07-14** ("whether the injected-conversion-
complete interrupt needs enabling in NVIC... deferred with the current-sense read logic"): no
interrupt is needed, because the injected conversion is triggered by OC4REF right before the timer's
own period-elapsed event (the same TIM1 configuration decided in D-2026-09-07-14), so by the time
that periodic ISR runs, the conversion is already complete and can be read synchronously. Also
sourced: BHL runs a one-time per-channel zero-current offset calibration (10-sample average over
100ms) before applying its scaling coefficient — our board will need an equivalent calibration step,
not just a fixed-formula scale, consistent with the nonzero bias term already derived in the
resistor-network transfer function (D-2026-09-07-02).

**Decision (Owner-directed):** mirror this structure — poll the injected ADC registers directly
inside our own 10kHz TIM1 ISR (no NVIC interrupt for ADC injected-conversion-complete), run an
equivalent per-channel zero-offset calibration once, apply the coefficient derived from this board's
own gain=16/resistor-network math (D-2026-09-07-02/05), and store results in the state fields the
SDO parameter lookup table (D-2026-09-07-16) maps the existing `I_A/B/C_MEASURED` IDs to.

**Decision (Owner-directed):** current-sense telemetry stays **SDO-poll-only, matching BHL exactly**
— no proactive/periodic broadcast of current values added to any PDO frame at this time. This can be
revisited later as a scoped protocol addition if a specific monitoring need emerges; not decided
against permanently, just not added now.

**Confidence:** High (~85%) on the NVIC-question closure (direct read of BHL's actual, working code,
consistent with the already-decided TIM1 trigger scheme). High (~85%) on the overall tie-in
approach (reuses infrastructure already decided across this whole item, no new protocol risk).

**Section 5 Item 5 of `firmware_design_kickoff.md` (CAN task/dispatch architecture) is now fully
resolved at the design-decision level across D-2026-09-07-15 through -19.** Summary of the five
parts: (1) hardware filter stays accept-all, addressing/dispatch in software, matching BHL; (2) SDO
read/write kept wire-compatible with BHL but implemented via an explicit parameter lookup table
instead of a raw struct-byte-offset dereference; (3) unrecognized FrameFunction values now set the
same error flag as a malformed known-function frame (a deliberate improvement over BHL, which leaves
this case silent), active fault-reporting-over-CAN deferred to Item 4 (safety/fault philosophy); (4)
dispatch runs in the FDCAN ISR for everything except `FUNC_FLASH`, which defers the actual flash
operation to the main loop, motivated by a flash-execution-stall concern that is Moderate confidence
and flagged for RM0440 verification, not yet Tier-1 confirmed; (5) current-sense values tie in via
the existing SDO parameter IDs with no new protocol work, read by direct polling in the same 10kHz
ISR (no new NVIC interrupt needed), SDO-poll-only for now, no proactive broadcast added. No firmware
code was written in this session — per Owner's framing, actual implementation happens in a separate
local Claude Code session against the firmware git repository. `firmware_design_kickoff.md` and
`open_gaps.md` updated in the same pass to reflect this closure and to carry forward the one
genuine open item this walkthrough surfaced (RM0440 flash-timing/single-bank verification,
recommended as a Knowledge Gap Request to CKE).

## D-2026-09-07-20 — RM0440 (Owner-supplied) confirms the Part 4 flash-stall concern with primary-source certainty; STM32G431.pdf's own timing table gives real numbers — raises D-2026-09-07-18's confidence from Moderate to Very High and closes the recommended RM0440 Knowledge Gap Request

**Role:** Chief Knowledge Engineer (resuming this hat for evidence/knowledge-gap resolution, having
worked the Section 5 Item 5 design walkthrough as Embedded Firmware Engineer/Motor Controls
Engineer in D-2026-09-07-15 through -19 above).

**Context:** Owner supplied `rm0440 stm32g4.pdf` directly into `design/incoming/` (39 MB, STM32G4
series reference manual, Rev 9) in response to the RM0440-access question raised in
D-2026-09-07-18/19 and open_gaps.md. Extracted via `pdftotext -layout` and searched directly
(2140-page document, not summarized from memory or any secondary source).

**Findings, all Tier 1, primary source, page/line-cited:**
- **Table 1 (Section 1.5, "Product category definition"):** STM32G431 and STM32G441 are explicitly
  listed as **Category 2** devices, at 32/64/128 Kbyte flash densities. Table 2 (Section 1.6)
  confirms Category 2's flash as "128/64/32K, **single bank**" — no dual-bank option exists on this
  part at all, confirming the premise of the concern raised in D-2026-09-07-18.
- **Section 3.3.8 / RWW:** read-while-write (RWW) — the mechanism that lets one bank be read while
  the other is erased/programmed — is explicitly stated as "available only in dual bank mode." Since
  Category 2 has no dual-bank mode, this board's MCU has no RWW capability under any configuration.
- **Section 5.3.5 (the Category-2-specific "Embedded flash memory (FLASH) for category 2 devices"
  chapter, page 194/2140 per the document's own pagination), quoted verbatim:** "During a
  program/erase operation to the flash memory, **any attempt to read the flash memory stalls the
  bus**. The read operation proceeds correctly once the program/erase operation has completed."
  Since program code executes by being read from flash, this confirms the mechanism suspected in
  D-2026-09-07-18: the CPU cannot fetch instructions (or any other flash read, including from any
  other interrupt handler) while a flash program/erase operation is in progress on this part.
  Directly analogous language (same wording) also appears in the Category 3 chapter (page 109/2140),
  so this is a family-wide single-bank-operation behavior, not a Category-2-specific quirk.
- **STM32G431.pdf's own Table 46 ("Flash memory characteristics," Section 5.3.10), real numbers, not
  estimated:** page (2 Kbyte) erase time (`tERASE`) = **22.02 ms typ / 24.47 ms max**; mass erase
  time (`tME`) = 22.13 ms typ / 24.6 ms max; one-bank (128 Kbyte) programming time (`tprog_bank`) =
  1.34 s typ / 1.49 s max (normal mode); single 64-bit double-word programming (`tprog`) = 81.7 µs
  typ / 83.35 µs max.

**Resolution:** this fully confirms, from primary sources, the concern that motivated
D-2026-09-07-18's decision to defer `FUNC_FLASH` handling out of the FDCAN ISR. A page erase alone
(the minimum operation `MotorController_storeConfig`-equivalent logic would need) stalls the entire
MCU, including the 10kHz current-loop ISR, for **~22-24.5 ms** — roughly 220-245 missed current-loop
ticks if it happened while the motor were under active current control. This is no longer a
Moderate-confidence inference from general STM32G4-family knowledge; it is now a Tier-1-sourced,
quantified fact specific to this exact part.

**Confidence:** Very High (~97%) — direct primary-source reads (RM0440 Rev 9 and the on-file
STM32G431.pdf's own datasheet table), not inferred or summarized secondhand.

**Action taken:** this closes the Knowledge Gap Request recommended in D-2026-09-07-18/19 and
open_gaps.md. `firmware_design_kickoff.md` Section 5 Item 5 part (4) and `open_gaps.md` updated in
the same pass to reflect the confirmed numbers and raised confidence. The underlying design decision
(defer `FUNC_FLASH` to the main loop) is unchanged — it is now on firmer evidentiary footing, not
revised.

## D-2026-09-07-21 — Section 5 Item 3 (bus-voltage divider ratio) closed: R68=169k/R76=18k independently re-verified directly against this board's own netlist, confirming the value already cited in KGR-20260830-02

**Role:** Chief Knowledge Engineer (evidence verification, not a design decision).

**Context:** Owner asked for autonomous overnight progress. `firmware_design_kickoff.md` Section 5
Item 3 still listed the bus-voltage divider ratio as unresolved ("not yet traced from the
schematic"), but `KGR-20260830-02.md` (Closed 2026-09-07, D-2026-09-07-08) already cites
"R68=169k, R76=18k" as the divider values, sourced from `Design_Review_Report_2026-08-30.md`.
Since this number determines a safety-relevant threshold (bus overvoltage/undervoltage detection)
and its formula structure happens to numerically match BHL's own reference constant (also 18/169),
it was independently re-verified against this board's own netlist rather than trusted on citation
alone, to rule out an inherited copy-paste error from the reference firmware.

**Verification (Tier 1, direct read, `design/incoming/Motor Driver.NET`):**
```
( 00000120 R_0402 R68 169k
  ( 1 V+ )
  ( 2 PA0 - BUSV )
)
( 00000125 R_0402 R76 18k
  ( 1 PA0 - BUSV )
  ( 2 GND )
)
```
Confirms both the values and the topology independently: R68 (169k) ties the bus voltage rail
(`V+`) to the `PA0/BUSV` node; R76 (18k) ties that same node to GND — a standard two-resistor
divider feeding the ADC pin already confirmed in Section 2. This is genuinely this board's own
wiring (Tier 1 netlist evidence), not an artifact of the reference firmware's matching formula
constants — the numeric coincidence with BHL's own `ADC_BUS_VOLTAGE_COEFFICIENT` divider ratio is
real but unrelated (two independent designs landing on the same resistor ratio).

**Resulting values:** `V_PA0 = V_BUS × 18/(169+18) = V_BUS × 18/187`. Full-scale ADC (3.3V)
corresponds to `V_BUS ≈ 34.3V`. Coefficient: `ADC_BUS_VOLTAGE_COEFFICIENT = (3.3/4096) × (187/18)`
V per ADC count — same formula shape as BHL's own constant, now confirmed correct for this board
independently. Combined with the battery pack confirmed in D-2026-09-07-08 (6S1P LiPo, 19.2V min /
25.2V max full-charge), this ADC channel has ~1.36x headroom above the actual pack's max voltage —
already noted as a minor design-efficiency observation in D-2026-09-07-08, not a safety concern.

**Action taken:** `firmware_design_kickoff.md` Section 5 Item 3 and `open_gaps.md` updated to mark
this closed. **This does not decide what the firmware does with an over/undervoltage reading** —
that remains Section 5 Item 4 (safety/fault philosophy), still genuinely open and requiring Owner
review per the Embedded Firmware Engineer's own charter boundary. Only the ADC scaling math itself
is resolved here.

**Confidence:** Very High (~95%) — direct, independent netlist verification, not a citation carried
forward unchecked.

### D-2026-09-07-22: Overnight CAN-dispatch/current-sense draft — syntax-check-only verification, not integration-tested
**Role:** Chief Knowledge Engineer (resuming this hat)
**Context:** Following D-2026-09-07-15 through -19 (CAN dispatch design walkthrough) and D-2026-09-07-20 (RM0440 flash-stall confirmation), Owner asked to have the project "continue overnight" with a request for "complete working source code." The real firmware git repo is not connected to this session — a `device_request_folder_access` attempt to reach it was blocked by this session's own auto-mode tooling (not an Owner decision), so no code could be written into or checked against the actual project.
**Decision:** Wrote a standalone draft implementing exactly the 5 decided CAN-dispatch sub-items (D-15..19) plus the current-sense tie-in, to `firmware_drafts/2026-09-07_can_dispatch/` (can_dispatch.h/.c, current_sense.h/.c, integration_example.c, README.md, PENDING_OWNER_DECISION_item4_fault_philosophy.md). Verified only via `gcc -fsyntax-only -std=c11 -Wall -Wextra` against a hand-written stub `stm32g4xx_hal.h` (not the real STM32 HAL/CMSIS headers, not the real project's type definitions) — this confirms C syntax/type correctness of the draft in isolation only. It does NOT confirm: compatibility with the real HAL API surface, correctness against the real project's existing types/build, or any actual hardware behavior.
**Explicitly not attempted:** integration into the real firmware repo, unit/HIL testing, bench validation, or any decision on Item 4 (fault/safety philosophy), which remains open and deferred to the Owner per the Embedded Firmware Engineer role's charter boundary.
**Confidence:** Very High (~95%) that the draft is internally syntax-consistent C11. Low/Not Assessed on whether it will compile or behave correctly inside the real project until reviewed there.
**Evidence tier:** Tier 5 (CKE-authored draft artifact, self-consistency-checked only; not yet reviewed against Tier 1 project source).

### D-2026-09-10-01: Item 4 sub-decision 1 (watchdog timeout) — adopt BHL's actual mechanism (Option A), more precisely characterized than the 2026-09-07 options memo
**Role:** Chief Knowledge Engineer
**Context:** Owner reviewed `PENDING_OWNER_DECISION_item4_fault_philosophy.md` and said "I like your recommendations" (adopting Option A for sub-decisions 1 and 3, board's-own-values for sub-decision 2). Before wiring this into the `can_dispatch.c` draft, re-read BHL's `app.c` and `motor_controller.c` in full rather than relying on the options memo's summary — the summary ("1000ms timeout forces MODE_DAMPING, sets ERROR_WATCHDOG_TIMEOUT") was directionally correct but incomplete in ways that matter for implementation.
**Findings (Tier 1, direct source read):**
- The watchdog is a dedicated free-running hardware timer (`htim2`), NOT a software last-frame-timestamp check inside CAN dispatch. `MotorController_init` starts it (`HAL_TIM_Base_Start_IT(&htim2)`) and sets its autoreload from `controller->watchdog_timeout` (a runtime `PARAM_WATCHDOG_TIMEOUT` = 0x008, not a hardcoded constant — 1000ms is just app.c's configured default, confirmed via the `* 10 - 1` autoreload math implying a 10 kHz tick).
- The timer is KICKED (`__HAL_TIM_SET_COUNTER(&htim2, 0)`) by FOUR frame types, not just heartbeat: `FUNC_RECEIVE_PDO_1`, `FUNC_RECEIVE_PDO_2`, `FUNC_RECEIVE_PDO_3`, and `FUNC_HEARTBEAT` — i.e. any host command traffic OR an explicit heartbeat counts as "host is alive," not heartbeat alone.
- The actual fault response (`MotorController_setMode(&controller, MODE_DAMPING)` + `SET_BITS(controller.error, ERROR_WATCHDOG_TIMEOUT)`) lives in `htim2`'s own `HAL_TIM_PeriodElapsedCallback` — i.e. it fires from the timer's own overflow interrupt when nothing has kicked it in time — and is gated: it does NOT force MODE_DAMPING if the controller is already in `MODE_DISABLED`, `MODE_IDLE`, or `MODE_CALIBRATION`.
**Decision:** Adopt this mechanism as designed (Option A, now correctly characterized). `can_dispatch.c` gets a new weak hook, `CANDispatch_onHostTrafficReceived(void)`, called from the `FUNC_HEARTBEAT` case and the `FUNC_RECEIVE_PDO_1` case (both already implemented in the draft). `FUNC_RECEIVE_PDO_2`/`_PDO_3` are still explicitly NOT IMPLEMENTED in this draft (per D-2026-09-07-15..19 scope) — a comment flags that they must call the same hook once implemented, so the watchdog-kick surface stays complete. The hook itself, the actual TIM2 setup, and the timeout-response ISR are explicitly OUT OF SCOPE for `can_dispatch.c` (that module owns CAN routing/dispatch only, not the mode state machine or hardware timer ownership) — this hook is the wire-up point, not the implementation.
**Confidence:** Very High (~95%) that this now accurately describes BHL's mechanism (direct source read of `app.c` + `motor_controller.c`, both switch-case sites quoted above). Not yet bench-validated.
**Evidence tier:** Tier 1 (direct primary-source code read) for the BHL mechanism description; Tier 5 (CKE-authored draft) for the `can_dispatch.c` hook addition itself.

### D-2026-09-10-02: Item 4 sub-decision 3 (active fault reporting) — stays passive; reserved FrameFunction placeholder added at Owner's request for future use
**Role:** Chief Knowledge Engineer
**Context:** Owner adopted Option A for sub-decision 3 (stay passive — host polls `PARAM_ERROR` via SDO, matches D-2026-09-07-19's already-implemented behavior, no change needed there) but separately asked to "add the placeholder to add a new frame function for fault reporting in the future."
**Finding worth flagging (Tier 1):** BHL's own protocol already has a nominally similar reserved-but-unused slot — `FUNC_SYNC_EMCY` (FrameFunction code 1; "EMCY" is CANopen's standard term for an Emergency/fault-broadcast message, combined here with SYNC in one function code). BHL's actual handler for it (`motor_controller.c` case `FUNC_SYNC_EMCY`) does nothing but echo the device ID back in 1 byte — it never implements real SYNC or EMCY semantics. This draft's `can_dispatch.c` currently mirrors that same inert behavior. Surfacing this because it's directly relevant context, not because it changes what was asked: Owner asked for a NEW frame function, not a repurposing of this one, so this decision adds a new code rather than touching `FUNC_SYNC_EMCY`. Worth keeping in view if protocol code space ever gets tight.
**Decision:** Add `FUNC_FAULT_REPORT = 0b1111U` to `CANDispatch_FrameFunction` in `can_dispatch.h` — this is the LAST remaining unused 4-bit FrameFunction code (0b0000-0b1110 are all already assigned by BHL's protocol, D-2026-09-03-05); after this addition, zero codes remain free in the 4-bit field without a protocol-breaking change. Documented as RESERVED / NOT IMPLEMENTED — no payload format, no handler behavior decided. Added an explicit `case FUNC_FAULT_REPORT:` in `CANDispatch_handleRxFrame`'s switch (a documented no-op, `break;` with no error flag set) rather than letting it fall into the `default:` unrecognized-FrameFunction path (D-2026-09-07-17) — receiving this code isn't malformed/unknown traffic now that it's a named reservation, so it should not trip `CAN_ERROR_RX_FAULT`.
**Confidence:** Very High (~95%) on the code-space accounting (direct count of the existing enum). Not Assessed on any future payload/semantics for this code — none decided.
**Evidence tier:** Tier 1 for the `FUNC_SYNC_EMCY` finding (direct source read); Tier 5 (Owner-directed placeholder) for the new reservation itself.

### D-2026-09-10-03: Item 4 sub-decision 2 (bus over/undervoltage response) — genuinely still open, no BHL pattern exists to adopt
**Role:** Chief Knowledge Engineer
**Context:** The options memo's recommendation ("setting sub-decision 2's actual threshold numbers from this board's own confirmed values") assumed BHL had a working over/undervoltage response mechanism whose numbers just needed swapping. Direct source read before implementing anything shows that assumption was wrong.
**Finding (Tier 1, direct source read):** BHL's `motor_controller_conf.h` defines `PARAM_POWERSTAGE_UNDERVOLTAGE_THRESHOLD` (0x0F4) and `PARAM_POWERSTAGE_OVERVOLTAGE_THRESHOLD` (0x0F8) as configurable parameters, and defines an `ERROR_OVER_VOLTAGE` bit — but grep across every reviewed BHL source file (`motor_controller.c`, `powerstage.c`, `app.c`) shows these threshold fields are only ever set (from config) in `MotorController_updateConfig`, and never compared against `bus_voltage_measured` anywhere. `ERROR_OVER_VOLTAGE` is never `SET_BITS`'d anywhere in the reviewed source. In short: BHL reserved the parameter/error infrastructure for this but never wired up the actual check-and-respond logic. There is nothing here to copy — "Option A" as a literal code pattern does not exist for this sub-decision the way it does for sub-decisions 1 and 3.
**Status:** OPEN — not decided. This is a genuine new design call, not a BHL-inherited one. Needs from Owner: (1) actual undervoltage/overvoltage threshold voltages (or the design philosophy for setting them), (2) what firmware does when crossed (hard PWM disable? BHL's own `MODE_DAMPING` ramped-shutdown pattern, matching the watchdog response in D-2026-09-10-01 for consistency? flag-only, no automatic action?). Asked Owner directly in chat rather than guessing at safety-relevant setpoints.
**Confidence:** Very High (~97%) that no existing BHL logic exists for this (direct, exhaustive grep across all reviewed source for the relevant identifiers). Not Assessed on the eventual threshold values/response — genuinely undecided.
**Evidence tier:** Tier 1 (direct source read/grep, absence-of-evidence claim explicitly checked rather than assumed).

### D-2026-09-10-05: CAN dispatch / current-sense drafts integrated into Core/Src, Core/Inc; PWM output stage (motor_hal.c) and AS5600L encoder driver (as5600.c) implemented
**Role:** Embedded Firmware Engineer
**Context:** Task handoff from the Owner to integrate `drafts/2026-09-07_can_dispatch/{can_dispatch,current_sense}.{c,h}` into the real firmware repo (per that draft's own README "before this touches real hardware" checklist item 2), build the PWM output stage per the already-decided TIM1 config (D-2026-09-07-13/-14), build the AS5600L driver, and expose the `MotorHAL_getFeedback`/`MotorHAL_setPhaseDuty` interface for the Motor Controls Engineer.
**Decision/action:**
- `can_dispatch.{c,h}` and `current_sense.{c,h}` moved into `Core/Src`/`Core/Inc` essentially unchanged (both were already handle-agnostic -- took `FDCAN_HandleTypeDef*`/`ADC_HandleTypeDef*` params -- so no rename against the real `hfdcan1`/`hadc1`/`hadc2` globals was needed). Wired into `main.c`: `HAL_FDCAN_RxFifo0Callback` (DLC-conversion switch adapted from `reference/BHL_Recoil/can.c`'s `CAN_getRxFrame`, per the draft's own `integration_example.c` TODO), an SDO parameter table, and the `CANDispatch_serviceFlashRequest()` main-loop call.
- New `Core/Src/motor_hal.c` implements the required `MotorHAL_Feedback`/`MotorHAL_getFeedback`/`MotorHAL_setPhaseDuty` interface unchanged from the task spec, plus additions (`MotorHAL_init/enablePWM/disablePWM/calibrateCurrentOffsets/setPolePairs/setFluxOffsetRad`) needed to wire the driver layer up -- documented in the header rather than silently added. PWM start/stop pattern (`HAL_TIM_PWM_Start` + `HAL_TIMEx_PWMN_Start` per channel) adopted from `reference/BHL_Recoil/powerstage.c`'s `PowerStage_start()`, a HAL-mechanical sequencing pattern, not a board-specific constant.
- **Flagged, not fixed:** `main.c`'s CubeMX-generated `MX_TIM1_Init()` (matching the decided Period/RepetitionCounter/CenterAligned1/CH4-TRGO values exactly, D-2026-09-07-14) currently has `DeadTime = 0` and `BreakState/OSSR/OSSI = DISABLE`. This was never part of the decided TIM1 configuration and is a real shoot-through risk once `MotorHAL_enablePWM()` is called with the gate driver connected. Per this role's charter ("flag anything that touches... power-stage assumptions" for the Motor Controls Engineer's input), this is NOT decided here -- flagged loudly in `motor_hal.h`'s `MotorHAL_enablePWM()` doc comment and in `open_gaps.md`.
- New `Core/Inc/as5600.h`/`Core/Src/as5600.c`: AS5600L I2C1 driver. Register map (I2C address 0x36, `RAW_ANGLE`/`STATUS`/etc. addresses) adopted verbatim from `reference/BHL_Recoil/encoder.h`'s `AS5600_*_ADDR` defines -- these are the AS5600-family IC's own fixed register addresses, not a board-specific computed constant (unlike current-sense gain or the bus-voltage divider), so reused as-is per the standing rule's "IC-level constant, not derived-from-board-components" carve-out. NOT independently re-verified against a primary AS5600L (vs. AS5600) datasheet in this repo's `docs/` -- flagged for a bench I2C-scan/register-readback sanity check once hardware is available (AS5600 and AS5600L share the same functional register map per ams's product-family convention, but this hasn't been cross-checked against a primary AS5600L register-map source here).
**Confidence:** High that the integration compiles correctly and preserves the draft's already-reviewed dispatch logic unchanged (verified via `cmake --preset Debug && cmake --build --preset Debug`, zero warnings). Not Assessed / explicitly flagged on real-hardware behavior -- nothing in this pass has been bench-tested.
**Evidence tier:** Tier 5 (this role's own implementation), citing Tier 1 BHL source reads (`powerstage.c`, `encoder.h`, `can.c`) for each adopted pattern/constant as noted above.

### D-2026-09-10-06: Mode/ErrorCode enum values and the mode state machine's transition logic adopted from BHL's `motor_controller_conf.h`/`motor_controller.c`; TIM2 watchdog wired for real (not a stub)
**Role:** Embedded Firmware Engineer
**Context:** Task item 4 (mode-state-machine skeleton for NMT mode changes and the watchdog's `MODE_DAMPING` response, per D-2026-09-10-01) -- required to be a real implementation, not a stub hook.
**Decision/action:** New `Core/Inc/mode_state_machine.h`/`Core/Src/mode_state_machine.c`. `MSM_Mode`/`MSM_ErrorCode` enum values adopted verbatim from `reference/BHL_Recoil/motor_controller_conf.h`'s `Mode`/`ErrorCode` enums -- these values travel over the wire in NMT frames' requested-mode byte and would back `PARAM_MODE`/`PARAM_ERROR` SDO reads, so (per the standing rule) they're effectively part of "keep BHL's CAN protocol" (D-2026-09-03-01/05) rather than an internal detail free to renumber -- a host built against BHL's protocol semantics expects these codes. `ModeStateMachine_setMode()`'s transition logic (disable PWM before any switch; only allow entry into the closed-loop/override mode group from `{IDLE, DAMPING, <closed-loop/override modes>}`, else force `MODE_IDLE` + `ERROR_INVALID_MODE`; zero phase duty + re-enable PWM on entry) is adapted line-for-line from `reference/BHL_Recoil/motor_controller.c`'s `MotorController_setMode()`, with the `PositionController`/`CurrentController` reset calls and the status-LED (`htim3`) blink-pattern side effects dropped (neither module exists in this codebase; FOC state reset is the Motor Controls Engineer's responsibility, not reproduced here).
TIM2 watchdog: implements D-2026-09-10-01 as decided -- a dedicated free-running 10kHz-tick hardware timer, kicked by `CANDispatch_onHostTrafficReceived()` (wired from `FUNC_HEARTBEAT`/`FUNC_RECEIVE_PDO_1` in `can_dispatch.c`), whose `HAL_TIM_PeriodElapsedCallback` forces `MODE_DAMPING` + sets `ERROR_WATCHDOG_TIMEOUT`, gated off in `MODE_DISABLED`/`IDLE`/`CALIBRATION` -- all per BHL's own sourced mechanism as characterized in D-2026-09-10-01. TIM2 is NOT in this project's `.ioc` (no CubeMX GUI access this session) -- initialized and NVIC-enabled by hand in `mode_state_machine.c`/`stm32g4xx_hal_msp.c`; flagged in both files for reconciliation if the Owner later adds TIM2 via CubeMX.
**Deliberately NOT implemented:** the actual flux-angle calibration sequence body for `MODE_CALIBRATION` (only the mode-transition/PWM-enable side effect is real) -- that is FOC-specific and out of scope per this role's charter and the task brief's item 7.
**Confidence:** High that this matches BHL's sourced pattern (direct read of `motor_controller.c`/`app.c`, already cited in D-2026-09-10-01). Not bench-validated.
**Evidence tier:** Tier 1 for the BHL patterns adopted; Tier 5 for this role's own adaptation/integration.

### D-2026-09-10-07: Persistent config storage (flash page 63) implemented; linker script updated to reserve that page
**Role:** Embedded Firmware Engineer
**Context:** Task item 6 -- design and implement persistent config storage backing `CANDispatch_onFlashStoreRequested`/`onFlashLoadRequested`, left as stubs in the 2026-09-07 draft.
**Decision/action:** New `Core/Inc/config_store.h`/`Core/Src/config_store.c`. Storage address/page (`0x0801F800`, page 63, the last 2KB page of this MCU's 128KB flash) adopted from `reference/BHL_Recoil/motor_controller.h`'s `FLASH_CONFIG_ADDRESS`/`FLASH_CONFIG_PAGE` -- reused as-is because it's a flash-geometry fact (last page of a 128K/64-page single-bank part), not a board-specific computed constant; this board's MCU (STM32G431CBU6) is confirmed to have the identical 128KB/64-page/single-bank geometry BHL's target used (D-2026-09-07-20, RM0440 + datasheet Table 46 direct read). Erase+program only ever called from the main loop (via `CANDispatch_serviceFlashRequest()`), matching the `FUNC_FLASH` deferral contract from D-2026-09-07-18/20 (page erase stalls all code execution ~22-24.5ms on this single-bank part).
**New, not previously flagged anywhere:** `STM32G431xx_FLASH.ld` had no reservation for this page -- the linker's `FLASH` region spanned the full 128K, meaning ordinary code/rodata could in principle grow into the same page `config_store.c` erases, corrupting the running image the first time `ConfigStore_save()` runs. Fixed by splitting the linker's `MEMORY` block into a 126K `FLASH` region (linked code/data) and a separate, unused-by-`SECTIONS` 2K `CONFIG` region at `0x0801F800`, so an accidental overflow into the config page becomes a link-time "region overflow" error instead of a silent flash-corruption bug. Verified via a full `cmake --preset Debug && cmake --build --preset Debug` -- the linker's own memory-usage report now shows the `CONFIG` region separately (0/2KB used, as expected since nothing is placed there).
**TODOs left in the stored config struct, not final values:** `bus_undervoltage_threshold_v`/`bus_overvoltage_threshold_v` fields exist but are unused placeholders (D-2026-09-10-03 still OPEN -- no threshold check reads them); `current_limit_placeholder_mA` defaults to a conservative 5000 (5A), explicitly commented as a placeholder pending KGR-20260830-01, not a final current-loop limit, and nothing currently reads/enforces it either.
**Confidence:** High that the flash program/erase sequencing is correct HAL usage (standard `HAL_FLASH_Unlock`/`HAL_FLASHEx_Erase`/`HAL_FLASH_Program(FLASH_TYPEPROGRAM_DOUBLEWORD, ...)`/`HAL_FLASH_Lock` pattern) and that the linker split is necessary and correctly scoped (confirmed via the build's own memory-region report). Not bench-tested -- an actual flash erase/program cycle on real hardware, and its ~22-24.5ms stall, has not been observed.
**Evidence tier:** Tier 1 for the BHL flash-address/page reuse rationale (`motor_controller.h`, cross-checked against D-2026-09-07-20's RM0440 read); Tier 5 for this role's own linker-script fix and struct design.

### D-2026-09-10-08: FOC control loop implemented (Clarke/Park, current PI, position/velocity cascade, SVPWM) -- new `foc_math`/`current_controller`/`position_controller`/`foc_controller` modules
**Role:** Motor Controls Engineer
**Context:** Task brief item 7/8 -- implement the FOC control loop (current controller, velocity controller, position controller, commutation math) and wire it to `MotorHAL_getFeedback()`/`MotorHAL_setPhaseDuty()`.
**Decision/action:** Four new modules, all clean-sheet per CLAUDE.md ("FOC as the control concept only... not a port of Recoil's control code"):
- `Core/Inc/foc_math.h`/`Core/Src/foc_math.c`: Clarke/Park/invPark transforms + inverse-Clarke with min-max centering injection (SVPWM-equivalent). Function names/signatures mirror `reference/BHL_Recoil/foc_math.h` (adopted per the standing rule -- a proven interface shape), but the math bodies are independently written standard textbook FOC equations -- BHL's own `foc_math.c` was never supplied to this repo (only the header), so there was no implementation to diverge from or copy.
- `Core/Inc/current_controller.h`/`.c`: Iq/Id PI controller. Struct shape mirrors `reference/BHL_Recoil/current_controller.h`. Gains derived via standard bandwidth/pole-placement method (`kp = L*wc`, `ki = R*wc`) using `reference/BHL_Recoil/motor_profiles.h`'s `MOTORPROFILE_MAD_M6C12_150KV` phase resistance/inductance (R=0.1379327499999995 ohm, L=3.039166666666666668e-05 H -- the un-commented, currently-selected profile in that file) with `wc = 2*pi*500 rad/s` (this role's own conservative bandwidth choice, ~20x below the 10kHz sample rate). Result: kp≈0.0955 V/A, ki≈433.4 V/(A*s). Per this session's pole-pairs decision (below), these gains carry the same "sourced but unconfirmed motor identity" caveat -- a documented starting point, NOT a bench-calibrated result.
- `Core/Inc/position_controller.h`/`.c`: cascaded position->velocity->torque(current) PI controller with multi-turn unwrap (this board's `as5600.c` does not track rotation count, unlike BHL's own `encoder.c`, not supplied to this repo -- reimplemented here). Gains (`position_kp=5.0`, `velocity_kp=0.02`, `velocity_ki=0.002`, `torque_limit=0.4Nm`, `velocity_limit=20rad/s`) are deliberately conservative, non-aggressive placeholders -- no rotor+load inertia data exists anywhere in this project to do a real bandwidth-based derivation the way `current_controller.c`'s gains were derived. `torque_constant=0.08958 Nm/A` sourced from the same BHL motor profile as the R/L values above, same caveat. `gear_ratio` defaults to **1.0**, deliberately NOT BHL's gitbook-cited 15:1 for the MAD M6C12 gearbox variant -- see the pole-pairs discussion below for why this is a separate, weaker-evidence question than motor identity.
- `Core/Inc/foc_controller.h`/`.c`: top-level orchestration -- the 10kHz tick (`FocController_tick()`, called from `mode_state_machine.c`'s new TIM1 ISR branch, see D-2026-09-10-10 below), mode dispatch (MODE_CURRENT/TORQUE/VELOCITY/POSITION run the current-PI+cascade path; MODE_VQD_OVERRIDE/VALPHABETA_OVERRIDE/VABC_OVERRIDE bypass the PI loop entirely and go straight to inverse-Park/Clarke+SVPWM from host-settable voltage targets; MODE_DAMPING writes duty=(0,0,0) directly, matching `reference/BHL_Recoil/powerstage.c`'s `PowerStage_setOutputPWM(0,0,0,...)` raw-CCR=0 semantics exactly, since `MotorHAL_setPhaseDuty()`'s duty->CCR mapping is the same linear relationship as BHL's own CCR write), voltage->duty conversion (bus-voltage normalize + `[0.02,0.98]` bootstrap/current-sense-settling clamp, structurally adapted from `reference/BHL_Recoil/powerstage.c`'s `PowerStage_setOutputVoltage` -- same technique, not a copied literal, per `motor_hal.h`'s explicit documentation that this conversion is the Motor Controls Engineer's responsibility), and the flux-angle/pole-pair calibration sequence (see D-2026-09-10-12 below).
**Current limit wiring:** `FocController_init()` reads `config_store.h`'s `current_limit_placeholder_mA` (5000mA = 5A, per D-2026-09-10-07) into `CurrentController.i_limit`, converted to amps -- per this session's task brief instruction to wire the current limit through that existing placeholder field "rather than inventing a separate unlinked constant." This is the same conservative, explicitly-marked placeholder from D-2026-09-10-07/KGR-20260830-01 -- NOT a final current-loop limit.
**Current-sense sign/phase-order dependency (inherited, not verified):** `foc_controller.c`'s Clarke transform consumes `i_a/i_b/i_c` from `MotorHAL_getFeedback()` as-is. `current_sense.c`'s `CURRENT_SENSE_SIGN` constant and its identity phase-channel mapping (flagged unverified in that file's own comments) are inherited unchanged -- this module adds its own separate, real `FOC_PHASE_ORDER` knob (default +1/identity, mirroring `reference/BHL_Recoil`'s `MOTOR_PHASE_ORDER` concept) that swaps A<->C for both measured current and commanded duty together if bench bring-up shows a sign mismatch (e.g. between the AS5600L DIR-pin mechanical convention, D-2026-08-30-02, and the drive's electrical phase sequence) -- not bench-validated either way.
**Build:** `cmake --preset Debug && cmake --build --preset Debug` succeeds with zero warnings (`-Wall` enabled, confirmed in `cmake/gcc-arm-none-eabi.cmake`). RAM usage after this pass: 3512B/32KB (10.7%).
**Confidence:** High that this compiles and follows the documented layering correctly. Not Assessed / explicitly flagged on all control math (gains, calibration behavior, transform correctness) -- nothing in this pass has been bench-tested, no hardware exists to validate against.
**Evidence tier:** Tier 1 for the BHL motor-profile R/L/Kt/pole-pairs citations (`motor_profiles.h`) and the structural patterns adopted from `powerstage.c`; Tier 5 (this role's own derivation/implementation) for the actual gain numbers, calibration algorithm, and all control math bodies.

### D-2026-09-10-09: pole-pairs default changed to 14 (sourced-but-unconfirmed), citing BHL's MAD M6C12 150KV motor profile
**Role:** Motor Controls Engineer
**Context:** Task brief item 1 -- decide whether to use BHL's `motor_profiles.h` `MOTOR_POLE_PAIRS=14` (for `MOTORPROFILE_MAD_M6C12_150KV`) as a documented, sourced-but-unconfirmed default, vs. keeping `motor_hal.c`'s original `pole_pairs=1` as a purely arbitrary placeholder.
**Decision:** Changed the default to **14** in both `Core/Src/motor_hal.c` (`s_pole_pairs`) and `Core/Src/config_store.c` (`applyDefaults()`'s `cfg->pole_pairs`), each with a comment citing the source and caveat. **Reasoning:** `pole_pairs=1` is not a neutral/safe placeholder the way, say, a zero current target is -- it is actively WRONG for any real PMSM with more than one pole pair, and using it would make `theta_e` (the commutation angle) meaningless for FOC math regardless of calibration (the flux-angle calibration sequence itself needs a correct pole-pair count to know how many electrical revolutions span one mechanical revolution). Per D-2026-09-07-04 (Chief Knowledge Engineer, already on file), `reference/BHL_Recoil/motor_controller_conf.h` has exactly one motor profile un-commented (`MOTORPROFILE_MAD_M6C12_150KV`), and `motor_profiles.h` gives `MOTOR_POLE_PAIRS=14` for it -- this is explicitly documented there as "CKE's best available evidence for which motor, NOT a confirmation this board drives that specific actuator." Using 14 as a documented, flagged, override-when-confirmed default is more useful than an admittedly-arbitrary 1 that is guaranteed wrong, and matches this project's established pattern elsewhere (D-2026-09-07-04/05, the OPAMP PGA gain selection) of using the best available Owner-directed estimate to unblock forward progress while explicitly not treating it as final. **This is used to compute this session's current-loop PI gains too (D-2026-09-10-08) and the motor's torque constant -- if this motor identity is later confirmed wrong, pole_pairs, R, L, and Kt (and therefore the current-loop gains and calibration sweep) all need revisiting together, not just pole_pairs in isolation.**
**Confidence:** Same as CKE's original D-2026-09-07-04 finding -- this is evidence about "which motor," not a new independent confirmation. Flagged loudly (motor_hal.h, config_store.c comments, this entry) as sourced-but-unconfirmed, not bench-verified.
**Evidence tier:** Tier 1 citation of `reference/BHL_Recoil/motor_profiles.h` (direct read); the "is this actually our motor" question itself stays Tier 2/estimate per D-2026-09-07-04, unchanged by this entry.

### D-2026-09-10-10: TIM1 10kHz ISR infrastructure wired up (NVIC enable, update-interrupt start, ADC injected-conversion start) -- previously entirely missing from the codebase
**Role:** Motor Controls Engineer
**Context:** Task brief item 5 anticipated the `HAL_TIM_PeriodElapsedCallback` duplicate-weak-symbol trap and asked for a TIM1 branch there -- but during implementation this role found that TIM1's update interrupt was never enabled or started ANYWHERE in the codebase (no `HAL_TIM_Base_Start_IT(&htim1)`, no NVIC `HAL_NVIC_EnableIRQ` for TIM1's update vector, no `TIM1_UP_TIM16_IRQHandler` in `stm32g4xx_it.c`), and ADC1/ADC2's injected conversions (current-sense) were configured but never started (`HAL_ADCEx_InjectedStart()` was called nowhere either) -- so even with the ISR branch added, neither the 10kHz tick nor live current-sense data would actually have existed. This is necessary infrastructure the control loop cannot function without, not optional.
**Decision/action (all new, no prior value to diverge from):**
- `Core/Src/stm32g4xx_hal_msp.c`: added the NVIC `HAL_NVIC_SetPriority(TIM1_UP_TIM16_IRQn, 2, 0)` / `HAL_NVIC_EnableIRQ(...)` calls to `HAL_TIM_PWM_MspInit()`'s existing TIM1 branch -- NOT to `HAL_TIM_Base_MspInit()` (this role initially placed it there, matching the pattern `HAL_TIM_Base_MspInit`'s own comment anticipated, but found via direct read of `stm32g4xx_hal_tim.c` that `HAL_TIM_Base_MspInit` is only invoked by `HAL_TIM_Base_Init()`, which `MX_TIM1_Init()` never calls for `htim1` -- only `HAL_TIM_PWM_Init()`/`HAL_TIM_OC_Init()`, which invoke `HAL_TIM_PWM_MspInit()` instead. A branch in `HAL_TIM_Base_MspInit` would have been silently dead code; corrected before finalizing). Priority 2 -- numerically lower (higher urgency) than TIM2's watchdog (3) and FDCAN1 (5), both already-existing comments in that file explicitly anticipating and requiring this ordering.
- `Core/Src/stm32g4xx_it.c`/`Core/Inc/stm32g4xx_it.h`: added `TIM1_UP_TIM16_IRQHandler()` (`HAL_TIM_IRQHandler(&htim1)`), matching the existing hand-added TIM2/FDCAN1 pattern in that file exactly. Confirmed against `startup_stm32g431xx.s` that this vector is a weak alias to `Default_Handler`, safely overridden by a strong definition.
- `Core/Src/main.c`: added `HAL_TIM_Base_Start_IT(&htim1)` (enables TIM1's update interrupt + starts its counter) and `HAL_ADCEx_InjectedStart(&hadc1)`/`(&hadc2)`, both called once at boot, independent of `MotorHAL_enablePWM()`/`disablePWM()` -- verified via direct read of `stm32g4xx_hal_tim.c` that `HAL_TIM_PWM_Stop()` (called by `MotorHAL_disablePWM()`, itself called unconditionally at the top of every `ModeStateMachine_setMode()`) unconditionally clears TIM1's CEN bit, so relying on the PWM-channel start/stop calls alone to keep the counter (and therefore TRGO/ADC-injected-sampling and the ISR) running would have made both stop every time the controller entered `MODE_DISABLED`/`MODE_IDLE`. A single separate `HAL_TIM_Base_Start_IT()` call, matching `reference/BHL_Recoil/powerstage.c`'s own `PowerStage_start()` (which likewise calls `HAL_TIM_Base_Start_IT()` once, separately from the per-channel `HAL_TIM_PWM_Start()` calls), avoids this.
**Confidence:** High that this is necessary and correctly wired (confirmed via direct reads of `stm32g4xx_hal_tim.c` and the startup file, not assumed) and that the build succeeds with it in place. Not bench-validated -- no oscilloscope/logic-analyzer confirmation that TIM1 actually free-runs and triggers ADC injected conversions as designed.
**Evidence tier:** Tier 1 for the `reference/BHL_Recoil/powerstage.c` `PowerStage_start()` pattern citation and the direct HAL-source reads; Tier 5 for this role's own integration.

### D-2026-09-10-11: `motor_hal.c`/`.h` edited -- encoder I2C decoupled from the 10kHz ISR path (real interface-fit problem, not a stylistic change)
**Role:** Motor Controls Engineer
**Context:** `motor_hal.h`'s original `MotorHAL_getFeedback()` doc comment stated it was "safe to call from wherever the Motor Controls Engineer's own control-loop tick lives (e.g. a TIM1 period-elapsed callback)." Its implementation called `AS5600_update()` (I2C) on every invocation. `as5600.h`'s own `AS5600_update()` doc comment already flagged this as unsafe ("NOT designed to be called from the 10kHz current-loop ISR... call from a slower position-loop-rate context"), which this role independently confirmed with real numbers: this board's `hi2c1.Init.Timing = 0x30D29DE4` (main.c) decodes to PRESC=3 (40MHz I2C kernel clock off 160MHz PCLK1), SCLH=0x9D/SCLL=0xE4 -> ~103kHz SCL (Standard Mode, not Fast Mode). `AS5600_update()`'s two back-to-back `HAL_I2C_Mem_Read()` calls (RAW_ANGLE 2 bytes, STATUS 1 byte), each with full START/address/repeated-start overhead, block for roughly 400-500us apiece -- ~800-900us total, i.e. 8-9x this board's entire 100us (10kHz) ISR budget, in a single call. Calling it from the TIM1 ISR (as the original design did) would not just miss a tick, it would stall the whole system -- including CAN, since TIM1 now runs at NVIC priority 2, higher than FDCAN1's priority 5 (D-2026-09-10-10) -- for the better part of a millisecond, every time it fired.
**Decision/action:** Per the task brief's explicit permission to edit `motor_hal.c`/`.h` "if the required interface signature genuinely doesn't fit," documenting exactly what changed and why:
- `MotorHAL_getFeedback()`'s signature and `MotorHAL_Feedback`'s fields are **UNCHANGED** from the original spec.
- `MotorHAL_getFeedback()` no longer calls `AS5600_update()` -- `theta_e` now uses whatever raw angle was last captured by a NEW function, `MotorHAL_pollEncoder()`, which performs the actual I2C read and must only ever be called from the main loop (never the ISR). Between polls, `theta_e` is a zero-order hold on the last successfully read sample.
- NEW function `MotorHAL_getMechanicalAngleRad()`: raw `[0, 2*pi)` mechanical angle (not pole-pair-scaled), needed by `position_controller.c`'s multi-turn unwrap (which cannot be recovered from `theta_e` once `pole_pairs > 1`, a many-to-one mapping) and reused by the calibration sequence (D-2026-09-10-12).
- `Core/Src/main.c`'s main loop now calls `MotorHAL_pollEncoder()` every iteration (alongside the pre-existing `MotorHAL_getFeedback(&s_feedback)` call, which is now fast/I2C-free).
**Cross-cutting finding, NOT fixed here (out of this role's mandate -- driver/peripheral layer):** the root cause is that `as5600.c` (Embedded Firmware Engineer's file) uses fully blocking/polling I2C with no DMA or interrupt-driven transfer. `reference/BHL_Recoil/encoder.h`'s own doc comment ("It initiates a position memory read request on the I2C. The subsequent updates can therefore stream the measured position with only I2C read frames") suggests BHL's own encoder driver uses a streaming/auto-increment read, consistent with `motor_controller.c`'s own profiling comment ("this block takes 1.4us to run... if issuing new I2C frame... else 1.1us") -- i.e. BHL's actual driver (never supplied to this repo, only its header) is architecturally different and much faster than this board's polling `as5600.c`. A DMA- or interrupt-driven I2C driver would remove the main-loop-vs-ISR split entirely; flagged here and in the final report as a good follow-up for the Embedded Firmware Engineer, not attempted.
**Confidence:** High on the I2C timing derivation (direct decode of this board's own real `Init.Timing` register value, not assumed) and on the fix being necessary. Not bench-validated (no oscilloscope confirmation of actual I2C bus timing).
**Evidence tier:** Tier 1 for the `as5600.h` pre-existing flag and the `hi2c1.Init.Timing` direct read; Tier 5 for this role's own fix and the `encoder.h` BHL-driver-architecture inference (flagged as an inference, not confirmed against BHL's actual `encoder.c`, never supplied to this repo).

### D-2026-09-10-12: Flux-angle/pole-pair calibration sequence implemented -- adapted from BHL's open-loop-ramp + forward/backward sweep, deliberately WITHOUT the per-LUT-entry cogging-compensation table
**Role:** Motor Controls Engineer
**Context:** Task brief item 6 -- design and implement the calibration sequence, and decide how it's invoked from `MODE_CALIBRATION`.
**Decision/action:** `reference/BHL_Recoil/motor_controller.c`'s `MotorController_runCalibrationSequence()` (lines ~380-508) was read in full and used as the structural template: (1) wait for bus voltage to indicate a pack is connected, (2) ramp an open-loop voltage vector at a fixed angle until a target phase current is reached, (3) sweep the applied angle through one or more full mechanical revolutions forward then backward (canceling static friction/hysteresis by averaging), recording the angular error between commanded and measured angle at each step, (4) average into a flux offset, (5) release the motor and persist the result. Implemented in `foc_controller.c`'s `runCalibrationSequence()`, adapted (not copied -- BHL's function body itself is real code this role chose to structurally follow per the standing rule, but every numeric constant was independently re-derived or replaced, listed below) with these deliberate changes:
- **Invocation, non-blocking trigger + main-loop service split (this role's own design, not from BHL):** `mode_state_machine.c`'s `ModeStateMachine_setMode()` can run in FDCAN ISR context (a host NMT frame requesting `MODE_CALIBRATION` dispatches synchronously from `HAL_FDCAN_RxFifo0Callback`, per `can_dispatch.h`'s documented "dispatch runs directly in the FDCAN ISR" contract, D-2026-09-07-18) -- calling a multi-second blocking routine there would stall CAN handling for the whole duration. `mode_state_machine.c`'s `MODE_CALIBRATION` case now calls a new, non-blocking `FocController_notifyCalibrationRequested()` (just sets a flag), and the actual blocking sequence runs later from `FocController_service()`, polled every iteration from `main.c`'s main loop (not an ISR) -- matching BHL's own architectural split between `MotorController_setMode()` (quick) and `MotorController_updateService()`/`runCalibrationSequence()` (the actual blocking work, main-loop-driven), just implemented as an explicit flag rather than BHL's implicit "check mode every main-loop iteration" pattern.
- **No cogging-compensation LUT:** BHL's routine also builds `encoder.flux_offset_table[128]`, a per-electrical-cycle moving-average table (`ENCODER_LUT_ENTRIES*pole_pairs` = up to 1792 stack-allocated floats, ~7-16KB, in BHL's own code) used elsewhere to compensate cogging-torque ripple. This implementation computes only a single scalar `flux_offset` -- basic correct commutation does not require the LUT, it is a refinement beyond that, and building it would need either a large static RAM allocation (this MCU has 32KB total) or the same large stack allocation BHL uses (a real stack-overflow risk on a smaller part than BHL's own target was necessarily sized for -- not independently confirmed BHL's target had headroom for it either). Flagged as a deliberate scope reduction, not an oversight; a good candidate for a future refinement pass with real bench data on whether cogging ripple is actually a problem for this motor/application.
- **Calibration target current: 1.5A** (this role's own conservative choice) instead of BHL's `MOTOR_CALIBRATION_CURRENT=5` (from `motor_profiles.h`) -- deliberately well under both `config_store.h`'s 5A current-limit placeholder and the low end of the ~10-15A continuous EXPERIMENTAL estimate (D-2026-09-07-04), since calibration only needs enough current to reliably align the rotor, not a motor-specific rated value, and this session has zero bench validation to justify pushing closer to either limit.
- **Bail-out ceiling: a fraction (0.5) of the actually-measured bus voltage**, not BHL's fixed `NOMINAL_BUS_VOLTAGE + 10V` absolute offset -- BHL's constant is tuned for their 12V-nominal system; a fixed +10V bail would be far too permissive on this board's confirmed 19.2-25.2V pack (D-2026-08-30-02/D-2026-09-07-08) and is not a portable literal. Self-scaling to whatever pack voltage is actually present at calibration time.
- **Bus-voltage pre-check is timeout-bounded (2s)**, unlike BHL's real infinite `while` loop -- explicitly NOT a redefinition of the still-open system-wide over/undervoltage threshold decision (D-2026-09-10-03), just a narrowly-scoped "is a pack plausibly connected" sanity gate for entering calibration, using a value (10V) well below the confirmed pack's 19.2V minimum and clearly distinguished in the code comments from that still-open decision.
- **Current-sense zero-offset calibration** (`MotorHAL_calibrateCurrentOffsets()`) is now called from inside this sequence (with the motor confirmed de-energized, per that function's documented precondition), rather than never being called anywhere -- `main.c`'s original comment already flagged this as needing to happen "as part of an explicit calibration sequence," not solved until now.
**Confidence:** Moderate-High that the structural adaptation is sound (BHL's real, working algorithm as the template). Low/Not Assessed on every specific numeric constant (target current, bail fraction, sweep step counts/delays) -- none are bench-validated, all are this role's own conservative first-cut choices.
**Evidence tier:** Tier 1 for the BHL structural citation (`motor_controller.c` lines ~380-508, direct read); Tier 5 for every numeric constant and the non-blocking-trigger architecture, both this role's own design.

### D-2026-09-10-13: STDRIVE101TR dead time -- ESCALATED, not fixed (genuine "no BHL/datasheet answer to adopt" case)
**Role:** Motor Controls Engineer
**Context:** Task brief item 4 flagged `main.c`'s `MX_TIM1_Init()` `sBreakDeadTimeConfig.DeadTime = 0` / `BreakState = TIM_BREAK_DISABLE` (Embedded Firmware Engineer, D-2026-09-10-05) as an unreviewed shoot-through risk, and asked this role to compute a correct DTG value from an STDRIVE101TR turn-on/turn-off propagation-timing spec if one exists anywhere in `docs/`, or escalate (same as the still-open bus over/undervoltage threshold, D-2026-09-10-03) if not.
**Search performed:** `Grep` across all of `docs/` (`decisions.md`, `firmware_design_kickoff.md`, `open_gaps.md`) for "propagation", "turn-on", "turn-off", "dead time"/"deadtime", "DTG", "t_don"/"t_doff" (case-insensitive). Only match: `open_gaps.md`'s own entry recording this exact gap as still open (citing D-2026-09-10-05), which itself contains no timing numbers -- confirming no STDRIVE101TR turn-on/turn-off propagation-delay spec has ever been extracted into this project's knowledge base. `reference/BHL_Recoil/main.c`'s own `DeadTime = 128` value (cited in the task brief as BHL's analogous setting) is tied to BHL's own gate driver part and TIM clock configuration, neither of which transfers to this board (different gate driver -- STDRIVE101TR vs. whatever BHL's reference board uses; this board's TIM1 clock is 160MHz per the already-decided clock config, D-2026-09-05-02, not necessarily BHL's).
**Decision:** Per this session's standing rule ("Only stop and escalate... when BHL has no answer either") and CLAUDE.md's explicit instruction ("do not invent threshold values or a response action" for the analogous open bus-voltage item) -- **NOT FIXED.** `main.c`'s `sBreakDeadTimeConfig` was NOT edited; `DeadTime` stays 0, `BreakState` stays `TIM_BREAK_DISABLE`. This is a genuine gap requiring either (a) the STDRIVE101TR datasheet's turn-on-propagation-delay/turn-off-propagation-delay figures (needed to compute a DTG value that guarantees the low-side and high-side complementary outputs on this specific gate driver never overlap), or (b) an Owner-supplied dead-time value directly, neither of which exists anywhere in this project's evidence trail today.
**Escalation, loud and explicit:** `motor_hal.h`'s pre-existing `MotorHAL_enablePWM()` doc comment (Embedded Firmware Engineer) already flags this prominently ("DO NOT energize the gate driver with this code until dead time has been reviewed and set"). This entry adds: `foc_controller.h`'s file header now repeats the same warning at the point where this role's code actually calls into that function chain (via `mode_state_machine.c`'s `MotorHAL_enablePWM()` calls on entry to `MODE_CALIBRATION` and the closed-loop/override mode group). **Bottom line for the final report: every FOC code path in this pass that would apply real PWM to the gate driver depends on `MotorHAL_enablePWM()`, which depends on TIM1's dead time being safe -- it is not, on real hardware, as configured today. This must be resolved (a real STDRIVE101TR datasheet timing figure, or an Owner-supplied value) before any bench power-up with the gate driver connected, not just before "full" testing.**
**Confidence:** Very High that no applicable datasheet value exists anywhere in this project's `docs/` today (direct, exhaustive grep, not inferred). Not Assessed on what the correct value should be -- genuinely undecided, same category as D-2026-09-10-03.
**Evidence tier:** Tier 1 (direct, exhaustive search across all of `docs/`, absence-of-evidence explicitly checked rather than assumed) for the "no value exists" finding.

### D-2026-09-11-01: STDRIVE101TR dead time -- de-escalated: real timing data exists, was just never opened (PDF datasheets, not markdown docs); computed recommendation supplied, still needs EFE implementation + bench verification

**Role:** Motor Controls Engineer (separate Cowork session; picked up this project's open dead-time gap independently, then found D-2026-09-10-13 already covering the identical question)

**Context:** D-2026-09-10-13's grep was scoped to this repo's own markdown files (`docs/*.md`) and correctly found nothing there. It did not open the two manufacturer datasheet PDFs already present in the project's design-library `design/incoming/` folder (`stdrive101.pdf` -- STDRIVE101, DS13472 Rev 2; `STL220N6F7.pdf` -- DS10089 Rev 6) -- a text-only grep across `.md` files cannot see into PDF content, so this was a tooling gap, not a research failure. Reading both PDFs directly (via PDF-page image rendering) surfaces real Tier-2 timing data.

**Mode confirmation (prerequisite fact):** This board wires TIM1's hardware complementary-PWM outputs (CH1/CH1N, CH2/CH2N, CH3/CH3N -- e.g. PC13=CH1N, PB1=CH3N per D-2026-09-04-02/D-2026-09-07-xx) directly to the STDRIVE101TR's 6 independent `INHx`/`INLx` input pins (`firmware_design_kickoff.md`'s explicit "6 independent input lines, not 3 hardware-complementary" framing). Per the STDRIVE101 datasheet's own pin description (Table 6, DT/MODE pin): this input pattern is only reachable when DT/MODE is shorted to ground, which selects **INHx/INLx mode and explicitly disables the driver's own internal dead-time generator**. (The alternative ENx/INx mode, with a resistor on DT/MODE, would have the driver generate dead time itself, 480ns-3200ns depending on the resistor value -- not this board's wiring.) Consequence: dead time **must** come from TIM1's own `BDTR.DTG` field, exactly the gap D-2026-09-10-05/-13 already identified -- this confirms rather than changes that framing.

**Timing data extracted (both datasheets, real Tier-2 evidence):**
- STDRIVE101TR, Table 5 "Electrical characteristics" (p.7-8): `t_on`/`t_off` (input-to-output propagation delay), footnoted "measured using INHx/INLx mode" (our mode, no extrapolation needed) -- Typ 40 ns / Max 70 ns at the datasheet's default test condition; separately, **Max 120 ns** at the low-supply/full-temperature corner (V_S=V_REG12=5.5 V, -40 to 125°C). `MT` (turn-on/turn-off delay matching, same channel): Max 20 ns. `MTCH` (matching between channels): Max 20 ns.
- STL220N6F7, Table 5 "Switching times" (p.3), test condition V_DD=30V, I_D=20A, R_G=4.7Ω, V_GS=10V: t_d(on)=41ns, t_r=45ns, t_d(off)=68ns, t_f=35ns -- **Typ only, no Min/Max given anywhere in this datasheet.**

**Calculation:** Minimum dead time to prevent shoot-through ≈ (worst-case total turn-off of the outgoing switch) − (fastest-case total turn-on of the incoming switch):
- Worst-case turn-off ≈ driver t_off max (120 ns, full-temp/low-V_S corner) + FET t_d(off)+t_f (68+35=103 ns, typ -- no max exists to use instead) = **223 ns**
- Fastest-case turn-on ≈ driver t_on typ (40 ns -- no min is published, so this is an optimistic stand-in) + FET t_d(on)+t_r (41+45=86 ns, typ) = **126 ns**
- Bare-minimum dead time ≈ 223 − 126 = **97 ns**, before any margin.

**Recommendation:** `BDTR.DeadTime = 32` (0x20), giving **200 ns** at this board's confirmed 160 MHz TIM1 clock (D-2026-09-05-02) assuming `CR1.CKD` is left at its reset value (no additional deadtime-generator clock division -- **this assumption needs Embedded Firmware Engineer confirmation**, since this role has not directly read `MX_TIM1_Init()`'s current `CR1` configuration): DTG stays in the generator's first range (`DTG[7:5]=0xx`, DT = DTG × t_DTS, t_DTS = 1/160 MHz = 6.25 ns/step), so `DeadTime=32` -> 32×6.25ns = 200.0 ns exactly. This is roughly 2x the bare-minimum 97 ns figure above, sized to absorb: (a) the STL220N6F7's switching times being Typ-only with no guaranteed worst case, (b) this board's actual gate-resistor value between STDRIVE101TR outputs and the MOSFET gates being unconfirmed in this project's `docs/` (the FET datasheet's 41/45/68/35 ns figures were measured at R_G=4.7Ω, which may not match; a larger board R_G would slow switching further and eat into this margin), and (c) the driver's own 20 ns MT/MTCH matching uncertainty. `DeadTime=48` (~300 ns) is a reasonable more-conservative alternative if the Owner/Embedded Firmware Engineer wants additional headroom against (a)/(b) above. **This value is a computed recommendation, not a bench-confirmed one** -- per this project's established convention (e.g. D-2026-09-10-10/-11's own framing), it needs an oscilloscope check across each half-bridge's GHS/GLS (or drain-source) nodes once boards exist, before being trusted at full bus voltage/current.

**Not resolved by this entry, left for others:** (1) Actually writing `DeadTime`/`CR1.CKD` into `MX_TIM1_Init()`'s `sBreakDeadTimeConfig` in `main.c` is peripheral/timer-configuration work -- Embedded Firmware Engineer's mandate, not this role's; this entry supplies the number and its derivation, not the code edit. (2) `BreakState = TIM_BREAK_DISABLE` (noted alongside `DeadTime=0` in D-2026-09-10-05) is a separate fault-philosophy question (whether an external break/fault input should hard-disable PWM) -- untouched here, consistent with both roles' charters ("does not change safety/fault philosophy without review"). (3) The board's actual gate-resistor value (needed to fully validate the R_G=4.7Ω test-condition match) was not found in this pass -- worth a quick schematic/BOM check.

**Confidence:** Moderate-High (roughly 70%) that 200 ns is a safe starting value given real, directly-read datasheet timing figures in the correct operating mode (INHx/INLx, confirmed by footnote) and a standard worst-case-minus-fastest-case derivation. Not High, because the FET side of the calculation rests on Typ-only figures (no datasheet-guaranteed max) and an unconfirmed board gate-resistor value -- both explicitly flagged above rather than glossed over. Bench oscilloscope verification is still required before this is trusted with the gate driver connected, same bar this project has applied to every other unverified timing figure to date.

**Evidence tier:** Tier 2 (manufacturer datasheets, `design/incoming/stdrive101.pdf` and `design/incoming/STL220N6F7.pdf`, read directly) for all timing figures and the INHx/INLx mode-disables-internal-deadtime fact; Tier 1 (direct source read) for the TIM1-clock/complementary-PWM-wiring facts cited from earlier decisions; Tier 5 (this role's own derivation and margin choice) for the 97 ns calculation and the 200 ns recommended value.

## D-FW-2026-09-11-01 — Pre-commit hook added for decisions.md ID format; firmware_design_kickoff.md re-copied from library

Cross-reference only — full write-up in the knowledge library's
`HumanoidSkillLibrary/04_projects/Custom_Motor_Controller/decisions.md`, D-KB-2026-09-11-04. This
is the first entry in this file filed under the `D-FW-YYYY-MM-DD-NN` convention from
`HumanoidSkillLibrary/02_standards/knowledge_sync.md` — existing entries above (including this
file's own `D-2026-09-11-01`) are not renumbered, per that same doc.

Summary: `hooks/pre-commit` + `hooks/README.md` added to this repo, enforcing this ID format on
newly-added `docs/decisions.md` entries (existing history never flagged). Not active until
`git config core.hooksPath hooks` is run once per clone — not yet run as of this entry. `docs/
firmware_design_kickoff.md` also re-copied from the library's current version (was stale since
2026-09-03, missing the 2026-09-07/09-10 PWM-resolution notes).

**Confidence:** Very High — mechanical, directly verifiable by reading the added files.

**Evidence tier:** Tier 1 (direct file write, this repo, this session).

## D-FW-2026-09-11-02 — Code-review finding #2/5 fixed: `runCalibrationSequence()` now re-checks mode mid-sweep and refuses to persist a mode-change-aborted result

**Role:** Motor Controls Engineer (separate Cowork session; task brief: fix the 5 findings logged
in `docs/open_gaps.md`'s "NEW (2026-09-11): Code review pass..." entry, one at a time, building
between each).

**Context:** `foc_controller.c`'s `runCalibrationSequence()` never polled
`ModeStateMachine_getMode()` during its multi-second blocking bus-wait/voltage-ramp/angle-sweep
sequence, so a host-issued mode change mid-calibration (e.g. an NMT frame to `MODE_IDLE`, handled
directly in the FDCAN ISR per `can_dispatch.h`'s dispatch-in-ISR contract, or a TIM2 watchdog
timeout forcing `MODE_DAMPING`) would disable PWM out from under the still-running sweep, but the
sweep kept computing against a now-coasting/uncontrolled rotor and unconditionally called
`ConfigStore_save()` at the end, persisting a garbage `flux_offset`/`pole_pairs` to flash with no
error flagged.

**Fix (`Core/Src/foc_controller.c`):** added a `calibrationAborted()` helper (`ModeStateMachine_
getMode() != MODE_CALIBRATION`), polled at the top of every blocking-loop iteration in the
sequence (the bus-wait loop, the voltage-ramp loop, and both the forward and backward angle-sweep
loops). On abort: the motor is still released (`MotorHAL_setPhaseDuty(0.5,0.5,0.5)`) and
`pole_pairs` restored (both already ran unconditionally before this fix, for the `cal_failed`
path), the pre-calibration `flux_offset` is restored, and the function returns WITHOUT calling
`ConfigStore_save()` and WITHOUT calling `ModeStateMachine_setMode()`/`setErrorBits()` — the
reasoning for the latter: whoever changed the mode away from `MODE_CALIBRATION` already owns that
transition, and stomping it with our own `MODE_IDLE`/error-bit write would fight a decision this
role doesn't have context for (e.g. a watchdog-triggered `MODE_DAMPING` should stay `MODE_DAMPING`,
not get silently overwritten to `MODE_IDLE`).

**BHL precedent check:** none applicable/needed. This is pure local logic-correctness (a
missing re-entrancy/abort check in this board's own calibration-sequence control flow), not a
ported routine or a value requiring datasheet evidence.

**Verified:** `cmake --preset Debug && cmake --build --preset Debug` succeeds cleanly (zero
warnings) after this fix, in isolation, before the next finding was touched.

**Confidence:** High — this is a deterministic control-flow fix (loop-guard placement), not a
tuned/uncertain numeric value.

**Evidence tier:** Tier 5 (this role's own code, reviewed against the finding's own stated failure
mode in `docs/open_gaps.md`).

## D-FW-2026-09-11-03 — Code-review finding #3/5 fixed: decimated position/velocity loop now uses real elapsed time between encoder samples, not a fixed nominal dt

**Role:** Motor Controls Engineer (same session as D-FW-2026-09-11-02).

**Context:** `foc_controller.c`'s decimated position/velocity cascade divided the position delta
by a fixed nominal `dt = FOC_POSITION_LOOP_DECIM * FOC_DT_S` (500us), but `MotorHAL_pollEncoder()`
(the only thing that actually refreshes the mechanical-angle sample, per D-2026-09-10-11) only
runs at the main loop's real rate, ~1-1.1kHz per `foc_controller.h`'s own documented caveat, not
the 2kHz this decimation constant nominally labels. Dividing by the wrong fixed dt produced
near-zero velocity readings when a sample was stale (position delta ~0 that tick even though the
motor was moving) and ~2x-too-high readings when a fresh sample landed late (a full ~1ms of real
motion divided by only a 500us assumed window).

**Fix (`Core/Inc/motor_hal.h`, `Core/Src/motor_hal.c`, `Core/Src/foc_controller.c`):** added
`MotorHAL_getEncoderSampleTimestampMs()` — a new `motor_hal` getter returning the `HAL_GetTick()`
value captured immediately after each `MotorHAL_pollEncoder()` call completes, i.e. exactly when
the mechanical-angle sample it exposes was actually captured. `foc_controller.c`'s decimated loop
now computes `dt` as the real millisecond delta between the current sample's timestamp and the
timestamp of the sample last used to compute a velocity estimate (`s_position_loop_prev_sample_
tick_ms`, a new static), converts to seconds, and passes that real `dt` into
`PositionController_update()` instead of the fixed nominal value. If no new sample has arrived
since the last decimated tick, `dt` comes out to 0 and `PositionController_update()`'s own
pre-existing `dt_s > 1e-6f` guard holds the last velocity estimate rather than computing a
spurious near-zero one; when a fresh sample does land, `dt` correctly reflects however long it
actually took to arrive. A one-shot `s_position_loop_time_initialized` guard avoids a bogus
first-call `dt` computed against the zero-initialized timestamp state at boot. Millisecond (not
microsecond) resolution was a deliberate choice — consistent with this codebase's existing
`HAL_GetTick()`/`HAL_Delay()` usage for main-loop-rate timing elsewhere (e.g. the calibration
sequence), and sufficient given the ~1ms real sample interval this loop actually runs at.

**BHL precedent check:** none applicable. BHL's own reference architecture does not have this
board's specific main-loop-polled-I2C-encoder-underneath-a-10kHz-ISR split (that split itself is
this board's own design, from D-2026-09-10-11, necessitated by this board's actual I2C1 timing) —
there is no equivalent BHL mechanism to check for a timestamp-based dt pattern. Pure local
logic-correctness fix.

**Verified:** `cmake --preset Debug && cmake --build --preset Debug` succeeds cleanly (zero
warnings) after this fix, in isolation.

**Confidence:** High on the fix's correctness relative to the stated failure mode (deterministic,
directly traceable data flow). Not bench-validated — same caveat as every other timing-sensitive
piece of this codebase to date; a real oscilloscope/logic-analyzer check of actual encoder-sample
cadence and resulting velocity-estimate quality is still recommended once hardware exists.

**Evidence tier:** Tier 5 (this role's own code and derivation).

## D-FW-2026-09-11-04 — Code-review finding #4/5 fixed: anti-windup gate now checks output-saturation direction, not integrator sign, in both `current_controller.c` and `position_controller.c`

**Role:** Motor Controls Engineer (same session).

**Context:** Both `CurrentController_update()` (`current_controller.c`) and the velocity-PI branch
of `PositionController_update()` (`position_controller.c`, a duplicated instance of the same
pattern) gated clamped-integrator anti-windup on `(error * integrator) <= 0`, i.e. comparing the
new error's sign against the INTEGRATOR'S OWN stored sign, rather than against the actual
saturation direction of the unclamped output. This can fail to halt integration in exactly the
case clamped-integration anti-windup exists to catch: proportional term dominating (a large
error driving a large unclamped output), integrator small and opposite-signed, output already
saturated — that combination passes the old `error*integrator <= 0` check (the product is
negative) and keeps integrating even though the output is saturated and the error is pushing
further into that same saturated direction.

**Fix:**
- `current_controller.c`'s `CurrentController_update()`: the gate is now
  `saturated && (error_q * v_q_unclamped > 0.f)` (and the `_d` analogue) — comparing the error
  against `v_q_unclamped`/`v_d_unclamped` (the actual unclamped, potentially-saturated output)
  instead of `cc->i_q_integrator`/`cc->i_d_integrator`. Applied per-axis, consistent with the
  existing vector-clamp structure of this function.
- `position_controller.c`'s `PositionController_update()` velocity-PI branch: identical fix,
  `saturated && (velocity_error * torque_unclamped > 0.f)` replacing `(velocity_error *
  pc->velocity_integrator) <= 0.f`, against the same `torque_unclamped` value already computed
  just above it for the saturation check.

**BHL precedent check:** none applicable/needed — per this role's own header comments in both
files, the PI math/anti-windup scheme in both modules is this role's own design (BHL's
`current_controller.c`/`position_controller.c` bodies were never supplied to this repo, only
headers), so there is no reference implementation to check against. Pure local logic-correctness
fix, same category flagged as likely in the task brief.

**Verified:** `cmake --preset Debug && cmake --build --preset Debug` succeeds cleanly (zero
warnings) after this fix, in isolation.

**Confidence:** High on the logic correctness of the fix relative to the stated failure mode.
Not bench-validated — this changes closed-loop dynamic behavior under saturation, which (like the
underlying PI gains themselves, per current_controller.c's/position_controller.c's own header
comments) has zero bench data behind it yet; worth a deliberate saturated-step-response check once
hardware exists, not just a "does it compile" check.

**Evidence tier:** Tier 5 (this role's own code).

## D-FW-2026-09-11-05 — Code-review finding #5/5 fixed: voltage-override debug modes now clamp to the same v_bus/sqrt(3) magnitude ceiling as the closed-loop current controller

**Role:** Motor Controls Engineer (same session).

**Context:** `foc_controller.c`'s `MODE_VQD_OVERRIDE`, `MODE_VALPHABETA_OVERRIDE`, and
`MODE_VABC_OVERRIDE` apply host-settable voltage targets (via `FocController_setVoltageOverrideQD
()`/`...AlphaBeta()`/`...ABC()`) with no magnitude clamp before reaching `FOC_invParkTransform`/
`FOC_invClarkSVPWM`/`applyPhaseVoltages()`, unlike `current_controller.c`'s closed-loop path,
which clamps its PI output vector to `v_bus * FOC_ONE_OVER_SQRT3_F` (the linear,
non-overmodulated SVPWM voltage-magnitude ceiling) before the same voltage-synthesis stage. An
out-of-range host-supplied override target would silently distort the output waveform only after
`applyPhaseVoltages()`'s final per-phase duty clamp (`[0.02, 0.98]`) — a much less predictable
failure mode than a clean voltage-vector-magnitude clamp applied up front.

**Fix (`Core/Src/foc_controller.c`):** added a shared `clampVoltageVector2()` helper (vector
magnitude clamp to a caller-supplied limit, identical math to the scaling already done in
`current_controller.c`'s final vector clamp). Applied per mode:
- `MODE_VQD_OVERRIDE`: `(v_q, v_d)` clamped to `v_bus/sqrt(3)` before `FOC_invParkTransform`.
- `MODE_VALPHABETA_OVERRIDE`: `(v_alpha, v_beta)` clamped to the same limit before
  `FOC_invClarkSVPWM`.
- `MODE_VABC_OVERRIDE`: no inv-Park/inv-Clark stage exists in this mode (targets are already
  phase voltages), so each of `v_a`/`v_b`/`v_c` is independently clamped to `+-v_bus/sqrt(3)`
  immediately before `applyPhaseVoltages()` — the analogous "just before the voltage-synthesis
  hand-off" location for a mode with no alpha-beta/dq stage to clamp at.

**BHL precedent check:** none applicable/needed — pure local logic-correctness fix (a missing
clamp on this board's own debug-mode voltage targets), not a ported value or BHL-specific
constant. The `v_bus/sqrt(3)` figure itself is not new here; it is the same value
`current_controller.c` already derives and cites (linear SVPWM ceiling), reused for consistency,
not re-derived.

**Verified:** `cmake --preset Debug && cmake --build --preset Debug` succeeds cleanly (zero
warnings) after this fix, in isolation.

**Confidence:** High — deterministic vector-clamp math, same technique already used elsewhere in
this codebase.

**Evidence tier:** Tier 5 (this role's own code).

## D-FW-2026-09-11-06 — Code-review finding #1/5 fixed: `BDTR.DeadTime = 32` (~200ns) now written into `main.c`'s `MX_TIM1_Init()`; CKD assumption independently read from this same file but still flagged for a second, independent Embedded Firmware Engineer confirmation

**Role:** Motor Controls Engineer (same session; picking up the computed-but-unapplied
recommendation from D-2026-09-11-01, per this session's task brief item 5).

**Context:** D-2026-09-11-01 (this file, same date) computed `BDTR.DeadTime = 32` (0x20, ~200ns
at this board's confirmed 160MHz TIM1 clock) as a Moderate-High-confidence (~70%), NOT
bench-validated recommendation, explicitly leaving the actual `main.c` code edit "for others"
(peripheral/timer-configuration work) and flagging that its derivation's `CR1.CKD`-at-reset-value
assumption needed Embedded Firmware Engineer confirmation, since that entry's author had not
directly read `MX_TIM1_Init()`'s current `CR1` configuration. Finding #1 of the 2026-09-11
code-review entry (`docs/open_gaps.md`) restates this as still-live: "every FOC code path that
would apply real PWM depends on `MotorHAL_enablePWM()`, which depends on TIM1's dead time being
safe — it is not, as configured today."

**Action taken:** `Core/Src/main.c`'s `MX_TIM1_Init()`, `sBreakDeadTimeConfig.DeadTime` changed
from `0` to `32`. `BreakState` left at `TIM_BREAK_DISABLE`, untouched, per the task brief and
D-2026-09-11-01's own framing (separate, still-open fault-philosophy question, not this fix's
scope).

**On the CKD assumption:** this role read `MX_TIM1_Init()` directly as part of making this edit
and confirmed `htim1.Init.ClockDivision = TIM_CLOCKDIVISION_DIV1` (line ~726 as of this edit) —
`TIM_CLOCKDIVISION_DIV1` is the register's reset value (`CR1.CKD = 00`, no deadtime-generator
clock division), i.e. exactly the assumption D-2026-09-11-01's 200ns derivation depends on. This
is a real, directly-read confirmation, not a guess. **However, per this session's task brief,
this is NOT being treated as a fully closed item on that basis alone** — the task brief's
instruction was to flag this for actual Embedded Firmware Engineer confirmation regardless of
whether this role could independently verify it by reading the same file, since `MX_TIM1_Init()`
is Embedded-Firmware-Engineer-owned peripheral/timer configuration and a second, independent
review of the same assumption (ideally alongside an actual oscilloscope dead-time measurement,
not just a register-value read) is the more defensible bar for a shoot-through-risk-relevant
setting than a single role's own self-check. See `docs/open_gaps.md`'s resolution note on this
finding for the explicit "still needs EFE confirmation" flag.

**Not resolved by this entry:** the 200ns figure itself remains a computed, NOT bench-validated
recommendation (D-2026-09-11-01's own confidence figure, ~70%, unchanged by this edit) — an
oscilloscope check across each half-bridge's GHS/GLS nodes is still required before this is
trusted with the gate driver connected at real bus voltage/current. `BreakState =
TIM_BREAK_DISABLE` remains untouched, unresolved fault-philosophy question.

**Verified:** `cmake --preset Debug && cmake --build --preset Debug` succeeds cleanly (zero
warnings) after this fix.

**Confidence:** Moderate-High (~70%, unchanged from D-2026-09-11-01) on the 200ns value itself.
Very High that `CR1.CKD` is at its reset value in the code as it stands today (directly read, not
inferred) — but see above for why this role is still flagging EFE confirmation as outstanding
rather than treating that as equivalent to a second reviewer's sign-off.

**Evidence tier:** Tier 1 (direct read of `main.c`'s own `htim1.Init.ClockDivision` value, this
edit) for the CKD state as of this commit; Tier 2 (carried forward from D-2026-09-11-01, unchanged)
for the 200ns timing derivation itself.

## D-FW-2026-09-11-07 — `/code-review medium` follow-up pass on the just-committed fix set: 2 findings fixed (encoder-timestamp-on-failure regression; duplicated vector-clamp math)

**Role:** motor-controls-engineer (same session), acting on a `/code-review medium` pass run
against the working tree immediately after the D-FW-2026-09-11-02 through -06 commit landed.

**Finding 1 — `motor_hal.c`'s `MotorHAL_pollEncoder()` stamped `s_encoder_sample_tick_ms`
unconditionally, even when `AS5600_update()` fails.** This was a regression introduced by
D-FW-2026-09-11-03's own real-dt fix: `as5600.c`'s `AS5600_update()` returns `HAL_StatusTypeDef`
and leaves `dev->raw_angle` unchanged on a failed I2C transaction (confirmed by direct read,
`as5600.c` lines ~29-32), but the caller discarded that return value and stamped the timestamp
regardless. A run of failed I2C polls (e.g. a transient I2C1 bus glitch) followed by one success
would make `foc_controller.c`'s decimated position/velocity loop compute `dt` against a much
shorter interval than the real elapsed time since the angle last actually changed, producing an
artificial velocity spike into `PositionController`'s velocity-PI loop and then the torque
command — i.e. this defeated the correctness the -03 fix was meant to add, under exactly the
"encoder read fails" condition -03's own dt-tracking design didn't account for.

**Action taken:** `MotorHAL_pollEncoder()` now only writes `s_encoder_sample_tick_ms` when
`AS5600_update()` returns `HAL_OK`; a failed poll leaves the timestamp (and thus dt on the next
real sample) untouched, which `PositionController_update()`'s existing `dt_s > 1e-6f` guard
already handles safely as "no new sample yet, hold last estimate" when it causes `dt` to read 0.

**Finding 2 — duplicated vector-magnitude clamp math.** `current_controller.c`'s final P+I output
clamp (`CurrentController_update()`) and `foc_controller.c`'s new voltage-override clamp
(`clampVoltageVector2()`, added by D-FW-2026-09-11-05) independently implemented the identical
`mag = sqrt(x^2+y^2); if (mag > limit) scale...` logic. Factored into one shared inline helper,
`FOC_clampVectorMagnitude()`, added to `foc_math.h` (both files already include it); both call
sites now call the shared function instead of maintaining separate copies. Pure maintainability
fix, not a behavior change — the math is unchanged, only its location.

**BHL precedent:** neither finding needed a BHL check — finding 1 is an I2C-error-handling
correctness bug in this board's own driver layer (`as5600.c`/`motor_hal.c` are not ported from
BHL), and finding 2 is a pure local refactor of this role's own previously-added code.

**Verified:** `cmake --build --preset Debug` succeeds cleanly (zero warnings) after both fixes
applied together (incremental rebuild of the 5 affected translation units).

**Confidence:** Very High on finding 1 (directly read `as5600.c`'s early-return-on-error behavior
and `motor_hal.c`'s prior unconditional timestamp write before fixing). Very High on finding 2
(direct byte-for-byte comparison of the two previously-duplicated code blocks).

## D-FW-2026-09-11-08 — `/code-review high` follow-up pass on D-FW-2026-09-11-07: 2 more findings fixed (partial-failure gap in `AS5600_update()`'s return contract; third missed vector-clamp duplicate)

**Role:** motor-controls-engineer (same session), acting on a `/code-review high` pass run
immediately after D-FW-2026-09-11-07 landed.

**Finding 1 — `AS5600_update()`'s return value didn't distinguish "angle not refreshed" from
"angle refreshed but STATUS read also failed."** `as5600.c`'s `AS5600_update()` does two
back-to-back I2C reads (RAW_ANGLE, then STATUS). `dev->raw_angle` is written as soon as the first
read succeeds (line ~33, before the second read even starts), but the prior version of this
function returned non-`HAL_OK` if *either* read failed — including a STATUS-read-only failure,
after `raw_angle` had already been successfully refreshed. `motor_hal.c`'s `MotorHAL_pollEncoder()`
(the caller this fix's own D-FW-2026-09-11-07 entry, finding 1, just added) gates its sample
timestamp write on that return value, so a STATUS-read failure on an otherwise-successful poll
would skip the timestamp even though the angle genuinely was fresh — silently reintroducing the
same class of dt-corruption bug -07 finding 1 had just fixed, via the second I2C transaction
instead of no transaction at all.

**Action taken:** Fixed at the source rather than working around it in the caller. `as5600.c`'s
`AS5600_update()` now returns `HAL_OK` whenever the RAW_ANGLE read succeeds, regardless of whether
the follow-on STATUS read also succeeds (a STATUS-read failure still sets `dev->fault = 1` and
leaves `dev->status` stale, but no longer flips the overall return value). `as5600.h`'s doc comment
on `AS5600_update()` now states this contract explicitly: HAL_OK means "the angle was refreshed
this call," not "every I2C transaction in this call succeeded" — a caller that also needs
fault/MD freshness must check `dev->fault` directly rather than inferring it from the return
value. `motor_hal.c`'s `MotorHAL_pollEncoder()` gating logic itself was already correct (added by
-07) and needed no code change, only an updated comment reflecting the corrected upstream
contract.

**Finding 2 — a third, previously-missed copy of the vector-magnitude clamp math.**
`current_controller.c`'s `CurrentController_update()` clamps `(i_q_target, i_d_target)` to
`i_limit` (lines ~78-83 as of D-FW-2026-09-11-07) using the same hand-rolled
`sqrtf`+scale-if-over-limit pattern that D-FW-2026-09-11-07's dedup was specifically meant to
eliminate — that entry only found and fixed two of the three duplicates (the final P+I output
clamp in the same file, and `foc_controller.c`'s voltage-override clamp). Fixed by switching this
third site to the same shared `FOC_clampVectorMagnitude()` helper (`foc_math.h`) the other two now
use.

**BHL precedent:** neither finding needed a BHL check — both are this board's own driver
(`as5600.c`)/math-layer (`current_controller.c`) code, not ported.

**Verified:** `cmake --build --preset Debug` succeeds cleanly (zero warnings) after both fixes.

**Confidence:** Very High on both — finding 1 confirmed by direct read of `as5600.c`'s read-order
and `dev->raw_angle` write point; finding 2 confirmed by direct byte-for-byte comparison against
the two already-deduped copies.

## D-FW-2026-09-11-09 — `/code-review xhigh` follow-up pass on D-FW-2026-09-11-08: `ERROR_ENCODER_FAULT` wired (passive report only); duplicated fix-rationale comments trimmed; stale open_gaps.md sentence corrected

**Role:** motor-controls-engineer (same session), acting on a `/code-review xhigh` pass run
immediately after D-FW-2026-09-11-08 landed (commit `e14137d`).

**Finding 1 — `dev->fault`/`AS5600_isMagnetDetected()` were never read anywhere in the firmware,
despite D-FW-2026-09-11-08's own new doc contract in `as5600.h` explicitly telling callers "a
caller that also needs fault/MD freshness must check `dev->fault` separately."** That safety
fallback the contract describes didn't actually exist: an encoder losing magnet lock, or every
STATUS I2C transaction failing, would set `dev->fault = 1` exactly as designed, but with nothing
in `main.c`/`mode_state_machine.c`/`can_dispatch.c`/`motor_hal.c` ever reading it, the motor would
keep commutating on a feed the driver itself had flagged faulty with zero CAN fault frame, mode
transition, or safe-stop ever triggered.

**Action taken:** Found `mode_state_machine.h` already defines `ERROR_ENCODER_FAULT` (0x2000) and
`ERROR_I2C_FAULT` (0x1000) bits that were themselves dead — defined, never set anywhere — strongly
suggesting the original design intent already anticipated wiring this up. `MotorHAL_pollEncoder()`
(`motor_hal.c`) now calls `ModeStateMachine_setErrorBits(ERROR_ENCODER_FAULT)` whenever
`s_encoder.fault` is set after a poll. **Deliberately report-only** — matches the
already-adopted passive-fault-reporting convention (D-2026-09-10-02: active fault reporting stays
passive) and does NOT force a mode change, disable PWM, or otherwise invent a response action.
What (if anything) should automatically happen on an encoder fault is a fault-philosophy decision
in the same category as the still-open bus over/undervoltage response question
(`docs/open_gaps.md`'s "OPEN (2026-09-10): Item 4 sub-decision 2") — genuinely not decided here,
consistent with CLAUDE.md's standing instruction to flag rather than assume a fault-handling
default. `ERROR_I2C_FAULT` (a separate, more granular bit) was left unwired — `dev->fault` doesn't
distinguish "I2C transaction failed" from "I2C succeeded but MD bit clear," so mapping both onto
the one already-passively-reported `ERROR_ENCODER_FAULT` bit was the minimal, non-inventive fix;
splitting them out to also set `ERROR_I2C_FAULT` on the I2C-failure subset specifically would be a
reasonable future refinement but is a separate, non-blocking decision, not made here.

**Finding 2 — near-duplicate multi-paragraph restatement of the same AS5600_update() fix
rationale across `as5600.h`, `as5600.c`, and `motor_hal.c`.** Trimmed the `as5600.c` inline
comment and the `motor_hal.c` inline comment down to a one-line pointer at `as5600.h`'s doc
comment (kept as the one authoritative statement of the HAL_OK contract, being the header/natural
single source of truth for a function's contract) instead of each restating the full rationale.
`docs/decisions.md`/`docs/open_gaps.md`'s own restatements were deliberately NOT touched or
shortened — this project's append-only decision-log convention (used throughout this file) means
each entry is meant to be a self-contained historical record, not a live doc subject to
single-sourcing; that duplication is by design, not the code-comment duplication finding #2 was
actually describing.

**Finding 3 — `docs/open_gaps.md`'s newly-added entry said "Left uncommitted... Owner to decide
whether/when to commit," which became false the instant `git commit` landed it in the same
commit.** Not editable in place (append-only convention) — see `docs/open_gaps.md`'s own
correction note added directly after that sentence for the fix, rather than duplicating it here.

**BHL precedent:** none needed/checked — `ERROR_ENCODER_FAULT` is this repo's own
already-defined-but-unused enum value (not a BHL import), and the other two findings are pure
local documentation cleanup.

**Verified:** `cmake --build --preset Debug` succeeds cleanly (zero warnings) after the
`motor_hal.c`/`as5600.c` code changes.

**Confidence:** Very High — `dev->fault`/`AS5600_isMagnetDetected()` non-use confirmed by grepping
the entire `Core/` tree; `ERROR_ENCODER_FAULT`/`ERROR_I2C_FAULT` dead-definition confirmed the same
way.

## D-FW-2026-09-11-10 — `/code-review xhigh` (Phase-3 multi-agent sweep) follow-up on D-FW-2026-09-11-09: 2 of 15 findings fixed (both independently confirmed critical); 13 deferred to open_gaps.md for triage

**Role:** motor-controls-engineer (same session), acting on a `/code-review xhigh` pass (a
multi-phase, multi-agent sweep) run immediately after D-FW-2026-09-11-09 landed. This pass
returned 15 findings, a much larger batch than the prior medium/high/xhigh follow-ups. Given the
severity and scope, the two most severe findings were independently verified against the actual
source (not just taken on the review's word) before fixing; the Owner was then asked how to scope
the remaining 13, and chose "fix the 2 confirmed-critical ones now, defer the rest to
`docs/open_gaps.md` for separate triage" rather than working through all 15 in this pass.

**Finding A (fixed) — `config_store.c`'s `applyDefaults()` still set `cfg->pole_pairs = 1U`,
contradicting `docs/decisions.md` D-2026-09-10-09's own explicit claim that this exact field had
already been changed to 14 alongside `motor_hal.c`'s `s_pole_pairs` default.** Independently
confirmed by direct read: `config_store.c` line 24 (pre-fix) genuinely still read `1U`, and
D-2026-09-10-09's own text says "Changed the default to 14 in both `Core/Src/motor_hal.c`
(`s_pole_pairs`) and `Core/Src/config_store.c` (`applyDefaults()`'s `cfg->pole_pairs`)" -- the
`config_store.c` half of that claimed action was never actually applied (`git log`/diff history
shows no such edit ever landed in this file). **Real consequence:** on any boot with
blank/unformatted flash (this board's actual current state, no hardware yet), `main.c` runs
`MotorHAL_init()` first, then `ConfigStore_init()` second (confirmed by direct read, `main.c` lines
175/177, and its own ordering comment: "MotorHAL before ModeStateMachine..., ConfigStore after
both (it applies loaded/default values into them)") -- so `ConfigStore_init()`'s `applyToSubsystems()` unconditionally
calls `MotorHAL_setPolePairs(cfg->pole_pairs)`, overwriting `motor_hal.c`'s correct compile-time
default of 14 with the stale 1 -- breaking `theta_e`'s pole-pair scaling for the entire session, and
(via `runCalibrationSequence()` reading the now-corrupted value through `MotorHAL_getPolePairs()`)
persisting the wrong value back to flash on any subsequent calibration, making the error permanent.

**Action taken:** `config_store.c`'s `applyDefaults()` now sets `cfg->pole_pairs = 14U`, matching
`motor_hal.c` and actually fulfilling D-2026-09-10-09's own already-recorded decision (this fix
does not re-litigate that decision -- 14 remains the same sourced-but-UNCONFIRMED
`MOTORPROFILE_MAD_M6C12_150KV` value from `reference/BHL_Recoil/motor_profiles.h`, per
D-2026-09-07-04, unchanged).

**Finding B (fixed) — the 10kHz control loop (and ADC-injected current-sense sampling) can
permanently stop while the device sits in `MODE_IDLE`, its normal resting state.** Independently
traced through the actual HAL source (`Drivers/STM32G4xx_HAL_Driver/Src/stm32g4xx_hal_tim.c`) rather
than taken on the review's word: `HAL_TIM_PWM_Stop()` calls `stm32g4xx_hal_tim.h`'s
`__HAL_TIM_DISABLE()` macro, which clears `CR1.CEN` (stops the counter) once every CCx/CCxN channel
on the instance is already disabled -- true by the time `MotorHAL_disablePWM()`'s 6th and final
`HAL_TIM_PWM_Stop()`/`HAL_TIMEx_PWMN_Stop()` call runs (it always stops all 6: CH1/1N, CH2/2N,
CH3/3N). `ModeStateMachine_setMode()` calls `MotorHAL_disablePWM()` unconditionally at the top of
every mode transition, but `MODE_IDLE`/`MODE_DISABLED`/`MODE_DEBUG`'s switch cases never call
`MotorHAL_enablePWM()` afterward to restart the counter. D-2026-09-10-10 (this file, 2026-09-10)
already anticipated needing the counter to survive PWM start/stop cycling and added a one-time
`HAL_TIM_Base_Start_IT(&htim1)` call at boot specifically to address it -- but that fix's reasoning
does not actually hold: a `HAL_TIM_PWM_Stop()` call made AFTER boot still clears CEN via the
mechanism above regardless of how/when the counter was originally started, so the boot-time-only
fix does not prevent this. **Real consequence:** the very first transition into `MODE_IDLE` (e.g.
`runCalibrationSequence()`'s own final `ModeStateMachine_setMode(MODE_IDLE)` call,
`foc_controller.c`) permanently halts TIM1's counter -- and with it, TRGO-triggered ADC injected
current-sense conversions and the update interrupt that ticks `FocController_tick()` -- until the
device happens to re-enter `MODE_CALIBRATION` or a closed-loop mode. All CAN-exposed telemetry
(current/torque/velocity/position measured) freezes at stale values indefinitely while idle, a
state a host polling telemetry (a common monitoring pattern) would have no reason to expect.

**Action taken:** `MotorHAL_disablePWM()` now calls `__HAL_TIM_ENABLE(s_htim1)` (the raw
`CR1|=CEN` macro) immediately after its existing 6 `HAL_TIM_PWM_Stop()`/`HAL_TIMEx_PWMN_Stop()`
calls, forcing the counter back on regardless of what those calls did to it. Verified this is safe:
by the time all 6 Stop calls complete, `BDTR.MOE` (Main Output Enable) has already been cleared by
the same mechanism (`__HAL_TIM_MOE_DISABLE()`'s own "only once every channel is disabled" guard is
satisfied by the same 6th call) -- so the physical gate-driver outputs stay forced off regardless
of the counter running; re-enabling CEN only keeps the ISR/ADC-sync alive, it does not re-energize
anything. `MotorHAL_enablePWM()` was NOT changed -- it already correctly re-enables channels/MOE/CEN
via `HAL_TIM_PWM_Start()`/`HAL_TIMEx_PWMN_Start()`, unaffected by this fix.

**Deferred (13 findings, NOT fixed this pass):** recorded verbatim (unverified beyond the review's
own report) in `docs/open_gaps.md`'s new entry for this pass, for separate Owner/engineer triage --
ranging from a real interrupt-priority race (watchdog ISR vs. TIM1 ISR acting on a stale mode
during a transition), an ADC re-entrancy hazard (`BusVoltage_read()` called from both main-loop and
ISR context on the same `hadc1` handle), a `MODE_VABC_OVERRIDE` clamp gap (per-phase clamping
doesn't bound the combined vector magnitude the way the other override modes do), several
lower-severity documentation-staleness/robustness items, to a pre-commit hook regex bug
(`^\+## D-` only matches H2 `##` headers, silently missing H3 `###` decisions.md entries like this
very file's own D-2026-09-07-22 through D-2026-09-11-01 range). None of these were independently
re-verified by this role beyond the two fixed above -- treat as reported-but-unconfirmed until
triaged.

**BHL precedent:** neither fix needed a BHL check -- finding A restates an already-recorded local
decision (D-2026-09-10-09) that was never actually applied; finding B is a pure HAL-mechanics
correctness fix specific to this board's own TIM1 wiring, not ported code.

**Verified:** `cmake --build --preset Debug` succeeds cleanly (zero warnings) after both fixes.

**Confidence:** Very High on both -- finding A confirmed by direct read of `config_store.c` before
the fix and direct comparison against D-2026-09-10-09's own text; finding B confirmed by direct
read of `__HAL_TIM_DISABLE()`/`__HAL_TIM_MOE_DISABLE()`'s actual macro definitions in
`stm32g4xx_hal_tim.h`, not assumed from the review's description alone.

## D-FW-2026-09-11-11 — Continuing D-FW-2026-09-11-10's deferred `/code-review xhigh` list: 3 more findings fixed (mode-transition PWM-enable race; ADC1 regular-conversion re-entrancy; encoder torn-read timestamp)

**Role:** motor-controls-engineer (same session), continuing through the 13 findings deferred by
D-FW-2026-09-11-10, at the Owner's request to keep working the batch. Each finding below was
independently re-verified against the actual source (HAL macro semantics, register behavior, or
direct code reads) before fixing, same standard as D-FW-2026-09-11-10's two critical fixes.

**Finding 3 (fixed) — `ModeStateMachine_setMode()` calls `MotorHAL_enablePWM()` several
instructions before its (previously single, end-of-function) `s_mode = mode` write, with no
critical section, while running at 3 different interrupt priorities.** Confirmed by direct read of
`mode_state_machine.c`: TIM1's ISR (priority 2, the most urgent of the three contexts that touch
this function -- main loop, TIM2 watchdog at priority 3, FDCAN1 at priority 5) can preempt
`ModeStateMachine_setMode()` between its `MotorHAL_enablePWM()` call and the old end-of-function
`s_mode = mode` write. In that window, `FocController_tick()` would read
`ModeStateMachine_getMode()` and see the STALE pre-transition mode while PWM was already
physically live -- e.g. a TIM2-watchdog-triggered `MODE_DAMPING` transition preempted at exactly
this point would let `FocController_tick()` still see the old mode, skip its own
reset-on-mode-change logic (`mode == s_prev_mode` from its point of view, since `s_mode` hadn't
changed yet), and run a full closed-loop control update with a stale target through
`applyPhaseVoltages()` -- driving real, non-neutral current for one 10kHz tick during what should
have been an immediate, neutral-duty stop.

**Action taken:** `s_mode = mode` is now written immediately before each of the two
`MotorHAL_enablePWM()` call sites (the `MODE_CALIBRATION` case and the closed-loop-mode-group's
valid-transition branch), not left solely to the common end-of-function write. Verified safe: any
TIM1 preemption from that point onward already sees the new mode (and correctly runs its own
reset-on-transition), and any control output `FocController_tick()` computes before
`MotorHAL_enablePWM()` finishes is harmless -- `BDTR.MOE` (physical output enable) isn't set until
that call completes, so nothing reaches the gate driver early. The end-of-function `s_mode = mode`
write is left in place (a harmless idempotent no-op for the two fixed cases; still the only write
for `MODE_DISABLED`/`MODE_IDLE`/`MODE_DEBUG`, which never touch PWM and have no equivalent race).

**Finding 4 (fixed) — `BusVoltage_read()`'s blocking ADC1 regular-conversion transaction
(`HAL_ADC_Start`/`PollForConversion`/`GetValue`/`Stop`, PA0/bus-voltage, software-triggered) is
called from both the main loop and the 10kHz TIM1 ISR (via `MotorHAL_getFeedback()`) with no
synchronization, unlike `current_sense.c`'s `CurrentSense_update()` (which only reads an
already-latched, hardware-autonomous TIM1-TRGO-triggered INJECTED conversion register -- inherently
reentrant-safe).** Confirmed by direct read of `main.c`'s `MX_ADC1_Init()`: ADC1 genuinely has both
a regular group (channel 1/PA0, software-start, single-conversion) and an injected group (VOPAMP1,
TRGO-triggered) configured simultaneously -- the injected side is fine (hardware-autonomous, no
software Start/Stop races), but the regular side's software Start/Poll/Stop sequence has no
protection against being re-entered from a higher-priority context mid-transaction. Also confirmed
via `stm32g4xx_ll_adc.h` that this MCU's regular-group `ADSTART` auto-clears once a single
conversion completes -- meaning a TIM1 preemption landing between the main loop's
`PollForConversion` returning and its `GetValue()` call would see "no conversion ongoing," start a
brand-new conversion, and race the main loop for the same `DR` register: the loser reads a value
from whichever conversion happens to land in `DR`, not necessarily its own. (Note: the review's
original failure-scenario text describing a possible "up to 10ms ISR stall" does NOT match
`HAL_ADC_Start()`'s actual source -- it checks `LL_ADC_REG_IsConversionOngoing()` and returns
`HAL_BUSY` immediately without ever calling `PollForConversion` if a conversion is already running,
so that specific worst case doesn't occur; the real hazard is the DR-register data race described
above, not an ISR stall.)

**Action taken:** `BusVoltage_read()`'s entire Start/PollForConversion/GetValue/Stop transaction is
now wrapped in a `__disable_irq()`/`__enable_irq()` critical section. Deliberately a software-only
fix, not a CubeMX/ADC-channel change -- migrating bus-voltage onto an injected-conversion path
(matching current-sense's inherently-safe pattern) would be the more architecturally consistent
fix, but is a bigger, CubeMX-touching change not made here. The critical section is bounded by this
single 12-bit conversion's real duration (a few ADC clock cycles at this board's
`ADC_CLOCK_SYNC_PCLK_DIV4` setting), not the 10ms `PollForConversion` timeout ceiling.

**Finding 5 (fixed) — `MotorHAL_pollEncoder()` stamped its sample timestamp only after
`AS5600_update()` fully returned, but `as5600.c` writes `dev->raw_angle` ~400-500us earlier
(immediately after the first, RAW_ANGLE, I2C read) -- a torn (fresh-angle, stale-timestamp) state
was observable for that whole window on effectively every single poll**, since a ~800-900us I2C
transaction (D-2026-09-10-11's own figure) vastly exceeds TIM1's 100us tick period, guaranteeing
several decimated-position-loop ticks land inside this window on any given poll, not a rare edge
case. Confirmed by direct read of `position_controller.c`'s `PositionController_update()`:
`pc->position_measured` is updated unconditionally every call (line 129 as of this fix), while only
`pc->velocity_measured` is gated on `dt_s > 1e-6f` (line 126) -- so a torn-read tick advances
`position_measured` to the fresh angle with `dt=0` (velocity held), and the VERY NEXT tick (once
the timestamp catches up) computes a near-zero position delta over a now-normal `dt`, producing a
spurious near-zero velocity reading even under constant real rotation.

**Action taken:** Moved timestamp capture to the actual source of freshness. `AS5600_HandleTypeDef`
(`as5600.h`) gained a new `raw_angle_tick_ms` field, stamped by `as5600.c`'s `AS5600_update()`
immediately after `raw_angle` itself is written (before the second, STATUS, I2C read even starts).
`MotorHAL_getEncoderSampleTimestampMs()` now reads `s_encoder.raw_angle_tick_ms` directly;
`motor_hal.c`'s own separately-stamped `s_encoder_sample_tick_ms` static (and the
`HAL_OK`-gating logic around it, now redundant -- `raw_angle_tick_ms` is only ever written on the
same success path that writes `raw_angle`) were removed. `AS5600_init()` initializes the new field
to 0, matching the previous default.

**BHL precedent:** none needed/checked for any of the three -- all are this board's own
architecture-specific concurrency/timing bugs (interrupt priorities, this board's specific ADC
channel layout, this board's specific I2C transaction timing), not ported code.

**Verified:** `cmake --build --preset Debug` succeeds cleanly (zero warnings) after all three
fixes applied together (5 affected translation units rebuilt).

**Confidence:** Very High on all three -- finding 3 confirmed by direct read of
`mode_state_machine.c`'s actual control flow and NVIC priority assignments (documented elsewhere in
this file); finding 4 confirmed by direct read of `MX_ADC1_Init()`'s channel configuration and
`stm32g4xx_ll_adc.h`'s `ADSTART` semantics, correcting the review's own overstated failure-scenario
claim in the process; finding 5 confirmed by direct read of `position_controller.c`'s actual
per-line update-gating logic, not assumed from the review's description alone.

## D-FW-2026-09-11-12 — Completing the `/code-review xhigh` list: findings 6-15 fixed, all 15 of the original 15 now closed (3 lower-priority "also noted" extras remain open)

**Role:** motor-controls-engineer (same session), completing the remainder of the 13 findings
deferred by D-FW-2026-09-11-10 (10 of them; findings 3-5 were already closed by D-FW-2026-09-11-11).
Each independently verified against source before fixing, same standard as the prior two entries
in this series.

**Finding 6 (fixed) — `FocController_tick()` unconditionally computed/exposed
`i_q_measured`/`i_d_measured`/`torque_measured` via `theta_e` every tick, even during
`MODE_CALIBRATION`, when `runCalibrationSequence()` deliberately hijacks `theta_e`'s inputs
(`MotorHAL_setPolePairs(1)`/`setFluxOffsetRad(0)`) for its own raw-mechanical-angle sweep math.**
Confirmed by direct read: `i_q`/`i_d` are Park-transform outputs (theta_e-dependent) computed
unconditionally before the mode-dispatch switch; `MODE_CALIBRATION`'s own switch case is a
documented no-op ("Measured/feedback state above is still updated harmlessly" -- the "harmlessly"
part was wrong). Fixed: `s_cc.i_q_measured`/`i_d_measured` and the decimated block's
`torque_measured` low-pass update are now both skipped (frozen at pre-calibration values) when
`mode == MODE_CALIBRATION`. `i_a/i_b/i_c/i_alpha/i_beta` (Clark-transform outputs, theta_e-
independent) and `PositionController_update()`'s position/velocity tracking (driven by
`MotorHAL_getMechanicalAngleRad()`, the raw encoder angle, also theta_e-independent) were
confirmed NOT affected by the hijack and are left ungated.

**Finding 7 (fixed) — `MODE_VABC_OVERRIDE` clamped `v_a`/`v_b`/`v_c` independently via
`FOC_clampf()`, which does not bound the combined vector magnitude the way
`MODE_VQD_OVERRIDE`/`MODE_VALPHABETA_OVERRIDE`'s joint `FOC_clampVectorMagnitude()` does.**
Confirmed the review's arithmetic (`va=+v_limit, vb=vc=-v_limit` passes all 3 independent clamps
but Clarke-transforms to an equivalent magnitude of `(4/3)*v_limit`, ~33% over the linear-SVPWM
ceiling). Fixed by computing the equivalent `(v_alpha, v_beta)` via `FOC_clarkTransform()` (reused
for voltages -- unit-agnostic linear math) and, if its magnitude exceeds `v_limit`, scaling all
three raw phase voltages down by the same factor. Deliberately uniform 3-phase scaling, not
`FOC_invClarkSVPWM()` (which would apply third-harmonic injection and change the commanded
waveform shape, defeating this mode's "raw ABC voltages" debug purpose).

**Finding 8 (fixed) — `ModeStateMachine_setErrorBits()`'s `s_error |= bits` is a non-atomic
read-modify-write, called from at least 3 different interrupt priorities (main loop, TIM2 watchdog
at priority 3, FDCAN1 at priority 5) with no synchronization.** A preemption mid-RMW can silently
drop a bit set by the preempting context (e.g. main-loop `ERROR_ENCODER_FAULT` losing TIM2's
`ERROR_WATCHDOG_TIMEOUT`, or vice versa). Fixed: `ModeStateMachine_setErrorBits()` now wraps its
RMW in `__disable_irq()`/`__enable_irq()`. Also found and fixed 3 more direct `s_error |= ...`
write sites in the same file (`ModeStateMachine_setMode()`'s two `ERROR_INVALID_MODE` paths,
`HAL_TIM_PeriodElapsedCallback()`'s `ERROR_WATCHDOG_TIMEOUT` set) that bypassed the function
entirely -- all now routed through the now-atomic `ModeStateMachine_setErrorBits()` instead.

**Finding 9 (fixed) — `hooks/pre-commit`'s own D-FW-format enforcement regex, `^\+## D-`, only
matches exactly two `#` characters (H2), silently missing an added `### D-...` (H3) entry** --
this file's own history already uses H3 for 14 entries (D-2026-09-07-22 through D-2026-09-11-01).
Fixed: both the match and exclusion patterns changed to `^\+#{2,3} D-`/`^\+#{2,3} D-FW-...`,
covering both heading levels genuinely used in this file (confirmed via
`grep -oE '^#+ D-' docs/decisions.md`). Deliberately not a bare `#+` (would also match an unrelated
H1). Sanity-tested against synthetic H2/H3 valid/invalid lines before committing to the change.

**Finding 10 (fixed) — `foc_controller.h`'s dead-time safety-warning paragraph (and the closely
related one in `motor_hal.h`'s `MotorHAL_enablePWM()` doc comment) still asserted `DeadTime=0`/
unfixed/"NOT decided anywhere in this repo,"** stale since D-FW-2026-09-11-06 actually set it to 32.
Both rewritten to state the current status accurately: value applied, still needing (a) independent
Embedded Firmware Engineer confirmation of the `CKD`-at-reset assumption (self-check by the same
role who wrote the fix doesn't count per that entry's own framing), (b) a bench oscilloscope
check (Moderate-High confidence, ~70%, not bench-validated), (c) `BreakState = TIM_BREAK_DISABLE`
remaining a separate, untouched, still-open fault-philosophy question.

**Finding 11 (fixed) — `runCalibrationSequence()`'s ~100ms `MotorHAL_calibrateCurrentOffsets()`
call had no `calibrationAborted()` check before or during it,** unlike every other stage of the
function. Note: the original failure scenario ("frozen ADC reads" from `MotorHAL_disablePWM()`
stopping TIM1's counter/TRGO) no longer applies as originally described, since D-FW-2026-09-11-10's
finding-B fix already keeps the counter (and therefore TRGO/ADC-injected-conversion refresh)
running through a mode change -- but silently continuing to run and apply a ~100ms calibration step
after an abort was requested is still wrong regardless of whether the ADC data stays live. Fixed:
bracketed with `calibrationAborted()` checks immediately before and after the call (setting the
existing `cal_aborted` flag, routing into the function's existing shared abort-handling tail, not a
bare early `return` -- the earlier `MotorHAL_setPolePairs(1U)`/`setFluxOffsetRad(0.f)` calls at
this point in the function need the existing tail's restoration logic, which a bare return would
have skipped). No abort check was added INSIDE `MotorHAL_calibrateCurrentOffsets()`
itself -- that would require threading mode-state-machine knowledge into `current_sense.c`'s
driver-layer code, breaking this codebase's existing layering; bracketing before/after is the
appropriately-scoped fix.

**Finding 12 (fixed) — `runCalibrationSequence()`'s final `ConfigStore_save()` call discarded its
`HAL_StatusTypeDef` return,** so a flash erase/program failure after an otherwise-successful
calibration went completely unreported -- next power cycle silently reverts to defaults. Fixed:
return value now checked; on failure, sets `ERROR_CALIBRATION_ERROR` (no dedicated
"persistence failed" bit exists in this project's error enum; inventing a new CAN-exposed error bit
was judged out of scope for this fix). The live-applied `flux_offset`
(`MotorHAL_setFluxOffsetRad()`, already run before this check) is deliberately NOT reverted on a
save failure -- it's correct for the current session regardless of whether it persists.

**Finding 13 (fixed, partially) — `s_pole_pairs`/`s_flux_offset_rad`/`s_encoder_sample_tick_ms`
(`motor_hal.c`) are shared between main-loop/calibration writers and the 10kHz ISR reader but were
not qualified `volatile`,** unlike `s_mode`/`s_error`/`s_calibration_requested` elsewhere in this
codebase. Currently masked (this project builds at `-O0`/`-Os` without LTO, and every access goes
through a real cross-translation-unit function call the compiler can't see through) -- fragile, not
actively wrong, against a future LTO/inlining change. Fixed: `s_pole_pairs`/`s_flux_offset_rad` now
`volatile`. `s_encoder_sample_tick_ms` no longer exists as a separate variable (folded into
`AS5600_HandleTypeDef.raw_angle_tick_ms` by D-FW-2026-09-11-11's finding-5 fix). **NOT extended to
`s_encoder` itself** (the `AS5600_HandleTypeDef` instance, also main-loop-written/ISR-read) in this
pass -- marking that whole struct `volatile` would require volatile-qualifying every `AS5600_*()`
function signature in `as5600.h`/`.c` too, a bigger, more invasive ripple-effect change judged out
of scope here. Flagged as a known remaining gap in `docs/open_gaps.md`.

**Finding 14 (fixed) — the calibration sweep sampled the rotor's absolute-zero position twice as
heavily as every other position** (forward loop `i=0..FOC_CAL_SWEEP_STEPS` inclusive and the
backward loop's mirror both included the wrap-around endpoint, which is the SAME physical position
as `i=0` -- one full mechanical revolution later, electrically equivalent). Confirmed by direct
read and hand-verification of the loop bounds. Fixed: forward loop's bound changed to
`i < FOC_CAL_SWEEP_STEPS` (exclusive), backward loop's starting index changed from
`FOC_CAL_SWEEP_STEPS + 1U` to `FOC_CAL_SWEEP_STEPS` -- both now cover exactly the same
`FOC_CAL_SWEEP_STEPS` distinct physical positions, each sampled exactly once per direction (2 total
per position, uniformly), removing the small systematic skew in the averaged `flux_offset`.

**Finding 15 (fixed) — `main.c`'s boot order let `CANDispatch_init()` (which activates the FDCAN
RX-new-message notification, and can synchronously call `MotorHAL_enablePWM()` via an NMT
mode-change frame dispatched straight from the ISR) run BEFORE
`HAL_ADCEx_InjectedStart()`/`HAL_TIM_Base_Start_IT(&htim1)`** later in the same sequence -- a CAN
frame landing in that window could enable PWM before current-sense ADC data existed and before
`FocController_tick()` was wired to fire at all. Reported as mitigated in practice (neutral duty is
always set immediately before `MotorHAL_enablePWM()`) but not structurally prevented. Fixed: moved
the `HAL_ADCEx_InjectedStart()`/`HAL_TIM_Base_Start_IT()` block to run immediately after
`FocController_init()`, before `CANDispatch_init()` -- confirmed via direct read that this block has
no dependency on anything `CANDispatch_init()`/the param-table setup provides, so the reorder is
safe. Closes the window structurally rather than relying solely on the existing "always set neutral
duty first" mitigation.

**Still open, NOT addressed by this entry or any prior one in this series:** 3 lower-priority items
the original review noted but did not detail (cut from its 15-slot ranking) -- a calibration
voltage-ramp lag, a dormant `position_offset` read/write asymmetry, and a missing sign-guard on
`v_limit`. Recorded in `docs/open_gaps.md` for future triage, not fabricated or guessed at here.

**BHL precedent:** none needed/checked for any of the 10 -- all are this board's own architecture-
specific correctness/concurrency/robustness issues (calibration-sequence structure, error-bit
concurrency, this repo's own pre-commit tooling, this repo's own stale documentation, this board's
own boot sequence), not ported code.

**Verified:** `cmake --build --preset Debug` succeeds cleanly (zero warnings) after each individual
fix in this batch (confirmed incrementally, not just once at the end).

**Confidence:** Very High on all 10 -- each confirmed by direct source read (exact line-level
control flow, HAL macro semantics, or hand-verified arithmetic) before fixing, not taken on the
original review's description alone; finding 4's own confidence note (already logged in
D-FW-2026-09-11-11) about the review's overstated ADC-stall claim is a useful precedent for why this
discipline matters even for a review that got the underlying defect right.

## D-FW-2026-09-11-13 — The 3 lower-priority `/code-review xhigh` items (never detailed by the original review) investigated and fixed: calibration voltage-ramp lag, dormant `position_offset` read/write asymmetry, missing sign-guard on `v_limit`

**Role:** motor-controls-engineer (same session), at the Owner's request to also address the 3
items the original `/code-review xhigh` review noted but explicitly did NOT detail (cut from its
15-slot ranking, per its own note). Since no description beyond a one-line label existed anywhere
on file, each had to be independently investigated from scratch (find the relevant code, determine
what the label actually refers to, confirm it's real) before any fix was possible -- none of this
was taken on faith from a prior finding's wording, because there was no prior wording to take.

**Item 1 (fixed) — "calibration voltage-ramp lag."** Investigated `runCalibrationSequence()`'s
voltage-ramp loop (`foc_controller.c`) and found the bug: each iteration computed `phase_current`
from a `MotorHAL_getFeedback()` call made BEFORE that same iteration's voltage
increment/`openLoopSetAngleVoltage()` call -- i.e. the loop's `phase_current < FOC_CAL_TARGET_CURRENT_A`
exit condition was always checked against the PREVIOUS iteration's current, one step behind the
voltage actually just applied. Net effect: the loop always applied one extra voltage step beyond
what was strictly needed to reach the target current, since "target reached" could only be detected
one iteration late. **Fixed:** reordered to apply-voltage -> delay -> measure-feedback -> compute
phase_current, so each iteration's exit check uses a measurement that actually reflects the voltage
just applied. The overshoot safety check (`voltage > FOC_CAL_MAX_VOLTAGE_FRACTION_OF_VBUS * fb.v_bus`)
still uses the previous iteration's `fb.v_bus` (not refetched before the check) -- deliberate,
acceptable staleness given bus-voltage sag is a much slower phenomenon than these ~ms-scale ramp
steps, and this is only a coarse safety ceiling, not the loop's real (now-fixed) exit condition.

**Item 2 (fixed) — "dormant `position_offset` read/write asymmetry."** Investigated
`position_controller.h`/`.c` and `foc_controller.c`'s SDO/telemetry wiring. Confirmed:
`PositionController_setPositionTarget()` (called by `FocController_setPositionTarget()`, the
CAN-writable position-target path) ADDS `position_offset` when converting a host-provided target
into the controller's internal raw units. But `FocController_getPositionMeasuredPtr()` (wired
directly into `main.c`'s `s_param_table[10]`, the CAN-readable measured-position telemetry) returned
`&s_pc.position_measured` -- the RAW value -- bypassing `PositionController_getPositionMeasured()`'s
existing offset-SUBTRACTING inline getter entirely (that getter exists in the header but is never
actually called anywhere in the codebase). Confirmed via grep that `position_offset` has NO setter
anywhere (only initialized to `0.f` in `PositionController_init()`) -- genuinely dormant, provably
always `0.f` today, so this asymmetry causes zero behavioral difference right now, but would
silently break host round-trip consistency (set target at offset X, read measured position not
shifted by the same X) the instant a host-settable `position_offset` CAN parameter is ever wired up
-- not invented here, that remains a separate protocol-design decision. **Fixed:** added a new
`position_measured_reported` field to `PositionController` (kept in sync with
`position_measured - position_offset` inside `PositionController_update()`, right alongside
`position_measured` itself), and pointed `FocController_getPositionMeasuredPtr()` at it instead of
the raw field. Internal control-loop math (`position_setpoint`/`position_error`/etc., all
RAW-unit-consistent with `position_target`) is untouched -- only the externally-reported telemetry
value changed.

**Item 3 (fixed) — "missing sign-guard on `v_limit`."** Investigated every `v_limit` computation
(`current_controller.c`, `foc_controller.c`'s 3 override modes) -- all derive it as
`v_bus * FOC_ONE_OVER_SQRT3_F`, and `BusVoltage_read()` cannot return a negative value under its
current implementation (unsigned raw ADC count times a positive coefficient, or `0.f` on failure) --
so a negative `v_limit` is not currently reachable; this is a defensive fix, not an active bug.
Found the actual hazard in `foc_math.h`'s shared `FOC_clampVectorMagnitude()` (and the structurally
identical inline 3-phase scale logic added to `MODE_VABC_OVERRIDE` by D-FW-2026-09-11-12's finding
7): `mag = sqrtf(...)` is always >= 0, so if `limit` (or `v_limit`) were ever negative, `mag > limit`
would be true for any nonzero vector, and the resulting scale factor `limit / mag` would ALSO be
negative -- silently FLIPPING the clamped vector's sign/direction instead of safely reducing its
magnitude, a materially worse failure mode than simple under-clamping. **Fixed:** both
`FOC_clampVectorMagnitude()` and `MODE_VABC_OVERRIDE`'s duplicated inline logic now guard
`limit <= 0` (covers both negative AND exactly-zero, since "voltage ceiling is undefined/negative"
and "voltage ceiling is exactly zero" should both resolve to the same safe "zero output" outcome,
not just the already-correctly-handled zero case) by forcing the output vector to `(0, 0)` /
`(0, 0, 0)` directly rather than falling through to the scale computation.

**BHL precedent:** none needed/checked for any of the 3 -- all are this board's own control-loop
correctness/defensive-programming issues, not ported code.

**Verified:** `cmake --build --preset Debug` succeeds cleanly (zero warnings) after all 3 fixes
applied together (5 affected translation units rebuilt).

**Confidence:** Very High on all 3 -- each investigated from a bare one-line label with no existing
detail to inherit, confirmed by direct read of the relevant control-flow/math before fixing (the
voltage-ramp lag was hand-traced iteration-by-iteration; the position_offset asymmetry was confirmed
by grepping for every read/write site; the v_limit sign hazard was confirmed by working through
`FOC_clampVectorMagnitude()`'s actual arithmetic for a hypothetical negative `limit`).

**This closes the `/code-review xhigh` multi-agent sweep entirely** -- all 15 ranked findings
(D-FW-2026-09-11-10/-11/-12) plus these 3 previously-undetailed extras are now fixed. The one
remaining known gap from that whole series is `s_encoder`'s `volatile` qualification (flagged under
D-FW-2026-09-11-12 finding 13, `docs/open_gaps.md`), deliberately left open as a bigger,
more-invasive ripple-effect change.

## Reconciliation pass 2026-09-11
First run (no prior marker) — read both decisions.md/open_gaps.md files in this repo and in the
knowledge library's `04_projects/Custom_Motor_Controller/`, project inception through 2026-09-11.
None needed here — this file's existing cross-references to the library (D-FW-2026-09-11-01, citing
D-KB-2026-09-11-04) were already current; one new cross-reference was added on the library side
instead (D-KB-2026-09-11-08, pointing back to this file's D-FW-2026-09-11-02 through -13). Also
surfaced, not fixed here: this repo's `docs/open_gaps.md` cites the library's `decisions.md`
D-KB-2026-09-11-06, which does not exist in that file as of this pass — reported to the Owner.

## D-FW-2026-09-11-14 — `s_encoder` (`AS5600_HandleTypeDef`) qualified `volatile`, closing the one known remaining gap from the `/code-review xhigh` series

**Role:** motor-controls-engineer (same session), at the Owner's explicit request to close the
single remaining gap flagged under D-FW-2026-09-11-12 finding 13 (and restated in
D-FW-2026-09-11-13's closing summary): `motor_hal.c`'s `s_encoder` -- the sole instance of
`AS5600_HandleTypeDef` in this codebase -- is written from the main loop
(`MotorHAL_pollEncoder()`) and read every 10kHz tick from the TIM1 ISR
(`MotorHAL_getFeedback()`'s `theta_e` computation via `AS5600_getAngleRad()`, and
`MotorHAL_getEncoderSampleTimestampMs()`'s direct `raw_angle_tick_ms` field read), the same
ISR/main-loop sharing pattern that motivated marking `s_pole_pairs`/`s_flux_offset_rad` `volatile`
in that earlier entry -- but `s_encoder` itself was left unfixed there specifically because closing
it required a bigger, ripple-effect change: every function that takes an `AS5600_HandleTypeDef *`
needed to accept a `volatile`-qualified pointer instead, or passing this object's address to them
would silently discard the qualifier (a real correctness gap, not just a style nit -- the compiler
is then free to treat the object as unchanging through that non-volatile-typed pointer, defeating
the entire purpose of marking it volatile in the first place).

**Action taken:**
- `Core/Src/motor_hal.c`: `static AS5600_HandleTypeDef s_encoder;` changed to
  `static volatile AS5600_HandleTypeDef s_encoder;`.
- `Core/Inc/as5600.h` / `Core/Src/as5600.c`: all 4 function signatures updated to match --
  `AS5600_init()`/`AS5600_update()` now take `volatile AS5600_HandleTypeDef *dev`;
  `AS5600_getAngleRad()`/`AS5600_isMagnetDetected()` (read-only) now take
  `const volatile AS5600_HandleTypeDef *dev`. Function bodies unchanged -- reading/writing struct
  fields through a volatile-qualified pointer is standard, well-defined C, no logic changes needed.
- Confirmed via `grep` (before making the change) that `motor_hal.c` is the ONLY caller of any
  `AS5600_*()` function and the only file that touches `s_encoder` -- a fully contained,
  4-signature change, not a wider ripple through the codebase.

**BHL precedent:** none needed/checked -- pure C-language correctness fix for this board's own
driver code, not ported.

**Verified:** `cmake --build --preset Debug` succeeds cleanly (zero warnings) -- confirms no
qualifier-discard warning existed anywhere the new signatures didn't already cover, i.e. the
4-signature change was complete and consistent on the first pass.

**This closes the entire `/code-review xhigh` multi-agent sweep with no known remaining gaps.**

**Confidence:** Very High -- confirmed complete by a clean, warning-free rebuild after the change
(a mismatched or missed call site would have produced a qualifier-discard warning under this
project's `-Wall` build).

## D-FW-2026-09-11-15 — Independent read-only verification of a 16-finding firmware review, then fixing the 10 findings that need neither Owner input nor bench testing (3 skipped by design, 3 already fixed by prior entries)

**Role:** motor-controls-engineer (same session), at the Owner's explicit request: (1) independently
verify (not accept on faith) 16 findings from a firmware review, tracing through `main.c`, the
STM32 HAL implementation, `.ioc`-equivalent init code, the linker script, and RM0440/the STM32G431
datasheet as authoritative hardware references; (2) report findings without fixing anything; (3)
once reviewed, fix only the findings that require neither Owner input nor real-hardware bench
testing. **Explicit constraint from the Owner: no pin may be remapped externally (board already
fabricated/received); any internal-to-the-MCU pin reassignment must be flagged in ALL CAPS.** None
of the 10 fixes below touch any pin assignment, internal or external -- explicitly confirmed for
each one below, not merely asserted.

**Verification method:** direct source reads (this repo's own `.c`/`.h` files, `Drivers/STM32G4xx_HAL_Driver/Src/*.c`
for actual register-level HAL behavior, `Drivers/CMSIS/Include/cmsis_gcc.h` for CMSIS intrinsic
semantics), plus `pdftotext -layout` extraction of both `rm0440 stm32g4.pdf` and `STM32G431.pdf`
(found `pdftotext` already available via `/mingw64/bin/pdftotext`) so the PDFs could be `grep`ed
directly for primary-source citations rather than guessed at from memory. Cross-checked
`reference/BHL_Recoil/main.c`'s own TIM1/ADC configuration where this repo's own prior decisions
claimed to "match BHL exactly," and found one such claim (D-2026-09-07-14, re: TIM1 CH4) was
factually wrong -- BHL uses `TIM_OCMODE_PWM1` for CH4, this repo used `TIM_OCMODE_TIMING`
("Frozen"); the two are not equivalent (see finding 2 below).

**16 findings, verification verdicts:** 13 CONFIRMED (2 of those stronger/broader than originally
stated, one with a correction to the original review's own overstated failure-scenario claim
carried over from this session's own prior habit of checking rather than trusting), 3 requiring
Owner fault-philosophy input (deliberately not fixed here, see below).

### Fixed this pass (10 findings, all independently confirmed with primary-source evidence first)

**1. OPAMP1-3 never enabled (`main.c` `MX_OPAMP1/2/3_Init()`).** Confirmed via direct read of
`stm32g4xx_hal_opamp.c`: `OPAMP_CSR_OPAMPxEN` is set only inside `HAL_OPAMP_Start()`, never
`HAL_OPAMP_Init()`. Without this, all 3 current-sense PGA amplifiers were configured but never
powered on. **Fixed:** added `HAL_OPAMP_Start(&hopamp1/2/3)` (with `Error_Handler()` on failure) in
`main.c`'s `USER CODE BEGIN 2`, not inside the CubeMX-generated `MX_OPAMPx_Init()` functions, so a
future CubeMX regeneration won't silently drop it. **No pin touched** -- OPAMP enable is an
internal amplifier-block power-on, no GPIO/AF involved.

**2. TIM1 CH4 `TIM_OCMODE_TIMING` ("Frozen") may not generate the ADC's TRGO trigger.** Confirmed
via direct RM0440 text (advanced-control-timer OC1M description): Frozen mode's "comparison...has
no effect on the outputs" and the output "keeps the state it had before entering the frozen state"
-- i.e. `oc4ref` (the literal TRGO source, since `MasterOutputTrigger = TIM_TRGO_OC4REF`) never
transitions under this mode. Cross-checked `reference/BHL_Recoil/main.c` directly: BHL never resets
`OCMode` away from `TIM_OCMODE_PWM1` before configuring CH4 -- this repo's own
`docs/decisions.md` D-2026-09-07-14 entry claiming "matches BHL's working values exactly" is
factually incorrect for this specific field. **Fixed:** `sConfigOC.OCMode` for CH4 changed from
`TIM_OCMODE_TIMING` to `TIM_OCMODE_PWM1` (Pulse=3998 unchanged), now actually matching BHL.
**PIN CHECK, IN ALL CAPS PER OWNER INSTRUCTION: NO PIN IS TOUCHED BY THIS CHANGE.** Confirmed by
direct read that CH4's channel-enable bit (CC4E) is never set anywhere in this codebase (no
`HAL_TIM_OC_Start()`/`HAL_TIM_PWM_Start()` call exists for `TIM_CHANNEL_4`) -- CC4E, not OCMode, is
what gates whether a channel's compare-match behavior reaches its physical pin, and `oc4ref` (the
TRGO source) is generated by OCMode alone. CH4 has "no physical pin" (avoiding the PA11/FDCAN1_RX
conflict this design deliberately routed around) because CC4E stays 0, not because OCMode was
Frozen -- changing OCMode does not reintroduce that conflict. **Needs bench confirmation**
(scope/logic-analyzer on TRGO, or the ADC injected-conversion-complete flag) once hardware exists --
flagged in the verification report, not something this fix can self-verify without real silicon.

**3. VOPAMP ADC sampling time (62.5ns) below the STM32G431 datasheet's 200ns minimum.** Confirmed
via `STM32G431.pdf` Table 74 "OPAMP characteristics" (DS12589 Rev 6, p.146/198): `TS_OPAMP_VOUT`
("ADC sampling time when reading the OPAMP output, OPAINTOEN=1") minimum 200ns at VDDA>=2V. This
board's ADC1/2 kernel clock is 40MHz (`ADC_CLOCK_SYNC_PCLK_DIV4`, PCLK2=SYSCLK=160MHz, confirmed via
`SystemClock_Config()`'s PLL math) -- `ADC_SAMPLETIME_2CYCLES_5` = 62.5ns, over 3x under spec. (Note:
BHL uses the identical setting at the identical clock -- not a deviation introduced here, inherited
as-is, and BHL appears to have the same violation.) **Fixed:** raised
`InjectedSamplingTime` to `ADC_SAMPLETIME_12CYCLES_5` (312.5ns) for all 3 VOPAMP channels (2 edit
sites in `main.c` cover all 3, since ADC2's VOPAMP3 rank reuses `sConfigInjected`'s value from the
VOPAMP2 rank without resetting it). **No pin touched** -- sampling-time is an internal ADC timing
parameter, not a channel/pin assignment.

**4. ADC1/2 never calibrated.** Confirmed via RM0440's own ADC calibration section: "Calibration is
preliminary to any ADC operation. It removes the offset error which may vary from chip to chip due
to process or bandgap variation." Repo-wide grep for `HAL_ADCEx_Calibration_Start` found zero hits.
**Fixed:** added `HAL_ADCEx_Calibration_Start(&hadc1/2, ADC_SINGLE_ENDED)` (both ADCs are configured
single-ended throughout this project) in `main.c`, placed before `HAL_ADCEx_InjectedStart()` per
RM0440's own requirement that calibration can only run while `ADEN=0` (i.e. before the ADC is
enabled). **No pin touched.**

**7. Flux-offset calibration incorrectly arithmetic-averaged wrapped angles.** Confirmed by direct
read of `foc_controller.c`'s sweep-averaging math: each per-sample error was wrapped into
`[-pi, pi)` via `FOC_wrapToPi()` then summed and divided by `n` -- textbook-unsound for averaging a
circular quantity whenever the true mean sits near the wrap boundary (per-sample noise straddling
+-pi collapses the arithmetic mean toward 0, nowhere near correct). **Fixed:** replaced with a
proper circular mean -- accumulate `sum_cos`/`sum_sin` (`cosf`/`sinf` of the unwrapped error; no
`FOC_wrapToPi()` needed first, since `cosf`/`sinf` are already periodic in `2*pi`) and compute
`flux_offset = FOC_wrapTo2Pi(atan2f(sum_sin, sum_cos))` at the end. The now-unused sample counter
`n` was removed entirely rather than left as dead state. **No pin touched** -- pure math.

**8. `ModeStateMachine_setMode()` reentrancy race (CAN/watchdog mode-transition race).** Confirmed:
this function runs at 3 interrupt priorities (main loop, TIM2 watchdog at priority 3, FDCAN1 at
priority 5) with no critical section. A prior fix in this same function (moving `s_mode = mode`
before `MotorHAL_enablePWM()`) closed only one specific failure mode
(`FocController_tick()` reading a stale mode) -- not this broader one: TIM2 can preempt the FDCAN
ISR mid-function, run a complete `ModeStateMachine_setMode(MODE_DAMPING)` call to completion, then
the original (resumed) FDCAN-context call finishes its own switch-case body and overwrites `s_mode`
back to the host-requested mode -- silently undoing the watchdog's emergency stop. **Fixed:**
wrapped the function's entire body in a PRIMASK-save/restore critical section (`do { } while (0)`
plus a `goto critical_section_exit` cleanup label for the two early-exit paths that a plain `break`
can't reach past the enclosing `switch`) -- see finding 15 for why save/restore, not bare
`__disable_irq()`/`__enable_irq()`. Cost, documented in the fix's own comment: this makes the
function briefly uninterruptible by ANY maskable interrupt including TIM1's 10kHz tick (PRIMASK
masks independent of NVIC priority) -- acceptable since the body is short/non-blocking and this
only runs during an actual mode transition, not every tick. **No pin touched.**

**10. Foreground test-and-clear of flash-request flags could lose an ISR request.**
Confirmed: `CANDispatch_serviceFlashRequest()`'s `if (flag) { flag = 0; ... }` is two separate,
non-atomic accesses; the FDCAN ISR setting the flag in the narrow window between the read and the
write-back-to-0 gets silently clobbered. **Fixed:** each flag is now taken via a PRIMASK-save/
restore critical section (read-and-clear as one atomic unit) before its handler runs. **No pin
touched.**

**11. Config store lacks torn-write/semantic-value protection.** Confirmed by tracing
`ConfigStore_save()`'s field-by-field double-word programming order: a power loss after the first
double-word (magic+struct_version) but before a later one (pole_pairs+flux_offset_rad) leaves the
magic/version check passing while `pole_pairs` reads back as `0xFFFFFFFF` and `flux_offset_rad` as
a NaN bit pattern -- both applied directly with no check, corrupting `theta_e` and propagating NaN
through all downstream FOC math. **Fixed:** repurposed the `ConfigStore_Data.reserved0` padding
field (struct size unchanged, still 40 bytes / 5 double-words) as `crc32`, a bit-by-bit IEEE 802.3
CRC32 over `device_id` through `current_limit_placeholder_mA`, computed and stored in
`ConfigStore_save()` and checked (alongside magic/version) in a new `isConfigDataValid()` used by
`loadOrDefault()`. Added semantic/range checks as defense-in-depth beyond the CRC: `device_id` in
`[1,63]` (its own documented DEVICE_CAN_ID convention), `pole_pairs` in `[1,100]`, `flux_offset_rad`
must be finite (`isfinite()`), `watchdog_timeout_ms` in `[10,60000]` (same range as finding 12's
fix, for consistency). Deliberately did NOT add range checks for
`bus_under/overvoltage_threshold_v` or `current_limit_placeholder_mA` -- neither is read/enforced
anywhere in this codebase yet, so there is nothing unsafe to validate against, and adding a check
would just be inventing a threshold with nothing behind it. **No pin touched.**

**12. Watchdog timeout arithmetic can underflow/overflow.** Confirmed: `Period = timeout_ms * 10 -
1` (unsigned 32-bit) with no bounds check anywhere; `timeout_ms=0` underflows to `0xFFFFFFFF`
(TIM2 is a 32-bit timer, so this is representable -- an effective ~119-hour watchdog period,
silently disabling practical protection). Not live-CAN-reachable today (`PARAM_WATCHDOG_TIMEOUT` is
defined but not wired into any param table), but reachable via a corrupted `ConfigStore` load (see
finding 11) since `watchdog_timeout_ms` sits in the same struct. **Fixed:** added
`clampWatchdogTimeoutMs()`, applied in both `configureWatchdogTimer()` and
`ModeStateMachine_setWatchdogTimeoutMs()`, clamping to `[10,60000]` ms -- independent of whatever
any caller (including `ConfigStore`) validated, so this function protects itself regardless. **No
pin touched.**

**13. Ignored HAL return values.** Confirmed exact locations: `main.c`'s boot-time
`HAL_ADCEx_InjectedStart(&hadc1/2)` and `HAL_TIM_Base_Start_IT(&htim1)`, and
`mode_state_machine.c`'s `configureWatchdogTimer()`'s `HAL_TIM_Base_Init(&htim2)`/
`HAL_TIM_Base_Start_IT(&htim2)`. (Explicitly NOT flagged, and correctly so: `HAL_FLASHEx_Erase`/
`HAL_FLASH_Program` in `config_store.c`, `HAL_I2C_Mem_Read` in `as5600.c`, and
`HAL_ADC_Start`/`PollForConversion` in `bus_voltage.c` already had proper checks.) **Fixed:** the
`main.c` calls now route into `Error_Handler()` on failure, matching this project's existing
convention for every other init call in that file. The `mode_state_machine.c` calls now set
`ERROR_INITIALIZATION_ERROR` (already defined in the enum, previously never set anywhere) via the
now-atomic `ModeStateMachine_setErrorBits()` -- this file has no local `Error_Handler()`-style
convention of its own (it's hand-written, not CubeMX-generated), so this matches how every other
runtime fault in this codebase is reported. **No pin touched.**

**14. CAN frame validation / TX error handling incomplete.** Partially confirmed on independent
review: RX-side length/DLC validation (`handleNMT`/`handleSDO`/`FUNC_RECEIVE_PDO_1`/`FUNC_FLASH`'s
own size checks, plus the already-fixed unrecognized-`func_id` case) is actually reasonably
thorough -- not "incomplete" without qualification. The genuinely missing piece: `can_dispatch.c`'s
`HAL_FDCAN_AddMessageToTxFifoQ()` return was discarded -- a full TX FIFO or bus-off condition
silently dropped a response with zero trace. **Fixed:** added `CAN_ERROR_TX_FAULT` (a new bit,
`can_dispatch.h`, alongside the existing `CAN_ERROR_RX_FAULT`) and check the TX call's return,
setting the new bit on failure. Deliberately did NOT retry the send (this function runs in the
FDCAN ISR; spinning on a full FIFO would block RX handling for an unbounded time) and did NOT add
SDO-write value-range validation (every `s_param_table` entry today has `writable=0`, so there is
no reachable unvalidated-write path to protect yet -- scaffolding with nothing to validate would be
premature). **No pin touched.**

**15. Interrupt masking doesn't preserve the caller's PRIMASK state.** Confirmed via direct read of
`Drivers/CMSIS/Include/cmsis_gcc.h`: `__enable_irq()`/`__disable_irq()` are plain `cpsie i`/
`cpsid i` -- unconditional, no save/restore -- while `__get_PRIMASK()`/`__set_PRIMASK()` (same
header) are the correct nesting-safe primitives. This was present in `bus_voltage.c`'s
`BusVoltage_read()` and `mode_state_machine.c`'s `ModeStateMachine_setErrorBits()`, both added by
this same role earlier in this session's fix series -- **full disclosure: this finding correctly
caught a gap in my own recently-added code, not legacy code.** **Fixed:** both converted to
`__get_PRIMASK()`-save / `__set_PRIMASK()`-restore; the same pattern was used for all NEW critical
sections added in this pass (findings 8, 10) from the start, so every critical section in this
codebase as of this entry is nesting-safe. **No pin touched.**

### Deliberately NOT fixed this pass (require Owner input or bench testing -- per the Owner's own
instruction to skip these)

**5. Energized modes enterable before valid calibration** and **6. control/calibration can use
missing/stale/faulty encoder data without any gating** both require a fault-philosophy decision
(hard block vs. soft warning vs. something else) -- same category as the still-open bus
over/undervoltage response item (`docs/open_gaps.md` "OPEN (2026-09-10)"). Not invented here.

**9. Flash erase can suspend the 10kHz loop for ~22-24.47ms while actively driving a motor** --
confirmed broader than originally stated: `CANDispatch_serviceFlashRequest()` has no mode gate at
all, so a host-triggered `FUNC_FLASH` store can hit at any time, including during active closed-loop
control, stalling the TIM1/TIM2/FDCAN ISRs simultaneously (RM0440: "any attempt to read the flash
memory stalls the bus" during program/erase) while PWM hardware keeps outputting whatever was last
loaded into CCR, unresponsive to feedback or a fault condition, for the whole duration. The
mode-gating policy (refuse vs. defer vs. queue) is itself a fault-philosophy decision -- not
invented here either, per the Owner's explicit instruction to skip anything needing that kind of
call.

**16. Bus-voltage ADC polling inside the 10kHz ISR (latency/jitter)** -- the finding-15 PRIMASK fix
above directly improves this (nesting-safe now), but the deeper architectural fix (move bus-voltage
onto ADC1's injected-conversion group, matching current-sense's inherently-safe pattern, eliminating
the blocking regular-conversion Start/Poll/Stop sequence entirely) is a bigger, CubeMX-configuration-
touching change, not attempted in this pass -- flagged in the verification report as needing
coordination, not something to decide unilaterally mid-fix-pass.

**BHL precedent:** checked and cited directly where relevant (findings 2 and 3, both against
`reference/BHL_Recoil/main.c`); the rest are this board's own architecture-specific
correctness/concurrency/documentation issues with no BHL equivalent to check.

**Verified:** `cmake --build --preset Debug` succeeds cleanly (zero warnings) after each individual
fix, confirmed incrementally throughout, AND via one final full from-scratch reconfigure+rebuild
(`rm -rf build`, then `cmake --preset Debug && cmake --build --preset Debug`, 46/46 objects
including the startup assembly and every HAL driver translation unit) at the end of this pass.

**Confidence:** Very High on all 10 fixed findings -- every one confirmed by direct source read,
HAL implementation trace, RM0440/datasheet primary-source citation, or hand-verified arithmetic
before fixing, not taken from the original review's wording alone (finding 2's BHL-comparison catch
and finding 14's RX-validation correction are both examples of this discipline changing the
reported picture, not just confirming it).

**PIN REMAPPING SUMMARY (per the Owner's explicit ALL-CAPS instruction): NONE OF THE 10 FIXES IN
THIS ENTRY REMAP, REASSIGN, OR NEWLY DRIVE ANY PIN, INTERNALLY OR EXTERNALLY.** Every fix is either
a peripheral-internal register/timing change (OPAMP enable, ADC calibration/sampling-time, TIM1
OCMode) with no GPIO/AF effect, or pure software logic (critical sections, CRC, circular mean,
clamping, error-flag routing) with no hardware-pin dimension at all.

## D-FW-2026-09-12-01 — Second independent verification pass (11 candidate-finding categories, Owner-supplied checklist), fixing 6 confirmed-unresolved defects: wrong AS5600L I2C address, no readiness gate before closed-loop modes, no encoder-health validation during calibration, and no PWM-energized gate on CAN-triggered flash requests

**Role:** motor-controls-engineer (same session), at the Owner's request to independently re-verify
the current (post-D-FW-2026-09-11-15) source against a fresh, more detailed 11-category checklist
(AS5600L register/address handling; startup/peripheral readiness; explicit readiness gating;
encoder validity/freshness; calibration correctness; shared-state/interrupt safety;
mode-transition/fault precedence; real-time ISR content; flash persistence; CAN handling; watchdog
handling), tracing from `main.c` through the HAL implementation, and to implement fixes for
whatever is confirmed-and-unresolved and needs neither Owner input nor bench testing. Same pin
constraint as D-FW-2026-09-11-15 still applies (board already fabricated/received, no external
remap) -- **NONE of this entry's fixes touch any pin, internal or external; confirmed per-item
below.**

**Verification method:** direct reads of every driver/control module (`as5600.c/.h`, `motor_hal.c/.h`,
`mode_state_machine.c/.h`, `can_dispatch.c/.h`, `config_store.c/.h`, `foc_controller.c`,
`foc_math.h`, `current_controller.c`, `position_controller.c/.h`, `bus_voltage.c/.h`,
`current_sense.c/.h`, `main.c`), `stm32g4xx_hal_msp.c` for NVIC priorities, and the primary AS5600L
datasheet found on disk at `HumanoidSkillLibrary/04_projects/Custom_Motor_Controller/design/
incoming/AS5600L.pdf` (ams DS, [v1-12] 2020-May-14) -- extracted via `pdftotext -layout` and grepped
directly, not read from memory or from BHL's own (AS5600, non-L) driver.

### 1. AS5600L I2C address was wrong (0x36, the plain-AS5600 default) -- CONFIRMED, FIXED

`Core/Inc/as5600.h`'s `AS5600_I2C_ADDR` was `(0x36U << 1)`, inherited from
`reference/BHL_Recoil/encoder.h` without independently checking it against an AS5600L (vs. AS5600)
datasheet -- flagged as an open gap in D-2026-09-10-05 at the time. Direct read of the primary
AS5600L datasheet, pages 19-21 ("AS5600L - Register Description" / "AS5600L - Detailed
Description"): *"The 7-bit slave address of the slave is 0x40 (1000000 in binary)... The default
slave address is 0x40."* BHL's reference board uses the plain AS5600, whose own default (0x36) is a
different, real IC variant -- not a typo, but the wrong part's address. With 0x36, every I2C
transaction in this driver (`HAL_I2C_IsDeviceReady`, both `HAL_I2C_Mem_Read` calls) would NAK
against real AS5600L silicon -- the encoder path would never have worked at all on this board's
actual hardware; this is the single most severe defect found in either verification pass, since
nothing else in the FOC stack (calibration, commutation, position/velocity) can function without a
working encoder. Register map (RAW_ANGLE=0x0C/0x0D, ANGLE=0x0E/0x0F, STATUS=0x0B, AGC=0x1A,
MAGNITUDE=0x1B/0x1C) and the STATUS MD(bit5)/ML(bit4)/MH(bit3) bit positions were independently
cross-checked against this same datasheet's Register Map and STATUS Register figures (pages 20-22)
and are correct as already implemented -- only the address was wrong. **Fixed:** `AS5600_I2C_ADDR`
changed to `(0x40U << 1)`; `as5600.h`'s file-header and `#define` comments updated to state the
verified-correct address/register-map status instead of the old "NOT independently re-verified"
caveat. **No pin touched** -- this is an I2C bus target address (a data-link-layer value sent over
the wire), not a GPIO/pin assignment; I2C1's SDA/SCL pins are unchanged.

### 2. No explicit readiness gate before closed-loop/override modes -- CONFIRMED, FIXED

Candidate finding #3 (explicit readiness gating). Before this fix, `ModeStateMachine_setMode()`
only checked that the REQUESTED mode was a legal transition from the CURRENT mode (e.g. from
MODE_IDLE) -- it never checked whether calibration had ever actually run, or whether the encoder
was even present. A host could request MODE_CURRENT/VELOCITY/POSITION/TORQUE or any override mode
directly from MODE_IDLE on a factory-fresh (never-calibrated) unit: `flux_offset_rad` would still be
its uncalibrated 0.0 default, current-sense zero-offsets would still be all-zero from `CurrentSense_init()`,
and `theta_e` would be a wrong commutation angle from the very first 10kHz tick that
`CurrentController_update()`/`applyPhaseVoltages()` would drive real, non-neutral phase voltages
through. Confirmed by direct read of `mode_state_machine.c`'s pre-fix switch statement (the
combined MODE_DAMPING+closed-loop-group case) and `config_store.c`/`motor_hal.c` (nothing anywhere
tracked "has calibration ever completed," and `flux_offset_rad`'s uncalibrated default is
numerically indistinguishable from a real calibration that happened to converge near zero).
Recommended architecture (Owner-supplied checklist) proposes a full BOOT/DISABLED_READY/
CALIBRATION/RUN/FAULT hierarchical state machine; independently judged that the smaller addition
below establishes the same required invariant ("a mode request must not enable PWM unless its
prerequisites are satisfied") without a rewrite of the existing direct-callback/critical-section
architecture, which the rest of this pass's audit (see items 6-8 below) confirms already handles
concurrency correctly. **Fixed:**
- `ConfigStore_Data` gained a `calibration_valid` field (+ `reserved1` padding, keeping the struct a
  multiple of 8 bytes; `CONFIG_STORE_VERSION` bumped 1->2 since the layout changed -- an old v1
  flash record now correctly fails the version check and falls back to safe "never calibrated"
  defaults rather than being misread). Set to 1 only by `foc_controller.c`'s
  `runCalibrationSequence()`, on its actual success path, immediately before `ConfigStore_save()`
  (i.e. only after a COMPLETE, non-aborted, non-failed sweep -- matches finding #5's "does not mark
  calibration valid after an incomplete sequence").
- `MotorHAL_isEncoderHealthy()` added (`motor_hal.c/.h`): thin accessor over `s_encoder.fault`
  (already-existing, already-computed signal from `as5600.c` -- I2C failure OR magnet not detected)
  -- no new threshold invented, per finding #4's own "do not invent arbitrary thresholds"
  instruction.
- `mode_state_machine.c`'s combined MODE_DAMPING+closed-loop-group `case` was split in two:
  MODE_DAMPING keeps the original (transition-validity-only) check, unchanged -- it is this
  codebase's safe/stopped fallback target (exactly what the TIM2 watchdog callback forces on
  timeout) and does not depend on `theta_e`/calibration validity for correctness, so gating it on
  calibration would risk the opposite failure (a controller that got PWM enabled by some other bug
  becoming unable to reach its own safe-stop mode). The 7 genuinely closed-loop/override modes
  (POSITION/VELOCITY/TORQUE/CURRENT/VQD_OVERRIDE/VALPHABETA_OVERRIDE/VABC_OVERRIDE) additionally
  require `ConfigStore_isCalibrationValid() && MotorHAL_isEncoderHealthy()`; failing either sets the
  new `ERROR_NOT_READY` bit (distinct from `ERROR_INVALID_MODE`: the mode value itself IS legal,
  its prerequisites just aren't met yet) and forces MODE_IDLE, same shape as the existing
  invalid-mode path. MODE_CALIBRATION's own entry is deliberately NOT gated on
  `calibration_valid` (gating the only way to ESTABLISH `calibration_valid` on itself would make it
  impossible to ever calibrate) -- see item 3 below for its own new internal check instead. **No pin
  touched** -- pure state-machine/software-precondition logic.

**Note to Owner:** D-FW-2026-09-11-15's open_gaps.md entry previously listed this exact class of gap
(there labeled findings 5/6, "energized modes enterable before valid calibration" /
"control/calibration can use stale/faulty encoder data ungated") as **skipped, requiring a
fault-philosophy decision**. This pass's judgment is that THIS specific fix does not actually invent
a new fault-philosophy/threshold decision -- it only wires together two signals that already exist
and are already trusted elsewhere in this codebase (the calibration-completion event itself, and the
existing `s_encoder.fault`/`ERROR_ENCODER_FAULT` signal), refusing PWM enable when they say
"not ready" rather than silently proceeding. No new numeric threshold, no new response action beyond
the mode already forcing MODE_IDLE (the existing invalid-mode fallback), and no change to what
happens once a fault occurs mid-operation (that remains open, see item 5 below). Please double-check
this judgment call -- it reopens something explicitly marked deferred last pass.

**Consequence for hardware that had already calibrated-and-saved under the OLD firmware:** the
`CONFIG_STORE_VERSION` bump means that unit's persisted record will fail validation on next boot
(safe fallback to defaults) and it will need to run calibration once more before a closed-loop mode
is accepted again. Zero practical impact today (no board has been flashed/calibrated yet per this
session's context) but flagging per this project's documentation discipline.

### 3. Calibration sweep did not validate encoder health -- CONFIRMED, FIXED

Candidate finding #5 ("validates current-offset results before accepting them" / "does not persist
invalid or partial results," applied here to the encoder input the sweep depends on just as much as
the current-offset input). Confirmed by direct read of `runCalibrationSequence()`: the forward/
backward angle sweep computed `flux_offset` from `MotorHAL_getMechanicalAngleRad()` with no check
that the AS5600L was actually detected/responding. If the magnet were missing or the encoder
disconnected, the sweep would run to ordinary "successful" completion against garbage/stale
`raw_angle` data (whatever `AS5600_update()` last wrote, or the zeroed init value if it had never
succeeded even once) and PERSIST a bogus `flux_offset` to flash as if it were a valid calibration.
**Fixed:** added `MotorHAL_isEncoderHealthy()` checks (reusing the same existing signal as item 2,
no new threshold) at 3 points in `runCalibrationSequence()`: once right after the bus-voltage wait
succeeds (fails fast, before the ~1-2s sweep even starts, mirroring the existing bus-voltage-timeout
handling exactly -- `ERROR_CALIBRATION_ERROR` + MODE_IDLE + return), and once per sample inside both
the forward and backward sweep loops (a magnet dropout mid-sweep now sets `cal_failed` and breaks
out, discarding the partial sweep and restoring `prior_flux_offset`, instead of silently blending
garbage samples into the circular-mean accumulators). **No pin touched.**

### 4. CAN-triggered flash store/load had no PWM-energized gate -- CONFIRMED (broader than previously scoped), FIXED

Candidate finding #9. `docs/open_gaps.md`'s D-FW-2026-09-11-15 entry already flagged this
("flash erase can suspend the 10kHz loop ~22-24.5ms with no mode gate... host-triggerable at any
time via FUNC_FLASH") but left the actual gating POLICY open as a fault-philosophy question.
Independently re-examined: the two concrete hazards are (a) `ConfigStore_save()`'s erase/program
stalling ALL code execution for ~22-24.5ms (D-2026-09-07-20, single-bank flash) while a closed-loop
mode is actively driving current -- the control loop would run open-loop/frozen-output for the
entire stall; and (b) `ConfigStore_load()` re-applying `pole_pairs`/`flux_offset_rad`/
`watchdog_timeout_ms` LIVE into `MotorHAL`/`ModeStateMachine` while spinning closed-loop -- an
instantaneous commutation-angle-scaling discontinuity, equivalent to an encoder glitch. Judged this
as a correctness/safety GUARD against an async host request landing mid-motion, not a new
fault-response-philosophy decision (no new threshold, no ambiguity about what "energized" means --
it's exactly the existing PWM-enable/disable state the mode state machine already tracks), so
implementable now under the Owner's "fixes that don't need my input or bench testing" instruction.
**Fixed:** added `ModeStateMachine_isEnergized()` (`mode_state_machine.c/.h`, true for every mode
except DISABLED/IDLE/DEBUG, i.e. every mode where `MotorHAL_enablePWM()` gets called, MODE_CALIBRATION
included). `config_store.c`'s `CANDispatch_onFlashStoreRequested()`/`onFlashLoadRequested()` (the
CAN-triggered entry points) now check it first and REJECT (set new `ERROR_FLASH_FAULT`, do not touch
flash) rather than defer/queue -- chosen as the smallest change (no new pending-state bookkeeping),
bounded behavior (no indefinitely-deferred request), and fully discoverable via the existing
PARAM_ERROR poll (matches D-2026-09-10-02's passive-reporting model); the host can simply retry once
idle. Deliberately does NOT gate `ConfigStore_save()`/`ConfigStore_load()` themselves --
`runCalibrationSequence()`'s own end-of-sequence `ConfigStore_save()` call (duty already neutral,
PWM about to be disabled by the immediately-following `ModeStateMachine_setMode(MODE_IDLE)`) is
unaffected and continues to work exactly as before. Also fixed in the same pass: `ConfigStore_save()`
previously discarded `HAL_FLASH_Lock()`'s own return value unconditionally -- now captured and
folded into the returned status (only when the erase/program already succeeded, so a real failure is
never masked). **No pin touched.**

### Reviewed, no defect found / no action taken this pass

- **Startup/peripheral readiness (finding #2), CAN-cannot-enable-PWM-before-init (finding #2), and
  partial-init-leaves-non-energized (finding #2):** re-confirmed already correctly closed by
  D-FW-2026-09-11-15's fixes (OPAMP/ADC-cal/injected-start/TIM1-start all sequenced before
  `CANDispatch_init()`; every init-path HAL failure routes through `Error_Handler()`'s
  `__disable_irq(); while(1){}`, which runs before `ModeStateMachine_init()`/`CANDispatch_init()` for
  every checked call in `main.c`). Confirmed via direct NVIC-priority read
  (`stm32g4xx_hal_msp.c`: FDCAN1=5, TIM1=2, TIM2=3, matching every doc comment's claim) that FDCAN's
  own NVIC IRQ, even though enabled earlier at `MX_FDCAN1_Init()`, cannot deliver a live RX message
  before `HAL_FDCAN_Start()` (inside `CANDispatch_init()`, sequenced after OPAMP/ADC/TIM1 bring-up).
- **Shared-state/interrupt-safety audit (finding #6):** re-audited every static shared between TIM1/
  TIM2/FDCAN/main-loop/calibration context. `s_error` (mode_state_machine.c), the two flash-pending
  flags, `s_encoder`/`s_pole_pairs`/`s_flux_offset_rad` (motor_hal.c), and `bus_voltage.c`'s
  Start/Poll/GetValue/Stop sequence are all already PRIMASK-protected from D-FW-2026-09-11-15.
  `can_dispatch.c`'s `s_error_flags` is written only from within the FDCAN ISR itself (never
  concurrently from another context in this call graph) -- confirmed single-writer, no atomicity
  defect despite the plain `|=`. `foc_controller.c`'s `s_calibration_requested` flag's
  read-then-clear-then-run in `FocController_service()` could theoretically race a second
  ISR-context set, but `ModeStateMachine_setMode()`'s own `if (s_mode == mode) { break; }` early-exit
  means a second "enter MODE_CALIBRATION" request while already in MODE_CALIBRATION never reaches
  the `FocController_notifyCalibrationRequested()` call -- the race is unreachable given the current
  call graph, not fixed defensively to avoid unrelated-refactor scope creep.
- **10kHz ISR content (finding #8):** confirmed no blocking I2C, flash operation, `HAL_Delay`, or
  unbounded loop anywhere in `FocController_tick()`'s call graph. One item NOT fully closed:
  `BusVoltage_read()` (called every tick via `MotorHAL_getFeedback()`) performs a software-triggered
  regular-group `HAL_ADC_Start`/`PollForConversion`/`GetValue`/`Stop` sequence inside a
  global-IRQ-disabled critical section (added last pass to fix a real data race, D-FW-2026-09-11-11
  finding 4) -- in the fault-free case this completes in under ~1us (12-bit conversion at this
  board's 40MHz ADC clock) and is bounded by design, but `HAL_ADC_PollForConversion`'s 10ms timeout
  argument is a worst-case ceiling that, if ever actually hit (hardware fault, not the expected
  path), would stall the entire system with interrupts globally masked for up to 10ms at 10kHz. The
  architecturally clean fix (move V_BUS onto an ADC1 injected channel, matching current_sense.c's
  already-reentrant-safe pattern, eliminating the software Start/Stop/critical-section entirely) is a
  CubeMX-touching ADC-channel-grouping change -- NOT a pin/GPIO change, but bigger than this pass's
  "no bench testing needed" scope justifies attempting blind; flagged as the top remaining item under
  finding #8 (see `open_gaps.md`), not implemented this pass.
- **Mode-transition/fault precedence (finding #7):** the recommended invariant ("a blocking fault
  takes precedence over every ordinary mode request... ordinary commands must not re-enable PWM"
  after a fault) is NOT currently enforced -- e.g. a CAN mode-change request arriving immediately
  after a watchdog-forced MODE_DAMPING can re-enter a closed-loop mode without the host ever clearing
  `ERROR_WATCHDOG_TIMEOUT` first, since MODE_DAMPING is (correctly) in the allowed-source-state set
  for re-entering closed-loop modes. This exactly matches BHL's own adopted mechanism
  (D-2026-09-10-01, "Option A, adopt as designed") and this project's settled passive-fault-reporting
  decision (D-2026-09-10-02: host polls PARAM_ERROR, no automatic gating) -- implementing the
  recommended invariant would be a NEW fault-response-philosophy decision (what should "blocking"
  mean, does watchdog-timeout count, does invalid-mode count, how does recovery get triggered), not
  a mechanical gap-closure like items 2/3/4 above. Left OPEN, consistent with the Owner's "skip what
  needs my input" instruction -- flagged prominently in `open_gaps.md`.
- **Current-offset-result validation (finding #5):** `CurrentSense_calibrateOffset()`'s 10-sample
  average is accepted unconditionally, with no plausibility check against the gain chain's own
  documented ~2050-count nominal zero-current bias (`current_sense.c`'s coefficient-derivation
  comment). Not fixed: any numeric acceptance band would be an invented threshold with no bench data
  behind it (finding #4's "do not invent arbitrary thresholds" applies here too) -- left open,
  named explicitly rather than silently skipped.
- **CAN handling (finding #10) and watchdog handling (finding #11):** re-audited in full: DLC/size
  checks precede every payload access in `handleNMT`/`handleSDO` (`can_dispatch.c`); the one
  currently-registered SDO parameter table (`main.c`) has `writable=0` on every entry, so the
  "validate write value before applying" sub-item has no live code path to exercise yet (no
  fabricated check added for an unreachable path); `ModeStateMachine_setMode()`'s `default:` case
  already rejects any requested-mode byte that isn't one of the named `MSM_Mode` values;
  `clampWatchdogTimeoutMs()`/`HAL_TIM_Base_Init`/`HAL_TIM_Base_Start_IT` return-value checks are
  already in place from D-FW-2026-09-11-15. No new defects found.

**Build:** `cmake --preset Debug` (fresh reconfigure) then `cmake --build --preset Debug --clean-first`
-- 46/46 objects, zero warnings, zero errors, link succeeds (FLASH 58224B/126KB=45.13%,
RAM 3536B/32KB=10.79%, CONFIG 0B/2KB as expected pre-first-save).

**Confidence:** Very High on the AS5600L address fix (direct primary-datasheet citation, unambiguous).
High on the readiness-gate and flash-energized-gate fixes (correct given the stated design intent;
the "is this actually still fault-philosophy or is it mechanical gap-closure" judgment call is
Moderate-High and explicitly flagged above for Owner review, not asserted as certain).

**PIN REMAPPING SUMMARY (per the Owner's explicit ALL-CAPS instruction): NONE OF THE FIXES IN THIS
ENTRY REMAP, REASSIGN, OR NEWLY DRIVE ANY PIN, INTERNALLY OR EXTERNALLY.** Item 1 changes an I2C bus
target address (wire-protocol data, not a pin). Items 2-4 are pure software/state-machine logic
(config-store fields, mode-transition preconditions, error bits) with no GPIO/AF/pin dimension.

## D-FW-2026-09-12-02 — Fixed live bit collision between CAN_ERROR_RX_FAULT/TX_FAULT and ERROR_GENERAL/ERROR_ESTOP in the unified PARAM_ERROR word

**Context:** While answering a user question enumerating the CAN protocol's commands (not part of
a formal review pass), re-reading `can_dispatch.h` alongside `mode_state_machine.h` surfaced that
`main.c`'s `PARAM_ERROR` read (`s_error_param = CANDispatch_getErrorFlags() | ModeStateMachine_getError();`,
`main.c:274`) ORs two independently-numbered bitmasks into one word sent to the host:
`can_dispatch.h` defined `CAN_ERROR_RX_FAULT = (1U << 0)` / `CAN_ERROR_TX_FAULT = (1U << 1)`, while
`mode_state_machine.h`'s `MSM_ErrorCode` independently defines `ERROR_GENERAL = 0x0001U` /
`ERROR_ESTOP = 0x0002U`. This is a direct bit collision once OR'd together.

The prior verification pass (D-FW-2026-09-12-01) had noted this same collision but mischaracterized
it as "currently dormant" -- that was wrong. `CAN_ERROR_RX_FAULT` is set by
`CANDispatch_handleRxFrame()` on any malformed frame within a recognized `FrameFunction` OR any
unrecognized `FrameFunction` value at all (`can_dispatch.c`, D-2026-09-07-17) -- trivially
triggerable by the Jetson host sending any frame this firmware doesn't recognize. So the collision
is live on ordinary bus traffic, not a theoretical edge case: a host could not distinguish a CAN RX
framing fault from `ERROR_GENERAL`, or a dropped/failed CAN TX response from `ERROR_ESTOP` -- the
latter being exactly the kind of bit a safety response must never false-positive on.

**Fix:** `MSM_ErrorCode` already reserved two unused, correctly-named slots for precisely this
purpose -- `ERROR_CAN_RX_FAULT = 0x0400U` and `ERROR_CAN_TX_FAULT = 0x0800U`
(`mode_state_machine.h`) -- defined since an earlier pass but never referenced by `can_dispatch.c`.
Repointed `can_dispatch.h`'s `CAN_ERROR_RX_FAULT`/`CAN_ERROR_TX_FAULT` at those same bit positions
(`(1U << 10)` / `(1U << 11)`, i.e. 0x0400/0x0800) instead of independently numbering from bit 0.
No other code changes: `can_dispatch.c`'s `s_error_flags |= CAN_ERROR_RX_FAULT`/`TX_FAULT` call
sites and `CANDispatch_getErrorFlags()` are unaffected by the macro's numeric value.
`mode_state_machine.h`'s `ERROR_CAN_RX_FAULT`/`ERROR_CAN_TX_FAULT` were left untouched (already
correctly placed) aside from a cross-reference comment. Added matching comments on both sides
(`can_dispatch.h` and `mode_state_machine.h`) stating the two definitions must stay numerically
equal, since no single shared header unifies the two enums.

This is a minimal bit-reassignment using slots the codebase had already reserved for this exact
purpose, not new design or an invented value.

**Build:** `cmake --preset Debug` (fresh reconfigure) then `cmake --build --preset Debug --clean-first`
-- build succeeded, zero warnings, zero errors.

**PIN REMAPPING: NONE.** Pure bitmask constant change in two header files; no GPIO/AF/pin dimension
touched.

## D-FW-2026-09-12-03 — Third independent verification pass (14-item Owner checklist, SW-001..SW-014), fixing 10 confirmed-unresolved software defects; SW-008 deferred at Owner's explicit direction

**Scope:** formal, Owner-supplied review tracing main.c's execution order through startup, main
loop, ISR/callback chain, mode transitions, calibration, encoder acquisition, CAN handling,
watchdog, and flash persistence, against 14 candidate findings (SW-001..SW-014) with recommended
directions to independently verify (not assume correct) and compare against before implementing.
Full evidence, per-issue disposition, severity, confidence, and verification notes: see
`docs/software_issues.md`. Hardware-dependent items spun out to `docs/hardware_validation_issues.md`
(both new files, per this pass's required workflow).

**Fixed this pass** (see `docs/software_issues.md` for full evidence per item):
1. **SW-001** — per-boot current-offset readiness: added `MotorHAL_areCurrentOffsetsValid()`
   (RAM-only, session-scoped), added to the readiness gate alongside the existing
   `ConfigStore_isCalibrationValid()`/`MotorHAL_isEncoderHealthy()` checks.
2. **SW-002** — continuous encoder fault response: `FocController_tick()` now suppresses
   commutated output (neutral duty) for all 7 closed-loop/override modes when the encoder snapshot
   is unhealthy, instead of only checking health at mode-entry time.
3. **SW-003** — bus-voltage polling moved out of the TIM1 ISR: `BusVoltage_read()`/`_service()`
   split, ISR now does a cached read only; the blocking ADC transaction moved to the main loop.
4. **SW-004** — encoder sample coherence: `AS5600_update()` now commits raw_angle/timestamp/
   status/fault together under one critical section; new `MotorHAL_getEncoderSnapshot()`.
5. **SW-005** — encoder timestamp resolution: DWT cycle-counter microsecond timebase replacing
   `HAL_GetTick()` milliseconds, closing a dt=0 quantization artifact.
6. **SW-006** — flash operation during calibration: explicit `MotorHAL_disablePWM()` before
   `ConfigStore_save()`'s ~22-24.5ms flash stall in `runCalibrationSequence()`.
7. **SW-009** — PWM HAL return values: `MotorHAL_enablePWM()`/`disablePWM()` now return
   `HAL_StatusTypeDef`; callers fall back to MODE_IDLE + `ERROR_POWERSTAGE_ERROR` on failure.
8. **SW-010** — CAN init handling: `CANDispatch_init()` now sequential with early-return; `main.c`
   checks the return and calls `Error_Handler()`, matching this file's own convention.
9. **SW-011** — current-limit structural validation: `current_limit_placeholder_mA` now rejects 0
   or >100A (a sanity ceiling, not a proposed rating — see hardware log HW-001).
10. **SW-012** — calibration-result quality (partial): exact-degeneracy, stuck-encoder-liveness,
    and NaN/Inf checks added to the circular-mean flux-offset result; a real numeric coherence
    threshold logged as HW-003 (needs bench noise data).
11. **SW-013** — CAN receive validation: reject non-Standard-ID/non-Data-frame/non-Classic-CAN
    frames in `HAL_FDCAN_RxFifo0Callback()` before they reach the dispatcher.

**Confirmed but already fixed:** SW-014's bit-collision concern was already fixed earlier this
session (commit `940d3ab`, D-FW-2026-09-12-02); re-verified, no further action.

**Partially valid, no code change:** SW-007 (calibration-valid RAM flag after a failed save) —
investigated and found the current behavior correct for the running session, self-healing via the
existing CRC32 check on the next boot; see `docs/software_issues.md` for the full reasoning.

**Confirmed, blocked by an unresolved engineering decision:** SW-008 (blocking-fault precedence).
Real and matches `reference/BHL_Recoil/motor_controller.c`'s own `MotorController_setMode()`
exactly (verified by direct read) — not a regression. Implementing the stated invariant ("a
blocking fault takes precedence over every ordinary mode request") requires deciding which error
bits block and what clears them, a fault-response-philosophy decision this project's CLAUDE.md
says not to invent unilaterally. **Raised directly with the user during this pass; the user chose
to defer** (options offered: implement a minimal version now, defer again, or specify a narrower
rule — "defer again" was selected). A ready-to-implement minimal design is documented in
`mode_state_machine.h`'s `ModeStateMachine_clearError()` doc comment for whenever this is
authorized.

**Testing:** `tests/test_pure_logic.c` (new) — host-executable characterization tests (MSVC
`cl.exe`, no host gcc available in this environment) for the pure-logic rules touched this pass:
watchdog timeout clamp bounds, the new current-limit structural bound, the SW-001 readiness-gate
boolean combination, the SW-012 circular-mean degeneracy/NaN checks, and wraparound-safe unsigned
dt subtraction (covers both the old millisecond and new microsecond timebases' shared math). 26/26
pass, zero MSVC warnings under `/W4`. These are characterization tests of the extracted algorithmic
rules, not integration tests of the linked firmware object code (not feasible in this environment
without an ARM emulator) — explicitly not claimed as more than that.

**Build:** `cmake --preset Debug` (fresh reconfigure) then `cmake --build --preset Debug` --
zero warnings, zero errors, link succeeds.

**Confidence:** High on SW-003/006/009/010 (direct, unambiguous evidence of the described defect
and a mechanical fix). Moderate-High on SW-001/002/004/013 (correct given stated design intent).
Moderate on SW-005/012 (real improvements; SW-012's numeric-threshold sub-item explicitly deferred
to hardware). High on SW-008's "this is genuinely a deferred decision, not a mechanical gap" and
SW-007's "no change needed" judgment calls, both reasoned through explicitly above and in
`docs/software_issues.md` rather than asserted.

**PIN REMAPPING SUMMARY (per the Owner's explicit ALL-CAPS instruction): NONE OF THE FIXES IN THIS
ENTRY REMAP, REASSIGN, OR NEWLY DRIVE ANY PIN, INTERNALLY OR EXTERNALLY, AND NO CubeMX-GENERATED
FILE OR .ioc SETTING WAS TOUCHED.** SW-005's DWT cycle counter is a software-only Cortex-M4
debug-block feature (no pin/peripheral dimension). All other fixes are pure software logic
(state flags, critical sections, return-value checks, validation bounds) confined to
hand-written `Core/Src`/`Core/Inc` files, edited only inside pre-existing `USER CODE` markers in
`main.c`.

## D-FW-2026-09-12-04 — Fourth independent verification pass (findings A-I + a new HAL_ADC_Stop defect found mid-pass), fixing 10 confirmed defects, reversing one prior "no change" disposition, and correcting a real regression from the previous pass

**Scope:** an independent senior-reviewer persona re-examined the firmware after commit `dff2706`,
specifically re-checking work from the previous two passes (bus-voltage servicing, the DWT
microsecond timestamp, calibration persistence ordering, CAN RX handling) rather than covering new
ground. Every finding independently re-verified against current source and, where a claim
depended on exact peripheral behavior, against the real STM32G4 HAL implementation
(`Drivers/STM32G4xx_HAL_Driver/Src/stm32g4xx_hal_adc.c`, `stm32g4xx_hal_fdcan.c`,
`stm32g4xx_hal_tim.h`) rather than assumed correct. Full evidence, disposition, severity,
confidence, and verification notes per finding: `docs/software_issues.md` (new entries
SW-015..SW-022). New hardware-validation items: `docs/hardware_validation_issues.md` (HW-008
through HW-011, plus updates to HW-003 and HW-007).

**Two findings (B, and by extension C) identified a real regression introduced in the previous
pass** (D-FW-2026-09-12-03's SW-005 fix): the DWT-based microsecond encoder timestamp divided
`DWT->CYCCNT` into microseconds BEFORE storing it, which wraps at ~26,843,545 (not 2^32) at this
MCU's 160MHz core clock — breaking the wraparound-safe unsigned-subtraction pattern this codebase
depends on elsewhere, and corrupting the position-loop's `dt` by an enormous margin every ~26.8
seconds of runtime, continuously, not as a rare fault case. Fixed by storing the raw, undivided
cycle count and converting only the resulting delta to seconds after subtracting (SW-017).

**Verifying finding A's own stated precondition surfaced a second, more severe, pre-existing
defect** unrelated to the original PRIMASK question and predating both prior passes:
`BusVoltage_service()`'s use of plain `HAL_ADC_Stop()` — read directly from the HAL source — stops
BOTH the ADC's regular AND injected conversion groups and can disable the ADC peripheral entirely,
despite pairing with the regular-only `HAL_ADC_Start()`. Since ADC1's injected group is
`current_sense.c`'s own phase-current channel, every past call carried a real risk of aborting an
in-flight current conversion and a nonzero chance of permanently disabling that phase's current
sensing (nothing in this codebase ever re-arms it). Fixed (SW-016) by removing the stop call from
the success path entirely (this ADC's regular group is single-conversion/software-triggered, so
`ADSTART` self-clears in hardware) and using the HAL's own public `ADC_ConversionStop(hadc,
ADC_REGULAR_GROUP)` — verified to touch only the regular group — on the failure path.

**Fixed this pass** (see `docs/software_issues.md` for full evidence per item):
1. **SW-015** — bus-voltage PRIMASK removed (no remaining concurrent accessor of ADC1's regular
   group).
2. **SW-016** — the `HAL_ADC_Stop()` injected-group defect described above.
3. **SW-017** — the DWT wraparound regression described above.
4. **SW-018** — encoder sample staleness: a new `MotorHAL_isSampleFresh()` (pure, host-testable),
   kept deliberately separate from `MotorHAL_isEncoderHealthy()` (health and freshness are
   independent questions), applied at the continuous per-tick check, the mode-entry readiness
   gate, and (as a demonstrated-poll-advanced-the-timestamp proof, not an age check)
   `runCalibrationSequence()`'s per-sample checks. Default max-age budget (10ms) is an explicit
   software liveness/scheduling constant, not a hardware threshold, checked against every current
   main-loop blocking operation.
5. **SW-019** — `runCalibrationSequence()` now checks `MotorHAL_disablePWM()`'s return before
   proceeding into the ~22-24ms flash write; on failure, calls a new
   `MotorHAL_emergencyDisableOutputs()` (an unconditional `BDTR.MOE` clear,
   `__HAL_TIM_MOE_DISABLE_UNCONDITIONALLY()`), skips persistence, sets `ERROR_POWERSTAGE_ERROR`,
   and goes to `MODE_IDLE` (not `MODE_DAMPING`, which re-enables PWM).
6. **SW-020** — `calibration_valid`'s in-RAM flag is now rolled back to its prior value if
   `ConfigStore_save()` fails, matching the field's own documented "persisted" contract. **This
   reverses D-FW-2026-09-12-03's SW-007 disposition** ("no change needed") after re-weighing the
   field's documented meaning more heavily than the "is it safe to keep using this session"
   argument that drove the original call — both considerations were valid, the balance was wrong.
7. **SW-021** — `CurrentSense_calibrateOffset()` now returns success/failure: rejects any sample
   pinned at the ADC's 0/4095 rails, and proves each ADC's injected sequence demonstrably
   completed (via the `JEOS` flag) during each sample's delay window, rather than inferring
   liveness from "are all samples identical" (rejected as a false-positive risk against a
   legitimately stable, low-noise ADC — corrected mid-pass after review feedback).
   `MotorHAL_calibrateCurrentOffsets()` clears readiness before attempting and only sets it on
   confirmed success.
8. **SW-022** — `HAL_FDCAN_RxFifo0Callback()`: `HAL_FDCAN_GetRxMessage()` failure now reports
   `CAN_ERROR_RX_FAULT`; the notification re-arm call is removed (verified via direct HAL trace
   that `FDCAN_IT_RX_FIFO0_NEW_MESSAGE` is a persistent, not one-shot, interrupt enable); a bounded
   drain loop (`HAL_FDCAN_GetRxFifoFillLevel()`) now defensively handles multiple queued messages.

**Confirmed but no code change:**
- **G** (calibration coherence checks) — the existing exact-degeneracy checks already cover what's
  staticaly detectable without inventing a threshold; added two named, explicit quality metrics
  (resultant-vector magnitude, observed excursion) for a future bench pass to threshold, not new
  gates.
- **I** (watchdog not latched) — re-confirmed the behavior exists exactly as described, matches
  `reference/BHL_Recoil/motor_controller.c`'s own identical behavior (not a regression). This is
  the same gap already tracked as **SW-008**, already deferred at the user's explicit direction in
  the previous pass — no duplicate entry, no new decision.

**Two open questions posed to the reviewer got no response before implementation; defaulted
conservatively, both reversible:** whether bus-voltage acquisition failures (SW-016) should get a
new dedicated `ERROR_ADC_FAULT` bit instead of reusing `ERROR_GENERAL` (defaulted to reuse); and
whether bus-voltage acquisition should be rate-limited below every main-loop iteration (defaulted
to no change).

**Owner decisions still required (not decided or invented here), consistent with this project's
standing fault-philosophy rule:**
- Should `ERROR_POWERSTAGE_ERROR` (SW-019) latch out all energized modes until an explicit
  reset/acknowledgement? Same category as SW-008.
- Is closed-loop operation ever required after a flash persistence failure (SW-020), which would
  justify a two-flag session-valid/persisted-valid design instead of the rollback implemented?

**Testing:** `tests/test_pure_logic.c` extended with `test_sample_freshness()`,
`test_current_offset_rail_check()`, `test_calibration_valid_rollback()`,
`test_calibration_quality_metrics()`, and a rewritten `test_dt_wraparound()` that both models the
corrected raw-cycle domain AND reproduces the SW-017 bug directly (the old divide-then-subtract
approach, shown to produce a multi-minute false delta from a true ~199us gap) — demonstrating the
regression was real, not merely asserted fixed. 39/39 tests pass, zero MSVC `/W4` warnings.
Characterization tests of extracted algorithmic rules, not integration tests of the linked firmware
object code (no host gcc available, and arm-none-eabi-gcc output cannot run natively on this
Windows host without an emulator) — not claimed as more than that.

**Build:** `cmake --preset Debug` (fresh reconfigure) then `cmake --build --preset Debug
--clean-first` — 46/46 objects, zero warnings, zero errors, link succeeds.

**Confidence:** Very High (99%) on SW-016 (the HAL_ADC_Stop defect, directly confirmed by reading
the exact HAL source and this project's own ADC init parameters) and SW-017 (the DWT wraparound
regression, directly confirmed by arithmetic and reproduced in a test). High on SW-015/019/022
(direct evidence, mechanical fixes). Moderate-High on SW-018/021 (correct given stated design
intent; SW-018's 10ms budget is explicitly provisional). Moderate on SW-020 (a considered reversal
of a prior judgment call, reasoned through explicitly in `docs/software_issues.md` rather than
asserted). No hardware validation is claimed for any item in this entry — a clean build and
passing host tests are not evidence of correct behavior on real hardware.

**PIN REMAPPING SUMMARY (per the Owner's explicit ALL-CAPS instruction): NONE OF THE FIXES IN THIS
ENTRY REMAP, REASSIGN, OR NEWLY DRIVE ANY PIN, INTERNALLY OR EXTERNALLY, AND NO CubeMX-GENERATED
FILE OR .ioc SETTING WAS TOUCHED.** All fixes are pure software logic (register-level HAL/LL calls
already available through existing includes, critical-section removal, return-value checks,
state-flag corrections) confined to hand-written `Core/Src`/`Core/Inc` files, with `main.c` edits
confined to pre-existing `USER CODE` markers.

---

## D-FW-2026-09-12-05 — Fifth independent verification pass (findings 1-8, post commit `2040f10`), fixing all 8 confirmed defects; one fix supersedes a mechanism from the previous pass, one is deliberately scoped narrower than a full fix

**Scope:** a follow-up independent-reviewer pass re-examined the firmware after commit `2040f10`
(the fourth pass, findings A-I). All 8 new findings were independently re-verified against current
source before accepting anything; for finding 6, also checked against
`reference/BHL_Recoil/powerstage.c` to determine whether the flagged formula was a faithful port of
BHL's own reference (it was — `PowerStage_setOutputVoltage()` uses the identical
`0.5*(v/vbus+1)` formula) or an introduced error, since that changes whether the "bug" is a defect
in this codebase's own adaptation or an inherited convention question. All 8 findings CONFIRMED
real defects; no finding was rejected or found to already be handled. Full evidence, disposition,
severity, confidence, and verification notes per finding: `docs/software_issues.md` (new entries
SW-023..SW-030). New hardware-validation items: `docs/hardware_validation_issues.md` (HW-012
through HW-016).

**Fixed this pass** (see `docs/software_issues.md` for full evidence per item):
1. **SW-023** (finding 1) — `runCalibrationSequence()`'s initial-voltage-apply guard and
   voltage-ramp `while` loop now both also check `!cal_failed` (previously only `!cal_aborted`) —
   a detected current-offset-calibration failure no longer lets the sequence apply real open-loop
   voltage on top of a zero-offset already known to be wrong.
2. **SW-024** (finding 2) — closed a check-then-act race between CAN-triggered flash store/load
   requests and a mode-change request landing from the FDCAN ISR. New
   `ModeStateMachine_beginFlashOp()`/`endFlashOp()` make the check-and-reserve atomic (brief PRIMASK
   section, matching this file's existing critical-section idiom) without holding interrupts
   disabled across the actual ~22-24.5ms flash operation; `ModeStateMachine_setMode()`'s energizing
   branches also now refuse entry while a flash op is in progress, closing the race from both
   directions.
3. **SW-025** (finding 3) — a plain `now - sample` age check over the DWT's fixed-width cycle
   counter is inherently periodic: a sample frozen for longer than one full 2^32 wrap (~26.8s at
   this MCU's 160MHz clock) reads "fresh" again. Added a small, pure, wrap-immune tracker
   (`MotorHAL_checkFreshnessTracked()`, change-detection via bit-exact timestamp equality plus a
   saturating call counter) applied at `FocController_tick()`'s per-tick output gate — the one call
   site with a reliable, known 10kHz cadence this design needs. `mode_state_machine.c`'s one-shot
   mode-entry gate deliberately keeps the plain age check (see the scoping note below).
4. **SW-026** (finding 4) — every `MotorHAL_serviceBusVoltage()` caller discarded its
   success/failure return, so a persistently-failing bus-voltage acquisition left `v_bus` silently
   frozen forever. Reused the exact freshness pattern already accepted for the encoder (a new
   `BUS_VOLTAGE_MAX_SAMPLE_AGE_MS` budget + `MotorHAL_isBusVoltageFresh()`) rather than inventing a
   new policy — the still-OPEN physical over/undervoltage question (D-2026-09-10-03) is untouched.
   `FocController_tick()`'s output gate and `runCalibrationSequence()`'s voltage ramp both now act
   on this.
5. **SW-027** (finding 5) — **supersedes the previous pass's SW-020 "restore prior value" mechanism**
   (see the note added to SW-020's entry). On a `ConfigStore_save()` failure, `calibration_valid` is
   now unconditionally set to 0 rather than restored to whatever it held before the attempt — a
   RE-calibration of an already-valid unit applies its new flux_offset/pole_pairs live and
   unconditionally BEFORE the save is attempted, so restoring the flag to `true` on failure would
   vouch for a persisted record that may no longer match the live data (or may no longer exist in
   flash at all, if the page erase already ran). Strictly tightens, never loosens, the prior
   disposition.
6. **SW-028** (finding 6) — `applyPhaseVoltages()`'s duty formula was delivering only HALF the
   requested phase-voltage difference (`duty = 0.5*(v/v_bus+1)` gives
   `v_bus*(duty_a-duty_b) = 0.5*(v_a-v_b)`). Confirmed this is a byte-for-byte port of BHL's own
   reference formula, but verified THIS codebase's own `foc_math.c` inverse-Clarke is unity-gain and
   `CurrentController`'s `v_limit = v_bus/sqrt(3)` ceiling assumes unity gain end-to-end — so
   regardless of BHL's own (unavailable-in-this-repo) convention, this codebase's chain is only
   internally consistent with the corrected `duty = 0.5 + v/v_bus`. Fixed.
7. **SW-029** (finding 7) — `PositionController_update()` (multi-turn unwrap, velocity
   finite-difference, velocity integrator) ran unconditionally, before the encoder-readiness output
   gate further down `FocController_tick()`. Confirmed via `as5600.c` that a fresh-but-unhealthy
   sample is real and reachable (RAW_ANGLE I2C read succeeds, updating the sample, while the
   separate STATUS read fails, setting `fault=1`). The whole decimated position/velocity/torque
   block is now gated on the same `encoder_ready` flag the output gate uses — skip-and-hold on an
   unhealthy/stale tick.
8. **SW-030** (finding 8) — `BusVoltage_service()`'s ADC regular-group recovery
   (`ADC_ConversionStop()`) discarded its own return, folding "recovery failed" into the same
   `BUSVOLTAGE_RESULT_TIMEOUT` value as an ordinary poll timeout. Added a distinct
   `BUSVOLTAGE_RESULT_RECOVERY_FAILED` value — a diagnostic distinction only; no escalated recovery
   (e.g. ADC peripheral re-init) was added, since SW-026's new freshness gate already bounds the
   real-world consequence.

**Two deliberate scoping decisions, reasoned through rather than silently narrowed:**
- **SW-025** is intentionally applied ONLY at `FocController_tick()`'s per-tick gate, not at
  `mode_state_machine.c`'s one-shot mode-entry readiness check. That check is a single evaluation at
  a transition decision, not a sustained re-evaluated loop — even in the extremely narrow case where
  it were fooled by the exact same 26.8s wraparound boundary, `FocController_tick()`'s now-latched
  tracker still refuses to drive real output on every subsequent tick regardless of which mode was
  entered. Extending the same tracker design to `as5600.c`'s own sample capture (for a fully general
  fix) was considered and rejected — it would require threading a wrap-tracking epoch across the
  `motor_hal.c`/`as5600.c` boundary, reintroducing the exact circular dependency this codebase's
  existing `MotorHAL_getCycleCount()` design deliberately avoids.
- **SW-030** does not add an escalated ADC-recovery path (e.g. `HAL_ADC_DeInit()`/`HAL_ADC_Init()`)
  if `ADC_ConversionStop()` itself ever fails — no plausible real-world trigger for that specific
  failure was identified from source review, and re-initializing a peripheral shared with
  `current_sense.c`'s injected-group phase-current sampling is a bigger, riskier change than the
  evidence currently justifies. Logged as HW-016 for revisiting if a real trigger is ever observed.

**No open questions required reviewer input before implementation this pass** — all 8 findings had
either a single objectively-correct fix (1, 6, 8) or a fix reasoned through independently using
this codebase's own already-established conventions (2, 3, 4, 5, 7), rather than a genuine
fault-philosophy or threshold judgment call needing Owner/reviewer sign-off.

**Owner decisions still required (carried over, not newly raised or resolved this pass):**
- SW-019's `ERROR_POWERSTAGE_ERROR` latching policy (from the fourth pass) — unaffected by this
  pass.
- SW-020/SW-027's rollback-vs-two-flag tradeoff — SW-027 tightens the DEFAULT behavior (unconditional
  invalidation), but the underlying question (should closed-loop operation ever be allowed after a
  flash persistence failure) remains exactly as open as before.

**Testing:** `tests/test_pure_logic.c` extended with `test_calibration_failed_blocks_energizing()`,
`test_encoder_freshness_tracker()` (including a bug-reproduction case simulating an arbitrarily long
run of unchanged samples), `test_bus_voltage_freshness_gate()`, `test_duty_conversion_invariant()`
(including a bug-reproduction case reproducing the reviewer's own +4V/-2V/24V-bus example), and a
renamed/updated `test_calibration_valid_no_restore_on_save_failure()` (supersedes the prior
`test_calibration_valid_rollback()`, asserting the new unconditional-invalidation behavior including
the exact case the old test asserted the opposite of). 47/47 tests pass, zero MSVC `/W4` warnings.
Characterization tests of extracted algorithmic rules, not integration tests of the linked firmware
object code — not claimed as more than that.

**Build:** `cmake --build --preset Debug` (incremental, building on the fourth pass's clean
reconfigure) — 46/46 objects, zero warnings, zero errors, link succeeds.

**Confidence:** Very High (98-99%) on findings 1, 2, 3, 4, 6, 8 (direct source/arithmetic
verification, or confirmed reachable precondition via `as5600.c`). High (97-99%) on findings 5 and
7 (correct given this codebase's own documented field contracts and existing conventions, reasoned
through explicitly rather than a mechanical fix). No hardware validation is claimed for any item in
this entry — a clean build and passing host tests are not evidence of correct behavior on real
hardware. Finding 6's fix in particular changes real, physical loop gain (see HW-014) and warrants
cautious first-bench-pass retuning before further use, independent of the fix's own correctness.

**PIN REMAPPING SUMMARY (per the Owner's explicit ALL-CAPS instruction): NONE OF THE FIXES IN THIS
ENTRY REMAP, REASSIGN, OR NEWLY DRIVE ANY PIN, INTERNALLY OR EXTERNALLY, AND NO CubeMX-GENERATED
FILE OR .ioc SETTING WAS TOUCHED.** All fixes are pure software logic (critical-section additions,
return-value checks, a new pure helper function, a corrected arithmetic formula, and a reordered
guard condition) confined to hand-written `Core/Src`/`Core/Inc` files; no `main.c` changes were
needed this pass.

---

## D-FW-2026-09-12-06 — Follow-up fix: `MODE_DAMPING` bypassed the SW-024 flash-operation inhibit

**Scope:** immediately after D-FW-2026-09-12-05 (fifth pass, SW-024's flash-op inhibit), an
independent reviewer found that the inhibit was applied to `MODE_CALIBRATION` and the closed-loop/
override group but missed `MODE_DAMPING` — the third and only other `MotorHAL_enablePWM()` call
site in `ModeStateMachine_setMode()`. Verified directly against source: confirmed real and
reachable (a CAN-requested `MODE_DAMPING` while a flash op is reserved, starting from
`MODE_IDLE`/`DISABLED`/`DEBUG` per `beginFlashOp()`'s own precondition), and confirmed the fix
cannot make the genuine watchdog-triggered safety-fallback path any less reachable (the watchdog
only forces `MODE_DAMPING` while already energized, a state `beginFlashOp()` already refuses to
reserve against). Full evidence: `docs/software_issues.md` SW-031.

**Fix:** added the same `s_flash_op_in_progress` check used by the other two sites to
`MODE_DAMPING`'s enable path, placed after the existing allowed-source-mode gate so a genuinely
illegal source mode still reports `ERROR_INVALID_MODE` rather than `ERROR_NOT_READY`. No shared
helper function was introduced — each site `goto`s a label in the enclosing function on refusal
(which a called helper can't do) and each site's exact response differs slightly — instead each of
the 3 sites now cross-references the other two in comment form, so a future 4th enable site is
harder to add without noticing the pattern.

**Build:** `cmake --build --preset Debug` (incremental) — 2/2 objects rebuilt, zero warnings, zero
errors, link succeeds. No new host-testable pure logic was extracted (a single added guard on an
existing, already-tested production path).

**Confidence:** Very High (99%) — directly confirmed missing check, mechanical fix identical in
form to the two already-reviewed sites it's modeled on.

**PIN REMAPPING SUMMARY: NONE.** A single added `if` guard in `Core/Src/mode_state_machine.c`; no
other file touched, no `.ioc`/CubeMX file touched.

---

## D-FW-2026-09-12-07 — Follow-up fix: calibration's own flash save never acquired the SW-024 flash-op reservation

**Scope:** the same reviewer, immediately after D-FW-2026-09-12-06, found that SW-024's flash-op
reservation was never wired into `runCalibrationSequence()`'s own end-of-sequence
`ConfigStore_save()` call — the exact call SW-006/SW-019 originally added a PWM-disable-before-save
step for. `ModeStateMachine_beginFlashOp()` can't be called directly there (it requires
`!ModeStateMachine_isEnergized()`, which `MODE_CALIBRATION` always fails), so no reservation was
ever held across the disable-then-save window. Verified reachable: since `MODE_CALIBRATION` is not
an allowed source mode for `MODE_DAMPING`/the closed-loop group, a single racing CAN request only
forces `s_mode` to `MODE_IDLE` (no PWM change), but a second request immediately following, now
legally entering from that `MODE_IDLE`, could enable PWM with nothing to stop it. Full evidence:
`docs/software_issues.md` SW-032.

**Fix:** new `ModeStateMachine_completeCalibrationAndReserveFlash()` — one PRIMASK critical section
that verifies `s_mode` is still `MODE_CALIBRATION`, transitions it to `MODE_IDLE`, and reserves
`s_flash_op_in_progress`, atomically (no separate mode-set-then-reserve calls that would leave their
own gap). `runCalibrationSequence()` calls this right after confirming PWM is disabled; on failure
(mode already changed), it discards the computed flux offset and returns, matching the existing
`cal_aborted` handling exactly. `ModeStateMachine_endFlashOp()` now runs unconditionally after
`ConfigStore_save()`, on every exit past the reservation point.

**Build:** `cmake --build --preset Debug` (incremental) — clean, zero warnings, zero errors, link
succeeds.

**Confidence:** High (98%) — directly confirmed missing reservation and reachable race; the fix
itself introduces one small, newly-reasoned-through atomic primitive rather than reusing an existing
one verbatim (unlike SW-031), so slightly more novel than a purely mechanical fix, but the
reachability analysis (documented in the new function's own doc comment, mode_state_machine.h) was
checked end-to-end including the residual few-instruction window between `MotorHAL_disablePWM()`
returning and the atomic reserve call, and confirmed safe even there.

**PIN REMAPPING SUMMARY: NONE.** `Core/Inc/mode_state_machine.h`, `Core/Src/mode_state_machine.c`,
`Core/Src/foc_controller.c` only; no `.ioc`/CubeMX file touched.

---

## D-FW-2026-09-12-08 — Follow-up fix: bus-voltage freshness reaccepted a frozen reading after DWT counter wrap

**Scope:** the same reviewer found that SW-026's bus-voltage freshness check was built on the same
plain `now - sample` age arithmetic SW-025 had already proven periodic for the encoder (a frozen
reading reads "fresh" again every ~26.8s DWT wrap). SW-026's own doc comment had rationalized not
fixing this by analogy to a full main-loop stall — the reviewer correctly refuted that: an ADC
regular-group-specific failure can persist indefinitely while the encoder poll, CAN dispatch, and
everything else keep running normally, and `ERROR_GENERAL` does not inhibit output, so the bug was
fully reachable. Full evidence: `docs/software_issues.md` SW-033.

**Fix:** replaced the SW-026 plain-age-check trio (`BUS_VOLTAGE_MAX_SAMPLE_AGE_MS`,
`MotorHAL_getBusVoltageMaxSampleAgeCycles()`, `MotorHAL_isBusVoltageFresh()`) with the same
saturating tracker design SW-025 introduced for the encoder, computed unconditionally every
`FocController_tick()` call (not short-circuited behind `is_commutated_mode`, which would have
defeated the fix — verified this precisely and restructured accordingly), plus a new
`BusVoltage_hasEverSucceeded()` latch closing the reviewer's additional "track whether any
successful sample exists" point (a tracker's own "first call is fresh" rule would otherwise
misfire at boot, before any real measurement exists).

**Build:** `cmake --build --preset Debug --clean-first` — 46/46 objects, zero warnings, zero
errors, link succeeds. `tests/test_pure_logic.c`'s `test_bus_voltage_freshness_gate()` rewritten to
match, including a bug-reproduction case — 51/51 tests pass.

**Confidence:** Very High (99%) — directly reachable given SW-030's own existing ADC-regular-group-
failure-can-persist finding, mechanical application of the already-validated SW-025 design.

**PIN REMAPPING SUMMARY: NONE.** `Core/Inc/bus_voltage.h`, `Core/Src/bus_voltage.c`,
`Core/Inc/motor_hal.h`, `Core/Src/motor_hal.c`, `Core/Src/foc_controller.c`,
`tests/test_pure_logic.c` only; no `.ioc`/CubeMX file touched.

---

## D-FW-2026-09-12-09 — Follow-up fix: calibration used unchecked/unrefreshed bus voltage at startup and throughout its sweep

**Scope:** the same reviewer found that SW-026's checked bus-voltage acquisition only ever reached
`runCalibrationSequence()`'s voltage-ramp loop — the initial bus-voltage wait loop, the initial
voltage application, and both 128-step sweeps (plus their settling delays, ~2.3s total) all
discarded `MotorHAL_serviceBusVoltage()`'s return, and the runtime freshness gate (SW-026/SW-033)
never applies to `MODE_CALIBRATION` in the first place. A stale cached reading from well before this
attempt started could let the initial wait loop pass without ever confirming a fresh acquisition,
and the sweeps ran their entire duration on whatever the ramp last fetched. Full evidence:
`docs/software_issues.md` SW-034.

**Fix:** every acquisition site in the function now checks the result, reusing the exact
"check-then-`cal_failed`" pattern already established for the ramp loop (SW-023/SW-026) — no new
mechanism invented. The initial wait loop tracks the current acquisition's own success separately
from the voltage magnitude check; the initial voltage-apply guard re-acquires immediately before
use; both sweep loops refresh at the top of every iteration, before that iteration's own voltage
application. All 6 `MotorHAL_serviceBusVoltage()` call sites in the function are now checked
(confirmed by direct grep).

**Build:** `cmake --build --preset Debug` (incremental) — clean, zero warnings, zero errors, link
succeeds. No new host test needed — pure sequencing around an already-tested boolean primitive.

**Confidence:** Very High (99%) — directly confirmed unchecked/unrefreshed call sites, mechanical
fix reusing an already-validated pattern from the same function.

**PIN REMAPPING SUMMARY: NONE.** `Core/Src/foc_controller.c` only; no `.ioc`/CubeMX file touched.

---

## D-FW-2026-09-12-10 — Follow-up fix: encoder recovery still computed elapsed time across an arbitrarily long dropout

**Scope:** the same reviewer found that SW-029's own doc comment made an unverified, and wrong,
claim: that dt computed at the first post-recovery sample was "still the real elapsed time across
the whole gap." It isn't — the raw-cycle subtraction feeding that dt is only valid modulo 2^32
(~26.8s at 160MHz), the exact class of bug SW-025/SW-033 already fixed elsewhere, just not
recognized here at the time. A dropout exceeding that wraps into a plausible-looking but wrong
(falsely small) dt, and `PositionController_update()` divides a real position change by it,
producing a large spurious velocity estimate a torque loop could act on. Full evidence:
`docs/software_issues.md` SW-035.

**Fix:** a new flag (`s_encoder_gap_since_last_position_update`) tracks, every tick, whether
`encoder_ready` was ever false since the last position-loop update; when set, the update reseeds
(`dt=0`, reusing the existing very-first-sample mechanism) instead of differentiating across the
gap. `PositionController_update()`'s own `dt_s > 1e-6f` guard means this single change also
correctly prevents the velocity integrator from ingesting a bogus contribution at the recovery
instant — the reviewer's two concerns (velocity spike, integrator corruption) turned out to share
one root cause and one fix, verified by reading `PositionController_update()`'s actual structure
rather than assumed.

**Explicitly NOT decided or implemented:** the reviewer's further point — whether accumulated
position should be marked invalid and require an explicit recovery action after a long-enough
dropout, rather than silently resuming — is a genuine fault-response-philosophy question (a
threshold, and a recovery-action design, neither of which exists yet) in the same category as
SW-008/SW-019/SW-020. Logged as an open Owner decision, not invented here.

**Build:** `cmake --build --preset Debug` (incremental) — clean, zero warnings, zero errors, link
succeeds. `tests/test_pure_logic.c`'s new `test_encoder_recovery_dt_reseed()` (including a
bug-reproduction case) — 56/56 tests pass.

**Confidence:** High (98%) — directly confirmed the wraparound arithmetic flaw and its reachability
(same verified mechanism as SW-025/SW-033); the "is this fix sufficient for the integrator too"
claim was independently checked against `PositionController_update()`'s actual code rather than
assumed.

**PIN REMAPPING SUMMARY: NONE.** `Core/Src/foc_controller.c`, `tests/test_pure_logic.c` only; no
`.ioc`/CubeMX file touched.

---

## D-FW-2026-09-12-11 — Follow-up fix: ADC recovery failure distinguished internally but never retained/exposed

**Scope:** the same reviewer found that SW-030's new `BUSVOLTAGE_RESULT_RECOVERY_FAILED` value never
survived past the single `BusVoltage_service()` call that produced it — `MotorHAL_serviceBusVoltage()`
collapses every failure into the same boolean/`ERROR_GENERAL` pair, so a genuine
recovery-itself-failed condition (ADSTART possibly still stuck) was indistinguishable from an
ordinary start failure to anything inspecting state afterward. Full evidence:
`docs/software_issues.md` SW-036.

**Fix (partial, by design):** the reviewer's recommendation had two parts. The observability part
("retain an acquisition fault/recovery state and expose the last detailed error") has one
objectively-correct implementation and is done: `bus_voltage.c` now retains the most recent
`BusVoltage_Result` and exposes it via `BusVoltage_getLastResult()`, deliberately kept out of
`motor_hal.h`'s public API (matching SW-015/SW-016's existing layering). The policy part ("choose
either bounded regular-only recovery or a persistent inhibit requiring explicit recovery... full
ADC reinitialization must be coordinated with current sensing and output shutdown") is a genuine
fault-response-philosophy decision — a new failure threshold, a new explicit-recovery mechanism,
and (if ever attempted) a cross-module ADC-reinit sequencing design, none of which exist today and
none of which this pass invents. Logged as an Owner decision, same category as
SW-008/SW-019/SW-020/SW-035.

**Build:** `cmake --build --preset Debug` (incremental) — clean, zero warnings, zero errors, link
succeeds. No new host test — a plain retained-state accessor, not algorithmic logic. 56/56 existing
tests still pass.

**Confidence:** Very High (99%) — directly confirmed the discarded detail; the fix is a minimal,
uncontroversial retain-and-expose addition, with the larger policy question explicitly deferred
rather than guessed at.

**PIN REMAPPING SUMMARY: NONE.** `Core/Inc/bus_voltage.h`, `Core/Src/bus_voltage.c` only; no
`.ioc`/CubeMX file touched.

---

## D-FW-2026-09-12-12 — Follow-up fix: calibration could reserve flash after a different calibration session re-enabled PWM

**Scope:** a further reviewer finding on SW-032's flash-reservation fix: `s_mode ==
MODE_CALIBRATION` alone cannot tell a calibration attempt's own session apart from a DIFFERENT,
later attempt that also happens to be sitting in MODE_CALIBRATION. `HAL_FDCAN_RxFifo0Callback`'s
bounded per-ISR drain loop (`main.c`) can process two queued host requests back-to-back —
IDLE-then-CALIBRATION — while the original attempt is still paused between its own
`MotorHAL_disablePWM()` call and `ModeStateMachine_completeCalibrationAndReserveFlash()`; the
original attempt would then reserve flash and persist its own stale result under the new attempt's
identity, silently clobbering the new attempt in the process. The reviewer also flagged that live
`MotorHAL`/`ConfigStore` state was mutated with the computed result BEFORE this ownership check,
even on the path that discards the result. Full evidence: `docs/software_issues.md` SW-037.

**Fix:** a monotonic `s_calibration_generation` counter (mode_state_machine.c), incremented once
per genuine `MODE_CALIBRATION` dispatch, captured by `FocController_service()` at the exact moment
it launches a `runCalibrationSequence()` call and threaded through every `calibrationAborted()`
check and into `ModeStateMachine_completeCalibrationAndReserveFlash()`, which now requires it to
still match (in addition to the pre-existing mode/flash-op checks) and re-confirms PWM is disabled
inside the same atomic step rather than trusting an earlier, separate disable call to still hold.
`runCalibrationSequence()`'s live-state writes (`MotorHAL_setFluxOffsetRad()`,
`ConfigStore_setPolePairs()`/`setFluxOffsetRad()`) moved to strictly after that ownership
confirmation succeeds — the computed `flux_offset` stays a local variable until then, so a
superseded attempt's result can never reach live state.

**Build:** `cmake --build --preset Debug --clean-first` — clean, zero warnings, zero errors, link
succeeds (46/46 objects). `tests/test_pure_logic.c`'s new
`test_calibration_generation_guards_against_session_confusion()` (including a bug-reproduction case
reconstructing the exact A/B interleaving) — 57/57 tests pass.

**Confidence:** High (98%) — directly traced the exact interleaving via
`HAL_FDCAN_RxFifo0Callback`'s drain loop, `ModeStateMachine_setMode()`'s existing critical-section
structure, and `runCalibrationSequence()`'s call graph; not bench-verified against a real induced
multi-CAN-request race (static trace only).

**PIN REMAPPING SUMMARY: NONE.** `Core/Inc/mode_state_machine.h`, `Core/Src/mode_state_machine.c`,
`Core/Src/foc_controller.c`, `tests/test_pure_logic.c` only; no
`.ioc`/CubeMX file touched.

---

## D-FW-2026-09-12-13 — Follow-up fix: controller resets ran after the flash inhibit was released, racing the 10kHz control ISR

**Scope:** a further reviewer finding on calibration's completion tail: it released the flash-op
inhibit (`ModeStateMachine_endFlashOp()`) and then, from the main loop, directly called
`CurrentController_reset(&s_cc)`/`PositionController_reset(&s_pc)` — each several sequential,
non-atomic field writes. Once the inhibit is released, a CAN-requested energized mode can be
entered immediately, and `FocController_tick()` (the 10kHz TIM1 ISR) can be actively computing
output for that new mode against the same `s_cc`/`s_pc` structures the main loop is still zeroing —
a torn-write hazard, and a risk of clobbering state the ISR had only just established for the new
mode. Full evidence: `docs/software_issues.md` SW-038.

**Fix:** re-read `FocController_tick()` in full before choosing a synchronization mechanism, and
found the codebase already implements the reviewer's own first-choice recommendation ("make the
control ISR own controller resets") generically, for every mode transition: `if (mode !=
s_prev_mode) { CurrentController_reset(...); PositionController_reset(...); s_prev_mode = mode; }`,
evaluated every tick inside the ISR's own single execution context. Since
`ModeStateMachine_completeCalibrationAndReserveFlash()` already transitions `s_mode` to MODE_IDLE
atomically, well before the flash write even starts, that existing mechanism already performs the
correct reset on the very next tick — tens of milliseconds before the tail's own call was ever
reached. The tail's direct call was therefore not a case needing a new synchronization primitive;
it was simply redundant, and the redundancy was the entire defect. Fixed by deleting it, not by
fencing it — this removes the race outright rather than narrowing its window or adding a recurring
critical-section cost to the 10kHz path for a call that was never necessary.

**Build:** `cmake --build --preset Debug --clean-first` — clean, zero warnings, zero errors, link
succeeds (46/46 objects). No new host test (a redundant-call deletion, not new decision logic) —
57/57 existing tests still pass.

**Confidence:** Very High (99%) — directly confirmed both reset functions' non-atomic multi-field
writes and `FocController_tick()`'s pre-existing, sufficient mode-change-triggered reset logic by
reading their full bodies; not bench-verified against real ISR/main-loop timing.

**PIN REMAPPING SUMMARY: NONE.** `Core/Src/foc_controller.c` only; no `.ioc`/CubeMX file touched.

---

## D-FW-2026-09-12-14 — Follow-up fix: calibration held energized, unmonitored 100-500 ms settling intervals

**Scope:** a further reviewer finding: four blocking `HAL_Delay()` calls inside
`runCalibrationSequence()` (three 500ms settles, one 100ms per-ramp-step delay) held an
already-applied open-loop voltage on the motor for the entire delay with nothing re-checking
bus-voltage acquisition, encoder health, or a mid-hold abort/supersession request until the delay
had fully elapsed — up to 500ms of energized time on stale/unverified data in the worst case. The
ordinary per-tick freshness gate in `FocController_tick()` doesn't help, since `MODE_CALIBRATION`
bypasses that output path entirely. Full evidence: `docs/software_issues.md` SW-039.

**Fix:** a new `calibrationServiceWait()` helper chunks each delay into 10ms pieces and re-checks
abort/generation, bus-voltage acquisition, and (parameterized per call site) encoder freshness
after every chunk, stopping immediately on the first failure rather than running to completion —
"the applied voltage is removed within the chosen software response budget, rather than after the
full delay," the reviewer's own verification framing. Encoder checking is enabled only for the two
settles that immediately precede sweep sampling (the ramp-stage holds don't consume an encoder
sample anywhere in this function).

**Build:** `cmake --build --preset Debug --clean-first` — clean, zero warnings, zero errors, link
succeeds (46/46 objects). `tests/test_pure_logic.c`'s new
`test_calibration_service_wait_detects_mid_hold_failures()` (including a bug-reproduction case
showing a failure at chunk 3 of 50 is caught immediately, versus the old behavior's equivalent of
never checking before all 50 chunks elapse) — 65/65 tests pass.

**Confidence:** Very High (99%) — directly confirmed all four delay sites and the absence of any
intervening check via direct read of `runCalibrationSequence()`'s full body; not bench-verified
against a real induced mid-hold acquisition/encoder failure.

**PIN REMAPPING SUMMARY: NONE.** `Core/Src/foc_controller.c`, `tests/test_pure_logic.c` only; no
`.ioc`/CubeMX file touched.

---

## D-FW-2026-09-12-15 — Follow-up fix: encoder recovery avoided the false delta but resumed control using stale velocity and integrators

**Scope:** a further reviewer finding on SW-035's dt-reseed fix: reseeding `dt_s=0` across an
encoder gap correctly stops a false velocity SPIKE, but leaves `velocity_measured` at its
pre-dropout value with nothing marking it stale — `PositionController_update()`'s velocity-error/
torque cascade then used that stale value immediately on the recovery tick (the reviewer's own
example: 20 rad/s retained even though the motor actually stopped during the dropout), and
`velocity_integrator` was left untouched rather than reconciled. Separately, `FocController_tick()`'s
output gate only checked `encoder_ready`, so MODE_POSITION/MODE_VELOCITY output could resume up to
`FOC_POSITION_LOOP_DECIM-1` ticks before the decimated update that actually re-evaluates velocity
even ran. This session's own earlier SW-035 write-up claimed both concerns were solved by the same
fix — that claim was incomplete; corrected in place, see `docs/software_issues.md` SW-035's new
"PARTIALLY SUPERSEDED" note and the full SW-040 entry.

**Fix:** a new `PositionController.velocity_valid` field, true only immediately after a real
(`dt_s > 1e-6f`) finite-difference velocity computation. The velocity-error/torque cascade in
`PositionController_update()` now requires it (in addition to mode), skipping entirely rather than
substituting any value while it's false — `velocity_measured` is never replaced with an assumed
zero, and `torque_setpoint`/`velocity_integrator` simply hold their last values until a genuine
second sample lands. `FocController_tick()`'s commutated-output gate gained a matching
`velocity_feedback_ready` condition scoped to MODE_POSITION/MODE_VELOCITY specifically, closing the
"output can resume before the recovered update runs" gap directly at the output stage.

**Explicitly NOT decided:** whether a sufficiently long dropout should require an explicit recovery
action rather than silently resuming once feedback looks healthy again — SW-035's own still-open
Owner decision, unchanged and not re-litigated here; this fix makes the short-term (one decimation
period) recovery window correct regardless of how that question is eventually settled.

**Build:** `cmake --build --preset Debug --clean-first` — clean, zero warnings, zero errors, link
succeeds (46/46 objects). `tests/test_pure_logic.c`'s new
`test_position_controller_velocity_validity_gates_recovery()` (including a bug-reproduction case
built from the reviewer's own 20 rad/s example) — 71/71 tests pass.

**Confidence:** High (98%) — directly confirmed the retained-stale-value and premature-output-resume
mechanisms by reading `PositionController_update()`'s and `FocController_tick()`'s full relevant
bodies; not bench-verified against a real induced dropout-then-recovery with genuine motion.

**PIN REMAPPING SUMMARY: NONE.** `Core/Inc/position_controller.h`, `Core/Src/position_controller.c`,
`Core/Src/foc_controller.c`, `tests/test_pure_logic.c` only; no `.ioc`/CubeMX file touched.

---

## D-FW-2026-09-12-16 — Follow-up fix: ADC recovery-failure history was overwritten by the next start failure

**Scope:** a further reviewer finding on SW-036's `s_last_result`: it retains only the single most
recent `BusVoltage_service()` call's outcome, so a genuine `BUSVOLTAGE_RESULT_RECOVERY_FAILED` is
silently overwritten by the very next call's predictable `BUSVOLTAGE_RESULT_START_FAILED` (ADSTART
stayed stuck, so the next `HAL_ADC_Start()` fails too) — losing the more serious condition entirely
unless observed within the single call's window. Full evidence: `docs/software_issues.md` SW-041.

**Fix:** a second, independently-latched fact (`s_recovery_ever_failed` +
`s_recovery_failure_tick_cycles`, exposed via `BusVoltage_hasRecoveryEverFailed()`/
`BusVoltage_getRecoveryFailureTickCycles()`) that a later call's own result cannot overwrite —
`BusVoltage_getLastResult()` is unchanged and still reports the latest call's outcome exactly as
SW-036 left it.

**Explicitly NOT decided:** the reviewer's own recommendation named this an Owner decision (clear
only via documented recovery/acknowledgment vs. auto-clear; escalate to a persistent inhibit vs.
stay a passive diagnostic) — the SAME open question SW-036 already logged, not a new one, and not
re-decided here: the new latch is never auto-cleared and no acknowledge/clear function is provided.

**Build:** `cmake --build --preset Debug --clean-first` — clean, zero warnings, zero errors, link
succeeds (46/46 objects). No new host test (a retained-state latch, matching SW-036's own
disposition) — 71/71 existing tests still pass.

**Confidence:** Very High (99%) — directly confirmed the overwrite mechanism by reading
`BusVoltage_service()`'s full body; the fix is a minimal, uncontroversial latch addition with the
policy question explicitly deferred rather than guessed at.

**PIN REMAPPING SUMMARY: NONE.** `Core/Inc/bus_voltage.h`, `Core/Src/bus_voltage.c` only; no
`.ioc`/CubeMX file touched.

---

## D-FW-2026-09-12-17 — Follow-up fix: normal repeated encoder samples interrupted position/velocity output

**Scope:** a regression in SW-040, caught by a further reviewer finding: this board's AS5600L I2C
poll cadence (~800-900us) is slower than the decimated position loop's own nominal period
(~500us), so it is ordinary for two consecutive decimated ticks to see the identical
`sample_tick_cycles` (no gap — `encoder_ready` stays true throughout). That case computed
`elapsed_cycles=0` the same way a genuine post-gap reseed does, and SW-040's `velocity_valid =
(dt_s > 1e-6f)` rule couldn't tell them apart — incorrectly invalidating velocity, and suppressing
MODE_POSITION/MODE_VELOCITY output, on roughly every other decimated tick under ordinary operation.
Full evidence: `docs/software_issues.md` SW-042.

**Fix:** a `new_sample_since_last_update` check (bit-exact comparison of `sample_tick_cycles`
against the position loop's own last-consumed value) added to the decimated block's existing gate,
alongside the already-existing gap/first-sample conditions. When none of the three hold, the
decimated tick now does nothing at all — `PositionController_update()` isn't called, so
`velocity_valid`, `torque_setpoint`, and `i_q_target` all simply hold their last values, exactly the
reviewer's own recommendation ("retain the last valid velocity and held command without
recomputing the derivative or accumulating the velocity integrator").

**Build:** `cmake --build --preset Debug --clean-first` — clean, zero warnings, zero errors, link
succeeds (46/46 objects). `tests/test_pure_logic.c`'s new
`test_position_loop_distinguishes_repeated_sample_from_reseed()` reproduces the reviewer's own
A→B→B→C verification scenario exactly, plus a bug-reproduction case — 77/77 tests pass.

**Confidence:** Very High (99%) — directly confirmed both the timing relationship
(`position_controller.h`'s own documented AS5600L estimate vs. `FOC_POSITION_LOOP_DECIM`'s nominal
period) and the exact code path by reading `FocController_tick()`'s full decimated block; not
bench-verified against this board's real I2C timing.

**PIN REMAPPING SUMMARY: NONE.** `Core/Src/foc_controller.c`, `tests/test_pure_logic.c` only; no
`.ioc`/CubeMX file touched.

---

## D-FW-2026-09-12-18 — Follow-up fix: encoder loss did not immediately invalidate the velocity-ready flag

**Scope:** a residual gap in SW-040/SW-042's design, caught by a further reviewer finding:
`s_pc.velocity_valid` is only ever written from inside `PositionController_update()`, which only
runs on a decimated tick when `encoder_ready` is true — so a loss shorter than one decimation
period (up to 4 ticks, ~400us) recovering entirely between two decimated updates never touched
`velocity_valid` at all. Output was correctly suppressed by `!encoder_ready` during the loss, but
the instant `encoder_ready` recovered, `velocity_valid` was still whatever it was before the loss,
letting output resume immediately on the previous torque/current target rather than waiting for the
position loop's own recovery reseed. Full evidence: `docs/software_issues.md` SW-043.

**Fix:** `s_pc.velocity_valid = 0U;` added to the existing unconditional per-tick
`if (!encoder_ready) { s_encoder_gap_since_last_position_update = 1U; ... }` branch in
`foc_controller.c` — invalidates immediately, every tick the loss is observed, mirroring that
existing flag's own per-tick latch exactly. Verified this cannot interfere with SW-042's
"ordinary duplicate sample" fix: SW-042's case never sets `encoder_ready` false in the first place,
so the two fixes operate on disjoint conditions.

**Build:** `cmake --build --preset Debug --clean-first` — clean, zero warnings, zero errors, link
succeeds (46/46 objects). `tests/test_pure_logic.c`'s new
`test_encoder_loss_immediately_invalidates_velocity()` (including a bug-reproduction case) — 82/82
tests pass.

**Confidence:** Very High (99%) — directly confirmed the gap by reading every place
`s_pc.velocity_valid` is read/written in the codebase; not bench-verified against every possible
position-decimator-phase alignment of an injected loss/recovery.

**PIN REMAPPING SUMMARY: NONE.** `Core/Src/foc_controller.c`, `tests/test_pure_logic.c` only; no
`.ioc`/CubeMX file touched.

---

## D-FW-2026-09-12-19 — Follow-up fix: a failed pre-sweep settling check could still start the forward calibration sweep

**Scope:** the pre-forward-sweep `calibrationServiceWait()` correctly sets `cal_failed` on a
bus-voltage or encoder failure during that settle, but the forward sweep's own `for` loop condition
checked only `!cal_aborted` — `!cal_failed` was missing, unlike the backward loop just below it,
which already checks both. A transient failure that cleared before the loop's own first-iteration
checks ran would let the forward sweep proceed to command a full sequence of real open-loop
voltages — persistence stayed blocked by existing downstream gates, but continued commanded motion
after an already-detected failure is a defect regardless. Full evidence: `docs/software_issues.md`
SW-044.

**Fix:** added `&& !cal_failed` to the forward loop's condition, bringing it in line with the
backward loop's own pre-existing, identical pattern.

**Build:** `cmake --build --preset Debug --clean-first` — clean, zero warnings, zero errors, link
succeeds (46/46 objects). No new host test — the underlying `!cal_aborted && !cal_failed` energize
rule is already characterized by SW-023's existing `test_calibration_failed_blocks_energizing()` —
82/82 existing tests still pass.

**Confidence:** Very High (99%) — a direct, minimal one-line fix matching an existing sibling
pattern one loop away in the same function.

**PIN REMAPPING SUMMARY: NONE.** `Core/Src/foc_controller.c` only; no `.ioc`/CubeMX file touched.

---

## D-FW-2026-09-12-20 — Follow-up fix: superseded calibration could still change the replacement session's outputs (previously reported, still open after SW-037/SW-038)

**Scope:** SW-037/SW-038 closed the ownership race for flash persistence and for the redundant
controller reset, but the reviewer identified that the completion tail's other output-affecting
writes remained ungated: the unconditional "release the motor" neutral duty/pole_pairs restore, the
`cal_aborted`/`cal_failed` paths' flux_offset restore, and a separate, unprotected early
`MotorHAL_disablePWM()` call that ran BEFORE `ModeStateMachine_completeCalibrationAndReserveFlash()`'s
own ownership check. A superseded attempt A could therefore still corrupt a genuinely active
attempt B's PWM/duty/parameters, even though persistence itself was already correctly refused. Full
evidence: `docs/software_issues.md` SW-045.

**Fix:** the reviewer's own closing point — "a separate ownership check followed by an unprotected
write would retain the race" — ruled out a plain guard-then-write shortcut. A new
`ModeStateMachine_releaseCalibrationOutputsIfCurrent()` makes the ownership check and every
output write (neutral duty, pole_pairs/flux_offset restore) ONE atomic step, called first, before
anything else in the tail. The separate early `MotorHAL_disablePWM()` call is removed entirely —
redundant with `ModeStateMachine_completeCalibrationAndReserveFlash()`'s own atomic, ownership-gated
disablePWM(), and it was the specific mechanism enabling "disables PWM before the ownership check."

**Explicitly bounded, not eliminated:** the `cal_failed` path's `ModeStateMachine_setErrorBits()`/
`setMode(MODE_IDLE)` calls run a few instructions after the atomic release, not inside the same
critical section — a residual, few-instruction-scale window remains there, qualitatively different
from the sweep- or flash-write-duration windows this fix closes. Logged, not silently accepted.

**Build:** `cmake --build --preset Debug --clean-first` — clean, zero warnings, zero errors, link
succeeds (46/46 objects). `tests/test_pure_logic.c`'s new
`test_calibration_release_outputs_guards_against_session_confusion()` (including a
bug-reproduction case reconstructing the A/B interleaving) — 86/86 tests pass.

**Confidence:** High (98%) — directly traced the exact interleaving and confirmed every unguarded
write by reading `runCalibrationSequence()`'s full tail; not bench-verified against a real induced
replacement-session transition at each completion-tail output operation.

**PIN REMAPPING SUMMARY: NONE.** `Core/Inc/mode_state_machine.h`, `Core/Src/mode_state_machine.c`,
`Core/Src/foc_controller.c`, `tests/test_pure_logic.c` only; no `.ioc`/CubeMX file touched.

---

## D-FW-2026-09-13-01 — Follow-up fix: rejected calibration completion could leave the temporary zero flux offset active (previously reported, still open after SW-045)

**Scope:** `runCalibrationSequence()` temporarily overrides the live pole_pairs/flux_offset to
`(1, 0.0)` for its entire sweep (a raw-mechanical-angle substitute). SW-045's
`ModeStateMachine_releaseCalibrationOutputsIfCurrent()` restores the original values only when
ownership is confirmed still current, reasoning that "whoever now owns the transition owns the
resulting state" — correct only when the new owner is ANOTHER calibration attempt (which
overwrites these values itself, unconditionally, before ever using them). If the mode changed to
something that is not calibration at all, nothing else in this codebase ever restores them, so the
live flux offset stays stuck at 0 indefinitely while `calibration_valid` still correctly claims a
good persisted record exists — a subsequently-entered closed-loop mode would then commutate using
the wrong (temporary) values with nothing detecting the mismatch. Full evidence:
`docs/software_issues.md` SW-046.

**Fix:** `ModeStateMachine_releaseCalibrationOutputsIfCurrent()` now distinguishes three outcomes,
still inside the same atomic step as before: (1) ownership confirmed — restore everything
including duty; (2) superseded by a DIFFERENT calibration attempt (mode still MODE_CALIBRATION,
generation mismatched) — restore nothing, that attempt owns its own setup; (3) mode is no longer
MODE_CALIBRATION at all — restore pole_pairs/flux_offset (not duty, which the new mode already
owns), since nothing else ever will.

**Explicitly considered and declined:** the recommendation's alternative option ("prefer local
calibration parameters rather than temporarily changing live commutation parameters") would mean
redesigning the sweep's own open-loop angle computation, not just its cleanup path — out of
proportion to a missing-restore defect; the restore-based fix was chosen instead, extending
SW-045's existing mechanism exactly as recommended.

**Build:** `cmake --build --preset Debug --clean-first` — clean, zero warnings, zero errors, link
succeeds (46/46 objects). `tests/test_pure_logic.c`'s new
`test_calibration_release_restores_parameters_even_when_superseded()` (including a
bug-reproduction case) — 92/92 tests pass.

**Confidence:** Very High (99%) — directly confirmed via `runCalibrationSequence()`'s own
unconditional top-of-function override and a full read of every `ModeStateMachine_setMode()` case
showing none of the non-calibration modes touch pole_pairs/flux_offset; not bench-verified against
a real induced rejection with a subsequent closed-loop mode entry.

**PIN REMAPPING SUMMARY: NONE.** `Core/Inc/mode_state_machine.h`, `Core/Src/mode_state_machine.c`,
`Core/Src/foc_controller.c`, `tests/test_pure_logic.c` only; no `.ioc`/CubeMX file touched.

---

## D-FW-2026-09-13-02 — Fix: controller voltage limit did not account for the final duty clamp (newly identified, pre-existing)

**Scope:** `current_controller.c`'s `v_limit = v_bus * FOC_ONE_OVER_SQRT3_F` (and three matching
voltage-override ceilings in `foc_controller.c`) implicitly assume the final PWM stage can realize
any duty in `[0, 1]`, but `applyPhaseVoltages()` clamps duty to `[0.02, 0.98]` — a real, physically
enforced margin. Reproduced the reviewer's own numerical example exactly with the actual
production formulas: `v_bus=24V`, a 30-degree vector at the old ceiling produces centered phase
commands `+12V/0V/-12V`, clipped by the duty clamp to a realized `23.04V` of the requested `24V`.
The anti-windup saturation check uses the SAME uncorrected ceiling, so it never recognized this
actuator-stage clipping as saturation. Full evidence: `docs/software_issues.md` SW-047.

**Fix:** adopted the recommendation's conservative, angle-independent bound directly: new
`FOC_DUTY_MARGIN_FACTOR_F` (`= FOC_DUTY_MAX_F - FOC_DUTY_MIN_F` = 0.96) and
`FOC_REALIZABLE_VOLTAGE_FRACTION_F` (`= FOC_ONE_OVER_SQRT3_F * FOC_DUTY_MARGIN_FACTOR_F`) in
`foc_math.h` (the duty-clamp constants moved there from `foc_controller.c` so
`current_controller.c` can share them). Every `v_bus * FOC_ONE_OVER_SQRT3_F` ceiling in the
codebase — `current_controller.c`'s `v_limit` (both the anti-windup check and the output clamp
already shared this one field, so consistency follows automatically) and `foc_controller.c`'s
three voltage-override modes — now uses the corrected fraction.

**Explicitly not implemented (logged as future refinement):** an exact angle-dependent realizable-
voltage limit, and feeding real modulation saturation back into anti-windup — both more precise
than the conservative bound but requiring additional design work disproportionate to this Medium-
severity finding; the conservative bound already closes the actual defect.

**Build:** `cmake --build --preset Debug --clean-first` — clean, zero warnings, zero errors, link
succeeds (46/46 objects). `tests/test_pure_logic.c`'s new
`test_voltage_limit_accounts_for_duty_clamp()` reproduces the reviewer's exact worked example via
the real production `FOC_invParkTransform()`/`FOC_invClarkSVPWM()` formulas, confirms the fix at
that angle, and sweeps a full 360-degree rotation confirming no angle requires duty clipping at the
new ceiling — 96/96 tests pass.

**Confidence:** High (98%) — directly reproduced the reviewer's numerical example with the actual
production math and confirmed the fix across a full angular sweep, not just the single example.

**PIN REMAPPING SUMMARY: NONE.** `Core/Inc/foc_math.h`, `Core/Src/current_controller.c`,
`Core/Src/foc_controller.c`, `tests/test_pure_logic.c` only; no `.ioc`/CubeMX file touched.

---

## D-FW-2026-09-13-03 — Fix: replacement calibration inherited temporary parameters from the cancelled attempt (previously reported, still open after SW-046)

**Scope:** SW-046's `mode_is_calibration` special case withheld the pole_pairs/flux_offset restore
whenever ownership was lost to ANOTHER calibration attempt B, reasoning B would overwrite these
values itself before using them. A further reviewer finding caught that `runCalibrationSequence()`
also READS the live values first (as B's own "prior" rollback capture) before overwriting them —
withholding the restore hands B the cancelled attempt A's temporary (1, 0.0) values as if they were
the true prior calibration, corrupting B's own sweep math and, if B's checks pass, its persisted
result. Full evidence: `docs/software_issues.md` SW-048.

**Fix:** removed the `mode_is_calibration` special case entirely — `pole_pairs`/`flux_offset` are
now restored unconditionally whenever ownership is lost, for any reason. Verified this is always
safe (not just safe-enough): two `runCalibrationSequence()` calls are provably serialized (both
dispatched from the same single-threaded `FocController_service()` call site), so restoring the
true values here can never race a different attempt's own capture, which provably has not run yet.
Only the duty restore remains conditional on still owning the session.

**Build:** `cmake --build --preset Debug --clean-first` — clean, zero warnings, zero errors, link
succeeds (46/46 objects). Updated the existing SW-046 test to assert the corrected outcome, and
added a new test directly simulating the reviewer's own suggested software test (pole_pairs=14,
nonzero offset, replace A mid-sweep, confirm B captures 14 and the original offset) — 99/99 tests
pass.

**Confidence:** Very High (99%) — directly re-derived SW-046's own reasoning from first principles
and confirmed it was incomplete (addressed only what the new attempt writes, not what it reads
first); not bench-verified against a real induced replacement-session interleave with a subsequent
successful replacement attempt.

**PIN REMAPPING SUMMARY: NONE.** `Core/Inc/mode_state_machine.h`, `Core/Src/mode_state_machine.c`,
`Core/Src/foc_controller.c`, `tests/test_pure_logic.c` only; no `.ioc`/CubeMX file touched.

---

## D-FW-2026-09-13-04 — Fix: closed-loop operation could begin before cancelled calibration restored parameters

**Scope:** SW-045/046/048 correctly close the race around RESTORING pole_pairs/flux_offset once a
calibration attempt ends, but a further reviewer finding identified a deeper gap: the temporary
substitution stays live for the sweep's entire blocking duration, and a racing CAN request can
already move `s_mode` into a previously-calibrated, now-legally-reachable closed-loop mode well
before this main-loop-blocking sequence ever notices the abort and restores. The very next 10kHz
tick then commutates using the wrong (temporary) parameters, applying real, physically-wrong
current — restoring the correct values eventually does not undo whatever incorrect control action
already happened during that window. Full evidence: `docs/software_issues.md` SW-049.

**Fix:** a new `s_calibration_params_pending_cleanup` flag (mode_state_machine.c), matching this
codebase's own existing `s_flash_op_in_progress` pattern almost exactly: set by
`ModeStateMachine_beginCalibrationParamOverride()` immediately before `runCalibrationSequence()`
overrides the live parameters, and cleared atomically together with the actual restore inside the
already-required `ModeStateMachine_releaseCalibrationOutputsIfCurrent()`. The closed-loop/override
group's readiness gate now also requires this flag clear, refusing entry with the existing
`ERROR_NOT_READY` bit. Deliberately does not gate MODE_CALIBRATION's own entry (already correctly
handled via the separate generation mechanism) or MODE_DAMPING (zero-duty, parameter-independent by
design).

**Build:** `cmake --build --preset Debug --clean-first` — clean, zero warnings, zero errors, link
succeeds (46/46 objects). Traced every exit path in `runCalibrationSequence()` after the flag is
set, confirming all reach the release function first. `tests/test_pure_logic.c`'s new
`test_readiness_gate_blocks_during_calibration_param_override()` (including a bug-reproduction
case) — 103/103 tests pass.

**Confidence:** High (98%) — directly traced the exact race and confirmed the new inhibit's
scoping decisions against every relevant mode-entry case; not bench-verified against a real induced
IDLE-to-CURRENT transition injected during each blocking calibration stage.

**PIN REMAPPING SUMMARY: NONE.** `Core/Inc/mode_state_machine.h`, `Core/Src/mode_state_machine.c`,
`Core/Src/foc_controller.c`, `tests/test_pure_logic.c` only; no `.ioc`/CubeMX file touched.

---

## D-FW-2026-09-13-05 — Fix: failed calibration could still force a replacement session into IDLE (already acknowledged, now closed)

**Scope:** SW-045's own "Remaining limitations" already named this exact residual and left it open
as an accepted short window: every calibration-failure exit reported the error and forced
`MODE_IDLE` via two separate, unprotected calls, with no ownership check covering the gap between
them. A further reviewer finding pressed on this directly and requested an audit of every
calibration-failure exit for the same pattern — which surfaced two ADDITIONAL vulnerable sites
beyond the one already flagged (the bus-voltage-wait-timeout and encoder-freshness-check exits), plus
confirmed a fourth candidate site (the persistence save-failure branch) is already safe as-is,
structurally protected by the still-held flash-op reservation. Full evidence:
`docs/software_issues.md` SW-050.

**Fix:** a new `ModeStateMachine_failCalibrationIfCurrent()` combines ownership verification,
output shutdown (PWM disable, with the same emergency-disable fallback used elsewhere), failure
reporting, and the MODE_IDLE transition into one atomic operation, matching
`ModeStateMachine_completeCalibrationAndReserveFlash()`'s own established shape. Applied at all
three vulnerable exits in `runCalibrationSequence()`, replacing the separate
`setErrorBits()`/`setMode()` pair at each.

**Build:** `cmake --build --preset Debug --clean-first` — clean, zero warnings, zero errors, link
succeeds (46/46 objects). `tests/test_pure_logic.c`'s two new tests mirror the ownership decision
(with a bug-reproduction case) and directly simulate the reviewer's own suggested software test
("start B immediately after A's release helper returns; A's failure handling must not alter B's
mode or outputs") — 109/109 tests pass.

**Confidence:** Very High (99%) — directly audited every calibration-failure exit as the
recommendation requested, confirming both the two newly-found vulnerable sites and the one
already-safe site's own protecting mechanism; not bench-verified against a real induced
replacement-session interleave landing in this specific gap.

**PIN REMAPPING SUMMARY: NONE.** `Core/Inc/mode_state_machine.h`, `Core/Src/mode_state_machine.c`,
`Core/Src/foc_controller.c`, `tests/test_pure_logic.c` only; no `.ioc`/CubeMX file touched.

---

## D-FW-2026-09-13-06 — Fix: the corrected voltage limit still did not protect raw ABC override from clipping

**Scope:** SW-047's `FOC_REALIZABLE_VOLTAGE_FRACTION_F` correction was applied uniformly to all
three voltage-override modes, but `MODE_VABC_OVERRIDE` deliberately bypasses the centered SVPWM
technique that correction's 0.96 margin was actually derived against. A further reviewer finding
identified two compounding reasons this doesn't protect that mode: an uncentered command has a
worse peak-phase-to-magnitude ratio than a centered one (reproduced the reviewer's own
`(12,-6,-6)V` example exactly: Clarke-equivalent magnitude 12V reads as safe under the 13.302V
limit, yet duty_a still clips), and the Clarke transform is mathematically blind to any
common-mode component added equally to all three phases. Full evidence: `docs/software_issues.md`
SW-051.

**Fix:** replaced `MODE_VABC_OVERRIDE`'s Clarke-transform-equivalent-magnitude check with a direct
peak-per-phase-voltage check (`v_phase_limit = v_bus * (FOC_DUTY_MARGIN_FACTOR_F * 0.5f)`), scaling
all three phases uniformly (preserving the existing shape-preserving philosophy) if the worst phase
exceeds this limit. Deliberately did not introduce centering into this path, matching the
recommendation's explicit instruction and this mode's own pre-existing rationale for staying
uncentered.

**Build:** `cmake --build --preset Debug --clean-first` — clean, zero warnings, zero errors, link
succeeds (46/46 objects). `tests/test_pure_logic.c`'s new
`test_vabc_override_uses_peak_phase_realizability_check()` reproduces the reviewer's exact worked
example plus a separate common-mode-component case — 116/116 tests pass.

**Confidence:** Very High (99%) — directly reproduced both failure modes the reviewer identified
(worse peak-to-magnitude ratio, and common-mode blindness) and confirmed the fix closes both; not
bench-verified against real hardware (a pure control-math correction).

**PIN REMAPPING SUMMARY: NONE.** `Core/Src/foc_controller.c`, `tests/test_pure_logic.c` only; no
`.ioc`/CubeMX file touched.

---

## D-FW-2026-09-13-07 — Fix: a cancelled calibration could begin overriding parameters after another mode had started

**Scope:** SW-049's `s_calibration_params_pending_cleanup` closes the window around restoring
calibration's temporary parameters, but the function that actually SETS that flag and applies the
substitute, `ModeStateMachine_beginCalibrationParamOverride()`, had no ownership check of its own —
a bare, unconditional write. A further reviewer finding traced how a blocking encoder poll between
calibration's last ownership check and this call gives a racing CAN request room to move a
previously-calibrated unit into a closed-loop mode before the pending-cleanup flag is ever set,
after which the stale calibration attempt applies its temporary substitute directly on top of that
now-active mode's live parameters. Full evidence: `docs/software_issues.md` SW-052.

**Fix:** `ModeStateMachine_beginCalibrationParamOverride()` now takes `expected_generation` and
atomically re-verifies ownership before setting the flag and applying the substitute, together, in
one critical section — matching this file's established atomic-operation shape. Returns 0 (nothing
touched) if a different mode/attempt already owns the controller.

**Build:** `cmake --build --preset Debug --clean-first` — clean, zero warnings, zero errors, link
succeeds (46/46 objects). `tests/test_pure_logic.c`'s new
`test_calibration_param_override_guards_against_session_confusion()` — 122/122 tests pass (combined
with D-FW-2026-09-13-08's own new test).

**Confidence:** Very High (99%) — directly traced the exact race via the blocking encoder poll and
confirmed the fix closes it.

**PIN REMAPPING SUMMARY: NONE.** `Core/Inc/mode_state_machine.h`, `Core/Src/mode_state_machine.c`,
`Core/Src/foc_controller.c`, `tests/test_pure_logic.c` only; no `.ioc`/CubeMX file touched.

---

## D-FW-2026-09-13-08 — Fix: an obsolete calibration could still write non-neutral duty into its replacement session

**Scope:** every prior fix in this ownership-race series protected calibration's entry, cleanup,
and parameter-override steps, but the sweep/ramp loops' own per-iteration open-loop duty commands
were never brought under the same discipline — each iteration checks ownership once at the top,
then performs blocking operations before the actual duty write. A further reviewer finding showed a
stale attempt's unprotected write can overwrite a brand-new attempt's just-established neutral
duty, and — because cleanup deliberately never touches duty on the "not ours" path — nothing
corrects this before the new attempt's own current-offset calibration samples "zero-current" ADC
offsets while the stale voltage command is still applied, corrupting that calibration step
entirely. Full evidence: `docs/software_issues.md` SW-053.

**Fix:** `applyPhaseVoltages()`'s conversion logic was split into a pure `computePhaseDuty()`
helper, shared by the existing real-time path and a new `applyCalibrationPhaseVoltagesIfCurrent()`,
which routes the duty write through a new atomic `ModeStateMachine_setCalibrationDutyIfCurrent()`.
`openLoopSetAngleVoltage()` and all four of its call sites now check this result and treat failure
exactly like `calibrationAborted()` returning true. Verified via PRIMASK's own priority-independent
exclusion that once a new attempt's mode-entry atomically establishes neutral duty together with
its generation increment, a stale attempt's later write can never corrupt it again, regardless of
interleaving order — and confirmed every new critical section wraps only a fast register write,
never an ADC poll, I2C transaction, or delay, per the recommendation's explicit instruction.

**Build:** `cmake --build --preset Debug --clean-first` — clean, zero warnings, zero errors, link
succeeds (46/46 objects). Confirmed no stray unguarded `openLoopSetAngleVoltage()` call sites
remain. `tests/test_pure_logic.c`'s new
`test_calibration_duty_write_guards_against_session_confusion()` — 122/122 tests pass.

**Confidence:** High (98%) — directly traced the reviewer's own forward-sweep scenario and
confirmed the atomicity argument for why the fix is complete, not merely narrowed; not
bench-verified against a real induced replacement-session entry landing in this specific gap.

**PIN REMAPPING SUMMARY: NONE.** `Core/Inc/mode_state_machine.h`, `Core/Src/mode_state_machine.c`,
`Core/Src/foc_controller.c`, `tests/test_pure_logic.c` only; no `.ioc`/CubeMX file touched.
