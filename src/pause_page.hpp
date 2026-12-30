// The page behind this mod's row in the pause menu, in the look of the game's own Settings: tabs, rows, switches, sliders, the chosen
// row explained on the right. While the game is paused no script runs, so the page is a picture made here, on the overlay's thread,
// and only made again when something changes. Places and sizes were measured on the game's own page (units: the screen is 1080 high).
#include <vise/kit_atlas.hpp>

namespace page {
using u8 = uint8_t;
using u32 = uint32_t;
struct Ink { double r, g, b, a = 1; };
constexpr Ink TEXT{249, 249, 249}, INK{32, 32, 44}, PINK{253, 172, 220}, EDGE{46, 26, 56}, LINE{255, 255, 255, 0.24}, FAINT{255, 255, 255, 0.5};

enum Kind { HEADER, SWITCH, SLIDER, BUTTON, ACTION }; // ACTION: does something when you choose it
struct Row {
    Kind kind = HEADER;
    std::string id, label, about;
    int value = 0, low = 0, high = 1, normal = 0;
    std::string pad = {}, key = {}, normal_pad = {}, normal_key = {}; // BUTTON
    std::vector<std::string> pads = {}; // the ones that work for it, all when empty
    std::vector<std::string> rivals = {}; // the rows it can't share one with
};
struct Tab { std::string name; std::vector<Row> rows; };
struct Event { std::string id; Kind kind; int value; std::string pad, key; };
enum Press : u32 { UP = 1, DOWN = 2, LEFT = 4, RIGHT = 8, ACCEPT = 16, BACK = 32, ONE = 64, ALL = 128, PREVIOUS = 256, NEXT = 512 };
struct Input { u32 held = 0; std::string pad, key; }; // and the first controller button and key that are down, by name

// drawing ---------------------------------------------------------------------------------------

struct Picture {
    int w = 0, h = 0;
    double k = 1; // pixels in a unit
    std::vector<u32> px;
    double wide() const { return w / k; }
    void blend(int x, int y, const Ink& c, double cover)
    {
        if (x < 0 || y < 0 || x >= w || y >= h || cover <= 0)
            return;
        u32& p = px[static_cast<size_t>(y) * static_cast<size_t>(w) + static_cast<size_t>(x)];
        const double a = std::min(1.0, cover) * c.a;
        const auto mix = [&](double to, int shift) { return static_cast<u32>(std::lround(((p >> shift) & 255) * (1 - a) + to * a)) << shift; };
        p = mix(c.r, 0) | mix(c.g, 8) | mix(c.b, 16) | 0xFF000000u;
    }
    // Whatever `far` says is inside (units, negative inside) between the corners, with soft edges.
    template <class F> void fill(double x1, double y1, double x2, double y2, const Ink& c, F far)
    {
        for (int y = std::max(0, int(y1 * k) - 1); y <= std::min(h - 1, int(y2 * k) + 1); y++)
            for (int x = std::max(0, int(x1 * k) - 1); x <= std::min(w - 1, int(x2 * k) + 1); x++)
                blend(x, y, c, std::clamp(0.5 - far((x + 0.5) / k, (y + 0.5) / k) * k, 0.0, 1.0));
    }
    void rect(double x, double y, double ww, double hh, const Ink& c, double round = 0)
    {
        const double cx = x + ww / 2, cy = y + hh / 2, rx = ww / 2 - round, ry = hh / 2 - round;
        fill(x, y, x + ww, y + hh, c, [=](double a, double b) {
            const double dx = std::abs(a - cx) - rx, dy = std::abs(b - cy) - ry;
            return std::hypot(std::max(dx, 0.0), std::max(dy, 0.0)) + std::min(std::max(dx, dy), 0.0) - round;
        });
    }
    void disc(double x, double y, double r, const Ink& c) { fill(x - r, y - r, x + r, y + r, c, [=](double a, double b) { return std::hypot(a - x, b - y) - r; }); }
    void ring(double x, double y, double r, double thick, const Ink& c, double part = 1) // clockwise from the top
    {
        fill(x - r, y - r, x + r, y + r, c, [=](double a, double b) {
            double turn = std::atan2(a - x, y - b) / 6.283185307;
            return part < 1 && (turn < 0 ? turn + 1 : turn) > part ? 9 : std::abs(std::hypot(a - x, b - y) - r + thick / 2) - thick / 2;
        });
    }
    void stroke(double x1, double y1, double x2, double y2, double t1, double t2, const Ink& c) // thicknesses at its ends
    {
        const double t = std::max(t1, t2) / 2, dx = x2 - x1, dy = y2 - y1, all = std::max(dx * dx + dy * dy, 1e-9);
        fill(std::min(x1, x2) - t, std::min(y1, y2) - t, std::max(x1, x2) + t, std::max(y1, y2) + t, c, [=](double a, double b) {
            const double at = std::clamp(((a - x1) * dx + (b - y1) * dy) / all, 0.0, 1.0);
            return std::hypot(a - x1 - dx * at, b - y1 - dy * at) - (t1 + (t2 - t1) * at) / 2;
        });
    }
    void fading(double x, double y, double ww, double hh, const Ink& c, double from) // solid until `from`, gone at its end
    {
        for (int j = std::max(0, int(std::lround(y * k))); j < std::min(h, std::max(int(std::lround((y + hh) * k)), int(std::lround(y * k)) + 1)); j++)
            for (int i = std::max(0, int(x * k)); i < std::min(w, int((x + ww) * k)); i++)
                blend(i, j, c, std::clamp((x + ww - i / k) / std::max(1.0, ww - from), 0.0, 1.0));
    }
};

static const vise::core::KitAtlas* g_font;
static std::vector<u32> g_palms;
static int g_palms_w = 0, g_palms_h = 0;

static const vise::core::KitFont* face(const char* name, double cap_px)
{
    const vise::core::KitFont *best = nullptr, *biggest = nullptr;
    for (const auto& f : g_font->fonts)
        if (f.face == name && f.cap > 0) {
            if (f.cap >= cap_px * 0.98 && (!best || f.cap < best->cap))
                best = &f;
            if (!biggest || f.cap > biggest->cap)
                biggest = &f;
        }
    return best ? best : biggest;
}
static const vise::core::KitGlyph* glyph(const vise::core::KitFont& f, u32 code)
{
    const vise::core::KitGlyph* other = nullptr;
    for (const auto& g : f.glyphs) {
        if (g.code == code)
            return &g;
        if (g.code == '?')
            other = &g;
    }
    return other;
}
static double width_of(const Picture& p, const char* name, const std::string& text, double cap, double gap)
{
    const auto* f = face(name, cap * p.k);
    if (!f)
        return 0;
    double all = 0;
    for (const char ch : text)
        if (const auto* g = glyph(*f, static_cast<u8>(ch)))
            all += g->advance * cap / f->cap + gap;
    return all - (text.empty() ? 0 : gap);
}
// `top` is where the capitals begin. Returns where the words end.
static double words(Picture& p, const char* name, const std::string& text, double x, double top, double cap, const Ink& c, double gap)
{
    const auto* f = face(name, cap * p.k);
    if (!f)
        return x;
    const double s = cap * p.k / f->cap; // pixels of the picture for one of the font's
    const u8* const from = g_font->rgba.data();
    const int across = static_cast<int>(g_font->width);
    for (const char ch : text) {
        const auto* g = glyph(*f, static_cast<u8>(ch));
        if (!g)
            continue;
        const double left = x * p.k + g->xoff * s, high = top * p.k - f->cap_top * s;
        if (ch != ' ')
            for (int y = std::max(0, int(high)); y <= std::min(p.h - 1, int(high + g->h * s) + 1); y++)
                for (int i = std::max(0, int(left)); i <= std::min(p.w - 1, int(left + g->w * s) + 1); i++) {
                    // the mean of what this pixel covers of the letter
                    const double x1 = std::max(0.0, (i - left) / s), x2 = std::min(double(g->w), (i + 1 - left) / s), y1 = std::max(0.0, (y - high) / s), y2 = std::min(double(g->h), (y + 1 - high) / s);
                    double sum = 0;
                    for (int v = int(y1); v < y2; v++)
                        for (int u = int(x1); u < x2; u++)
                            sum += from[(static_cast<size_t>(g->y + v) * static_cast<size_t>(across) + static_cast<size_t>(g->x + u)) * 4 + 3] * (std::min(x2, u + 1.0) - std::max(x1, double(u))) * (std::min(y2, v + 1.0) - std::max(y1, double(v)));
                    p.blend(i, y, c, sum * s * s / 255);
                }
        x += g->advance * cap / f->cap + gap;
    }
    return x - gap;
}
static double words_to(Picture& p, const char* name, const std::string& text, double right, double top, double cap, const Ink& c, double gap)
{
    const double left = right - width_of(p, name, text, cap, gap);
    words(p, name, text, left, top, cap, c, gap);
    return left;
}
static std::string upper(std::string s) { for (char& c : s) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c))); return s; }

