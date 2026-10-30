"""Read-only SDO check from the USB-CAN adapter (slcan on COM6, 1 Mbps Classic CAN). usage: sdo_read.py [COMn] [param_hex ...]"""
import sys, struct, time, can
port = sys.argv[1] if len(sys.argv) > 1 else "COM6"
params = [int(x, 16) for x in sys.argv[2:]] or [0x100, 0x240, 0x24C, 0x250]
bus = can.Bus(interface="slcan", channel=port, bitrate=1000000, ttyBaudrate=2000000)
try:
    while bus.recv(0.05):
        pass
    for p in params:
        bus.send(can.Message(arbitration_id=0x601, is_extended_id=False, data=[0x40, p & 0xFF, p >> 8]))
        t0 = time.time()
        m = bus.recv(0.5)
        if m is None:
            print(f"SDO 0x{p:03X}: no reply")
        else:
            raw = bytes(m.data[:4])
            print(f"SDO 0x{p:03X}: id=0x{m.arbitration_id:03X} dlc={m.dlc} u32=0x{struct.unpack('<I', raw)[0]:08X} f32={struct.unpack('<f', raw)[0]:.4f} rtt={1000*(time.time()-t0):.1f} ms")
finally:
    bus.shutdown()
