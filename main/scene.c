#include "scene.h"
#include "bsp_display_rounding.h"
#include <stdlib.h>
#include <string.h>

typedef struct {
    int first, end, left, right;
    const uint16_t *rows, *data;
} sprite_t;

#include "ride_art.inc"

enum { HUB_Y = 225, REAR_X = 63, FRONT_X = 177, CRANK_X = 112, CRANK_Y = 217 };
enum { BOAT_PERIOD = 368, ISLAND_PERIOD = 410, ROAD_PERIOD = 240 };

static int min_i(int a, int b) { return a < b ? a : b; }
static int max_i(int a, int b) { return a > b ? a : b; }
static int sine(int angle) { return sin_q10[angle & 255]; }
static int scale(int radius, int phase) { return (sine(phase) * radius + 512) >> 10; }

static unsigned isqrt_u(unsigned n)
{
    unsigned root = 0;
    for (unsigned bit = 1u << 30; bit; bit >>= 2) {
        if (n >= root + bit) {
            n -= root + bit;
            root = (root >> 1) + bit;
        } else root >>= 1;
    }
    return root;
}

// A two-link leg. Intersect equal-radius circles about the hip and ankle,
// always taking the forward knee. The ankle stays planted on the webbed foot.
static leg_t leg(int x, int y, int dx, int dy)
{
    leg_t l = { .hip = {x, y}, .pedal = {CRANK_X + dx, CRANK_Y + dy} };
    int ax = l.pedal.x - 8 - x, ay = l.pedal.y - 8 - y;
    int d2 = ax * ax + ay * ay;
    int bend = (int)isqrt_u((unsigned)max_i(0, 4 * 37 * 37 - d2) * 65536u / (unsigned)max_i(1, d2));
    l.knee.x = x + (ax * 256 + ay * bend + 256) / 512;
    l.knee.y = y + (ay * 256 - ax * bend + 256) / 512;
    return l;
}

void scene_prepare(scene_t *s, const ride_t *r, int battery)
{
    *s = (scene_t){ .gear = r->gear, .paused = r->paused, .battery = battery };
    // One turn covers 2*pi*41 px. The crank drives roughly 1.4 wheel turns.
    // All angles use 256 units per turn, clockwise in screen coordinates.
    s->wheel = (11 + (int)(r->travel % 257610598u * 256 / 257610598u)) & 255;
    s->crank = (21 + (int)(r->travel % 360000000u * 256 / 360000000u)) & 255;
    s->bob = scale(1, 2 * s->crank);
    s->nod = s->bob + scale(2, s->crank - 24);
    s->blink = r->active_us % 3720000u >= 3590000u;
    s->scarf = (int)((r->travel / 750000u + r->active_us / 6250u) & 255);
    int dx = scale(17, s->crank + 64), dy = scale(17, s->crank);
    s->near = leg(99, 156 + s->bob, dx, dy);
    s->far = leg(93, 155 + s->bob, -dx, -dy);

    uint64_t px = r->travel / 1000000u;
    s->clouds = (px / 48) % 280;
    s->rocks = (px / 32 + 24) % ISLAND_PERIOD;
    s->boat = (px / 16) % BOAT_PERIOD;
    s->waves = (px / 5) % 240;
    s->rail = (px / 2) % 80;
    s->road = px % ROAD_PERIOD;
    s->verge = (r->travel % 200000000u * 6 / 5000000u);
}

// Intersect each moving layer with this strip, then union the results.
// Include both footprints so an object moving off screen leaves no trails.
static void include(region_t *r, int y, int end, int x0, int y0, int x1, int y1)
{
    if (y0 >= end || y1 <= y || x1 <= 0 || x0 >= SCENE_W) return;
    r->x0 = min_i(r->x0, max_i(0, x0));
    r->x1 = max_i(r->x1, min_i(SCENE_W, x1));
    r->y0 = min_i(r->y0, max_i(y, y0));
    r->y1 = max_i(r->y1, min_i(end, y1));
}

