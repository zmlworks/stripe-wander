#!/usr/bin/env python3
"""Fit a screenshot of the stripes to the model of the renderer and report how well it matches.
   verify_wander.py SHOT.png WA WB [--hard] [--box X0,Y0,X1,Y1] [--colors RRGGBB RRGGBB]
   Model: u = cos(t)*x - sin(t)*y - K at the pixel centre, tile row = WA texels of A then WB of B, sampled
   with bilinear interpolation between texel centres (default) or nearest (--hard).  The angle t and the
   phase K are fitted; the box (the FPS label) is left out.  Prints the angle, the phase and the mean and
   largest error in grey levels.  Exit 0 if the mean error is below 1.5 and, unless --hard (an edge pixel can fall either way), the largest below 12."""
import argparse
import numpy as np
from PIL import Image
from scipy.optimize import minimize

ap = argparse.ArgumentParser()
ap.add_argument("png"); ap.add_argument("wa", type=int); ap.add_argument("wb", type=int)
ap.add_argument("--hard", action="store_true"); ap.add_argument("--box")
ap.add_argument("--colors", nargs=2, default=["FFFFFF", "000000"])
a = ap.parse_args()
wa, wb = a.wa, a.wb
P = wa + wb
CA, CB = (np.array([int(c[i:i + 2], 16) for i in (0, 2, 4)], float) for c in a.colors)
im = np.asarray(Image.open(a.png).convert("RGB")).astype(float)
H, W, _ = im.shape
keep = np.ones((H, W), bool)
if a.box:
    x0, y0, x1, y1 = map(int, a.box.split(","))
    keep[y0:y1, x0:x1] = False
tex = np.where(np.arange(P) < wa, 1.0, 0.0)          # weight of A

def weight(t, K, x, y):
    u = np.mod(np.cos(t) * x - np.sin(t) * y - K, P)
    if a.hard:
        return tex[np.floor(u).astype(int) % P]
    v = u - 0.5
    i0 = np.floor(v).astype(int)
    fr = v - i0
    return tex[i0 % P] * (1 - fr) + tex[(i0 + 1) % P] * fr

def model(t, K, x, y):
    w = weight(t, K, x, y)[..., None]
    return CA * w + CB * (1 - w)

def points(box, step):
    x0, y0, x1, y1 = box
    ys, xs = np.mgrid[y0:y1:step, x0:x1:step]
    kp = keep[y0:y1:step, x0:x1:step]
    return xs[kp] + .5, ys[kp] + .5, im[y0:y1:step, x0:x1:step][kp]

def fit(box, step, t, K, wide):
    x, y, g = points(box, step)
    err = lambda t, K: np.mean(np.abs(model(t, K, x, y) - g))
    best = (err(t, K), t, K)
    if wide:                                  # coarse scan around the spectrum angle: a small crop keeps it flat
        for tt in t + np.radians(np.arange(-3, 3, 0.2)):
            for KK in np.arange(0, P, 0.25):
                e = err(tt, KK)
                if e < best[0]:
                    best = (e, tt, KK)
    r = minimize(lambda v: err(v[0], v[1]), [best[1], best[2]], method="Nelder-Mead",
                 options={"xatol": 1e-6, "fatol": 1e-4, "initial_simplex": [[best[1], best[2]],
                          [best[1] + 0.002, best[2]], [best[1], best[2] + 0.1]]})
    return r.x[0], r.x[1]

# rough angle from the 2-D spectrum
g0 = im.mean(axis=2)
f = np.abs(np.fft.fftshift(np.fft.fft2(g0 - g0.mean())))
f[H // 2 - 2:H // 2 + 3, W // 2 - 2:W // 2 + 3] = 0
iy, ix = np.unravel_index(np.argmax(f), f.shape)
t = np.arctan2(-(iy - H // 2) / H, (ix - W // 2) / W)
K = 0.0
cx, cy = W // 2, H // 2
t, K = fit((cx - 60, cy - 60, cx + 60, cy + 60), 1, t, K, True)
t, K = fit((cx - 200, cy - 150, cx + 200, cy + 150), 2, t, K, False)
t, K = fit((0, 0, W, H), 3, t, K, False)
yy, xx = np.mgrid[0:H, 0:W]
if np.cos(t) < 0 or (abs(np.cos(t)) < 1e-9 and np.sin(t) > 0):   # a stripe pattern is its own mirror image: report the angle in (-90, 90]
    t, K = t - np.pi, -K - wa
d = np.abs(model(t, K, xx + .5, yy + .5) - im).mean(axis=2)[keep]
print(f"{a.png}: angle {np.degrees(np.arctan2(np.sin(t), np.cos(t))):.3f} deg, phase {K % P:.3f}, mean error {d.mean():.3f}, "
      f"largest {d.max():.0f} grey levels")
raise SystemExit(0 if d.mean() < 1.5 and (a.hard or d.max() < 12) else 1)
