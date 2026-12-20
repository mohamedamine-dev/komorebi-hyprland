// Offline colour grading + pagoda aperture map for the 1920x1080 Komorebi crop.
#include <algorithm>
#include <array>
#include <cairo.h>
#include <cmath>
#include <cstdio>
#include <random>
#include <string>
#include <vector>
using namespace std;
constexpr int W = 1920, H = 1080;
double sat(double t) { return clamp(t, 0., 1.); }
double smooth(double a, double b, double t) {
    t = sat((t - a) / (b - a));
    return t * t * (3 - 2 * t);
}
struct C {
    double r, g, b;
    C operator*(double w) const { return {r * w, g * w, b * w}; }
    C operator+(C c) const { return {r + c.r, g + c.g, b + c.b}; }
    int hex() {
        auto v = [](double a) { return (int)clamp(round(a), 0., 255.); };
        return 0xff000000 | (v(r) << 16) | (v(g) << 8) | v(b);
    }
};
C mix(C a, C b, double t) { return a * (1 - t) + b * t; }
struct Opening {
    int l, t, r, b;
    double strength, frame;
};
const Opening apertures[] = {
    {320, 398, 333, 454, .49, 0}, {338, 394, 368, 452, .59, 0}, {450, 396, 462, 438, .57, 0},
    {466, 397, 502, 437, .66, 1}, {525, 392, 562, 435, 1, 1},   {594, 395, 655, 439, .27, 2},
    {670, 406, 700, 445, .98, 1}, {275, 711, 282, 776, .28, 0}, {286, 708, 294, 776, .38, 0},
    {300, 703, 332, 774, .55, 1}, {387, 696, 423, 807, .48, 1}, {440, 711, 452, 778, .45, 0},
    {460, 717, 494, 777, .65, 1}, {525, 708, 582, 774, 1, 2},   {617, 708, 709, 805, .43, 3},
    {728, 710, 771, 774, 1, 1},   {638, 778, 642, 795, 1, 0},   {686, 778, 690, 784, 1, 0},
    {489, 779, 496, 784, .9, 0},  {652, 488, 657, 495, 1, 0},   {669, 463, 678, 473, .96, 0},
    {862, 826, 875, 834, .86, 0}, {902, 823, 916, 833, .83, 0}, {935, 822, 946, 831, .85, 0}};
