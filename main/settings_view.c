#include "settings_view.h"

enum { WIDTH = 240, HEIGHT = 320 };
typedef struct { uint16_t *data; int top, end; } band_t;
typedef struct { uint8_t w, h; const uint8_t *alpha; } mask_t;
#include "settings_font.inc"

// All drawing primitives use the panel's wire order, including alpha blending.
static uint16_t swap(uint16_t c)
{
    return (uint16_t)((c << 8) | (c >> 8));
}

#define RGB(x) swap((((x) >> 8) & 0xf800) | (((x) >> 5) & 0x7e0) | (((x) >> 3) & 31))
#define BACK RGB(0x0b1429)
#define TEXT RGB(0xf2f8ff)
#define MINT RGB(0x59f2cd)
#define CORAL RGB(0xff8995)

static uint16_t blend(uint16_t a, uint16_t b, unsigned weight)
{
    unsigned x = swap(a), y = swap(b);
    unsigned rb = ((x & 0xf81f) * (32 - weight) + (y & 0xf81f) * weight) >> 5;
    unsigned g = ((x & 0x07e0) * (32 - weight) + (y & 0x07e0) * weight) >> 5;
    return swap((rb & 0xf81f) | (g & 0x07e0));
}

static bool valid(uint16_t *p, int y, int rows)
{
    return p && y >= 0 && y < HEIGHT && rows > 0 && rows <= HEIGHT - y;
}

// All x coordinates are within the fixed layout. Clip vertically to the DMA band.
static void box(band_t b, int x, int y, int w, int h, int radius, uint16_t color)
{
    int end = y + h < b.end ? y + h : b.end;
    for (int j = y > b.top ? y : b.top; j < end; ++j) {
        int edge = j - y < y + h - 1 - j ? j - y : y + h - 1 - j;
        int inset = 0;
        if (edge < radius) {
            int dy = radius - edge;
            while ((radius-inset)*(radius-inset) + dy*dy > radius*radius) ++inset;
        }
        uint16_t *out = b.data + (j - b.top) * WIDTH + x;
        for (int i = inset; i < w - inset; ++i) out[i] = color;
    }
}

static void label(band_t b, int x, int cy, const mask_t *m, uint16_t color)
{
    int y = cy - m->h / 2;
    for (int j = y > b.top ? y : b.top; j < y + m->h && j < b.end; ++j) {
        uint16_t *out = b.data + (j - b.top) * WIDTH + x;
        unsigned k = (j - y) * m->w;
        for (int i = 0; i < m->w; ++i, ++k) {
            unsigned a = (m->alpha[k / 4] >> ((k % 4) * 2)) & 3;
            if (a) out[i] = a == 3 ? color : blend(out[i], color, a * 11);
        }
    }
}

static void card(band_t b, int y, bool active, uint16_t accent, const mask_t *icon,
                 const mask_t *name, const mask_t *value, int steps, int filled)
{
    if (b.end <= y || b.top >= y + 56) return;
    uint16_t panel = RGB(0x192842);
    box(b, 10, y, 220, 56, 10, active ? accent : RGB(0x293b58));
    int d = active ? 2 : 1;
    box(b, 10+d, y+d, 220-2*d, 56-2*d, 10-d, active ? blend(panel,accent,4) : panel);
    label(b, 24, y+20, icon, accent);
    label(b, 56, y+20, name, TEXT);
    label(b, 216-value->w, y+20, value, accent);
    for (int i = 0; i < steps; ++i) {
        int left = 24 + i*195/steps;
        int right = 24 + (i+1)*195/steps - 3;
        box(b, left, y+39, right-left, 6, 1, i < filled ? accent : RGB(0x405371));
    }
}

static void controls(band_t b, bool error)
{
    if (b.end <= 244) return;
    int x = (WIDTH - (47 + adjust.w + 18 + 42 + next.w)) / 2;
    for (int i = 0; i < 2; ++i) {
        box(b, x, 245, 19, 20, 4, RGB(0xc7d9f2));
        for (int j = 0; j <= 5; ++j)
            box(b, x+9-j, i ? 257-j : 252+j, 2*j+1, 1, 0, BACK);
        x += 21;
    }
    label(b, x+5, 255, &adjust, TEXT);
    x += 5 + adjust.w + 18;
    box(b, x, 245, 36, 20, 4, RGB(0xc7d9f2));
    label(b, x + 18 - key_ok.w/2, 255, &key_ok, BACK);
    label(b, x+42, 255, &next, TEXT);
    const mask_t *message = error ? &retry : &save;
    box(b, 10, 276, 220, 32, 10, error ? RGB(0x512136) : RGB(0x123943));
    label(b, (WIDTH-message->w)/2, 292, message, error ? RGB(0xffb7bc) : MINT);
}

void settings_draw(uint16_t *pixels, int y, int rows, int selected, unsigned brightness,
                   unsigned volume, unsigned timeout_s, bool save_error)
{
    if (!valid(pixels, y, rows)) return;
    band_t b = {pixels, y, y+rows};
    // Match the games' 30px corner mask.
    box(b, 0, 0, WIDTH, 30, 0, 0);
    box(b, 0, HEIGHT-30, WIDTH, 30, 0, 0);
    box(b, 0, 0, WIDTH, HEIGHT, 30, BACK);
    label(b, 17, 25, &sliders, MINT);
    label(b, 50, 25, &title, TEXT);
    unsigned light_level = brightness > 100 ? 10 : brightness < 10 ? 1 : brightness / 10;
    unsigned sound_level = volume > 100 ? 10 : volume / 10;
    static const unsigned seconds[] = {15, 30, 60, 120, 300, 0};
    static const mask_t *const times[] = {&time_0, &time_1, &time_2, &time_3, &time_4, &time_5};
    int t = 0;
    while (t < 5 && seconds[t] != timeout_s) ++t;
    card(b, 50, selected == 0, RGB(0xffcc57), &sun, &light, percent[light_level], 10, light_level);
    card(b, 114, selected == 1, MINT, sound_level ? &sound : &mute, &audio,
         percent[sound_level], 10, sound_level);
    card(b, 178, selected == 2, RGB(0xc4adff), &moon, &sleep_label, times[t], 6, t+1);
    controls(b, save_error);
}

void settings_battery(uint16_t *pixels, int y, int rows, int battery_percent)
{
    if (battery_percent < 0 || !valid(pixels, y, rows)) return;
    band_t b = {pixels, y, y+rows};
    uint16_t color = battery_percent <= 15 ? CORAL : MINT;
    int level = battery_percent > 100 ? 100 : battery_percent;
    box(b, 197, 19, 22, 12, 2, RGB(0xa3b7d5));
    box(b, 219, 22, 2, 6, 0, RGB(0xa3b7d5));
    box(b, 199, 21, 18, 8, 0, BACK);
    box(b, 200, 22, (level*16+99)/100, 6, 0, color);
}

void settings_hint(uint16_t *pixels, int y, int rows)
{
    if (!valid(pixels, y, rows) || y+rows <= SETTINGS_HINT_Y || y >= SETTINGS_HINT_Y+23) return;
    band_t b = {pixels, y, y+rows};
    int x = (WIDTH - hint.w - 26) / 2;
    box(b, x, SETTINGS_HINT_Y, hint.w+26, 23, 11, MINT);
    box(b, x+1, SETTINGS_HINT_Y+1, hint.w+24, 21, 10, BACK);
    label(b, x+13, SETTINGS_HINT_Y+11, &hint, TEXT);
}
