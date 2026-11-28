#!/usr/bin/env python3
"""wander_check.py NAME WA WB SPEED OMEGA < fits   Where is the pivot?  Three shots a fraction of a second apart give two
   equations for it: K_i = d_i.c + SPEED*t_i + const  =>  (d_{i+1} - d_i).c = (K_{i+1} - K_i) - SPEED*(t_{i+1} - t_i).
   Prints the pivot estimated from each consecutive triple of shots (WA + WB must be large, the phase must not wrap)."""
import re, sys
import numpy as np
name, wa, wb, v, om = sys.argv[1], int(sys.argv[2]), int(sys.argv[3]), float(sys.argv[4]), float(sys.argv[5])
P = wa + wb
tm = [sum(map(float, l.split())) / 2 for l in open(f"shots/{name}.times")]
fits = [tuple(map(float, re.search(r"angle (\S+) deg, phase (\S+),", l).groups())) for l in sys.stdin if "angle" in l]
a0 = fits[0][0]
seq = []
for (a, k), t in zip(fits, tm):
    pred = a0 + om * (t - tm[0])
    if abs((a - pred + 180) % 360 - 180) > 90:
        a, k = a + 180, (-k - wa) % P
    seq.append((np.radians(a), k, t))
est = []
for i in range(0, len(seq) - 2):
    rows, rhs = [], []
    for j in (i, i + 1):
        (a1, k1, t1), (a2, k2, t2) = seq[j], seq[j + 1]
        rows.append([np.cos(a2) - np.cos(a1), -np.sin(a2) + np.sin(a1)])
        dk = (k2 - k1 + P / 2) % P - P / 2
        rhs.append(dk - v * (t2 - t1))
    c = np.linalg.solve(np.array(rows), np.array(rhs))
    est.append((seq[i + 1][2] - tm[0], c))
for t, c in est:
    print(f"  t = {t:5.2f} s: pivot ({c[0]:7.1f}, {c[1]:7.1f})")
xs = [c[0] for _, c in est]; ys = [c[1] for _, c in est]
print(f"  pivot range over the shots: x {min(xs):.0f}..{max(xs):.0f}, y {min(ys):.0f}..{max(ys):.0f}")
