# agentic-fw-verification

Firmware for a custom STM32G431 FOC motor controller, **verified on real hardware by an AI agent working under written rules**, with the bench automation, test plans, and an honest record of what has not been tested.

Claude Code builds, flashes, runs bench tests, and files findings. A human owner does the lab work (wiring, fixtures, power) and is present at every powered run.

> **Status (December 2026):** no-load bench testing on one board. Loaded runs, thermal behavior, and a real stall are **not yet tested**. See [`docs/FINAL_VERIFICATION_REPORT.md`](docs/FINAL_VERIFICATION_REPORT.md), which says "NOT FINAL" on purpose.

![Bench rig block diagram](docs/images/bench_rig.png)

*The bench: a Windows host runs Claude Code, which drives two controller boards through ST-LINK probes, a relay board, a USB-CAN adapter, and a Saleae analyzer.*

## The Owner Console

The AI roles read and write a shared library. The owner's console is a small dashboard over that library: which role is active, and what the humans must answer or do at the bench.

![Owner Console overview](docs/images/owner_console_overview.png)

Testing sat paused for **29 days** waiting on one answer from the owner: L8, a yes/no confirmation that the gearbox was built as designed, which sets the current ceiling (yes keeps 1.0 A, no or unsure caps it at 0.5 A). It is a one-person project, and a human in the loop is slow. The tooling is built to show that, not hide it.

![L8 gearbox build confirmation, the blocker](docs/images/owner_console_l8_blocker.png)

More of the queue:

![Hard questions and lab tasks](docs/images/owner_console_hard_questions.png)

![Low priority items](docs/images/owner_console_low_priority.png)

The roles behind it:

![Cross-functional roles](docs/images/org_roles_cross_functional.png)

![Specialist roles](docs/images/org_roles_specialist.png)