static void moved(region_t *r, int y, int end, const sprite_t *sprite,
                  int a, int b, int period)
{
    if (a == b || end <= sprite->first || y >= sprite->end) return;
    for (int x = 0; x <= period; x += period) {
        include(r, y, end, x + sprite->left - a, sprite->first,
                x + sprite->right - a, sprite->end);
        include(r, y, end, x + sprite->left - b, sprite->first,
                x + sprite->right - b, sprite->end);
    }
}

static region_t damage(const scene_t *a, const scene_t *b, int y, int end)
{
    if (!a) return (region_t){0, y, SCENE_W, end};
    region_t r = { SCENE_W, end, 0, y };
    if (a->gear != b->gear) include(&r, y, end, 18, 12, 46, 24);
    if (a->battery != b->battery) include(&r, y, end, 198, 12, 222, 24);
    if (a->paused != b->paused) include(&r, y, end, 98, 5, 142, 25);
    if (a->clouds != b->clouds) include(&r, y, end, 0, art_clouds.first, SCENE_W, art_clouds.end);
    if (a->nod != b->nod)
        include(&r, y, end, art_head.left, art_head.first + min_i(a->nod, b->nod),
                art_head.right, art_head.end + max_i(a->nod, b->nod));
    if (a->blink != b->blink) include(&r, y, end, 114, 70, 138, 94);
    if (a->scarf != b->scarf || a->bob != b->bob) include(&r, y, end, 14, 86, 96, 125);
    if (a->bob != b->bob)
        include(&r, y, end, art_body.left, art_body.first - 1, art_body.right, art_body.end + 1);
    moved(&r, y, end, &art_island, a->rocks, b->rocks, ISLAND_PERIOD);
    moved(&r, y, end, &art_boat, a->boat, b->boat, BOAT_PERIOD);
    if (a->crank != b->crank) include(&r, y, end, 76, 144, 158, 240);
    if (a->waves != b->waves) include(&r, y, end, 0, 155, SCENE_W, 218);
    if (a->wheel != b->wheel) include(&r, y, end, 30, 192, 210, 259);
    if (a->rail != b->rail) include(&r, y, end, 0, 220, SCENE_W, 232);
    if (a->road != b->road) include(&r, y, end, 0, 249, SCENE_W, 286);
    if (a->verge != b->verge) include(&r, y, end, 0, art_flowers.first, SCENE_W, art_flowers.end);
    return r;
}

typedef struct {
    uint16_t *pixels;
    int top, end;
} strip_t;

static inline uint16_t *row(const strip_t *p, int y)
{
    return p->pixels + (y - p->top) * SCENE_W;
}

#define RGB(c) (uint16_t)((((c) >> 8) & 0xf800) | (((c) >> 5) & 0x07e0) | (((c) >> 3) & 31))
static inline uint16_t wire(uint16_t c) { return (uint16_t)((c << 8) | (c >> 8)); }

// Blend RGB565 red/blue in parallel with green. Coverage is quantized to 1/32.
// Only antialiased edges and translucent details pay for blending.
static inline void over(uint16_t *dst, uint16_t color, uint32_t alpha)
{
    const uint32_t mask = 0x07e0f81fu;
    uint32_t d = wire(*dst), s = color;
    s = (s | (s << 16)) & mask;
    d = (d | (d << 16)) & mask;
    uint32_t v = (d + (((s - d) * alpha) >> 5)) & mask;
    *dst = wire((uint16_t)(v | (v >> 16)));
}

static void draw(const strip_t *p, const sprite_t *sprite, int dx, int dy)
{
    int first = max_i(p->top, sprite->first + dy), end = min_i(p->end, sprite->end + dy);
    if (first >= end || dx + sprite->right <= 0 || dx + sprite->left >= SCENE_W) return;
    for (int y = first; y < end; ++y) {
        int i = y - dy - sprite->first;
        const uint16_t *src = sprite->data + sprite->rows[i];
        const uint16_t *limit = sprite->data + sprite->rows[i + 1];
        uint16_t *line = row(p, y);
        while (src < limit) {
            unsigned tag = *src++;
            int x = (int)(tag >> 8) + dx;
            int n = tag & 127;
            int left = max_i(-x, 0);
            int count = min_i(SCENE_W - x, n) - left;
            if (tag & 128) {
                if (count > 0) {
                    uint16_t *dst = line + (x + left);
                    const uint16_t *sample = src + left * 2;
                    for (int j = 0; j < count; ++j, sample += 2)
                        over(dst + j, sample[0], sample[1]);
                }
                src += n * 2;
            } else {
                if (count > 0) memcpy(line + (x + left), src + left, (size_t)count * 2);
                src += n;
            }
        }
    }
}

