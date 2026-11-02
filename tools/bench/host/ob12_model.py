"""OB-12 offline model (D-FW-2026-11-01-20): a line-by-line port of PositionController_update() (Core/Src/position_controller.c, tree 5831c44)
in float32, driven by a one-degree-of-freedom rotor model. No hardware. Answers:
  (a) multi-turn: position mode over 3.75 rotor turns (the 90 degree output travel at 15:1), both directions, 12-bit encoder quantisation, one new
      sample every 0.9 ms;
  (c) position offset beyond a hard stop: time from the first contact to a clamped current demand of 90 % of the limit, and the velocity integrator
      state (it is limited by the 0.4 Nm torque limit, not by the 0.5 A current limit).
Constants are the firmware's: kp_pos 10, kp_vel 0.006, ki_vel 0.03, friction ff 0.02 Nm, accel limit 100 rad/s^2, brake margin 0.8, velocity limit 100,
torque limit 0.4 Nm, Kt 0.082, rotor inertia 6e-5 kg m^2, Coulomb 0.012 Nm (D-FW-2026-10-01-01).
Run: python ob12_model.py   (prints the tables; --json <file> writes them)."""
import sys, json, math
import numpy as np

f32 = np.float32
TWO_PI = f32(2 * math.pi); PI = f32(math.pi)
KP_POS, KP_VEL, KI_VEL = f32(10.0), f32(0.006), f32(0.03)
FRIC_FF, ACC, BRAKE, VLIM, TLIM, KT = f32(0.02), f32(100.0), f32(0.8), f32(100.0), f32(0.4), f32(0.082)
J, COULOMB = 6e-5, 0.012


def clamp(x, lo, hi):
    return f32(min(max(x, lo), hi))


class PC:
    def __init__(self):
        self.n_rot = 0; self.prev = f32(0); self.init = False
        self.win_dpos = [f32(0)] * 4; self.win_dt = [f32(0)] * 4; self.idx = 0; self.n = 0
        self.vel = f32(0); self.vel_valid = False; self.pos = f32(0)
        self.pos_target = f32(0); self.vel_sp = f32(0); self.integ = f32(0); self.tq_sp = f32(0)

    def update(self, ang, dt):
        if not self.init:
            self.prev = ang; self.init = True
        delta = f32(ang - self.prev); step = delta
        if delta > PI: self.n_rot -= 1; step = f32(step - TWO_PI)
        elif delta < -PI: self.n_rot += 1; step = f32(step + TWO_PI)
        self.prev = ang
        self.pos = f32(f32(self.n_rot) * TWO_PI + ang)
        if dt > 1e-6:
            self.win_dpos[self.idx] = step; self.win_dt[self.idx] = f32(dt)
            self.idx = (self.idx + 1) % 4; self.n = min(self.n + 1, 4)
            sd = f32(sum(self.win_dpos[:self.n], f32(0))); st = f32(sum(self.win_dt[:self.n], f32(0)))
            self.vel = f32(sd / st); self.vel_valid = True
        else:
            self.vel_valid = False; self.n = 0; self.idx = 0
        # POSITION mode
        err = f32(self.pos_target - self.pos)
        wanted = f32(KP_POS * err)
        vb = f32(math.sqrt(2.0 * float(BRAKE) * float(ACC) * abs(float(err))))
        wanted = clamp(wanted, -vb, vb)
        wanted = clamp(wanted, -VLIM, VLIM)
        if dt > 1e-6:
            mx = f32(ACC * f32(dt))
            self.vel_sp = f32(self.vel_sp + clamp(f32(wanted - self.vel_sp), -mx, mx))
        if self.vel_valid:
            ve = f32(self.vel_sp - self.vel)
            ff = f32(FRIC_FF * clamp(self.vel_sp, -1, 1))
            tu = f32(KP_VEL * ve + self.integ + ff)
            sat = tu > TLIM or tu < -TLIM
            if not (sat and ve * tu > 0):
                self.integ = f32(self.integ + KI_VEL * ve * f32(dt))
            t = f32(KP_VEL * ve + self.integ + ff)
            self.tq_sp = clamp(t, -TLIM, TLIM)


