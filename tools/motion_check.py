#!/usr/bin/env python3
"""motion_check.py NAME WA WB SPEED ANGLE [OMEGA] < fits  (the output of motion_test.sh)
   SPEED px/s along the flow (negative: opposite), ANGLE the fixed angle in degrees, or OMEGA deg/s (counter-clockwise
   positive) with ANGLE = - : the rotation.  Compares the speed or rotation measured between the shots with it."""
import re, sys
import numpy as np
name, wa, wb, speed, angle = sys.argv[1], int(sys.argv[2]), int(sys.argv[3]), float(sys.argv[4]), sys.argv[5]
P = wa + wb
t = [tuple(map(float, l.split())) for l in open(f"shots/{name}.times")]
tm = [(a + b) / 2 for a, b in t]
fits = [tuple(map(float, re.search(r"angle (\S+) deg, phase (\S+),", l).groups())) for l in sys.stdin if "angle" in l]
bad = 0
if angle != "-":
    th = float(angle)
    ph = []
    for a, k in fits:
        if abs((a - th + 180) % 360 - 180) > 90:        # the mirror-image solution
            k = (-k - wa) % P
        assert abs((a - th + 180) % 360 - 180) < 1.0 or abs((a - th) % 180) < 1.0, (a, th)
        ph.append(k)
    for i in range(1, len(ph)):
        d = (ph[i] - ph[i - 1] + P / 2) % P - P / 2
        v = d / (tm[i] - tm[i - 1])
        ok = abs(v - speed) < 0.5
        bad += not ok
        print(f"  shots {i-1}-{i}: {v:+.2f} px/s along the flow (expected {speed:+.2f}) {'OK' if ok else 'FAIL'}")
else:
    ang = [a for a, _ in fits]
    for i in range(1, len(ang)):
        d = (ang[i] - ang[i - 1] + 90) % 180 - 90          # angle is known modulo 180
        w = d / (tm[i] - tm[i - 1])
        ok = abs(w - speed) < 0.1 * abs(speed) + 0.3
        bad += not ok
        print(f"  shots {i-1}-{i}: {w:+.2f} deg/s (expected {speed:+.2f}) {'OK' if ok else 'FAIL'}")
sys.exit(1 if bad else 0)