static void repeat(const strip_t *p, const sprite_t *sprite, int scroll, int period)
{
    draw(p, sprite, -scroll, 0);
    draw(p, sprite, period - scroll, 0);
}

static void bar(const strip_t *p, int x, int y, int width, int height, uint16_t color)
{
    int x0 = max_i(0, x), x1 = min_i(SCENE_W, x + width);
    for (int j = max_i(y, p->top); j < min_i(y + height, p->end); ++j) {
        uint16_t *line = row(p, j);
        for (int i = x0; i < x1; ++i) line[i] = wire(color);
    }
}

static void scenery(const strip_t *p, const scene_t *s)
{
    for (int y = p->top; y < p->end; ++y) {
        uint16_t *line = row(p, y);
        uint16_t c = base_color[y];
        for (int i = 0; i < SCENE_W; ++i) line[i] = c;
    }
    draw(p, &art_sun, 0, 0);
    repeat(p, &art_clouds, s->clouds, 280);
    draw(p, &art_gulls, 0, 0);
    draw(p, &art_coast, 0, 0);
    repeat(p, &art_island, s->rocks, ISLAND_PERIOD);
    repeat(p, &art_boat, s->boat, BOAT_PERIOD);
    if (p->end > 154 && p->top < 220) {
        for (int i = 0; i < 35; ++i) {
            int y = 155 + (i * 29 % 63);
            if (y < p->top || y >= p->end) continue;
            int x = (37 * i + 240 - s->waves) % 240;
            int len = 4 + (i * 17 % 21);
            uint16_t c = i % 3 ? RGB(0xb3f5e2) : RGB(0xefffdf);
            bar(p, x, y, len, 1, c);
            if (x + len > 240) bar(p, x - 240, y, len, 1, c);
        }
    }
    if (p->end > 220 && p->top < 232) {
        for (int i = -s->rail; i < SCENE_W; i += 80) {
            bar(p, i, 220, 2, 12, RGB(0xd28560));
            bar(p, i + 2, 224, 3, 8, RGB(0xf3b477));
        }
    }
    if (p->end > 232 && p->top < 294) {
        bar(p, 0, 237, SCENE_W, 2, RGB(0xfff5cc));
        for (int i = -s->road; i < SCENE_W; i += 80) {
            bar(p, i, 282, 46, 4, RGB(0xfff4c7));
            bar(p, i + 12, 249, 9, 2, RGB(0xf5b775));
            bar(p, i + 49, 257, 20, 1, RGB(0xe5a06b));
            bar(p, i + 32, 275, 12, 2, RGB(0xf0aa6c));
        }
    }
    draw(p, &art_shadow, 0, 0);
    repeat(p, &art_flowers, s->verge, 240);
}

// One antialiased diameter shared between both wheels. Walk the dominant
// axis so the spokes stay thin even when they cross the horizontal.
static void spokes(const strip_t *p, int phase)
{
    if (p->end <= HUB_Y - 34 || p->top > HUB_Y + 34) return;
    for (int i = 0; i < 4; ++i) {
        int a = phase + i * 32;
        int u = sine(a + 64), v = sine(a);
        bool steep = abs(v) > abs(u);
        int major = steep ? v : u, minor = steep ? u : v;
        int step = minor * 256 / major;
        int extent = (abs(major) * 32 + 512) >> 10;
        for (int t = -extent; t <= extent; ++t) {
            int k = t * step;
            int x = steep ? k >> 8 : t, y = HUB_Y + (steep ? t : k >> 8);
            int alpha = (k & 255) >> 3;
            for (int j = 0; j < 2; ++j) {
                int yy = y + (steep ? 0 : j);
                if (yy < p->top || yy >= p->end) continue;
                uint16_t *line = row(p, yy);
                int xx = x + (steep ? j : 0);
                int coverage = ((j ? alpha : 32 - alpha) * 25) >> 5;
                over(&line[REAR_X + xx], RGB(0x24465c), coverage);
                over(&line[FRONT_X + xx], RGB(0x24465c), coverage);
            }
        }
    }
}

