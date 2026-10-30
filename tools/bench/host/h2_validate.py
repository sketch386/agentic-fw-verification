"""H2: malformed and rejected host frames over the real bus (USB-CAN adapter). Each case: send, wait 30 ms, read the RX-fault reason (0x240), count (0x244) and last frame (0x248); then reset with 0x230.
usage: h2_validate.py [COMn]. Board 2 idle, PWM off. Gear 15 / bus gain / termination are read back after every case; a valid gear write 7 is restored to 15 at the end (RAM only)."""
import sys, time
from hostlib import *
bus = open_bus(sys.argv[1] if len(sys.argv) > 1 else "COM6")
NAN = 0x7FC00000
cases = [
 ("sdo_short",        lambda: send(bus, 0x601, [0x40, 0x1C]),                      2),
 ("sdo_unknown_read", lambda: send(bus, 0x601, [0x40, 0xFF, 0x07]),               3),
 ("write_readonly",   lambda: sdo_write(bus, 0x100, f32bits(5.0)),                 4),
 ("write_short",      lambda: send(bus, 0x601, [0x20, 0x1C, 0x00, 0, 0, 0, 0x70]), 5),
 ("bad_ccs",          lambda: send(bus, 0x601, [0x00, 0x1C, 0x00]),                6),
 ("nmt_short",        lambda: send(bus, 0x001, [0x01]),                            1),
 ("flash_bad_arg",    lambda: send(bus, 0x681, [3]),                               10),
 ("flash_no_data",    lambda: send(bus, 0x681, []),                                11),
 ("gear_zero",        lambda: sdo_write(bus, 0x01C, 0),                            16),
 ("gear_nan",         lambda: sdo_write(bus, 0x01C, NAN),                          16),
 ("busgain_zero",     lambda: sdo_write(bus, 0x200, 0),                            15),
 ("busgain_nan",      lambda: sdo_write(bus, 0x200, NAN),                          15),
 ("term_2",           lambda: sdo_write(bus, 0x208, 2),                            17),
 ("stats_reset_5",    lambda: sdo_write(bus, 0x230, 5),                            18),
 ("valid_gear_7",     lambda: sdo_write(bus, 0x01C, f32bits(7.0)),                 0),
]
fails = 0
def state():
    return dict(gear=sdo_read(bus, 0x01C), bg=sdo_read(bus, 0x200), term=sdo_read(bus, 0x208), err=sdo_read(bus, 0x240), cnt=sdo_read(bus, 0x244), frm=sdo_read(bus, 0x248))
try:
    drain(bus)
    base = state(); print("base", {k: (hex(v) if v is not None else None) for k, v in base.items()})
    for name, fn, exp in cases:
        sdo_write(bus, 0x230, 1); time.sleep(0.03)
        fn(); time.sleep(0.03)
        s = state()
        ok = s["err"] == exp and (s["cnt"] == (1 if exp else 0)) and (s["bg"] == base["bg"]) and (s["term"] == base["term"]) and (s["gear"] == (f32bits(7.0) if name == "valid_gear_7" else base["gear"]))
        fails += not ok
        print(f"{'PASS' if ok else 'FAIL'} {name:18s} reason={s['err']} (exp {exp}) count={s['cnt']} frame=0x{(s['frm'] or 0):08X} gear=0x{(s['gear'] or 0):08X}")
    sdo_write(bus, 0x01C, base["gear"]); time.sleep(0.03); sdo_write(bus, 0x230, 1); time.sleep(0.03)
    s = state(); print("restored", {k: (hex(v) if v is not None else None) for k, v in s.items()})
    print("H2 fails =", fails)
finally:
    bus.shutdown()