Their rules and records are in the companion repo [`ai-engineering-org-kit`](https://github.com/sketch386/ai-engineering-org-kit).

**Simulation, not bench data.** This is a simulated dynamometer rig the owner had Claude build as a visualization idea. Nothing in it is measured, and it is not part of the test evidence.

![Simulated dynamometer rig](docs/images/dynamometer_simulation.png)


## What is in here

- Clean-sheet FOC firmware for the STM32G431CBU6 and a custom board (STDRIVE101 gate driver, AS5600L encoder, CAN). Not a port of the Berkeley Humanoid Lite reference firmware.
- Bench automation: relay-controlled power cycling and bus faults, two ST-LINK probes, a Saleae logic analyzer driven from Claude Code, host-emulator tests over SWD.
- A full trail from plan to run to result to fix: test plans, campaign reports, a test index, and decision records tied to commits.

## The bench rig

The diagram is at the top of this page. Its source is below.

<details>
<summary>Diagram source (Mermaid)</summary>

```mermaid
flowchart TD
  host["Host PC (Windows)<br/>Claude Code, scripts, build"]
  stl["2x ST-LINK V3SET<br/>one per board, SWD"]
  relay["Arduino relay board (COM5)<br/>board power, CAN short"]
  saleae["Saleae Logic Pro 16<br/>captures via MCP server"]
  usbcan["USB-CAN adapter (COM6)"]
  psu["Bench supply<br/>22 V, 1 A limit"]
  b1["Controller board 1<br/>STM32G431, CAN host"]
  b2["Controller board 2<br/>STM32G431, no load"]
  bus{{"CAN bus, Classic CAN, 1 Mbps<br/>XT30 (2+2): power and CAN"}}
  jet["Jetson Orin Nano<br/>SocketCAN, test pending"]
  host --> stl
  stl --> b1
  stl --> b2
  host --> relay
  psu --> relay
  relay -->|power| b1
  relay -->|power| b2
  host --> saleae
  host --> usbcan
  usbcan --> bus
  b1 --- bus
  b2 --- bus
  jet -.-> bus
```

</details>

Solid lines are in use. The dashed line (Jetson host) is pending.

The CAN peripheral is FDCAN, but the firmware is configured for Classic CAN at 1 Mbps.

## Bugs the bench found

Real defects found by bench campaigns and fixed. Most fixes live on their own `fix-*` branch. Evidence is in [`docs/test_campaign_2026-10-29_report.md`](docs/test_campaign_2026-10-29_report.md), [`docs/test_campaign_2026-10-30_report.md`](docs/test_campaign_2026-10-30_report.md) and [`docs/DEFECT_LOG.md`](docs/DEFECT_LOG.md).

| Bug | How it showed up | Fix |
|---|---|---|
| Torn config write lost the stored calibration | 14 of 40 cuts in the first campaign, 7 of 60 in the second | Two-page record with a sequence trailer |
| No stall detection | A blocked rotor held the current limit indefinitely | Stall error, trip after 1 s |
| Over-voltage not raised when already above the trip | Board energized at 25.8 V did not flag it | Error raised while energized above the trip |
| Stall counter carried into the next session | Trip at 340 ms instead of 1.09 s | Reset on every mode change |
| The first stall fix introduced a regression | Alternating closed-loop mode requests defeated the stall timer | Reset only when not keeping the PI state |
| Current spikes over 3 A | 91 events in a 32 min soak on the old commutation code | Alpha-beta tracked encoder angle: 0 events |
| One failed encoder poll dropped the commutation projection | 5.6 to 11 A at 40 to 70 rad/s, a trip at 70 rad/s | Tracked state kept: 48 of 48 forced failures stayed under 1 A |

Full write-up: [`docs/case_studies/torn_config_write.md`](docs/case_studies/torn_config_write.md).

## Keeping the agent safe

- The owner is present at every powered run, with a hand near the supply switch.
- The shared supply has a current limit: 0.3 A idle, 1.0 A for energized tests.
- The relay sketch switches everything off after 3 seconds without a command. Only the positive feed is switched and ground never is. The relays are a convenience, not an emergency stop.
- A relay can short CANH to CANL for scripted bus-fault tests.
- Never power-cycle one board while the other is energized (shared rail).
- The board has no hardware overcurrent protection. The software trips in `foc_controller.c` are the only protection, and the docs say so.

## Confidence and escalation

The agent roles work under written rules in a companion knowledge base:

- Every substantive recommendation states `Confidence: XX%`, in five bands from Very High to Speculative.
- Confidence cannot exceed the strength of the evidence behind it.
- With insufficient information the agent does not guess. It files a knowledge gap request.
- Open critical or high gaps block hardware power-up until the risk is accepted in writing.
- Since 2026-10-31 decisions are delegated to a Chief Engineer role. The human keeps lab tasks and the items that are never delegated: spending money, deleting files, publishing, and changing the rules.

This is a written protocol with a few mechanical checks (a pre-commit hook for decision IDs and a test-index check), not a gate enforced in code.

The roles, charter, decision logs and knowledge-gap requests behind this work are in the companion repo [`ai-engineering-org-kit`](https://github.com/sketch386/ai-engineering-org-kit).

## Tests and evidence

- [`docs/test_index.md`](docs/test_index.md): every bench test, its status, and the decision that records it.
- `docs/test_campaign_*`: plans and reports for the autonomous campaigns.
- `docs/bench_data/`: raw logs and CSV from the bench runs.
- [`docs/hardware_validation_issues.md`](docs/hardware_validation_issues.md): open hardware questions and what equipment each needs.

- [`docs/test_plans/`](docs/test_plans/): the newer bench test plans (plans, not results). The plan checker script lives in the companion repo.

## Saleae from Claude Code

Logic 2 has an experimental MCP server. Turn it on in the Logic 2 settings only while capturing. It has no authentication, so leave it off otherwise. Raw analog exports are large (hundreds of MB), so the repo commits summaries only. See [`tools/bench/README.md`](tools/bench/README.md).

## Build and flash

```
cmake --preset Debug && cmake --build --preset Debug
STM32_Programmer_CLI.exe -c port=SWD mode=UR -w build/Debug/custom-motor-controller-fw.elf -v -rst
```

Toolchain: CMake, Ninja, arm-none-eabi-gcc. Bench scripts are in `tools/bench/`.

## Licenses

- Original firmware, tools, test plans, and docs: Apache-2.0 (see `LICENSE` and `NOTICE`).
- STM32 HAL: BSD-3-Clause. CMSIS and device headers: Apache-2.0 (license files are in `Drivers/`).
- `reference/BHL_Recoil/`: MIT, copyright T.K., from the Recoil motor controller project. Kept for provenance and cited by the design notes.

## About this snapshot

This is a sanitized public copy of a private working repo. The history was rewritten to remove personal file paths and the author's email. Decision IDs such as `D-FW-...` refer to the decision log in `docs/decisions/`. IDs starting with `D-KB-` or `KGR-` refer to the companion knowledge base.