// A palm in the dark, drawn anew here: a bent stem and leaves that hang from its top, each a rib with blades along it.
static void palm(Picture& p, double x, double top, double size, u32 seed, double lean)
{
    const Ink dark{84, 44, 98};
    std::mt19937 dice{seed};
    const auto some = [&](double a, double b) { return a + (b - a) * (dice() % 10000) / 10000.0; };
    double px = x, py = top;
    for (int i = 1; i <= 24; i++) { // down out of the picture
        const double t = i / 24.0, nx = x - lean * std::sin(t * 1.5) * size, ny = top + (1085 - top) * t;
        p.stroke(px, py, nx, ny, size * (0.075 + 0.04 * t), size * (0.075 + 0.04 * t), dark);
        px = nx, py = ny;
    }
    p.disc(x, top, size * 0.08, dark);
    constexpr int LEAVES = 13;
    for (int i = 0; i < LEAVES; i++) {
        const double way = 3.9 * (i / double(LEAVES - 1) - 0.5) + some(-0.13, 0.13); // from straight up, to both sides and a little down
        const double length = size * some(0.82, 1.08) * (1 - 0.12 * std::abs(way)), fall = size * (0.22 + 0.32 * std::abs(std::sin(way)));
        double ax = x, ay = top;
        constexpr int PARTS = 19;
        for (int n = 1; n <= PARTS; n++) {
            const double t = n / double(PARTS), bx = x + std::sin(way) * length * t, by = top - std::cos(way) * length * t * (1 - 0.18 * t) + fall * t * t;
            p.stroke(ax, ay, bx, by, size * 0.022 * (1.2 - t), size * 0.022 * (1.1 - t), dark);
            if (n > 3) {
                const double dx = bx - ax, dy = by - ay, step = std::max(std::hypot(dx, dy), 1e-6);
                const double blade = size * 0.235 * std::sin(std::min(1.0, t * 1.12) * 2.75 + 0.2) * some(0.75, 1.15);
                for (const int side : {-1, 1}) {
                    const double vx = dx / step * 0.75 - side * dy / step * 0.62, vy = dy / step * 0.75 + side * dx / step * 0.62 + 0.42, all = std::hypot(vx, vy);
                    p.stroke(bx, by, bx + vx / all * blade, by + vy / all * blade, size * 0.024, size * 0.003, dark);
                }
            }
            ax = bx, ay = by;
        }
    }
}

