"""OB-20 / OB-22 (D-FW-2026-11-01-28, -30): host-side guards for the stop runs (plan Rev 2, D-KB-2026-11-01-18). No hardware needed to import or test.

Stream     all torque / heartbeat frames of a run go through it. After `abort()` (or any `stop()`) it is STOPPED: every further send raises StreamStopped, so nothing can resume the demand (no auto-resend,
           no keepalive after a reboot; a new run needs a new Stream and a new mode request by a person).
TorqueClamp  refuses any torque PDO above the table demand + 2 % (plus 1e-4 Nm for rounding) in magnitude, and reads the frame back: the 8 data bytes that go on the wire are decoded again and compared with
           the value that was meant (the board has no SDO that returns the torque target; the PDO reply carries the MEASURED torque, so the independent check of the demand is the SWD logger's iq target).
abort_action  zero torque PDO (twice), then NMT IDLE, then STOP the stream; returns the host timestamps of each step.
StatusPoll  mode, error, SDO 0x254 poll at >= 2 Hz (target 5 Hz) during a dwell: any change from the expected values, no reply, or a gap between completed polls above 0.5 s returns a reason (the caller aborts).
FileTrigger  the SWD logger's iq rule (runlog.cfg.tmpl, iqrule.txt) writes abort.flag; the host checks the file every loop.
OB-29 (D-FW-2026-11-01-35, Chief Engineer D-KB-2026-11-02-02): rule_band() / rule_guard() / band_line() / max_line() build the logger's iq rule files; POLL_HZ = 10 is the status poll rate of the runs."""
import os, struct, time

POLL_HZ = 10.0                  # mode / error / SDO 0x254 poll rate of the runs (D-KB-2026-11-02-02); the abort gap stays 0.5 s (minimum 2 Hz)
BAND_FLOOR_A = 0.075            # -01 steps and -11b
BAND_FRACTION = 0.20
GUARD_PLUS_A = 0.30
GUARD_L_FRACTION = 0.9
GUARD_ROWS = 8                  # OB-30 (D-KB-2026-11-02-04): the instant guard needs this many consecutive rows at or above the level; 12 if the replay shows any false trip

def rule_band(iq_demand, sigma_mean, floor=BAND_FLOOR_A):
    """Half width of the band around the demand for the mean of the last 100 ms: max(20 % of the demand, 3 x sigma of the 100 ms mean, floor)."""
    return max(BAND_FRACTION * abs(iq_demand), 3.0 * sigma_mean, floor)

def rule_guard(iq_demand, limit_a):
    """Instant guard on a single measured row: demand + 0.30 A or 0.9 x the live limit, whichever is lower."""
    return min(abs(iq_demand) + GUARD_PLUS_A, GUARD_L_FRACTION * limit_a)

def band_line(demand_signed, sigma_mean, enable_ms, limit_a, floor=BAND_FLOOR_A, rows=GUARD_ROWS):
    """iqrule.txt for the logger, band form (the last field is the number of consecutive rows for the instant guard)."""
    return "%.4f %.5f %d %.4f %.4f %d" % (demand_signed, sigma_mean, enable_ms, rule_guard(demand_signed, limit_a), floor, rows)

def max_line(mean_limit, window_ms, instant, enable_ms, rows=GUARD_ROWS):
    """iqrule.txt for the logger, max form (-00): mean of |iq| over window_ms above mean_limit, or `rows` consecutive rows at or above instant."""
    return "max %.4f %d %.4f %d %d" % (mean_limit, window_ms, instant, enable_ms, rows)

def longest_run(values, level):
    """Longest run of consecutive |values| at or above level (the Python mirror of the logger's guard counter)."""
    best = cur = 0
    for v in values:
        cur = cur + 1 if abs(v) >= level else 0
        best = max(best, cur)
    return best

def guard_fires(values, level, rows=GUARD_ROWS):
    return longest_run(values, level) >= rows

class StreamStopped(Exception):
    pass

class TorqueLimitExceeded(Exception):
    pass

