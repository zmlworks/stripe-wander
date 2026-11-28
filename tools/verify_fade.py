#!/usr/bin/env python3
"""verify_fade.py SHOT.png WA WB BLUR   (hard vertical stripes, AntiAlias=0, Angle=0, EdgeFade=1)
   Checks the edge fade on all four sides: the implied opacity of the grey (the mix of white and black, gamma-aware)
   at each distance d from the edge must follow the smoothstep fade 1 - u*u*(3 - 2u), u = (d + 0.5) / BLUR.  The corners, where two bands overlap, are left out."""
import sys
import numpy as np
from PIL import Image
png, wa, wb, blur = sys.argv[1], int(sys.argv[2]), int(sys.argv[3]), int(sys.argv[4])
P = wa + wb
im = np.asarray(Image.open(png).convert("L")).astype(float)
H, W = im.shape
l = wa / P
g = round((12.92 * l if l <= 0.0031308 else 1.055 * l ** (1 / 2.4) - 0.055) * 255)
xs = np.arange(W)
mid = slice(blur + 4, W - blur - 4)
best = None
for s in range(P):                                   # phase of the hard stripes, from the unfaded middle
    white = ((xs - s) % P) < wa
    row = im[H // 2, mid]
    e = np.abs(np.where(white[mid], 255, 0) - row).mean()
    if best is None or e < best[0]:
        best = (e, s)
print(f"{png}: stripe phase {best[1]} (interior error {best[0]:.2f}), grey {g}")
white = ((xs - best[1]) % P) < wa
def expect(d):
    u = (d + .5) / blur
    return 1 - u * u * (3 - 2 * u)
worst = 0
for side in ("left", "right", "top", "bottom"):
    for d in range(blur):
        if side == "left":    vals, st = im[blur:H - blur, d], white[d]
        elif side == "right": vals, st = im[blur:H - blur, W - 1 - d], white[W - 1 - d]
        elif side == "top":   vals, st = im[d, blur:W - blur], white[blur:W - blur]
        else:                 vals, st = im[H - 1 - d, blur:W - blur], white[blur:W - blur]
        base = np.where(st, 255.0, 0.0)
        a = (vals - base) / (g - base)                # opacity implied by each pixel
        sel = np.abs(g - base) > 100                  # where the stripe differs enough from the grey to tell
        if not sel.any():
            continue
        est = np.median(a[sel] if np.ndim(a) else a)
        worst = max(worst, abs(est - expect(d)))
print(f"  largest difference of the implied opacity from the smoothstep: {worst:.3f}")
sys.exit(0 if worst < 0.02 else 1)