// Composite the game's own Settings palms texture (2048x1024 RGBA from ttdb_ui.ttpf) into the bottom-right quadrant.
// Premultiplied-alpha bilinear sampling prevents white fringes from transparent (255,255,255,0) background texels.
static void palms_image(Picture& p)
{
    const double dx = p.wide() - 960.0, dy = 540.0, dw = 960.0, dh = 540.0;
    const int x0 = std::max(0, int(std::floor(dx * p.k)));
    const int y0 = std::max(0, int(std::floor(dy * p.k)));
    const int x1 = std::min(p.w, int(std::ceil((dx + dw) * p.k)));
    const int y1 = std::min(p.h, int(std::ceil((dy + dh) * p.k)));
    const double sx_scale = g_palms_w / (dw * p.k), sy_scale = g_palms_h / (dh * p.k);
    const auto sample = [&](int sx, int sy) -> u32 {
        sx = std::clamp(sx, 0, g_palms_w - 1);
        sy = std::clamp(sy, 0, g_palms_h - 1);
        return g_palms[static_cast<size_t>(sy) * static_cast<size_t>(g_palms_w) + static_cast<size_t>(sx)];
    };
    for (int y = y0; y < y1; y++) {
        const double fy = (y + 0.5 - dy * p.k) * sy_scale - 0.5;
        const int iy = static_cast<int>(std::floor(fy));
        const double ty = fy - iy;
        for (int x = x0; x < x1; x++) {
            const double fx = (x + 0.5 - dx * p.k) * sx_scale - 0.5;
            const int ix = static_cast<int>(std::floor(fx));
            const double tx = fx - ix;
            const u32 c00 = sample(ix, iy), c10 = sample(ix + 1, iy), c01 = sample(ix, iy + 1), c11 = sample(ix + 1, iy + 1);
            const double w00 = (1 - tx) * (1 - ty), w10 = tx * (1 - ty), w01 = (1 - tx) * ty, w11 = tx * ty;
            const double a00 = ((c00 >> 24) & 255) / 255.0 * w00, a10 = ((c10 >> 24) & 255) / 255.0 * w10;
            const double a01 = ((c01 >> 24) & 255) / 255.0 * w01, a11 = ((c11 >> 24) & 255) / 255.0 * w11;
            const double a = a00 + a10 + a01 + a11;
            if (a <= 1e-4)
                continue;
            const auto ch = [&](int shift) {
                return (((c00 >> shift) & 255) * a00 + ((c10 >> shift) & 255) * a10 + ((c01 >> shift) & 255) * a01 + ((c11 >> shift) & 255) * a11) / a;
            };
            p.blend(x, y, {ch(0), ch(8), ch(16), a}, 1.0);
        }
    }
}

