#include <math.h>
#include "logic.h"

void sw_matrix(double t, double px, double py, double s, float m[6])
{
    double c = cos(t), n = sin(t);
    m[0] = (float)c;  m[1] = (float)-n;
    m[2] = (float)n;  m[3] = (float)c;
    m[4] = (float)(px - s * c);
    m[5] = (float)(py + s * n);
}

double sw_phase0(double t, double px, double py, double s)
{
    return s - (cos(t) * px - sin(t) * py);
}

void sw_tile(unsigned *out, int wa, int wb, unsigned ca, unsigned cb)
{
    int i, j, p = wa + wb;
    for (j = 0; j < p; j++)
        for (i = 0; i < p; i++) out[j * p + i] = 0xFF000000u | (i < wa ? ca : cb);
}

double sw_fade(double u)
{
    return u <= 0 ? 1 : u >= 1 ? 0 : 1 - u * u * (3 - 2 * u);
}

int sw_mix(int wa, int wb)
{
    double l = (double)wa / (wa + wb);
    double s = l <= 0.0031308 ? l * 12.92 : 1.055 * pow(l, 1 / 2.4) - 0.055;
    return (int)(s * 255 + 0.5);
}

/* ---- slow random change ---- */

static double wave(double t, unsigned long long seed, const double *per, const double *amp, int tag)
{
    double s = 0;
    int i;
    for (i = 0; i < 3; i++) {
        unsigned long long x = seed ^ ((unsigned long long)tag << 32) ^ ((unsigned long long)i * 0x9E3779B97F4A7C15ULL);
        double ph;
        x ^= x >> 30; x *= 0xBF58476D1CE4E5B9ULL;
        x ^= x >> 27; x *= 0x94D049BB133111EBULL;
        x ^= x >> 31;
        ph = (double)(x & 0xFFFFFFULL) / 16777216.0 * 6.283185307179586;
        s += amp[i] * sin(6.283185307179586 * t / per[i] + ph);
    }
    return s < -1 ? -1 : s > 1 ? 1 : s;
}

/* odd monotone map: quick through zero, lingers near the ends of the range */
static double shape(double u)
{
    return u <= -1 ? -1 : u >= 1 ? 1 : tanh(2.5 * u) / tanh(2.5);
}

static const double kAmp[3] = { 0.50, 0.32, 0.18 };

double sw_flow_speed(double t, unsigned long long seed)
{
    static const double per[3] = { 37, 53, 79 };
    return 20 * shape(wave(t, seed, per, kAmp, 0xF10));
}

double sw_rot_speed(double t, unsigned long long seed)
{
    static const double per[3] = { 43, 67, 97 };
    return 5 * shape(wave(t, seed, per, kAmp, 0xF20));
}

double sw_rotation(double base, int random_on, double range, double t, unsigned long long seed)
{
    if (!random_on) return base;
    return base - sw_rot_speed(t, seed) / 5 * (range + fabs(base));
}

void sw_pivot(double t, double w, double h, unsigned long long seed, double out[2])
{
    static const double px[3] = { 41, 63, 89 }, py[3] = { 47, 71, 97 };
    double nx = wave(t, seed, px, kAmp, 0x51), ny = wave(t, seed, py, kAmp, 0xA3);
    double mx = w * 0.08 > 8 ? w * 0.08 : 8, my = h * 0.08 > 8 ? h * 0.08 : 8;
    double rw = w - 2 * mx, rh = h - 2 * my;
    if (rw < 0) rw = 0;
    if (rh < 0) rh = 0;
    out[0] = mx + rw * (0.5 + 0.5 * nx);
    out[1] = my + rh * (0.5 + 0.5 * ny);
}

unsigned sw_bright_map(unsigned lo, unsigned hi, int pct)
{
    if (pct < 0) pct = 0;
    if (pct > 100) pct = 100;
    if (hi <= lo) return lo;
    return lo + ((hi - lo) * (unsigned)pct + 50) / 100;
}
