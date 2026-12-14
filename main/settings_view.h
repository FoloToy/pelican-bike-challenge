#pragma once

#include <stdbool.h>
#include <stdint.h>

// Full-width 240 x rows band starting at screen row y. RGB565, high byte first.
// Selection order: brightness, volume, screen timeout. Timeout 0 keeps it on.
void settings_draw(uint16_t *pixels, int y, int rows, int selected, unsigned brightness,
                   unsigned volume, unsigned timeout_s, bool save_error);
// Optional overlay on settings_draw. A negative reading hides the battery.
void settings_battery(uint16_t *pixels, int y, int rows, int battery_percent);
// Overlay 23 rows on a full-width game band before packing any dirty rectangle.
#define SETTINGS_HINT_Y 294
void settings_hint(uint16_t *pixels, int y, int rows);
