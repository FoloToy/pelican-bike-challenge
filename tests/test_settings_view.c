#include "settings_view.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

enum { W = 240, H = 320, GUARD = 0xaca5 };
static uint16_t frame[W*H], band[W*16+2];

static void render(uint16_t *p, int y, int rows, int scene)
{
    const unsigned timeout[] = {60, 30, 0, 120, 300, 15};
    settings_draw(p, y, rows, scene%3, scene == 0 ? 80 : scene == 1 ? 100 : 50,
                  scene == 0 ? 70 : scene == 1 ? 0 : 40,
                  timeout[scene%6], scene == 3);
    settings_battery(p, y, rows, scene == 3 ? 10 : 80);
}

static void check_levels(void)
{
    const unsigned seconds[] = {15, 30, 60, 120, 300, 0};
    // Sample the center of each bar segment at both endpoints and every step.
    for (int level = 0; level <= 10; ++level) {
        int selected = level % 3;
        int index = level % 6;
        settings_draw(frame, 0, H, selected, level*10, level*10, seconds[index], false);
        for (int i = 0; i < 3; ++i) {
            int y = 50 + 64*i;
            int count = i == 2 ? 6 : 10;
            int fill = i == 2 ? index + 1 : i == 0 && level == 0 ? 1 : level;
            // A selected row has a two-pixel outline in its accent color.
            assert((frame[y*W+120] == frame[(y+1)*W+120]) == (i == selected));
            for (int j = 0; j < count; ++j) {
                int x = 24 + 195*j/count + 5;
                const unsigned char *pixel = (const unsigned char *)&frame[(y+41)*W+x];
                bool empty = pixel[0] == 0x42 && pixel[1] == 0x8e;
                assert(empty == (j >= fill));
            }
        }
    }
}

int main(int argc, char **argv)
{
    check_levels();
    bool preview = argc == 2 && !strcmp(argv[1], "--preview");
    for (int i = 0; i < 6; ++i) {
        memset(frame, 0, sizeof(frame));
        render(frame, 0, H, i);
        assert(frame[0] == 0 && frame[W*H-1] == 0);
        const unsigned char *bg = (const unsigned char *)&frame[120];
        assert(bg[0] == 0x08 && bg[1] == 0xa5);
        for (int y = 0; y < H; y += 16) {
            band[0] = band[W*16+1] = GUARD;
            memset(band+1, 0xff, W*16*sizeof(uint16_t));
            render(band+1, y, 16, i);
            assert(band[0] == GUARD && band[W*16+1] == GUARD);
            assert(!memcmp(frame + y*W, band+1, W*16*sizeof(uint16_t)));
        }
        if (preview && i < 4 && fwrite(frame, sizeof(frame), 1, stdout) != 1) return 1;
    }
    memset(frame, 0, sizeof(frame));
    settings_battery(frame, 0, H, -1);
    settings_draw(frame, -1, 1, 0, 80, 40, 15, false);
    settings_draw(frame, 0, H+1, 0, 80, 40, 15, false);
    settings_hint(frame, 319, 2);
    for (int i = 0; i < W*H; ++i) assert(frame[i] == 0);
    settings_hint(frame, 0, H);
    for (int i = 0; i < W*H; ++i)
        if (i/W < SETTINGS_HINT_Y || i/W >= SETTINGS_HINT_Y+23) assert(frame[i] == 0);
    assert(frame[(SETTINGS_HINT_Y+11)*W+120] != 0);
    for (int y = 0; y < H; ++y) {
        memset(band, 0, sizeof(band));
        band[0] = band[W+1] = GUARD;
        settings_hint(band+1, y, 1);
        assert(band[0] == GUARD && band[W+1] == GUARD);
        assert(!memcmp(frame+y*W, band+1, W*sizeof(uint16_t)));
    }
    return 0;
}