class Stream:
    def __init__(self, rig):
        self.rig = rig; self.stopped = False; self.reason = None; self.sent = 0; self.refused = 0
    def _chk(self):
        if self.stopped: raise StreamStopped("stream stopped: %s" % self.reason)
    def hb(self):
        self._chk(); self.rig.hb()
    def pdo3(self, pos_out, torque_out):
        self._chk(); self.rig.pdo3(pos_out, torque_out); self.sent += 1
    def pdo2(self, pos_out, vel_out):
        self._chk(); self.rig.pdo2(pos_out, vel_out)
    def stop(self, reason):
        self.stopped = True; self.reason = reason

class TorqueClamp:
    """Wraps a Stream; torque_limit_out is the table demand in Nm at the output (signed value allowed, the magnitude is compared)."""
    def __init__(self, stream, demand_out, tol=0.02):
        self.stream = stream; self.demand_out = abs(demand_out); self.tol = tol
        self.last_sent = None; self.last_readback = None; self.max_sent = 0.0; self.refused = 0
    @property
    def limit_out(self): return self.demand_out * (1.0 + self.tol) + 1e-4
    def send(self, torque_out, pos_out=0.0):
        if abs(torque_out) > self.limit_out:
            self.refused += 1
            raise TorqueLimitExceeded("torque PDO %.4f Nm refused: above the demand %.4f Nm + %.0f %%" % (torque_out, self.demand_out, self.tol * 100))
        frame = struct.pack("<ff", pos_out, torque_out)            # exactly what goes on the wire
        back = struct.unpack("<ff", frame)[1]
        if abs(back) > self.limit_out or abs(back - torque_out) > 1e-6 + 1e-6 * abs(torque_out):
            self.refused += 1
            raise TorqueLimitExceeded("readback of the encoded frame %.6f Nm differs from %.6f Nm" % (back, torque_out))
        self.stream.pdo3(pos_out, torque_out)
        self.last_sent = torque_out; self.last_readback = back; self.max_sent = max(self.max_sent, abs(back))

def abort_action(stream, reason, now=time.time, pos=0.0):
    """Zero torque (twice), then IDLE, then the stream is stopped. Returns the host timestamps. `pos` is the position field of the PDO_3 frames: every PDO sets the position target in EVERY mode, so in POSITION mode
    (OB-25, free travel) pass the MEASURED host position (target = measured, no error); the default 0.0 is for the torque / velocity runs where the position target is ignored."""
    t = {"reason": reason, "t_trigger": now()}
    try:
        stream.rig.pdo3(pos, 0.0); t["t_zero1"] = now()
        stream.rig.pdo3(pos, 0.0); t["t_zero2"] = now()
        stream.rig.idle(); t["t_idle"] = now()
    finally:
        stream.stop(reason)
    return t

class StatusPoll:
    """expect: dict(mode=0x11, trip=2.25). poll(rig) returns None or a reason string."""
    def __init__(self, expect_mode, expect_trip, min_hz=2.0, clock=time.time):       # runs poll at POLL_HZ; the abort gap is 1 / min_hz
        self.mode, self.trip = expect_mode, expect_trip; self.max_gap = 1.0 / min_hz; self.clock = clock
        self.last_ok = clock(); self.polls = 0; self.worst_gap = 0.0
    def poll(self, read_mode, read_error, read_trip):
        now = self.clock(); gap = now - self.last_ok; self.worst_gap = max(self.worst_gap, gap)
        if gap > self.max_gap + 1e-9: return "poll gap %.2f s exceeds %.2f s (minimum %.1f Hz)" % (gap, self.max_gap, 1.0 / self.max_gap)
        m, e, tr = read_mode(), read_error(), read_trip()
        if m is None or e is None or tr != tr: return "no reply to the status poll"
        if m != self.mode: return "mode 0x%02x, expected 0x%02x" % (m, self.mode)
        if e & ~0x400: return "error word 0x%x" % e
        if self.trip is not None and abs(tr - self.trip) > 0.005: return "SDO 0x254 = %.3f A, expected %.3f A" % (tr, self.trip)
        self.last_ok = self.clock(); self.polls += 1
        return None

class FileTrigger:
    def __init__(self, path="abort.flag"): self.path = path
    def clear(self):
        if os.path.exists(self.path): os.remove(self.path)
    def fired(self):
        if os.path.exists(self.path):
            try: return open(self.path).read().strip() or "abort.flag"
            except OSError: return "abort.flag"
        return None
