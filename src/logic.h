/* Pattern maths of StripeWander.  No Windows calls, so it is unit-tested natively. */
#ifndef LOGIC_H
#define LOGIC_H

/* The picture is one square tile of (wa + wb) x (wa + wb) texels that the GPU repeats: every row is wa texels
 * of A, then wb of B.  Tile x is the position across the stripes ("phase"); tile y runs along them.  (The tile is
 * square because Wine's Direct2D scales a non-square brush tile wrongly once it is rotated.)
 *
 * Angle t is the direction of flow, counter-clockwise on screen (y points down): d = (cos t, -sin t).
 * The phase of a screen point p is  u(p) = d . (p - pivot) + s,  where s = comp - flow is the phase at the
 * pivot.  Moving the pivot by dp together with comp += d . dp leaves the picture where it was. */

/* tile -> screen matrix in Direct2D order: x' = x*m[0] + y*m[2] + m[4], y' = x*m[1] + y*m[3] + m[5] */
void sw_matrix(double t, double px, double py, double s, float m[6]);
double sw_phase0(double t, double px, double py, double s);   /* u at the screen origin: all that matters */
void sw_tile(unsigned *out, int wa, int wb, unsigned ca, unsigned cb);   /* ARGB texels, (wa+wb)^2 of them */

/* Edge fade: alpha 0..1 at a fraction u (0 = outermost edge, 1 = inner end) of the fade width (smoothstep),
 * and the gamma-aware (linear light) mix of white and black weighted by their widths, as a grey level. */
double sw_fade(double u);
int sw_mix(int wa, int wb);

/* slow random change (the Android "ゆっくりランダムに変化"): each is smooth in t and in -1..1 times
 * 20 px/s (flow), 5 deg/s (rotation); the pivot wanders on screen */
double sw_flow_speed(double t, unsigned long long seed);
double sw_rot_speed(double t, unsigned long long seed);
void sw_pivot(double t, double w, double h, unsigned long long seed, double out[2]);

/* signed rotation speed in deg/s (counter-clockwise positive): base is the rotation setting (0 when it is off);
 * with the random change on, a slow random value spans base -+ (range + |base|), so both directions occur */
double sw_rotation(double base, int random_on, double range, double t, unsigned long long seed);

/* monitor brightness: pct (0..100) mapped onto the monitor's own min..max range */
unsigned sw_bright_map(unsigned lo, unsigned hi, int pct);

#endif