// The colours of the game's page at a few places, from 1080 x 1920 units, and what lies between.
static void backdrop(Picture& p)
{
    constexpr double X[] = {7, 480, 998, 1425, 1905}, Y[] = {7, 180, 375, 570, 750, 938, 1073};
    static const Ink C[7][5] = {
        {{118, 67, 125}, {140, 79, 139}, {167, 91, 160}, {179, 96, 167}, {179, 96, 167}}, {{108, 61, 116}, {126, 72, 131}, {153, 85, 149}, {173, 93, 161}, {179, 96, 167}},
        {{100, 54, 111}, {114, 64, 122}, {135, 75, 138}, {157, 85, 150}, {179, 96, 167}}, {{88, 47, 101}, {101, 58, 114}, {118, 67, 125}, {140, 79, 140}, {162, 90, 156}},
        {{78, 41, 94}, {91, 50, 104}, {108, 61, 116}, {126, 72, 131}, {144, 84, 144}}, {{77, 40, 93}, {85, 44, 100}, {96, 53, 107}, {109, 63, 120}, {125, 74, 132}},
        {{77, 40, 93}, {77, 40, 93}, {90, 49, 105}, {99, 58, 112}, {118, 67, 125}}};
    const double stretch = 1920 / p.wide();
    for (int y = 0; y < p.h; y++) {
        const double uy = std::clamp((y + 0.5) / p.k, Y[0], Y[6]);
        int j = 0;
        while (j < 5 && uy > Y[j + 1]) j++;
        const double v = (uy - Y[j]) / (Y[j + 1] - Y[j]);
        for (int x = 0; x < p.w; x++) {
            const double ux = std::clamp((x + 0.5) / p.k * stretch, X[0], X[4]);
            int i = 0;
            while (i < 3 && ux > X[i + 1]) i++;
            const double u = (ux - X[i]) / (X[i + 1] - X[i]), grain = ((x * 7 + y * 13 + (x ^ y) * 5) % 16) / 16.0 - 0.5; // no stripes
            const auto at = [&](double Ink::*c) { return static_cast<u32>(std::clamp(std::lround((C[j][i].*c * (1 - u) + C[j][i + 1].*c * u) * (1 - v) + (C[j + 1][i].*c * (1 - u) + C[j + 1][i + 1].*c * u) * v + grain), 0L, 255L)); };
            p.px[static_cast<size_t>(y) * static_cast<size_t>(p.w) + static_cast<size_t>(x)] = at(&Ink::r) | at(&Ink::g) << 8 | at(&Ink::b) << 16 | 0xFF000000u;
        }
    }
    if (!g_palms.empty() && g_palms_w > 0 && g_palms_h > 0) {
        palms_image(p);
    } else {
        const double right = p.wide();
        palm(p, right - 815, 905, 122, 5, 0.10), palm(p, right - 175, 800, 205, 11, -0.10), palm(p, right - 515, 690, 265, 3, 0.16);
    }
}

