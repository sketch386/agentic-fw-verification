"""Summarize `SOAK CAP,tag,tick,...` ring dumps from host_speedcap (D-FW-2026-10-28-05/-06): per capture speed, id/iq spread, phase peak,
and the angle correction at each encoder sample update. usage: python -I analyze_cap.py <joined.log> [<joined.log> ...]"""
import sys, math, collections, statistics as st
for path in sys.argv[1:]:
    caps = collections.OrderedDict()
    raw = []
    for l in open(path, errors='replace'):
        l = l.rstrip('\r\n')
        if l.startswith('SOAK') or not raw: raw.append(l)
        else: raw[-1] += l
    for l in raw:
        if l.startswith('SOAK CAP,'):
            p = l.split(',')
            caps.setdefault(p[1], []).append([float(x) for x in p[3:]])
    print('==', path)
    for tag, rows in caps.items():
        d = []; age = []
        for i in range(1, len(rows)):
            d.append((rows[i][8] - rows[i-1][8] + math.pi) % (2*math.pi) - math.pi)
            age.append((rows[i][14] - rows[i][13]) % 16777216 / 170.0)
        nom = st.median(d)
        jumps = [x - nom for x, a in zip(d, age) if a < 100]
        v = st.mean(r[9] for r in rows)
        idd = [r[4] for r in rows]; iq = [r[3] for r in rows]
        pk = max(max(abs(r[0]), abs(r[1]), abs(r[2])) for r in rows)
        print(f"{tag:10s} v={v:5.1f}  id std {st.pstdev(idd):.2f}  iq std {st.pstdev(iq):.2f}  iq mean {st.mean(iq):.2f}  peak phase {pk:.2f}  angle-jump std {st.pstdev(jumps):.3f} max|{max(abs(j) for j in jumps):.3f}|  (n={len(jumps)})")