// Rounded stroke with a one-pixel coverage ramp. Endpoints and radii are
// confined to the small moving joints inside the illustration.
static void stroke(const strip_t *p, point_t a, point_t b, int r, uint16_t color)
{
    int y0 = max_i(p->top, min_i(a.y, b.y) - r);
    int y1 = min_i(p->end, max_i(a.y, b.y) + r + 1);
    if (y0 >= y1) return;
    int x0 = max_i(0, min_i(a.x, b.x) - r);
    int x1 = min_i(SCENE_W, max_i(a.x, b.x) + r + 1);
    int dx = b.x - a.x, dy = b.y - a.y;
    int len2 = dx * dx + dy * dy;
    int m = max_i(1, len2), inner = (r*r-r)*m, outer = (r*r+r)*m;
    for (int y = y0; y < y1; ++y) {
        uint16_t *line = row(p, y);
        for (int x = x0; x < x1; ++x) {
            int u = x - a.x, v = y - a.y, dot = u*dx + v*dy;
            int d;
            if (dot <= 0) d = (u*u + v*v)*m;
            else if (dot >= len2) d = ((u-dx)*(u-dx) + (v-dy)*(v-dy))*m;
            else {
                int cross = u*dy - v*dx;
                d = cross*cross;
            }
            if (d <= inner) line[x] = wire(color);
            else if (d < outer) over(line + x, color, (outer-d)*32/(outer-inner));
        }
    }
}

static void draw_leg(const strip_t *p, const leg_t *l, bool near)
{
    if (p->end < 144 || p->top > 240) return;
    point_t ankle = { l->pedal.x - 8, l->pedal.y - 8 };
    const point_t center = { CRANK_X, CRANK_Y };
    uint16_t dark = RGB(0x162d45), gold = near ? RGB(0xffac32) : RGB(0xdf6c2b);
    stroke(p, center, l->pedal, 4, dark);
    stroke(p, center, l->pedal, 2, near ? RGB(0xdaf5e8) : RGB(0x73929a));
    stroke(p, l->hip, l->knee, 6, dark);
    stroke(p, l->knee, ankle, 5, dark);
    stroke(p, l->hip, l->knee, 3, gold);
    stroke(p, l->knee, ankle, 2, gold);
    draw(p, &art_foot, l->pedal.x - CRANK_X, l->pedal.y - CRANK_Y);
}

static void bicycle(const strip_t *p, const scene_t *s)
{
    spokes(p, s->wheel);
    draw(p, &art_rim, 0, 0);
    draw(p, &art_rim, FRONT_X - REAR_X, 0);
    if (p->end > 184 && p->top < 266) {
        // A small reflector makes the direction readable even at high speed.
        for (int x = REAR_X; x <= FRONT_X; x += FRONT_X - REAR_X) {
            point_t a = { x + scale(23, s->wheel + 64), HUB_Y + scale(23, s->wheel) };
            point_t b = { x + scale(28, s->wheel + 64), HUB_Y + scale(28, s->wheel) };
            stroke(p, a, b, 3, RGB(0x884429));
            stroke(p, a, b, 2, RGB(0xffca3f));
        }
    }
    draw_leg(p, &s->far, false);
    draw(p, &art_frame, 0, 0);
    draw_leg(p, &s->near, true);
    point_t center = { CRANK_X, CRANK_Y };
    stroke(p, center, center, 3, RGB(0x182d43));
    stroke(p, center, center, 1, RGB(0xffebcc));
}