// A button of the controller around x, y; `s` is its height.
static double button_width(const std::string& pad, double s) { return pad == "LB" || pad == "RB" || pad == "LT" || pad == "RT" ? s * 1.2 : s; }
static void button(Picture& p, const std::string& pad, bool xbox, double x, double y, double s)
{
    const double r = s / 2;
    const auto letters = [&](const std::string& t, double cap) { words(p, "heavy", t, x - width_of(p, "heavy", t, cap, 0) / 2, y - cap / 2, cap, INK, 0); };
    if (pad == "LB" || pad == "RB" || pad == "LT" || pad == "RT") {
        const double w = s * 1.2;
        p.rect(x - w / 2 - 1.5, y - r * 0.86 - 1.5, w + 3, s * 0.86 + 3, INK, s * 0.27), p.rect(x - w / 2, y - r * 0.86, w, s * 0.86, TEXT, s * 0.24);
        letters(xbox ? pad : pad == "LB" ? "L1" : pad == "RB" ? "R1" : pad == "LT" ? "L2" : "R2", s * 0.48);
        return;
    }
    if (pad.rfind("DPAD_", 0) == 0) {
        const std::string way = pad.substr(5);
        const double a = s * 0.36;
        p.rect(x - a / 2 - 1.5, y - r - 1.5, a + 3, s + 3, INK, 4), p.rect(x - r - 1.5, y - a / 2 - 1.5, s + 3, a + 3, INK, 4);
        const Ink dim{140, 136, 146};
        p.rect(x - a / 2, y - r, a, r - a / 2 - 1, way == "UP" ? TEXT : dim, 3), p.rect(x - a / 2, y + a / 2 + 1, a, r - a / 2 - 1, way == "DOWN" ? TEXT : dim, 3);
        p.rect(x - r, y - a / 2, r - a / 2 - 1, a, way == "LEFT" ? TEXT : dim, 3), p.rect(x + a / 2 + 1, y - a / 2, r - a / 2 - 1, a, way == "RIGHT" ? TEXT : dim, 3);
        return;
    }
    p.disc(x, y, r + 1.5, INK), p.disc(x, y, r, TEXT);
    if (pad == "L3" || pad == "R3") {
        letters(xbox ? (pad == "L3" ? "LS" : "RS") : pad, s * 0.42);
    } else if (xbox) {
        letters(pad == "TRIANGLE" ? "Y" : pad == "CIRCLE" ? "B" : pad == "CROSS" ? "A" : "X", s * 0.55);
    } else if (pad == "CIRCLE") {
        p.ring(x, y, s * 0.27, s * 0.085, INK);
    } else if (pad == "SQUARE") {
        const double e = s * 0.2, t = s * 0.085;
        p.stroke(x - e, y - e, x + e, y - e, t, t, INK), p.stroke(x + e, y - e, x + e, y + e, t, t, INK), p.stroke(x + e, y + e, x - e, y + e, t, t, INK), p.stroke(x - e, y + e, x - e, y - e, t, t, INK);
    } else if (pad == "CROSS") {
        const double e = s * 0.2, t = s * 0.09;
        p.stroke(x - e, y - e, x + e, y + e, t, t, INK), p.stroke(x + e, y - e, x - e, y + e, t, t, INK);
    } else {
        const double e = s * 0.25, t = s * 0.085;
        p.stroke(x, y - e * 1.05, x + e, y + e * 0.7, t, t, INK), p.stroke(x + e, y + e * 0.7, x - e, y + e * 0.7, t, t, INK), p.stroke(x - e, y + e * 0.7, x, y - e * 1.05, t, t, INK);
    }
}
static double key_width(const Picture& p, const std::string& key, double s) { return std::max(s, width_of(p, "heavy", key, s * 0.5, 0.6) + s * 0.6); }
static void key_cap(Picture& p, const std::string& key, double x, double y, double s)
{
    const double w = key_width(p, key, s);
    p.rect(x - w / 2 - 1.5, y - s / 2 - 1.5, w + 3, s + 3, INK, 7), p.rect(x - w / 2, y - s / 2, w, s, TEXT, 5.5);
    words(p, "heavy", key, x - width_of(p, "heavy", key, s * 0.5, 0.6) / 2, y - s * 0.25, s * 0.5, INK, 0.6);
}

// the page --------------------------------------------------------------------------------------

constexpr double LIST = 31.5, WIDE = 936, TOP = 141, BOTTOM = 846, PITCH = 68.25, HEAD = 98.25, DETAIL = 1181;

struct Page {
    std::vector<Tab> tabs;
    int tab = 0, chosen = 0;
    double scroll = 0; // units of the list above what is shown
    bool xbox = false, keys = false; // the buttons to show
    // input
    u32 before = ~0u; // what was down: a button that opened the page has to come up first
    double held_for = 0, next = 0, hold = 0, note_left = 0, asking_for = 0;
    bool asking = false, asking_free = false, changed = true, wants_out = false, done_all = false;
    std::string note;
    std::vector<Event> events;

