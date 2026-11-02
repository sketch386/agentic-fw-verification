# Units: host (output shaft) versus rotor side

OB-15, D-KB-2026-11-01-12 (Chief Engineer), values checked against the code in D-FW-2026-11-01-20. Gear ratio 15 (SDO 0x01C, board 2), Kt 0.082 Nm/A at the rotor (`s_pc.gear_ratio` is 1.0 and is never written).
Script variables and phase-log keys end in `_out` (host, output shaft) or `_rotor` (rotor side). Host values are what PDO/SDO carry.

| Quantity | Host (`_out`) | Rotor side (`_rotor`) | Conversion | Where it matters |
|---|---|---|---|---|
| Position | rad at the output (PDO_2/PDO_3 position, SDO 0x060) | rad at the rotor | out = rotor / 15 | 90 degrees at the output = 3.75 rotor turns = 23.56 rotor rad |
| Velocity | rad/s at the output (PDO_2 velocity, SDO 0x054) | rad/s at the rotor | out = rotor / 15 | contact speed 0.8 rad/s rotor = 0.0533 rad/s host; velocity limit 100 rotor = 6.67 host; overspeed trip 150 rotor = 10 host |
| Torque | Nm at the output (PDO_3 torque, SDO 0x048) | Nm at the rotor | out = rotor x 15 (ideal gearbox, no efficiency) | host 0.4305 Nm = rotor 0.0287 Nm = iq 0.350 A |
| Current (iq, id, phase) | not scaled | A | none | all current limits, SDO 0x0C0, 0x254 |
| Torque limit (`torque_limit`) | no SDO, no host path | 0.4 Nm at the rotor = 4.878 A | host equivalent 0.4 x 15 = 6.0 Nm | host torque commands above 6.0 Nm are clamped |
| Current limit | not scaled | 5 A default (torque limit binds at 4.878 A), 0.5 A on the stop runs (SWD) | out torque = A x 0.082 x 15 | 0.5 A = 0.615 Nm at the output; 5 A default = 6.0 Nm |
| Stall speed (SDO 0x25C) | not scaled | rad/s at the rotor (default 2.0) | host equivalent 0.133 rad/s | the stall check compares the rotor speed |
| Encoder count | 1 count = 0.0015 rad at the rotor (4096 per turn) | 1 count = 0.698 rad/s as a velocity step | 1 rotor count = 0.000102 rad = 0.0059 degrees at the output | step 0: 2 counts = 1.395 rad/s rotor |

Trap (D-KB-2026-11-01-12): the host torque scale is output-side but the torque limit is rotor-side. A host torque of 6.0 Nm is the limit; iq = torque_out / (15 x 0.082).
