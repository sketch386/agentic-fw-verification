"""SDO read loop from the USB-CAN adapter: N back-to-back reads of one parameter, reply loss and round-trip times. usage: sdo_rate.py [COMn] [N] [param_hex]"""
import sys, time, statistics, can
port = sys.argv[1] if len(sys.argv) > 1 else "COM6"
n = int(sys.argv[2]) if len(sys.argv) > 2 else 500
p = int(sys.argv[3], 16) if len(sys.argv) > 3 else 0x100
bus = can.Bus(interface="slcan", channel=port, bitrate=1000000, ttyBaudrate=2000000)
rtt, miss, wrong = [], 0, 0
try:
    while bus.recv(0.05):
        pass
    for _ in range(n):
        t0 = time.perf_counter()
        bus.send(can.Message(arbitration_id=0x601, is_extended_id=False, data=[0x40, p & 0xFF, p >> 8]))
        m = bus.recv(0.2)
        if m is None:
            miss += 1
        elif m.arbitration_id != 0x581 or m.dlc != 4:
            wrong += 1
        else:
            rtt.append(1000 * (time.perf_counter() - t0))
    print(f"reads={n} replies={len(rtt)} missing={miss} wrong={wrong} rtt_ms min={min(rtt):.2f} median={statistics.median(rtt):.2f} max={max(rtt):.2f}")
finally:
    bus.shutdown()
