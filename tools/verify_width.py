#!/usr/bin/env python3
"""verify_width.py NAME N LO HI : hard vertical stripes (AntiAlias=0, Angle=0): the white and black run lengths of
   the middle row of shots/NAME-i.png must each be whole pixels within LO..HI (the random width change), the same along
   the whole row, and they must change between the shots."""
import sys
import numpy as np
from PIL import Image
name, n, lo, hi = sys.argv[1], int(sys.argv[2]), int(sys.argv[3]), int(sys.argv[4])
seen, bad = set(), 0
for i in range(n):
    row = np.asarray(Image.open(f"shots/{name}-{i}.png").convert("L"))[360] > 127
    edges = np.flatnonzero(row[1:] != row[:-1]) + 1
    runs = np.diff(edges)[1:-1]                      # leave out the cut runs at both ends
    wh, bl = set(runs[::2].tolist()), set(runs[1::2].tolist())
    if not row[edges[0]]: wh, bl = bl, wh            # the first full run was black
    ok = len(wh) == 1 and len(bl) == 1 and lo <= min(wh) <= hi and lo <= min(bl) <= hi
    bad += not ok
    seen.add((min(wh), min(bl)))
    print(f"  shot {i}: white {sorted(wh)}, black {sorted(bl)} {'OK' if ok else 'FAIL'}")
print("  distinct width pairs over the shots:", len(seen))
sys.exit(1 if bad or len(seen) < 2 else 0)