// All light, including the soft falloff, is clipped to the interiors.
double windowLight(double x, double y) {
    if (x < 275 || x > 948 || y < 390 || y > 834)
        return 0;
    for (auto a : apertures) {
        if (x < a.l || y < a.t || x > a.r || y > a.b)
            continue;
        if (a.l == 617 && y > 773 && (x < 645 || x > 684))
            continue;
        if (a.l == 300 && y > 762 && x > 317)
            continue;
        if (a.l == 460 && x > 485 && y > 773)
            continue;
        double u = (x - a.l) / (a.r - a.l), v = (y - a.t) / (a.b - a.t);
        double inner = exp(-3.2 * (pow(u - .54, 2) + pow(v - .59, 2)));
        double light = a.strength * (.46 + .56 * inner);
        if (a.frame) {
            double d = abs(remainder(u * (a.frame + 1), 1.)) * (a.r - a.l) / (a.frame + 1);
            if (d < 1.2 || abs(v - .30) * (a.b - a.t) < 1.05)
                light *= .29;
        }
        return light;
    }
    return 0;
}
C lamp(double w) {
    if (w < .25)
        return mix({39, 23, 46}, {210, 65, 37}, w * 4);
    if (w < .63)
        return mix({210, 65, 37}, {255, 150, 53}, (w - .25) / .38);
    return mix({255, 150, 53}, {255, 235, 159}, (w - .63) / .37);
}
double skyline(double x) {
    static constexpr double a[][2] = {{0, 0},     {145, 0},   {216, 54},  {274, 97},  {345, 90},  {400, 133},
                                      {454, 144}, {520, 169}, {570, 185}, {606, 201}, {657, 208}, {691, 232},
                                      {720, 237}, {760, 251}, {840, 245}, {960, 244}};
    for (int i = 1; i < 16; i++)
        if (x <= a[i][0])
            return lerp(a[i - 1][1], a[i][1], (x - a[i - 1][0]) / (a[i][0] - a[i - 1][0]));
    return 244;
}
int main(int argc, char **argv) {
    if (argc != 2)
        return 1;
    auto in = cairo_image_surface_create_from_png(argv[1]);
    if (cairo_image_surface_get_width(in) != W || cairo_image_surface_get_height(in) != H)
        return 2;
    unsigned *src = (unsigned *)cairo_image_surface_get_data(in);
    auto out = cairo_image_surface_create(CAIRO_FORMAT_RGB24, W, H);
    unsigned *dst = (unsigned *)cairo_image_surface_get_data(out);
    for (string phase : {"night", "dawn", "day", "sunset"}) {
        bool night = phase == "night", dawn = phase == "dawn", day = phase == "day";
        for (int j = 0; j < H; j++)
            for (int i = 0; i < W; i++) {
                unsigned v = src[j * W + i];
                double r = v >> 16 & 255, g = v >> 8 & 255, b = v & 255;
                double x = i * .5, y = j * .5;
                double l = (.28 * r + .43 * g + .29 * b) / 255.;
                double air = smooth(-8, 17, skyline(x) - y) * smooth(94, 190, r) * smooth(10, 56, r - g);
                double sun = exp(-pow((x - 835) / 320, 2) - pow((y - 235) / 105, 2));
                C base{r, g, b}, c = base;
                if (night) {
                    // A cool value ramp preserves the ridgelines, retaining a little red in the maple
                    // foliage.
                    c = C{3, 6, 19} + C{75, 79, 133} * pow(l, 1.47) + C{.14 * r, .055 * g, .115 * b};
                    c = mix(c, C{19, 19, 58} + C{44, 57, 106} * l + C{23, 3, 20} * sun, air * .8);
                    c = c + C{24, 6, 13} * (sun * smooth(.49, .94, l));
                } else if (day) {
                    C landscape = C{r * .73 + g * .12, g * .83 + b * .34, b * .9 + g * .36} + C{3, 7, 13};
                    landscape = mix(landscape, C{r * .98, g * 1.06, b * .88},
                                    smooth(1.45, 3.3, r / (g + 1)) * smooth(125, 240, r) * .82);
                    C sky = C{53, 128, 198} + C{170, 101, 44} * smooth(10, 244, y) + C{40, 30, 10} * sun;
                    sky = mix(sky, {255, 244, 229}, smooth(112, 215, g) * .86);
                    c = mix(landscape, sky, air);
                } else if (dawn) {
                    C landscape = C{r * .78 + g * .15, g * .82 + b * .21, b * .98 + r * .14} + C{8, 4, 14};
                    c = mix(landscape,
                            C{89, 88, 170} + C{155, 89, 20} * smooth(12, 233, y) + C{28, 31, 12} * sun,
                            air * .82);
                }
                double a = 0;
                if (i >= 315 && i < 660 && j > 370 && j < 600) {
                    for (double u : {.5, 1.5})
                        for (double h : {.5, 1.5})
                            a += .25 * windowLight((i - 180) * 2 + u, (j - 180) * 2 + h);
                    if (a > 0) {
                        if (day)
                            c = mix(c, {53, 53, 83}, .80);
                        else
                            c = mix(c, lamp(a), night ? 1 : dawn ? .46 : .94);
                    }
                }
                dst[j * W + i] = c.hex();
            }
        cairo_surface_mark_dirty(out);
        if (night) {
            mt19937 rng(422);
            auto ctx = cairo_create(out);
            for (int n = 0; n < 145; n++) {
                int x = 1090 + rng() % 824, y = 100 + rng() % 370;
                if (y > 2 * skyline(x / 2.) - 28 || (x < 1220 && y < 209) ||
                    (x > 1340 && x < 1790 && y < 317))
                    continue;
                bool sky = true;
                for (int h = -4; h <= 4; h++)
                    for (int k = -4; k <= 4; k++) {
                        auto v = src[(y + h) * W + x + k];
                        if ((v >> 16 & 255) < 224 || (v >> 8 & 255) < 86)
                            sky = false;
                    }
                if (!sky)
                    continue;
                cairo_set_source_rgba(ctx, 1, .94, .89, .30 + (rng() % 35) * .01);
                cairo_arc(ctx, x + .5, y + .5, .58 + .01 * (rng() % 75), 0, 2 * M_PI);
                cairo_fill(ctx);
            }
            cairo_destroy(ctx);
        }
        if (cairo_surface_write_to_png(out, ("lighting/" + phase + ".png").c_str()))
            return 3;
    }
}