    Row* row() { auto& rows = tabs[static_cast<size_t>(tab)].rows; return chosen >= 0 && chosen < static_cast<int>(rows.size()) ? &rows[static_cast<size_t>(chosen)] : nullptr; }
    static double tall(const Row& r) { return r.kind == HEADER ? HEAD : PITCH; }
    void show(int which)
    {
        tab = (which + static_cast<int>(tabs.size())) % static_cast<int>(tabs.size()), chosen = -1, scroll = 0, asking = false, note.clear(), changed = true;
        move(1);
    }
    void move(int by)
    {
        const auto& rows = tabs[static_cast<size_t>(tab)].rows;
        const int n = static_cast<int>(rows.size());
        int at = chosen;
        for (int i = 0; i < n; i++) {
            at = (at + by + n) % n;
            if (rows[static_cast<size_t>(at)].kind != HEADER)
                break;
        }
        chosen = at, changed = true, note.clear();
        double y = 0;
        for (int i = 0; i < at; i++)
            y += tall(rows[static_cast<size_t>(i)]);
        const double above = at > 0 && rows[static_cast<size_t>(at - 1)].kind == HEADER ? HEAD : 0, room = BOTTOM - TOP;
        scroll = std::max(std::min(scroll, y - above), y + PITCH - room); // the one chosen, with a heading right over it
        scroll = std::max(scroll, 0.0);
    }
    void tell(const Row& r) { events.push_back({r.id, r.kind, r.value, r.pad, r.key}), changed = true; }
    void set(Row& r, int value)
    {
        value = std::clamp(value, r.low, r.high);
        if (value != r.value)
            r.value = value, tell(r);
    }
    void back_to_normal(Row& r)
    {
        if (r.kind == BUTTON && (r.pad != r.normal_pad || r.key != r.normal_key))
            r.pad = r.normal_pad, r.key = r.normal_key, tell(r);
        else if (r.kind == SWITCH || r.kind == SLIDER)
            set(r, r.normal);
    }
    void say(const std::string& text) { note = text, note_left = 3, changed = true; }
    void take(Row& r, const Input& in) // the button or key for it
    {
        const bool is_key = !in.key.empty();
        for (Tab& t : tabs)
            for (Row& other : t.rows)
                if (other.kind == BUTTON && std::find(r.rivals.begin(), r.rivals.end(), other.id) != r.rivals.end() && (is_key ? other.key == in.key : other.pad == in.pad))
                    return say("Taken by " + other.label);
        if (!is_key && !r.pads.empty() && std::find(r.pads.begin(), r.pads.end(), in.pad) == r.pads.end())
            return say(r.pads[0] == "TRIANGLE" ? (xbox ? "Only Y, B, A and X work here" : "Only Triangle, Circle, Cross and Square work here") : xbox ? "Only LT, RT, LS and RS work here" : "Only L2, R2, L3 and R3 work here");
        (is_key ? r.key : r.pad) = is_key ? in.key : in.pad;
        tell(r);
    }
    void step(double dt, const Input& in)
    {
        const u32 fresh = in.held & ~before;
        before = in.held;
        if (!note.empty() && (note_left -= dt) <= 0)
            note.clear(), changed = true;
        Row* const r = row();
        if (asking && r) { // the next button or key you press; nothing else counts meanwhile
            asking_for += dt;
            if (in.key.empty() && in.pad.empty())
                asking_free = true;
            else if (asking_free) {
                if (in.key == "BACKSPACE")
                    back_to_normal(*r);
                else if (in.key != "ESCAPE")
                    take(*r, in);
                asking = false, changed = true, before = ~0u;
            }
            if (asking_for > 10)
                asking = false, changed = true;
            return;
        }
        if (before == ~0u)
            return;
        if (fresh & BACK) {
            wants_out = true;
            return;
        }
        if (fresh & PREVIOUS)
            return show(tab - 1);
        if (fresh & NEXT)
            return show(tab + 1);
        // held down: again and again
        const u32 ways = in.held & (UP | DOWN | LEFT | RIGHT);
        u32 go = fresh & (UP | DOWN | LEFT | RIGHT);
        if (go || !ways)
            held_for = 0, next = 0.38;
        else if ((held_for += dt) >= next)
            go = ways, next = held_for + (ways & (LEFT | RIGHT) ? 0.045 : 0.1);
        if (go & UP)
            return move(-1);
        if (go & DOWN)
            return move(1);
        // everything back: held, so it doesn't happen by accident
        if ((in.held & ALL) && !done_all) {
            hold += dt, changed = true;
            if (hold >= 0.8) {
                for (Tab& t : tabs)
                    for (Row& one : t.rows)
                        back_to_normal(one);
                done_all = true, hold = 0;
                say("Everything is as it was at first");
            }
        } else if (!(in.held & ALL)) {
            changed = changed || hold > 0;
            hold = 0, done_all = false;
        }
        if (!r)
            return;
        if (r->kind == SLIDER && (go & (LEFT | RIGHT)))
            set(*r, r->value + (go & LEFT ? -1 : 1));
        if (r->kind == SWITCH && ((fresh & ACCEPT) || (go & fresh & (LEFT | RIGHT))))
            set(*r, !r->value);
        if (r->kind == ACTION && (fresh & ACCEPT))
            tell(*r), say("Done when you are back in the game");
        if (r->kind == BUTTON && (fresh & ACCEPT))
            asking = changed = true, asking_free = false, asking_for = 0, note.clear();
        if (fresh & ONE)
            back_to_normal(*r);
    }

