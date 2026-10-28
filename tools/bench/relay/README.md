# Bench relay board (Arduino Uno R3 + Arduino 4 Relays Shield A000110)

Switches the boards' DC feed and the CANH-CANL short from the PC, so power cycles and bus faults can be scripted.
Parts: `relay_shield/relay_shield.ino` (the sketch), `relay.ps1` (PowerShell client and self-test). Specs of the shield (Arduino datasheet):
30 V DC / 2 A per contact, 48 V maximum load voltage, 60 W maximum switching, relays on D4, D7, D8, D12, 5 V coil supply from the Uno.

## Relay map

| Relay | Uno pin | Name in `relay.ps1` | Use | Contacts used |
|---|---|---|---|---|
| 1 | D4  | `board1` | Board 1 power, positive feed | COM + NO |
| 2 | D7  | `board2` | Board 2 power, positive feed | COM + NO |
| 3 | D8  | `can`    | CANH-CANL short (closed = bus shorted) | COM + NO |
| 4 | D12 | `spare`  | Nothing connected | none |

Leave every NC terminal unconnected: a relay that is off (or an Uno that is unplugged) must leave the boards unpowered and the bus open.
The three screw terminals of each relay are the common, normally-open and normally-closed contacts (check the labels on the board; the two
contacts of a relay are already paralleled by the shield). Confirm with a multimeter in step 2 below.

## Wiring (do all of it with the supply output OFF)

```
Bench supply (+) --+-- Relay 1 COM      Relay 1 NO -- NTC 1 -- Board 1 DC input (+)
                   +-- Relay 2 COM      Relay 2 NO -- NTC 2 -- Board 2 DC input (+)

Bench supply (-) --+-- Board 1 DC input (-)
                   +-- Board 2 DC input (-)       ground is never switched

CAN bus between the boards (existing wires stay as they are):
   CANH wire --+-- tap --- Relay 3 COM
   CANL wire --+-- tap --- Relay 3 NO         taps as short as you can (under 10 cm); nothing else on relay 3

Relay 4: nothing.     Uno: USB to the PC only (COM5). No other connection to the boards (the relay contacts are dry contacts).
```
- Only the positive lead of each board's supply goes through a relay. Keep the board end of each lead on the same connector as before.
- **NTC inrush limiter in series with each board's positive lead, after the relay** (a part sold as "inrush current limiter" / "power NTC":
  about 2 to 5 ohm cold, at least 3 A continuous, at least 30 V). The boards have bulk capacitance and one supply feeds both, so a bare
  relay closing into an uncharged board gives a current spike. Do **not** use a fixed resistor instead: 2.2 ohm at 1 A drops 2.2 V and
  would push board 2 toward the 21 V under-voltage warning (20 V latch).
- The shared supply keeps its current limit (0.3 A idle, 1.0 A for energized tests). Power-cycling one board can dip the rail for the other:
  never cycle a board while the other one is energized.
- Keep the manual switch of the supply within reach. The relays are a convenience, not an emergency stop (contacts can weld).

## Checks before any power is applied (supply OFF, boards disconnected or unpowered)

1. **LEDs at rest.** With only USB connected, the four relay LEDs on the shield must be OFF, and must stay off when you plug in USB and
   when you press the Uno's reset button (watch for flicker). If they light while the sketch says "all relays off", the shield is
   active-low: set `RELAY_ON_LEVEL` to `LOW` in the sketch and re-upload (command below).
2. **Click and continuity.** Run `powershell -NoProfile -File tools/bench/relay/relay.ps1 on 1` (then 2, 3, 4): the matching LED lights and you hear a click.
   With a multimeter on continuity, COM-NO must conduct and COM-NC must open while the relay is on, and the reverse after `off`.
   (`on` drops again after 3 s because of the failsafe; use `relay.ps1 timeout 60000` first if you need longer.)
3. **Self-test.** `relay.ps1 test` must print `ALL PASSED` (it clicks every relay and checks the failsafe, the minimum off time of the power
   relays, the automatic release of relay 3 and relay 4, and `cycle`).
4. **Failsafe by eye.** `relay.ps1 timeout 500`, then `relay.ps1 on 4`: the relay drops by itself about 0.5 s later. Restore with `relay.ps1 timeout 3000`.

## First power-up (after the wiring above)

1. Supply output OFF, voltage set to 22 V, current limit 0.3 A, multimeter on board 1's DC input.
2. Supply ON: the multimeter must read 0 V (relay open). `relay.ps1 timeout 60000`, `relay.ps1 on board1`: it must read about the supply voltage
   (a few tenths of a volt less is the NTC). `relay.ps1 off board1`: back to 0 V. Same for board 2.
3. Only then connect the probes and run a test.

## Everyday use

```
relay.ps1 status
relay.ps1 hold 120 [-OffAtEnd]        keep the failsafe quiet for 120 s (relays stay as set)
relay.ps1 timeout 60000               failsafe time-out in ms (500 to 600000, back to 3000 afterwards)
relay.ps1 on board2 | off board2 | alloff
relay.ps1 cycle board2 5000 [-Wait]   board 2 off for 5 s, then on again (power relays need at least 3 s off)
relay.ps1 short 5000                  CANH-CANL short for 5 s (relay 3 releases by itself, never longer than 30 s)
```
The sketch enforces, whatever the PC sends: failsafe (all off when silent for the time-out), minimum 3 s off for relays 1 and 2 (also after a
reset), automatic release of relays 3 and 4 after 30 s at most, everything off at power-up.

## Quirks

- Do not open the Uno with the Arduino IDE serial monitor or another tool that asserts DTR while boards are powered: that resets the Uno and
  all four pins float for about a second. `relay.ps1` opens the port with DTR off (verified: the Uno's uptime keeps counting across opens).
- Each open of the port produces one stray byte, so `relay.ps1` sends an empty line first and discards the reply.
- Re-flash the sketch (CLI bundled with the Arduino IDE, no extra download):
  ```
  $cli = "C:\Program Files\Arduino IDE\resources\app\lib\backend\resources\arduino-cli.exe"
  & $cli compile --fqbn arduino:avr:uno --output-dir $env:TEMP\relay_build tools\bench\relay\relay_shield
  & $cli upload -p COM5 --fqbn arduino:avr:uno --input-dir $env:TEMP\relay_build
  ```
