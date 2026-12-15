#include "../src/logic.h"
#include <stdio.h>
#include <math.h>

static int fails, n;
#define EQ(a, b) do { long long _a = (a), _b = (b); n++; if (_a != _b) { fails++; \
    printf("FAIL %s:%d %s = %lld, want %lld\n", __FILE__, __LINE__, #a, _a, _b); } } while (0)
#define OK(c) EQ(!!(c), 1)

static double frand(unsigned *s) { *s = *s * 1664525u + 1013904223u; return (*s >> 8) / 16777216.0; }

/* the matrix puts the tile where the phase formula says */
static void matrix(void)
{
    unsigned seed = 7;
    int it, k;
    for (it = 0; it < 2000; it++) {
        double t = frand(&seed) * 12.566 - 6.283, px = frand(&seed) * 3840, py = frand(&seed) * 2160;
        double s = (frand(&seed) - 0.5) * 400;
        double cx = cos(t), cy = -sin(t);
        float m[6];
        sw_matrix(t, px, py, s, m);
        for (k = 0; k < 4; k++) {
            double x = frand(&seed) * 3840, y = frand(&seed) * 2160;
            double u = cx * (x - px) + cy * (y - py) + s, v = -cy * (x - px) + cx * (y - py);   /* tile x, y */
            double sx = u * m[0] + v * m[2] + m[4], sy = u * m[1] + v * m[3] + m[5];
            OK(fabs(sx - x) < 0.01 && fabs(sy - y) < 0.01);
        }
        /* sw_phase0 is the phase of the origin; the pivot may move with comp and change nothing */
        {
            double dpx = (frand(&seed) - 0.5) * 300, dpy = (frand(&seed) - 0.5) * 300;
            double s2 = s + cx * dpx + cy * dpy;
            OK(fabs(sw_phase0(t, px + dpx, py + dpy, s2) - sw_phase0(t, px, py, s)) < 1e-9);
            OK(fabs(sw_phase0(t, px, py, s) - (cx * (0 - px) + cy * (0 - py) + s)) < 1e-9);
        }
    }
    {   /* angle 0: stripes are vertical and flow to the right by s; the tile starts at the pivot */
        float m[6];
        sw_matrix(0, 100, 50, 3, m);
        OK(m[0] == 1 && m[1] == 0 && m[2] == 0 && m[3] == 1 && m[4] == 97 && m[5] == 50);
    }
}

static void tile(void)
{
    unsigned t[49];
    int i, j;
    sw_tile(t, 3, 4, 0xFFFFFF, 0x102030);
    for (j = 0; j < 7; j++)
        for (i = 0; i < 7; i++) EQ(t[j * 7 + i], i < 3 ? 0xFFFFFFFFu : 0xFF102030u);
}

static void fade(void)
{
    int i;
    double prev = 2;
    EQ(sw_mix(1, 1), 188);                       /* #BCBCBC, as on Android */
    OK(sw_mix(9, 1) > sw_mix(1, 1));
    OK(sw_mix(1, 9) < sw_mix(1, 1));
    OK(sw_mix(200, 1) <= 255 && sw_mix(1, 200) >= 0);
    OK(sw_fade(0) == 1 && sw_fade(1) == 0 && sw_fade(-1) == 1 && sw_fade(2) == 0);
    OK(fabs(sw_fade(0.5) - 0.5) < 1e-12);
    for (i = 0; i <= 100; i++) { double a = sw_fade(i / 100.0); OK(a <= prev); prev = a; }   /* never rises inward */
}

static void slow(void)
{
    unsigned long long seeds[] = { 1, 2, 12345, 0xDEADBEEFCAFEULL };
    int si, i, neg = 0, pos = 0;
    for (si = 0; si < 4; si++) {
        double prevf = 0, prevr = 0, pp[2] = { 0, 0 };
        for (i = 0; i < 20000; i++) {          /* 10 minutes at 1/32 s */
            double t = i / 32.0, f = sw_flow_speed(t, seeds[si]), r = sw_rot_speed(t, seeds[si]), pv[2];
            sw_pivot(t, 1920, 1080, seeds[si], pv);
            OK(fabs(f) <= 20 + 1e-9 && fabs(r) <= 5 + 1e-9);
            OK(pv[0] >= 1920 * 0.08 - 1e-9 && pv[0] <= 1920 * 0.92 + 1e-9);
            OK(pv[1] >= 1080 * 0.08 - 1e-9 && pv[1] <= 1080 * 0.92 + 1e-9);
            if (i) {                            /* smooth: no jumps from step to step */
                OK(fabs(f - prevf) < 0.6 && fabs(r - prevr) < 0.15);
                OK(hypot(pv[0] - pp[0], pv[1] - pp[1]) < 12);
            }
            prevf = f; prevr = r; pp[0] = pv[0]; pp[1] = pv[1];
            if (f < 0) neg++; else pos++;
        }
        OK(sw_flow_speed(10.5, seeds[si]) == sw_flow_speed(10.5, seeds[si]));   /* deterministic */
    }
    OK(neg > 20000 && pos > 20000);             /* it reverses: both signs occur */
    OK(sw_flow_speed(5, 1) != sw_flow_speed(5, 2));
}

static void rotation(void)
{
    unsigned long long seeds[] = { 1, 2, 12345, 0xDEADBEEFCAFEULL };
    int si, i, cw, same = 1;
    for (si = 0; si < 4; si++)
        for (i = 0; i < 2000; i++) {            /* random off: exactly the setting, either direction */
            double t = i / 8.0;
            OK(sw_rotation(-5, 0, 5, t, seeds[si]) == -5 && sw_rotation(5, 0, 5, t, seeds[si]) == 5);
            OK(sw_rotation(0, 0, 5, t, seeds[si]) == 0);
            /* rotation off, random on: as before, the random value itself (both directions) */
            same &= sw_rotation(0, 1, 5, t, seeds[si]) == -sw_rot_speed(t, seeds[si]);
        }
    OK(same);
    for (cw = 0; cw < 2; cw++) {                 /* defaults: 5 deg/s clockwise or counter-clockwise, range 5 */
        double base = cw ? -5 : 5, lo = 99, hi = -99;
        int pos = 0, neg = 0;
        for (si = 0; si < 4; si++)
            for (i = 0; i < 40000; i++) {        /* 5000 s at 1/8 s */
                double w = sw_rotation(base, 1, 5, i / 8.0, seeds[si]);
                if (w < lo) lo = w;
                if (w > hi) hi = w;
                if (w > 0.5) pos++; else if (w < -0.5) neg++;
            }
        printf("random rotation, base %+.0f deg/s: %.2f .. %.2f deg/s, clockwise %d, counter-clockwise %d samples\n",
               base, lo, hi, neg, pos);
        OK(pos > 1000 && neg > 1000);            /* both directions occur */
        OK(lo >= -15 - 1e-9 && hi <= 15 + 1e-9);
    }
}

static void bright(void)
{
    int pct;
    unsigned prev = 0;
    OK(sw_bright_map(0, 100, 0) == 0 && sw_bright_map(0, 100, 100) == 100 && sw_bright_map(0, 100, 37) == 37);
    OK(sw_bright_map(10, 90, 0) == 10 && sw_bright_map(10, 90, 100) == 90 && sw_bright_map(10, 90, 50) == 50);
    OK(sw_bright_map(0, 255, 50) == 128);            /* rounds to nearest */
    OK(sw_bright_map(20, 20, 70) == 20);             /* an empty range stays at its minimum */
    OK(sw_bright_map(0, 100, -5) == 0 && sw_bright_map(0, 100, 500) == 100);
    for (pct = 0; pct <= 100; pct++) {
        unsigned v = sw_bright_map(3, 77, pct);
        OK(v >= 3 && v <= 77 && v >= prev);          /* inside the range and never going down */
        prev = v;
    }
}

int main(void)
{
    bright();
    matrix();
    tile();
    fade();
    slow();
    rotation();
    printf("%d checks, %d failed\n", n, fails);
    return fails != 0;
}
