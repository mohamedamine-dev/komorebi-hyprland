#include "layer.h"
#include "viewporter.h"
#include <algorithm>
#include <array>
#include <cairo.h>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <fcntl.h>
#include <fstream>
#include <gio/gio.h>
#include <glib-unix.h>
#include <json-c/json.h>
#include <malloc.h>
#include <pulse/glib-mainloop.h>
#include <pulse/pulseaudio.h>
#include <string>
#include <sys/inotify.h>
#include <sys/mman.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/un.h>
#include <unistd.h>
#include <vector>
#include <wayland-client.h>
using namespace std;
using J = json_object *;
static J get(J a, const char *k) { return json_object_object_get(a, k); }
static int num(J a, const char *k) { return json_object_get_int(get(a, k)); }
static string str(J a, const char *k) {
    const char *x = json_object_get_string(get(a, k));
    return x ? x : "";
}
static string home = getenv("HOME"), root = home + "/.local/share/komorebi-desktop/",
              cache = home + "/.cache/noctalia/", runtime = getenv("XDG_RUNTIME_DIR");
static string ipath = runtime + "/hypr/" + (getenv("HYPRLAND_INSTANCE_SIGNATURE") ?: "") + "/";
static void fail(const char *s) {
    perror(s);
    exit(1);
}
static int sock(const char *file) {
    int fd = socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0);
    sockaddr_un a{};
    a.sun_family = AF_UNIX;
    snprintf(a.sun_path, sizeof a.sun_path, "%s%s", ipath.c_str(), file);
    if (connect(fd, (sockaddr *)&a, sizeof a) < 0) {
        close(fd);
        return -1;
    }
    timeval tv{1, 0};
    setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof tv);
    return fd;
}
static J hypr(const char *req) {
    int fd = sock(".socket.sock");
    if (fd < 0)
        return nullptr;
    string s;
    char b[8192];
    if (send(fd, req, strlen(req), MSG_NOSIGNAL) > 0) {
        ssize_t n;
        while ((n = read(fd, b, sizeof b)) > 0)
            s.append(b, n);
    }
    close(fd);
    return json_tokener_parse(s.c_str());
}
static string fmt(const char *f, time_t t = time(nullptr)) {
    char b[120];
    strftime(b, sizeof b, f, localtime(&t));
    return b;
}
static void color(cairo_t *c, int rgb, double a = 1) {
    cairo_set_source_rgba(c, (rgb >> 16 & 255) / 255., (rgb >> 8 & 255) / 255., (rgb & 255) / 255., a);
}
static void box(cairo_t *c, double x, double y, double w, double h, double r, int rgb, double a) {
    cairo_new_sub_path(c);
    cairo_arc(c, x + w - r, y + r, r, -M_PI / 2, 0);
    cairo_arc(c, x + w - r, y + h - r, r, 0, M_PI / 2);
    cairo_arc(c, x + r, y + h - r, r, M_PI / 2, M_PI);
    cairo_arc(c, x + r, y + r, r, M_PI, 1.5 * M_PI);
    cairo_close_path(c);
    color(c, rgb, a);
    cairo_fill(c);
}
static void text(cairo_t *c, string s, double x, double y, double size, int rgb = 0xfff4e9, bool bold = false,
                 int align = 0) {
    cairo_select_font_face(c, "Noto Sans", CAIRO_FONT_SLANT_NORMAL,
                           bold ? CAIRO_FONT_WEIGHT_BOLD : CAIRO_FONT_WEIGHT_NORMAL);
    cairo_set_font_size(c, size);
    cairo_text_extents_t e;
    cairo_text_extents(c, s.c_str(), &e);
    cairo_move_to(c, x - (align == 0 ? e.x_advance / 2 : align < 0 ? 0 : e.x_advance), y);
    color(c, rgb);
    cairo_show_text(c, s.c_str());
}
constexpr int W = 1920, H = 1080;
struct Zone {
    int x, y, a, b, threshold;
};
// Canopy islands in half-resolution artwork space. Luminance rejects sky and mountain gaps.
const Zone zones[] = {
    {0, 68, 92, 114, 60},     {22, 105, 116, 146, 57},  {0, 158, 81, 247, 72},    {0, 245, 87, 341, 85},
    {0, 313, 128, 384, 75},   {75, 343, 151, 377, 82},  {157, 363, 318, 412, 56}, {204, 305, 275, 351, 64},
    {348, 292, 406, 332, 59}, {404, 269, 515, 320, 69}, {483, 287, 551, 316, 86}, {465, 323, 546, 369, 75},
    {521, 350, 580, 376, 74}, {571, 458, 648, 487, 66}, {846, 283, 960, 376, 82}, {815, 362, 955, 414, 61},
    {803, 406, 916, 446, 56}, {527, 0, 689, 56, 74},    {480, 38, 579, 96, 73},   {397, 73, 531, 133, 71},
    {455, 117, 528, 144, 65}, {623, 0, 732, 81, 71},    {745, 0, 874, 81, 73},    {693, 78, 766, 125, 86},
    {876, 0, 927, 28, 66},    {829, 27, 960, 53, 58},   {427, 413, 469, 442, 70}, {455, 447, 537, 496, 83},
    {0, 459, 127, 540, 60}};
