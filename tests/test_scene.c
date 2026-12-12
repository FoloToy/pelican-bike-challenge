#include "scene.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { STRIP_ROWS = 16, FRAME_US = 20000 };
static uint16_t full[SCENE_W * SCENE_H];
static uint16_t panel[SCENE_W * SCENE_H];

// Simulate retained LCD RAM. Every skipped strip must already match a clean
// render, including the pixels vacated by moving sprites.
static int present(const scene_t *previous, const scene_t *scene, int height)
{
    const uint16_t sentinel = 0xa55a;
    uint16_t strip[STRIP_ROWS * SCENE_W + 2];
    int sent = 0;
    assert(height > 0 && height <= STRIP_ROWS);
    memset(full, 0xff, sizeof full);
    scene_draw(scene, full, 0, SCENE_H);
    for (int y = 0; y < SCENE_H; y += height) {
        int rows = SCENE_H - y < height ? SCENE_H - y : height;
        const int pixels = rows * SCENE_W;
        memset(strip, 0, sizeof strip);
        strip[0] = strip[pixels + 1] = sentinel;
        region_t r;
        if (!scene_update(previous, scene, strip + 1, y, rows, &r)) continue;
        assert(strip[0] == sentinel && strip[pixels + 1] == sentinel);
        assert(r.x0 >= 0 && r.x0 < r.x1 && r.x1 <= SCENE_W);
        assert(r.y0 >= y && r.y0 < r.y1 && r.y1 <= y + rows);
        assert(!(r.x0 & 1) && !(r.x1 & 1));
        const int width = r.x1 - r.x0;
        for (int j = r.y0; j < r.y1; ++j)
            memcpy(panel + j * SCENE_W + r.x0, strip + 1 + (j - r.y0) * width,
                   width * sizeof(*strip));
        sent += width * (r.y1 - r.y0);
    }
    assert(memcmp(panel, full, sizeof panel) == 0);
    return sent;
}

static void check_corners(void)
{
    const int radius = 30;
    for (int y = 0; y < radius; ++y) {
        for (int x = 0; x < radius; ++x) {
            int dx = radius - x, dy = radius - y;
            if (dx * dx + dy * dy <= radius * radius) continue;
            int right = SCENE_W - 1 - x, bottom = SCENE_H - 1 - y;
            assert(panel[y * SCENE_W + x] == 0 && panel[y * SCENE_W + right] == 0);
            assert(panel[bottom * SCENE_W + x] == 0 && panel[bottom * SCENE_W + right] == 0);
        }
    }
    assert(panel[SCENE_W / 2] != 0);
}

static void check_pedals(const scene_t *scene)
{
    enum { CX = 112, CY = 217, RADIUS = 17 };
    const point_t a = scene->near.pedal, b = scene->far.pedal;
    assert(abs(a.x + b.x - 2 * CX) <= 1 && abs(a.y + b.y - 2 * CY) <= 1);
    const int dx = a.x - CX, dy = a.y - CY;
    const int r2 = dx * dx + dy * dy;
    // Allow rounding to the nearest screen pixel in both axes.
    assert(r2 >= (RADIUS - 1) * (RADIUS - 1) && r2 <= (RADIUS + 1) * (RADIUS + 1));
}

// Optional long run with the same retained-pixel checks as the short gate.
static void stress(void)
{
    ride_t ride;
    scene_t scene;
    for (int gear = 1; gear <= RIDE_GEARS; ++gear) {
        ride_init(&ride);
        ride.gear = gear;
        ride_advance(&ride, 1000000);
        scene_prepare(&scene, &ride, 70);
        present(NULL, &scene, STRIP_ROWS);
        int total = 0;
        for (int i = 0; i < 1000; ++i) {
            const scene_t previous = scene;
            ride_advance(&ride, FRAME_US);
            scene_prepare(&scene, &ride, 70);
            total += present(&previous, &scene, STRIP_ROWS);
        }
        printf("Gear %d, average updated area %.2f%% (1,000 frames)\n",
               gear, total * 0.1 / (SCENE_W * SCENE_H));
    }

    // Repeatable jitter, including intervals too small to move one pixel.
    uint32_t seed = 17;
    for (int i = 0; i < 2000; ++i) {
        seed = seed * 1664525u + 1013904223u;
        const scene_t previous = scene;
        if (i % 17 == 0) ride_press(&ride, seed & 0x8000 ? RIDE_UP : RIDE_DOWN);
        ride_advance(&ride, seed % 100000u);
        scene_prepare(&scene, &ride, (int)(seed % 102u) - 1);
        present(&previous, &scene, 1 + ((seed >> 16) % STRIP_ROWS));
    }
    puts("7,000 differential frames passed");
}

int main(int argc, char **argv)
{
    if (argc == 2 && strcmp(argv[1], "--stress") == 0) {
        stress();
        return 0;
    }
    ride_t ride;
    scene_t scene;
    ride_init(&ride);
    scene_prepare(&scene, &ride, -1);
    present(NULL, &scene, 1);
    check_corners();
    present(NULL, &scene, STRIP_ROWS - 1);  // Final strip shorter than the rest.

    const scene_t first = scene;
    int partial_frames = 0;
    for (int i = 0; i < 200; ++i) {
        if (i == 50) ride_press(&ride, RIDE_UP);
        if (i == 100 || i == 150) ride_press(&ride, RIDE_DOWN);
        const scene_t previous = scene;
        ride_advance(&ride, FRAME_US);
        scene_prepare(&scene, &ride, -1);
        check_pedals(&scene);
        const int sent = present(&previous, &scene, STRIP_ROWS);
        if (sent > 0 && sent < SCENE_H * SCENE_W) ++partial_frames;
    }
    assert(partial_frames > 0);
    scene_draw(&first, full, 0, SCENE_H);
    assert(memcmp(full, panel, sizeof panel) != 0);

    const scene_t running = scene;
    ride_press(&ride, RIDE_OK);
    scene_prepare(&scene, &ride, -1);
    assert(scene.paused && present(&running, &scene, STRIP_ROWS) > 0);
    const scene_t frozen = scene;
    ride_advance(&ride, 1000000);
    scene_prepare(&scene, &ride, -1);
    assert(present(&frozen, &scene, STRIP_ROWS) == 0);

    ride_press(&ride, RIDE_UP);
    scene_prepare(&scene, &ride, -1);
    assert(scene.gear == ride.gear);
    present(&frozen, &scene, STRIP_ROWS);
    const int levels[] = {0, 50, 100, -1};
    for (size_t i = 0; i < sizeof levels / sizeof levels[0]; ++i) {
        const scene_t previous = scene;
        scene_prepare(&scene, &ride, levels[i]);
        assert(present(&previous, &scene, STRIP_ROWS) > 0);
    }
    const scene_t paused = scene;
    ride_press(&ride, RIDE_OK);
    scene_prepare(&scene, &ride, -1);
    assert(!scene.paused && present(&paused, &scene, STRIP_ROWS) > 0);
    return 0;
}