def run(start_raw, move_rotor_rad, ilimit, stop_at=None, t_end=6.0, enc_dt=0.0009, log_every=0.01):
    """Closed loop: encoder samples every enc_dt, quantised to 12 bits, current controller ideal with the vector clamp |iq| <= ilimit."""
    pc = PC(); x = start_raw / 4096.0 * 2 * math.pi; v = 0.0
    first = True; t = 0.0; rows = []; t_contact = None; iq = 0.0
    x0 = x
    pc.update(f32(round(x / (2 * math.pi) * 4096) % 4096 / 4096 * 2 * math.pi), 0.0)
    pc.pos_target = f32(pc.pos + move_rotor_rad)
    pc.vel_sp = f32(0); pc.integ = f32(0)
    dt_c = 1e-4; next_enc = enc_dt; next_log = 0.0
    while t < t_end:
        # torque from the last controller output through the current clamp
        iq = max(-ilimit, min(ilimit, float(pc.tq_sp) / float(KT)))
        tq = iq * float(KT)
        fr = COULOMB * (1 if v > 0 else -1 if v < 0 else 0)
        if abs(v) < 1e-3 and abs(tq) <= COULOMB: a = 0.0; v = 0.0
        else: a = (tq - fr) / J
        v += a * dt_c; x += v * dt_c
        if stop_at is not None and x - x0 >= stop_at:
            x = x0 + stop_at; v = 0.0
            if t_contact is None: t_contact = t
        t += dt_c
        if t >= next_enc:
            raw = int(round(x / (2 * math.pi) * 4096)) % 4096
            pc.update(f32(raw / 4096.0 * 2 * math.pi), enc_dt)
            next_enc += enc_dt
        if t >= next_log:
            rows.append((t, x - x0, v, iq, float(pc.integ), float(pc.pos), pc.n_rot)); next_log += log_every
    return rows, t_contact


def multi_turn():
    out = []
    for start in (0, 1024, 3153, 4000):
        for sign, label in ((1, "forward"), (-1, "reverse")):
            rows, _ = run(start, sign * 3.75 * 2 * math.pi, 5.0, t_end=4.0)
            final = rows[-1]
            true_move = final[1]; pos_move = final[5] - rows[0][5]
            out.append(dict(start_raw=start, direction=label, target_rad=sign * 3.75 * 2 * math.pi, true_move_rad=round(true_move, 5),
                            reported_move_rad=round(pos_move, 5), error_rad=round(true_move - pos_move, 6), n_rot_end=final[6],
                            vmax=round(max(abs(r[2]) for r in rows), 1), settled_err=round(sign * 3.75 * 2 * math.pi - true_move, 4)))
    return out


def stop_offsets(ilimit=0.5):
    out = []
    lim_a = min(ilimit, float(TLIM / KT))
    # contact at 0.3 rad from the start, the target is the contact plus the offset
    for off in (0.05, 0.1, 0.2, 0.28, 0.3, 0.35, 0.5, 1.0, 3.0):
        contact = 0.3
        rows, tc = run(0, contact + off, ilimit, stop_at=contact, t_end=6.0)
        t90 = next((r[0] - tc for r in rows if tc is not None and r[0] >= tc and abs(r[3]) >= 0.9 * lim_a), None)
        t100 = next((r[0] - tc for r in rows if tc is not None and r[0] >= tc and abs(r[3]) >= 0.999 * lim_a), None)
        vcont = next((r[2] for r in rows if tc is not None and r[0] >= tc - 0.011), None)
        i2 = next(r for r in rows if r[0] >= (tc or 0) + 2.0)
        out.append(dict(offset_rotor_rad=off, offset_host_rad_at_15=round(off / 15, 5), contact_s=None if tc is None else round(tc, 3),
                        speed_before_contact_rad_s=None if vcont is None else round(vcont, 2),
                        t_to_90pct_s=None if t90 is None else round(t90, 3), t_to_100pct_s=None if t100 is None else round(t100, 3),
                        integrator_Nm_at_2s=round(i2[4], 4), integrator_as_A=round(i2[4] / float(KT), 2)))
    return out


if __name__ == "__main__":
    res = dict(multi_turn=multi_turn(), stop_offsets_0p5A=stop_offsets(0.5))
    print("(a) multi-turn, 3.75 rotor turns = 23.562 rad, limit 5 A, free rotor:")
    for r in res["multi_turn"]: print("  ", r)
    print("(c) offset beyond a stop at 0.3 rad, current limit 0.5 A (demand = clamped iq target; 90 % = 0.45 A):")
    for r in res["stop_offsets_0p5A"]: print("  ", r)
    if "--json" in sys.argv:
        json.dump(res, open(sys.argv[sys.argv.index("--json") + 1], "w"), indent=1)