static unsigned char hit[540][960];
static vector<pair<int, int>> points[size(zones)];
static void mask(bool generate) {
    if (generate) {
        auto s = cairo_image_surface_create_from_png((root + "sunset.png").c_str());
        if (cairo_surface_status(s))
            exit(1);
        for (unsigned i = 0; i < size(zones); i++) {
            auto z = zones[i];
            for (int y = z.y; y < z.b; y++)
                for (int x = z.x; x < z.a; x++) {
                    auto p = ((uint32_t *)cairo_image_surface_get_data(s))[y * 2 * W + x * 2];
                    int r = p >> 16 & 255, g = p >> 8 & 255, b = p & 255;
                    if (y < 319 && x >= 200 && x < 250)
                        continue;
                    if ((r + g * 2 + b) / 4 < z.threshold || (x < 140 && r > 130 && g < 50))
                        hit[y][x] = i + 1;
                }
        }
        cairo_surface_destroy(s);
        ofstream("canopy.bin", ios::binary).write((char *)hit, sizeof hit);
    } else if (!ifstream(root + "canopy.bin", ios::binary).read((char *)hit, sizeof hit))
        exit(2);
    for (int y = 0; y < 540; y++)
        for (int x = 0; x < 960; x++)
            if (auto id = hit[y][x])
                points[id - 1].emplace_back(x, y);
}
static double rnd() { return rand() / double(RAND_MAX); }
struct Leaf {
    double x, y, dx, dy, age, rot, phase, s;
    int shade;
};
vector<Leaf> leaves;
static void spawn(int x, int y, int n) {
    if (x < 0 || x >= 960 || y < 0 || y >= 540 || !hit[y][x])
        return;
    auto &pool = points[hit[y][x] - 1];
    int shades[] = {0xffb45f, 0xe8523a, 0xff8670, 0xf89248, 0xffcb79};
    while (n-- > 0 && leaves.size() < 55) {
        auto [u, v] = pool[rand() % pool.size()];
        leaves.push_back({double(u * 2), double(v * 2), rnd() * 46 - 23, 34 + 32 * rnd(), 0, rnd() * 6,
                          rnd() * 6, 4.5 + rnd() * 6, shades[rand() % 5]});
    }
}
static void autumn(cairo_t *c, Leaf l) {
    cairo_save(c);
    cairo_translate(c, l.x, l.y);
    cairo_rotate(c, l.rot);
    cairo_scale(c, l.s * (.32 + .68 * abs(cos(l.age * 1.8 + l.phase))), l.s);
    cairo_move_to(c, 0, 1);
    for (auto [x, y] : initializer_list<pair<double, double>>{{-.7, .63},
                                                              {-.5, .4},
                                                              {-1, -.1},
                                                              {-.55, -.06},
                                                              {-.63, -.63},
                                                              {-.22, -.4},
                                                              {0, -1.25},
                                                              {.22, -.4},
                                                              {.63, -.63},
                                                              {.55, -.06},
                                                              {1, -.1},
                                                              {.5, .4},
                                                              {.7, .63}})
        cairo_line_to(c, x, y);
    cairo_close_path(c);
    color(c, l.shade, min(1., l.age * 4) * .89);
    cairo_fill(c);
    cairo_move_to(c, 0, 1.45);
    cairo_line_to(c, 0, -.5);
    cairo_set_line_width(c, .1);
    color(c, 0x86322f, .73);
    cairo_stroke(c);
    cairo_restore(c);
}
static string phase = "night";
static string glassPath() { return root + "lighting/glass-" + phase + ".png"; }
static bool night, rain, mist, cloudy, valid;
static int code;
static J weather = nullptr;
static void forecast() {
    if (weather)
        json_object_put(weather);
    weather = json_object_from_file((cache + "weather.json").c_str());
    J a = get(weather, "snapshot"), b = get(a, "current");
    valid = num(a, "valid") && b && time(nullptr) - json_object_get_int64(get(a, "fetched_at")) < 10800;
    code = valid ? num(b, "weather_code") : 0;
    night = phase == "night" || (phase != "day" && valid && !num(b, "is_day"));
    rain = code >= 51 && !(code >= 71 && code <= 77) && code != 85 && code != 86;
    mist = code == 45 || code == 48;
    cloudy = code >= 2;
}
static string temp(J a, const char *k) {
    return get(a, k) ? to_string(lround(json_object_get_double(get(a, k)))) + "°" : "–";
}
static void icon(cairo_t *c, int v, double x, double y, double z, bool dark = false) {
    cairo_new_path(c);
    cairo_save(c);
    cairo_translate(c, x, y);
    cairo_scale(c, z, z);
    cairo_set_line_width(c, 1.7);
    cairo_set_line_cap(c, CAIRO_LINE_CAP_ROUND);
    color(c, 0xffd19a);
    if (v <= 2) {
        cairo_arc(c, v == 2 ? -4 : 0, v == 2 ? -3 : 0, 5, 0, 2 * M_PI);
        cairo_fill(c);
        if (dark) {
            color(c, 0x543445);
            cairo_arc(c, 2, -2, 4, 0, 2 * M_PI);
            cairo_fill(c);
        } else
            for (int k = 0; k < 8; k++) {
                cairo_rotate(c, M_PI / 4);
                cairo_move_to(c, 0, 7);
                cairo_line_to(c, 0, 9);
                cairo_stroke(c);
            }
    }
    if (v >= 2) {
        color(c, 0xffe5df);
        cairo_arc(c, -5, 1, 4, M_PI / 2, 1.5 * M_PI);
        cairo_arc(c, 0, -1, 5.5, M_PI, 2 * M_PI);
        cairo_arc(c, 5, 1, 4, -M_PI / 2, M_PI / 2);
        cairo_fill(c);
        if (v >= 51) {
            for (int i = -5; i <= 6; i += 5) {
                cairo_move_to(c, i, 7);
                cairo_line_to(c, i - 1, 9);
            }
            cairo_stroke(c);
        }
    }
    cairo_restore(c);
}
static void still(cairo_t *c, bool live) {
    if (live && valid && (cloudy || rain || mist)) {
        auto p = cairo_pattern_create_linear(0, 0, 0, 1080);
        // Time of day is baked into the native desktop. Only weather is layered here.
        cairo_pattern_add_color_stop_rgba(p, 0, .15, .16, .30, rain ? .29 : .10);
        cairo_pattern_add_color_stop_rgba(p, 1, .10, .10, .19, 0);
        cairo_set_source(c, p);
        cairo_paint(c);
        cairo_pattern_destroy(p);
        if (cloudy) {
            auto q = cairo_pattern_create_linear(0, 100, 0, 960);
            cairo_pattern_add_color_stop_rgba(q, 0, .9, .84, .95, 0);
            cairo_pattern_add_color_stop_rgba(q, .57, .89, .84, .95,
                                              (night ? .43 : 1.) * (mist   ? .34
                                                                    : rain ? .13
                                                                           : .055));
            cairo_pattern_add_color_stop_rgba(q, 1, .89, .84, .95, 0);
            cairo_set_source(c, q);
            cairo_paint(c);
            cairo_pattern_destroy(q);
        }
    }
    // The static, prefiltered inset gives the card soft edges without a live blur pass.
    auto glass = cairo_image_surface_create_from_png(glassPath().c_str());
    if (!cairo_surface_status(glass)) {
        cairo_save(c);
        cairo_new_sub_path(c);
        cairo_arc(c, 1123, 114, 23, -M_PI / 2, 0);
        cairo_arc(c, 1123, 361, 23, 0, M_PI / 2);
        cairo_arc(c, 797, 361, 23, M_PI / 2, M_PI);
        cairo_arc(c, 797, 114, 23, M_PI, 1.5 * M_PI);
        cairo_close_path(c);
        cairo_clip(c);
        cairo_set_source_surface(c, glass, 740, 60);
        cairo_paint_with_alpha(c, .91);
        cairo_restore(c);
    }
    cairo_surface_destroy(glass);
    box(c, 774, 91, 372, 293, 23, 0x211326, phase == "night" ? .48 : .55);
    text(c, fmt("%I:%M %p"), 960, 156, 46, 0xfff4ee, true);
    text(c, fmt("%A  ·  %d %B"), 960, 184, 16, 0xffdec7);
    if (!valid) {
        text(c, "Forecast offline", 960, 279, 18);
        return;
    }
    J a = get(weather, "snapshot"), b = get(a, "current"), ds = get(a, "forecast_days");
    icon(c, code, 861, 226, 1.8, night);
    text(c, temp(b, "temperature_c"), 914, 240, 34, 0xfff4ea, true);
    text(c, "Feels like " + temp(b, "apparent_temperature_c"), 963, 224, 16, 0xffead9, false, -1);
    text(c,
         to_string(lround(json_object_get_double(get(b, "wind_speed_kmh")))) + " km/h  ·  " +
             to_string(num(b, "relative_humidity_percent")) + "%",
         963, 245, 14, 0xf8d4c6, false, -1);
    box(c, 804, 267, 312, 1, .5, 0xffe5d6, .27);
    for (int i = 0; i < 5 && ds && i < (int)json_object_array_length(ds); i++) {
        auto d = json_object_array_get_idx(ds, i);
        int x = 838 + i * 61;
        tm dt{};
        strptime(str(d, "date_iso").c_str(), "%Y-%m-%d", &dt);
        dt.tm_isdst = -1;
        text(c, i == 0 ? "Today" : fmt("%a", mktime(&dt)), x, 295, 15, 0xffe8de, true);
        icon(c, num(d, "weather_code"), x, 320, 1.13);
        text(c, temp(d, "temperature_max_c") + " " + temp(d, "temperature_min_c"), x, 355, 13, 0xffedd9);
    }
}
static wl_display *display;
static wl_compositor *com;
static wl_shm *shm;
static wp_viewporter *vp;
static zwlr_layer_shell_v1 *shell;
static wl_surface *surf;
static zwlr_layer_surface_v1 *role;
static wp_viewport *view;
static wl_pointer *pointer;
static int sw = 1536, sh = 864, px = -1, py = -1;
static bool live = false, screen = false, ready = false, asleep = false;
static cairo_surface_t *base;
struct Frame {
    wl_buffer *buf{};
    void *mem{};
    bool busy{};
    cairo_surface_t *im{};
    vector<array<int, 4>> old;
    size_t generation{};
};
static Frame frames[2];
constexpr size_t bytes = W * H * 4;
static wl_buffer_listener releaseCB{[](void *d, wl_buffer *) { ((Frame *)d)->busy = false; }};
static Frame *available() {
    for (auto &f : frames)
        if (!f.busy) {
            if (!f.buf) {
                int fd = memfd_create("komorebi", MFD_CLOEXEC);
                if (fd < 0 || ftruncate(fd, bytes) < 0)
                    fail("shm");
                f.mem = mmap(nullptr, bytes, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
                if (f.mem == MAP_FAILED)
                    fail("mmap");
                auto p = wl_shm_create_pool(shm, fd, bytes);
                close(fd);
                f.buf = wl_shm_pool_create_buffer(p, 0, W, H, W * 4, WL_SHM_FORMAT_ARGB8888);
                wl_shm_pool_destroy(p);
                wl_buffer_add_listener(f.buf, &releaseCB, &f);
                f.im = cairo_image_surface_create_for_data((unsigned char *)f.mem, CAIRO_FORMAT_ARGB32, W, H,
                                                           W * 4);
            }
            return &f;
        }
    return nullptr;
}
static guint tick = 0, clockID = 0;
static double sound[35]{}, until = 0;
static bool playing = false, force = true;
static double now() { return g_get_monotonic_time() / 1e6; }
static size_t generation = 1;
static void paint(bool full) {
    if (!surf || !ready)
        return;
    auto f = available();
    if (!f) {
        force = true;
        return;
    }
    if (force)
        full = true;
    force = false;
    // Each damage rectangle includes both old and new particle positions.
    auto c = cairo_create(f->im);
    cairo_set_operator(c, CAIRO_OPERATOR_SOURCE);
    cairo_set_source_surface(c, base, 0, 0);
    if (f->generation == generation && !full) {
        for (auto d : f->old)
            cairo_rectangle(c, d[0], d[1], d[2], d[3]);
        cairo_fill(c);
    } else
        cairo_paint(c);
    f->old.clear();
    f->generation = generation;
    cairo_set_operator(c, CAIRO_OPERATOR_OVER);
    auto dirty = [](double x, double y, int w, int h) {
        wl_surface_damage_buffer(surf, int(x), int(y), w, h);
    };
    if (live) {
        for (auto &l : leaves) {
            f->old.push_back({int(l.x) - 24, int(l.y) - 24, 48, 48});
            if (l.x < 770 || l.x > 1150 || l.y < 85 || l.y > 395)
                autumn(c, l);
            if (!full)
                dirty(l.x - 40, l.y - 40, 80, 80);
        }
        if (rain) {
            double t = now();
            cairo_set_line_width(c, 1.2);
            color(c, 0xffefec, .31);
            for (int k = 0; k < 46; k++) {
                double y = fmod(k * 233 + t * (205 + (k % 5) * 14), 1120.) - 20,
                       x = fmod(k * 547. + 2100. - y * .18, 1920.);
                f->old.push_back({int(x) - 6, int(y) - 2, 10, 22});
                cairo_move_to(c, x, y);
                cairo_line_to(c, x - 3, y + 16);
                if (!full) {
                    dirty(x - 15, y - 53, 40, 80);
                    if (y < 46)
                        dirty(0, 1020, W, 60);
                }
            }
            cairo_stroke(c);
        }
        if (playing) {
            f->old.push_back({850, 399, 220, 86});
            box(c, 856, 403, 208, 76, 18, 0x201626, .54);
            for (int i = 0; i < 35; i++) {
                double h = 2. + min(49., sound[i] * 52.);
                box(c, 873 + i * 5, 441 - h / 2, 3, h, min(1.5, h / 2),
                    i > 10 && i < 24 ? 0xffcf98 : 0xffab9b, .97);
            }
            if (!full)
                dirty(850, 399, 220, 86);
        }
    }
    cairo_destroy(c);
    cairo_surface_flush(f->im);
    f->busy = true;
    wl_surface_attach(surf, f->buf, 0, 0);
    if (full)
        dirty(0, 0, W, H);
    wl_surface_commit(surf);
    wl_display_flush(display);
}
static void background() {
    ++generation;
    auto c = cairo_create(base);
    cairo_set_operator(c, CAIRO_OPERATOR_CLEAR);
    cairo_paint(c);
    cairo_set_operator(c, CAIRO_OPERATOR_OVER);
    still(c, live);
    cairo_destroy(c);
    paint(true);
}
static double priorTick = 0, nextLeaf = 0;
static gboolean animate(gpointer) {
    double t = now(), dt = clamp(t - priorTick, .01, .12);
    priorTick = t;
    if (t > nextLeaf) {
        auto &v = points[rand() % size(points)];
        if (v.size()) {
            auto [x, y] = v[rand() % v.size()];
            spawn(x, y, 1);
        }
        nextLeaf = t + 1.5 + rnd() * 2.5;
    }
    for (auto &l : leaves) {
        l.age += dt;
        l.x += dt * (l.dx + 32 * sin(l.phase + 1.65 * l.age) + 13);
        l.y += dt * l.dy;
        l.rot += dt * (1.1 + .7 * cos(l.phase + l.age));
    }
    auto erased = erase_if(leaves, [](Leaf l) { return l.y > H + 22 || l.x > W + 24 || l.x < -24; });
    bool on = t < until;
    bool changed = (playing != on);
    playing = on;
    if (!leaves.empty() || erased || rain || on || changed)
        paint(changed || erased);
    return G_SOURCE_CONTINUE;
}
static void pos(wl_fixed_t x, wl_fixed_t y) {
    px = wl_fixed_to_double(x) * 960 / sw;
    py = wl_fixed_to_double(y) * 540 / sh;
}
static wl_pointer_listener ptrCB{
    .enter = [](void *, wl_pointer *, uint32_t, wl_surface *, wl_fixed_t x, wl_fixed_t y) { pos(x, y); },
    .leave = [](void *, wl_pointer *, uint32_t, wl_surface *) { px = py = -1; },
    .motion = [](void *, wl_pointer *, uint32_t, wl_fixed_t x, wl_fixed_t y) { pos(x, y); },
    .button =
        [](void *, wl_pointer *, uint32_t, uint32_t, uint32_t b, uint32_t state) {
            if (live && b == 272 && state && !(px >= 387 && px <= 573 && py >= 45 && py <= 192))
                spawn(px, py, 22);
        },
    .axis = [](void *, wl_pointer *, uint32_t, uint32_t, wl_fixed_t) {}};
static wl_seat_listener seatCB{.capabilities =
                                   [](void *, wl_seat *s, uint32_t caps) {
                                       if (!pointer && (caps & 1)) {
                                           pointer = wl_seat_get_pointer(s);
                                           wl_pointer_add_listener(pointer, &ptrCB, nullptr);
                                       }
                                   },
                               .name = [](void *, wl_seat *, const char *) {}};
static wl_registry_listener regCB{[](void *, wl_registry *r, uint32_t n, const char *k, uint32_t v) {
#define BIND(var, iface, ver)                                                                                \
    if (!strcmp(k, #iface))                                                                                  \
    var = (iface *)wl_registry_bind(r, n, &iface##_interface, min(v, (uint32_t)ver))
                                      BIND(com, wl_compositor, 4);
                                      BIND(shm, wl_shm, 1);
                                      BIND(vp, wp_viewporter, 1);
                                      BIND(shell, zwlr_layer_shell_v1, 4);
                                      if (!strcmp(k, "wl_seat")) {
                                          auto s = (wl_seat *)wl_registry_bind(r, n, &wl_seat_interface, 3);
                                          wl_seat_add_listener(s, &seatCB, nullptr);
                                      }
                                  },
                                  [](void *, wl_registry *, uint32_t) {}};
static void input() {
    if (screen || !surf)
        return;
    auto r = wl_compositor_create_region(com);
    if (live)
        for (int y = 0; y < 540; y += 2)
            for (int x = 0; x < 960;) {
                if (!hit[y][x]) {
                    x++;
                    continue;
                }
                int i = x;
                while (x < 960 && hit[y][x])
                    x++;
                wl_region_add(r, i * sw / 960, y * sh / 540, (x - i) * sw / 960 + 1, 2 * sh / 540 + 1);
            }
    wl_surface_set_input_region(surf, r);
    wl_region_destroy(r);
}
static zwlr_layer_surface_v1_listener layerCB{
    [](void *, zwlr_layer_surface_v1 *l, uint32_t serial, uint32_t w, uint32_t h) {
        zwlr_layer_surface_v1_ack_configure(l, serial);
        sw = w;
        sh = h;
        wp_viewport_set_destination(view, sw, sh);
        ready = true;
        input();
        paint(true);
    },
    [](void *, zwlr_layer_surface_v1 *) { exit(1); }};
static void openLayer() {
    surf = wl_compositor_create_surface(com);
    view = wp_viewporter_get_viewport(vp, surf);
    role = zwlr_layer_shell_v1_get_layer_surface(shell, surf, nullptr, screen ? 3 : 1,
                                                 screen ? "komorebi-ascii" : "komorebi-scenery");
    zwlr_layer_surface_v1_add_listener(role, &layerCB, nullptr);
    zwlr_layer_surface_v1_set_anchor(role, 15);
    zwlr_layer_surface_v1_set_size(role, 0, 0);
    zwlr_layer_surface_v1_set_exclusive_zone(role, -1);
    zwlr_layer_surface_v1_set_keyboard_interactivity(role, screen ? 1 : 0);
    wl_surface_commit(surf);
    wl_display_flush(display);
}
static void closeLayer() {
    if (!surf)
        return;
    ready = false;
    zwlr_layer_surface_v1_destroy(role);
    wp_viewport_destroy(view);
    wl_surface_destroy(surf);
    surf = nullptr;
    wl_display_flush(display);
    for (auto &f : frames)
        if (f.buf) {
            wl_buffer_destroy(f.buf);
            cairo_surface_destroy(f.im);
            munmap(f.mem, bytes);
            f = {};
        }
    if (base) {
        cairo_surface_destroy(base);
        base = nullptr;
    }
}
static pa_context *pc;
static pa_stream *stream;
static pa_glib_mainloop *paLoop;
static string device;
static void stopAudio() {
    if (stream) {
        pa_stream_disconnect(stream);
        pa_stream_unref(stream);
        stream = nullptr;
    }
}
static void amplitude(const void *p, size_t n) {
    if (p && live) {
        auto a = (const int16_t *)p;
        int count = n / 2;
        double peak = 0;
        for (int i = 0; i < 35; i++) {
            double v = 0;
            for (int j = i * count / 35; j < (i + 1) * count / 35; j++)
                v = max(v, abs(a[j]) / 32768.);
            peak = max(peak, v);
            sound[i] = max(sound[i] * .52, sqrt(v) * (.6 + 1. - abs(i - 17) / 17.));
        }
        if (peak > .0018)
            until = now() + .23;
    }
}
static void samples(pa_stream *s, size_t, void *) {
    const void *p;
    size_t n;
    if (pa_stream_peek(s, &p, &n) < 0 || !n)
        return;
    amplitude(p, n);
    pa_stream_drop(s);
}
static void sinkInfo(pa_context *ctx, const pa_sink_info *i, int, void *) {
    if (!live)
        return;
    if (!i) {
        return;
    }
    if (!i->monitor_source_name) {
        stopAudio();
        return;
    }
    if (i->state != PA_SINK_RUNNING || i->mute) {
        stopAudio();
        return;
    }
    if (stream && device == i->monitor_source_name)
        return;
    stopAudio();
    device = i->monitor_source_name;
    pa_sample_spec ss{PA_SAMPLE_S16LE, 16000, 1};
    stream = pa_stream_new(ctx, "Sunset · output waveform", &ss, nullptr);
    if (!stream)
        return;
    pa_buffer_attr attr{(uint32_t)-1, (uint32_t)-1, (uint32_t)-1, (uint32_t)-1, 2000};
    pa_stream_set_read_callback(stream, samples, nullptr);
    if (pa_stream_connect_record(stream, device.c_str(), &attr, PA_STREAM_DONT_INHIBIT_AUTO_SUSPEND) < 0)
        stopAudio();
}
static void queryAudio() {
    if (!live || !pc || pa_context_get_state(pc) != PA_CONTEXT_READY)
        return;
    auto op = pa_context_get_sink_info_by_name(pc, "@DEFAULT_SINK@", sinkInfo, nullptr);
    if (op)
        pa_operation_unref(op);
}
static void audio(bool start) {
    if (!start) {
        stopAudio();
        if (pc) {
            pa_context_set_state_callback(pc, nullptr, nullptr);
            pa_context_disconnect(pc);
            pa_context_unref(pc);
            pc = nullptr;
        }
        return;
    }
    if (!paLoop)
        paLoop = pa_glib_mainloop_new(nullptr);
    pc = pa_context_new(pa_glib_mainloop_get_api(paLoop), "Komorebi");
    pa_context_set_state_callback(
        pc,
        [](pa_context *p, void *) {
            if (pa_context_get_state(p) == PA_CONTEXT_READY) {
                pa_context_set_subscribe_callback(
                    p, [](pa_context *, pa_subscription_event_type_t, uint32_t, void *) { queryAudio(); },
                    nullptr);
                auto op = pa_context_subscribe(p,
                                               (pa_subscription_mask_t)(PA_SUBSCRIPTION_MASK_SINK |
                                                                        PA_SUBSCRIPTION_MASK_SERVER |
                                                                        PA_SUBSCRIPTION_MASK_SINK_INPUT),
                                               nullptr, nullptr);
                if (op)
                    pa_operation_unref(op);
                queryAudio();
            }
        },
        nullptr);
    pa_context_connect(pc, nullptr, PA_CONTEXT_NOAUTOSPAWN, nullptr);
}
static GDBusConnection *bus;
static guint pending = 0;
static int mode = -1;
static bool saver() {
    auto val = g_dbus_connection_call_sync(
        bus, "net.hadess.PowerProfiles", "/net/hadess/PowerProfiles", "org.freedesktop.DBus.Properties",
        "Get", g_variant_new("(ss)", "net.hadess.PowerProfiles", "ActiveProfile"), G_VARIANT_TYPE("(v)"),
        G_DBUS_CALL_FLAGS_NONE, 600, nullptr, nullptr);
    if (!val)
        return true;
    GVariant *p;
    g_variant_get(val, "(v)", &p);
    bool s = !strcmp(g_variant_get_string(p, nullptr), "power-saver");
    g_variant_unref(p);
    g_variant_unref(val);
    return s;
}
static void minute() {
    if (!surf)
        return;
    clockID = g_timeout_add((60 - time(nullptr) % 60) * 1000 + 30,
                            [](gpointer) -> gboolean {
                                clockID = 0;
                                forecast();
                                background();
                                minute();
                                return false;
                            },
                            nullptr);
}
static void state() {
    auto locked = hypr("j/locked");
    auto mons = hypr("j/monitors");
    auto clients = hypr("j/clients");
    bool blocked = asleep || !locked || num(locked, "locked") || !mons || !clients ||
                   access((runtime + "/komorebi/idle").c_str(), F_OK) == 0;
    if (mons && clients && !blocked) {
        if (json_object_array_length(mons) != 1)
            blocked = true;
        else {
            auto m = json_object_array_get_idx(mons, 0);
            int ws = num(get(m, "activeWorkspace"), "id"), spec = num(get(m, "specialWorkspace"), "id");
            if (!num(m, "dpmsStatus"))
                blocked = true;
            for (size_t i = 0; i < json_object_array_length(clients); i++) {
                auto w = json_object_array_get_idx(clients, i);
                int id = num(get(w, "workspace"), "id");
                if (num(w, "mapped") && !num(w, "hidden") &&
                    (id == ws || (spec && id == spec) || num(w, "pinned")))
                    blocked = true;
            }
        }
    }
    json_object_put(locked);
    json_object_put(mons);
    json_object_put(clients);
    int target = blocked ? 0 : saver() ? 1 : 2;
    if (target == mode)
        return;
    mode = target;
    live = mode == 2;
    if (tick) {
        g_source_remove(tick);
        tick = 0;
    }
    if (clockID) {
        g_source_remove(clockID);
        clockID = 0;
    }
    audio(false);
    leaves.clear();
    until = 0;
    playing = false;
    closeLayer();
    if (!mode)
        malloc_trim(0);
    if (mode) {
        forecast();
        base = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, W, H);
        background();
        openLayer();
        minute();
        if (live) {
            priorTick = now();
            nextLeaf = priorTick + .4;
            tick = g_timeout_add(62, animate, nullptr);
            audio(true);
        }
    }
    string path = runtime + "/komorebi/mode";
    ofstream(path) << (mode == 0 ? "paused" : live ? "live" : "static") << endl;
}
static void queueCheck() {
    if (!pending)
        pending = g_timeout_add(
            45,
            [](gpointer) -> gboolean {
                pending = 0;
                state();
                return false;
            },
            nullptr);
}
// Solar changes are discrete scene switches, separate from the animation loop.
static guint solarTimer;
static bool runningSolar;
static void syncSolar();
static void solarWake(int seconds) {
    if (solarTimer)
        g_source_remove(solarTimer);
    solarTimer = g_timeout_add_seconds(
        max(1, seconds),
        [](gpointer) -> gboolean {
            solarTimer = 0;
            syncSolar();
            return false;
        },
        nullptr);
}
static void readPhase() {
    string next;
    time_t edge;
    if (ifstream(runtime + "/komorebi/phase") >> next >> edge) {
        if (next == "day" || next == "night" || next == "sunset" || next == "dawn") {
            bool changed = phase != next;
            phase = next;
            solarWake(int(edge - time(nullptr)));
            if (changed && surf) {
                forecast();
                background();
            }
        }
    }
}
static void syncSolar() {
    if (asleep || runningSolar)
        return;
    auto path = root + "light";
    gchar *args[] = {path.data(), const_cast<char *>("--sync"), nullptr};
    GPid child;
    if (!g_spawn_async(nullptr, args, nullptr, G_SPAWN_DO_NOT_REAP_CHILD, nullptr, nullptr, &child,
                       nullptr)) {
        solarWake(90);
        return;
    }
    runningSolar = true;
    g_child_watch_add(
        child,
        [](GPid pid, int status, gpointer) {
            g_spawn_close_pid(pid);
            runningSolar = false;
            if (status != 0)
                solarWake(60);
        },
        nullptr);
}
static void change(GDBusConnection *, const gchar *, const gchar *, const gchar *, const gchar *name,
                   GVariant *args, gpointer) {
    if (!strcmp(name, "PrepareForSleep")) {
        gboolean b;
        g_variant_get(args, "(b)", &b);
        asleep = b;
        if (!b)
            syncSolar();
        if (b) {
            state();
            return;
        }
    }
    queueCheck();
}
static void supervise() {
    bus = g_bus_get_sync(G_BUS_TYPE_SYSTEM, nullptr, nullptr);
    auto session = g_bus_get_sync(G_BUS_TYPE_SESSION, nullptr, nullptr);
    if (!bus || !session)
        exit(1);
    g_dbus_connection_signal_subscribe(bus, nullptr, "org.freedesktop.DBus.Properties", "PropertiesChanged",
                                       "/net/hadess/PowerProfiles", nullptr, G_DBUS_SIGNAL_FLAGS_NONE, change,
                                       nullptr, nullptr);
    g_dbus_connection_signal_subscribe(bus, nullptr, "org.freedesktop.DBus.Properties", "PropertiesChanged",
                                       "/org/freedesktop/UPower/PowerProfiles", nullptr,
                                       G_DBUS_SIGNAL_FLAGS_NONE, change, nullptr, nullptr);
    g_dbus_connection_signal_subscribe(bus, "org.freedesktop.login1", "org.freedesktop.login1.Manager",
                                       "PrepareForSleep", nullptr, nullptr, G_DBUS_SIGNAL_FLAGS_NONE, change,
                                       nullptr, nullptr);
    g_dbus_connection_signal_subscribe(session, nullptr, "org.freedesktop.ScreenSaver", "ActiveChanged",
                                       nullptr, nullptr, G_DBUS_SIGNAL_FLAGS_NONE, change, nullptr, nullptr);
    int h = sock(".socket2.sock");
    if (h < 0)
        fail("hyprland events");
    g_unix_fd_add(
        h, G_IO_IN,
        [](int fd, GIOCondition, gpointer) -> gboolean {
            static string lines;
            char b[8192];
            ssize_t n = read(fd, b, sizeof b);
            if (n <= 0)
                exit(1);
            lines.append(b, n);
            while (true) {
                auto i = lines.find('\n');
                if (i == string::npos)
                    break;
                auto event = lines.substr(0, i);
                lines.erase(0, i + 1);
                if (event.starts_with("workspace") || event.starts_with("openwindow") ||
                    event.starts_with("closewindow") || event.starts_with("movewindow") ||
                    event.starts_with("activewindow") || event.starts_with("activespecial") ||
                    event.starts_with("fullscreen") || event.starts_with("pin") ||
                    event.starts_with("monitor") || event.starts_with("lock") || event.starts_with("dpms") ||
                    event.starts_with("configreloaded"))
                    queueCheck();
            }
            return true;
        },
        nullptr);
    int fd = inotify_init1(IN_NONBLOCK | IN_CLOEXEC);
    inotify_add_watch(fd, (runtime + "/komorebi").c_str(),
                      IN_CREATE | IN_DELETE | IN_MOVED_TO | IN_MOVED_FROM);
    inotify_add_watch(fd, cache.c_str(), IN_CLOSE_WRITE | IN_MOVED_TO);
    g_unix_fd_add(
        fd, G_IO_IN,
        [](int fd, GIOCondition, gpointer) -> gboolean {
            alignas(inotify_event) char buf[8192];
            auto n = read(fd, buf, sizeof buf);
            for (int i = 0; i < n;) {
                auto e = (inotify_event *)(buf + i);
                i += sizeof(*e) + e->len;
                if (e->len && (!strcmp(e->name, "idle") || !strcmp(e->name, "lock-event")))
                    queueCheck();
                if (e->len && !strcmp(e->name, "phase"))
                    readPhase();
                if (e->len && !strcmp(e->name, "weather.json")) {
                    syncSolar();
                    if (!surf)
                        continue;
                    forecast();
                    background();
                }
            }
            return true;
        },
        nullptr);
    readPhase();
    syncSolar();
    state();
}
// One low-resolution PPM from grim. Store only the glyph render in the private runtime directory.
static int ascii(const char *path) {
    int w, h, maxv;
    if (scanf("P6 %d %d %d", &w, &h, &maxv) != 3 || w < 1 || h < 1 || maxv != 255 || w > 1024 || h > 1024)
        return 1;
    getchar();
    vector<unsigned char> input(w * h * 3);
    if (fread(input.data(), 1, input.size(), stdin) != input.size())
        return 1;
    auto s = cairo_image_surface_create(CAIRO_FORMAT_RGB24, W, H);
    auto c = cairo_create(s);
    color(c, 0x100e1a);
    cairo_paint(c);
    cairo_select_font_face(c, "Noto Sans Mono", CAIRO_FONT_SLANT_NORMAL, CAIRO_FONT_WEIGHT_BOLD);
    cairo_set_font_size(c, 13);
    string ramp = " .,:;irs+*x%#@";
    for (int y = 0; y < 72; y++)
        for (int x = 0; x < 240; x++) {
            int k = 3 * ((y * h / 72) * w + x * w / 240);
            auto p = &input[k];
            double v = (p[0] * .22 + p[1] * .70 + p[2] * .08) / 255.;
            char glyph[2] = {ramp[(int)(sqrt(v) * (ramp.size() - 1))], 0};
            cairo_set_source_rgb(c, .19 + .79 * p[0] / 255., .12 + .83 * p[1] / 255.,
                                 .16 + .78 * p[2] / 255.);
            cairo_move_to(c, x * 8, y * 15 + 12);
            cairo_show_text(c, glyph);
        }
    cairo_destroy(c);
    int rc = cairo_surface_write_to_png(s, path);
    cairo_surface_destroy(s);
    return rc;
}
int main(int argc, char **argv) {
    srand(time(nullptr));
    string arg = argc > 1 ? argv[1] : "";
    if (arg == "signal-test") {
        live = true;
        int16_t wave[1000] = {};
        amplitude(wave, sizeof wave);
        if (until)
            return 4;
        for (int i = 0; i < 1000; i++)
            wave[i] = (int16_t)(16000 * sin(i * .08));
        amplitude(wave, sizeof wave);
        if (until <= now() || sound[17] < .01)
            return 5;
        usleep(260000);
        return until > now() ? 6 : 0;
    }
    if (arg == "mask") {
        mask(true);
        return 0;
    }
    if (arg == "ascii" && argc == 3)
        return ascii(argv[2]);
    if (arg == "preview") {
        mask(false);
        if (argc == 3)
            phase = argv[2];
        forecast();
        auto s = cairo_image_surface_create_from_png((root + "lighting/" + phase + ".png").c_str());
        auto c = cairo_create(s);
        still(c, true);
        spawn(60, 320, 22);
        spawn(558, 41, 22);
        for (auto l : leaves) {
            l.age = 2;
            l.y += rnd() * 210;
            autumn(c, l);
        }
        if (hit[211][221] || hit[159][645] || leaves.size() != 44)
            return 3;
        cairo_destroy(c);
        return cairo_surface_write_to_png(s, "preview.png");
    }
    screen = arg == "show" && argc == 3;
    display = wl_display_connect(nullptr);
    if (!display)
        fail("Wayland");
    auto reg = wl_display_get_registry(display);
    wl_registry_add_listener(reg, &regCB, nullptr);
    wl_display_roundtrip(display);
    if (!shell || !vp || !com || !shm)
        return 2;
    if (screen) {
        base = cairo_image_surface_create_from_png(argv[2]);
        if (cairo_surface_status(base))
            return 3;
        openLayer();
    } else {
        mask(false);
        supervise();
    }
    g_unix_fd_add(
        wl_display_get_fd(display), G_IO_IN,
        [](int, GIOCondition, gpointer) -> gboolean {
            if (wl_display_dispatch(display) < 0)
                exit(1);
            wl_display_flush(display);
            return true;
        },
        nullptr);
    wl_display_flush(display);
    g_main_loop_run(g_main_loop_new(nullptr, false));
}