    void draw_row(Picture& p, const Row& r, double y, bool on) const
    {
        const double mid = y + 33, right = LIST + WIDE;
        if (r.kind == HEADER) {
            words(p, "condensed", upper(r.label), 32.5, y + 54, 24, TEXT, 1.3);
            return;
        }
        if (on) {
            p.rect(LIST, y - 1.5, WIDE, PITCH, {214, 182, 218, 0.34});
            for (int j = std::max(0, int((y - 1.5) * p.k)); j < std::min(p.h, int((y - 1.5 + PITCH) * p.k)); j++) // white left, fading smoothly right
                for (int i = int(LIST * p.k); i < int(right * p.k); i++)
                    p.blend(i, j, {255, 254, 255}, std::clamp(1.0 - ((i / p.k + (j / p.k - y) * 0.45) - 440) / 480, 0.0, 1.0));
            const Ink rim{255, 255, 255, 0.42};
            p.rect(LIST, y - 1.5, WIDE, 1.2, rim), p.rect(LIST, y - 1.5 + PITCH - 1.2, WIDE, 1.2, rim);
            p.rect(LIST, y - 1.5, 1.2, PITCH, rim), p.rect(right - 1.2, y - 1.5, 1.2, PITCH, rim);
        } else {
            p.fading(LIST, y + 65.5, WIDE, 1.5, LINE, WIDE * 0.62);
        }
        const Ink& c = on ? INK : TEXT;
        words(p, "plain", r.label, 49, mid - 9, 18, c, 0.9);
        if (r.kind == SWITCH) {
            const double w = 65, h = 29, x = right - 26 - w, knob = 10.5;
            if (r.value) {
                p.rect(x - 1.5, mid - h / 2 - 1.5, w + 3, h + 3, EDGE, h / 2 + 1.5);
                p.rect(x, mid - h / 2, w, h, PINK, h / 2);
            } else {
                const Ink rim = on ? Ink{32, 32, 44, 0.90} : Ink{236, 226, 242, 0.85};
                const auto pill = [=](double a, double b) {
                    const double cx = x + w / 2, cy = mid, rx = w / 2 - h / 2, ry = 0;
                    const double dx = std::abs(a - cx) - rx, dy = std::abs(b - cy) - ry;
                    return std::hypot(std::max(dx, 0.0), std::max(dy, 0.0)) + std::min(std::max(dx, dy), 0.0) - h / 2;
                };
                p.rect(x, mid - h / 2, w, h, on ? Ink{126, 108, 136, 0.45} : Ink{134, 102, 144, 0.55}, h / 2);
                p.fill(x - 2, mid - h / 2 - 2, x + w + 2, mid + h / 2 + 2, rim, [=](double a, double b) { return std::abs(pill(a, b) + 0.85) - 0.85; });
            }
            const double at = r.value ? x + w - 16 : x + 16;
            p.disc(at, mid, knob + 1.5, EDGE), p.disc(at, mid, knob, TEXT);
            words_to(p, "plain", r.value ? "On" : "Off", x - 24, mid - 9, 18, c, 0.9);
        } else if (r.kind == SLIDER) {
            const double x = 670, w = 180.5, h = 13.5, part = (r.value - r.low) / std::max(1.0, double(r.high - r.low));
            p.rect(x - 1.2, mid - h / 2 - 1.2, w + 2.4, h + 2.4, EDGE), p.rect(x, mid - h / 2, w, h, on ? Ink{252, 240, 252} : Ink{180, 148, 188}), p.rect(x, mid - h / 2, w * part, h, PINK);
            const double nub = std::clamp(x + w * part, x + 1.5, x + w - 1.5);
            p.rect(nub - 3.2, mid - 11, 6.4, 22, EDGE), p.rect(nub - 1.8, mid - 9.6, 3.6, 19.2, PINK);
            const std::string number = std::to_string(r.value);
            words(p, "plain", number, 905 - width_of(p, "plain", number, 18, 0.9) / 2, mid - 9, 18, c, 0.9);
        } else if (r.kind == ACTION) {
            if (on && !note.empty())
                words_to(p, "bold", note, right - 26, mid - 9, 18, INK, 0.7);
            else
                button(p, "CROSS", xbox, right - 26 - button_width("CROSS", 34) / 2, mid, 34);
        } else {
            if (on && (asking || !note.empty())) {
                words_to(p, "bold", asking ? "Press any button or key" : note, right - 26, mid - 9, 18, INK, 0.7);
                return;
            }
            double x = right - 26;
            if (!r.key.empty())
                key_cap(p, r.key, x - key_width(p, r.key, 31) / 2, mid, 31), x -= key_width(p, r.key, 31) + 16;
            button(p, r.pad, xbox, x - button_width(r.pad, 34) / 2, mid, 34);
        }
    }

