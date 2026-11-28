#!/usr/bin/env python3
"""center_check.py NAME WA WB SPEED OMEGA CX CY < fits   Rotation (OMEGA deg/s, counter-clockwise positive) about a fixed
   pivot (CX, CY).  With u = d.p - K the fitted K_i must equal d_i.c + SPEED*t_i + const (mod P) for every shot, i.e. the
   stripes turn about that point.  A stripe pattern is its own mirror image, so each shot is read in the
   one of its two equivalent forms (angle, or angle + 180 with K -> -K - WA) that continues the rotation."""
import re, sys
import numpy as np
name, wa, wb, v, om, cx, cy = sys.argv[1], int(sys.argv[2]), int(sys.argv[3]), *map(float, sys.argv[4:8])
P = wa + wb
tm = [sum(map(float, l.split())) / 2 for l in open(f"shots/{name}.times")]
fits = [tuple(map(float, re.search(r"angle (\S+) deg, phase (\S+),", l).groups())) for l in sys.stdin if "angle" in l]
a0 = fits[0][0]
seq = []
for (a, k), t in zip(fits, tm):
    pred = a0 + om * (t - tm[0])
    if abs((a - pred + 180) % 360 - 180) > 90:
        a, k = a + 180, (-k - wa) % P
    seq.append((a, k, t))
best = None
for sign in (1, -1):
    res = []
    for a, k, t in seq:
        th = np.radians(a)
        d = np.array([np.cos(th), -np.sin(th)])
        res.append((k - (d @ [cx, cy] + sign * v * (t - tm[0]))) % P)
    dev = [(r - res[0] + P / 2) % P - P / 2 for r in res]
    if best is None or max(map(abs, dev)) < max(map(abs, best)):
        best = dev
print("  residual per shot (px, zero if the pivot is right):", " ".join(f"{x:+.2f}" for x in best))
sys.exit(0 if max(abs(x) for x in best) < 0.7 else 1)