// Wind travels from the knot toward the two tails. Evaluate once per column,
// using 5 fractional bits for subpixel motion. No bank of animation frames.
static void ribbon(const strip_t *p, const scene_t *s)
{
    if (p->end <= 86 || p->top >= 125) return;
    const uint16_t outline = RGB(0x162d45);
    for (int x = 15; x < 96; ++x) {
        int t = 95 - x;
        int wave = sine(s->scarf + x * 3);
        int center = (115 + s->bob) * 32 - 5 * t + t * 7 * wave / 2560;
        int top = max_i(p->top, (center >> 5) - 8);
        int end = min_i(p->end, (center >> 5) + 9);
        for (int y = top; y < end; ++y) {
            int dy = y * 32 - center, d = abs(dy);
            int distance = max_i(d - 7 * 32, (24 - x) * 24 - d);
            if (distance >= 16) continue;
            uint16_t *pixel = row(p, y) + x;
            if (distance > -16) {
                over(pixel, outline, 16 - distance);
                continue;
            }
            uint16_t fill = RGB(0xf93938);
            if (dy < -64) fill = RGB(0xff8952);
            if (dy > 87) fill = RGB(0xdb2938);
            if (abs((x - 32) * 32 + dy / 4) < 50) fill = RGB(0xffe59c);
            *pixel = wire(outline);
            if (distance < -94) *pixel = wire(fill);
            else if (distance < -62) over(pixel, fill, -62 - distance);
        }
    }
}

static void indicators(const strip_t *p, const scene_t *s)
{
    if (p->top >= 26) return;
    uint16_t ink = RGB(0x154964), light = RGB(0xfffadc);
    for (int i = 0; i < RIDE_GEARS; ++i) {
        int height = 4 + 2*i;
        bar(p, 18 + 6*i, 24 - height, 4, height, i < s->gear ? ink : RGB(0xa3e1eb));
    }
    if (s->battery >= 0 && s->battery <= 100) {
        bar(p, 199, 13, 21, 11, ink);
        bar(p, 220, 16, 2, 5, ink);
        bar(p, 201, 15, 17, 7, RGB(0x79cee6));
        bar(p, 201, 15, (17 * s->battery + 50) / 100, 7, s->battery < 20 ? RGB(0xff6842) : light);
    }
    if (s->paused) {
        bar(p, 103, 5, 34, 20, ink);
        bar(p, 99, 9, 42, 12, ink);
        for (int i = 1; i < 4; ++i)
            bar(p, 103 - i, 5 + i, 34 + 2*i, 20 - 2*i, ink);
        bar(p, 114, 9, 4, 12, light);
        bar(p, 122, 9, 4, 12, light);
    }
}

void scene_draw(const scene_t *s, uint16_t *out, int y, int rows)
{
    const strip_t strip = { out, y, y + rows };
    const strip_t *p = &strip;
    scenery(p, s);
    bicycle(p, s);
    ribbon(p, s);
    draw(p, &art_body, 0, s->bob);
    draw(p, &art_head, 0, s->nod);
    draw(p, s->blink ? &art_sleepy : &art_eye, 0, s->nod);
    draw(p, &art_scarf, 0, s->bob);
    draw(p, &art_wing, 0, 0);
    indicators(p, s);
    // Reuse the board's exact physical corner geometry, including in previews.
    if (p->top < 30 || p->end > SCENE_H - 30) {
        for (int i = y; i < p->end; ++i) {
            int32_t left, right;
            if (bsp_display_rounded_row_span(i, SCENE_W, SCENE_H, 30, &left, &right)) {
                uint16_t *line = row(p, i);
                memset(line, 0, left * 2);
                memset(line + right + 1, 0, (SCENE_W - 1 - right) * 2);
            }
        }
    }
}

bool scene_update(const scene_t *previous, const scene_t *current, uint16_t *out,
                  int y, int rows, region_t *region)
{
    *region = damage(previous, current, y, y + rows);
    int height = region->y1 - region->y0;
    if (height <= 0) return false;
    scene_draw(current, out, region->y0, height);
    // Even columns keep both source and destination word-aligned for SPI DMA.
    region->x0 &= ~1;
    region->x1 = (region->x1 + 1) & ~1;
    int width = region->x1 - region->x0;
    if (width < SCENE_W) {
        for (int j = 0; j < height; ++j)
            memmove(out + j * width, out + j * SCENE_W + region->x0, width * sizeof(*out));
    }
    return true;
}