    void draw(Picture& p, const Picture& behind) const
    {
        p.px = behind.px;
        const auto& rows = tabs[static_cast<size_t>(tab)].rows;
        words(p, "condensed", "BETTER CRIMS", 32.5, 34.5, 25.5, TEXT, 0.6);
        // tabs
        const auto side = [&](const char* pad, const char* key, double x) { keys ? key_cap(p, key, x, 94, 25) : button(p, pad, xbox, x, 94, 26); };
        side("LB", "Q", 47);
        double x = 80;
        for (size_t i = 0; i < tabs.size(); i++) {
            const std::string name = upper(tabs[i].name);
            const double w = width_of(p, "condensed", name, 19, 0.8) + 34, lean = 4.5;
            const bool on = static_cast<int>(i) == tab;
            const auto inside = [=](double a, double b) { const double shift = lean * (b - 76.5) / 35.5; return std::max({x - shift - a, a - (x + w - shift), 76.5 - b, b - 112}); };
            p.fill(x - lean, 76.5, x + w, 112, on ? Ink{255, 255, 255} : Ink{255, 255, 255, 0.09}, inside);
            if (!on)
                p.fill(x - lean, 76.5, x + w, 112, {255, 255, 255, 0.28}, [=](double a, double b) { return std::abs(inside(a, b) + 0.75) - 0.75; });
            words(p, "condensed", name, x + 17 - lean / 2, 85, 19, on ? INK : TEXT, 0.8);
            x += w + 3.5;
        }
        side("RB", "E", x + 18);
        // the list
        double y = TOP - scroll, all = 0;
        int count = 0, at = 0;
        for (size_t i = 0; i < rows.size(); i++) {
            const double h = tall(rows[i]);
            if (y >= TOP - 1 && y + h <= BOTTOM + 1)
                draw_row(p, rows[i], y, static_cast<int>(i) == chosen);
            y += h, all += h;
            if (rows[i].kind != HEADER && (count++, static_cast<int>(i) == chosen))
                at = count;
        }
        if (all > BOTTOM - TOP) {
            const double room = 640, size = room * (BOTTOM - TOP) / all;
            p.rect(976.5, 174 + (room - size) * std::clamp(scroll / (all - (BOTTOM - TOP)), 0.0, 1.0), 7.5, size, {255, 255, 255, 0.4}, 3.7);
        }
        x = words(p, "plain", std::to_string(at), 34, 871.5, 18, TEXT, 0.5) + 18;
        x = words(p, "plain", "/", x, 871.5, 18, FAINT, 0) + 18;
        words(p, "plain", std::to_string(count), x, 871.5, 18, FAINT, 0.5);
        // what the chosen one is
        if (chosen >= 0 && chosen < static_cast<int>(rows.size())) {
            const Row& r = rows[static_cast<size_t>(chosen)];
            const double end = std::max(DETAIL + 400, p.wide() - 55);
            words(p, "condensed", upper(r.label), DETAIL, 195, 24, TEXT, 1.3);
            p.fading(DETAIL - 2, 236, end - DETAIL + 2, 2, PINK, (end - DETAIL) * 0.55);
            double pen = DETAIL, line = 272;
            std::stringstream text(r.about);
            for (std::string word; text >> word;) {
                const double w = width_of(p, "plain", word, 18, 0.9);
                if (pen > DETAIL && pen + w > end)
                    pen = DETAIL, line += 39;
                pen = words(p, "plain", word, pen, line, 18, TEXT, 0.9) + width_of(p, "plain", " ", 18, 0) + 0.9;
            }
        }
        // what the buttons do, from the right
        double right = p.wide() - 41;
        const auto hint = [&](const char* what, const char* pad, const char* key, bool held) {
            const double w = keys ? key_width(p, key, 27) : 28, cx = right - w / 2, cy = 1038;
            if (held && !keys) {
                p.disc(cx, cy, 20.5, {30, 24, 36, 0.75}), p.ring(cx, cy, 20, 4, {150, 142, 156});
                if (hold > 0)
                    p.ring(cx, cy, 20, 4, PINK, hold / 0.8);
            }
            keys ? key_cap(p, key, cx, cy, 27) : button(p, pad, xbox, cx, cy, 28);
            const double left = right - w - 11 - width_of(p, "heavy", what, 18, 1.3);
            for (const auto& [dx, dy] : {std::pair{-1.4, 0.0}, {1.4, 0.0}, {0.0, -1.4}, {0.0, 1.4}, {-1.0, -1.0}, {1.0, -1.0}, {-1.0, 1.0}, {1.0, 1.0}})
                words(p, "heavy", what, left + dx, cy - 9 + dy, 18, {14, 8, 18, 0.8}, 1.3);
            words(p, "heavy", what, left, cy - 9, 18, TEXT, 1.3);
            right = left - 16;
        };
        hint("BACK", "CIRCLE", "ESC", false);
        hint("RESTORE DEFAULT", "SQUARE", "X", false);
        hint("RESTORE ALL", "TRIANGLE", "F", true);
    }
};
} // namespace page
