#pragma once

#include "ride.h"

// This is the coordinate space of the original art. main.c checks panel fit.
#define SCENE_W 240
#define SCENE_H 320

typedef struct {
    int16_t x, y;
} point_t;

typedef struct {
    point_t pedal, knee, hip;
} leg_t;

typedef struct {
    int gear, battery;
    bool paused, blink;
    int bob, nod, scarf;
    int wheel, crank;
    int clouds, rocks, boat, waves, rail, road, verge;
    leg_t far, near;
} scene_t;

void scene_prepare(scene_t *scene, const ride_t *ride, int battery_percent);
// Full-width packed scanlines in panel order (high byte first).
void scene_draw(const scene_t *scene, uint16_t *out, int y, int rows);

typedef struct {
    int x0, y0, x1, y1;  // Exclusive end, like esp_lcd_panel_draw_bitmap.
} region_t;

// Render and pack the changed rectangle into a SCENE_W * rows buffer.
// A NULL previous scene forces a complete refresh. False means no transfer.
bool scene_update(const scene_t *previous, const scene_t *current, uint16_t *out,
                  int y, int rows, region_t *region);
