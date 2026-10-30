"""Shared helpers for the USB-CAN (slcan) host tests: board 2 is device 1, standard IDs, 1 Mbps Classic CAN."""
import struct, time, can
from can.interfaces.slcan import slcanBus

class TolerantBus(slcanBus):
    """python-can's slcan parser raises IndexError/ValueError on a truncated line from the adapter (seen once in a 2 min soak under 100-frame bursts); treat that as no frame and count it."""
    bad_lines = 0
    def _recv_internal(self, timeout):
        try:
            return super()._recv_internal(timeout)
        except (IndexError, ValueError):
            TolerantBus.bad_lines += 1
            return None, False

def open_bus(port="COM6"):
    return TolerantBus(channel=port, bitrate=1000000, ttyBaudrate=2000000)

def drain(bus, t=0.05):
    n = 0
    while bus.recv(t):
        n += 1
    return n

def send(bus, id_, data):
    bus.send(can.Message(arbitration_id=id_, is_extended_id=False, data=list(data)))

def sdo_read(bus, p, timeout=0.3, dev=1):
    """Request an SDO and return the u32 of the matching reply; frames from other IDs (an energized board also transmits its own periodic frames) are skipped until the timeout."""
    send(bus, 0x600 | dev, [0x40, p & 0xFF, p >> 8])
    end = time.time() + timeout
    while time.time() < end:
        m = bus.recv(max(0.0, end - time.time()))
        if m is None:
            return None
        if m.arbitration_id == (0x580 | dev) and m.dlc == 4:
            return struct.unpack("<I", bytes(m.data[:4]))[0]
    return None

def sdo_write(bus, p, u32, dev=1):
    send(bus, 0x600 | dev, [0x20, p & 0xFF, p >> 8, 0] + list(struct.pack("<I", u32 & 0xFFFFFFFF)))

def f32bits(x):
    return struct.unpack("<I", struct.pack("<f", x))[0]

def bitsf32(b):
    return struct.unpack("<f", struct.pack("<I", b))[0]
