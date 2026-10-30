"""Shared helpers for the USB-CAN (slcan) host tests: board 2 is device 1, standard IDs, 1 Mbps Classic CAN."""
import struct, time, can

def open_bus(port="COM6"):
    return can.Bus(interface="slcan", channel=port, bitrate=1000000, ttyBaudrate=2000000)

def drain(bus, t=0.05):
    n = 0
    while bus.recv(t):
        n += 1
    return n

def send(bus, id_, data):
    bus.send(can.Message(arbitration_id=id_, is_extended_id=False, data=list(data)))

def sdo_read(bus, p, timeout=0.3, dev=1):
    send(bus, 0x600 | dev, [0x40, p & 0xFF, p >> 8])
    m = bus.recv(timeout)
    if m is None or m.arbitration_id != (0x580 | dev) or m.dlc != 4:
        return None
    return struct.unpack("<I", bytes(m.data[:4]))[0]

def sdo_write(bus, p, u32, dev=1):
    send(bus, 0x600 | dev, [0x20, p & 0xFF, p >> 8, 0] + list(struct.pack("<I", u32 & 0xFFFFFFFF)))

def f32bits(x):
    return struct.unpack("<I", struct.pack("<f", x))[0]

def bitsf32(b):
    return struct.unpack("<f", struct.pack("<I", b))[0]
