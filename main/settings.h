#pragma once
#include <stdbool.h>
#include <stdint.h>

// No SDK dependencies. All timestamps are wrapping monotonic milliseconds.
typedef struct {
    uint8_t brightness, volume;
    uint16_t timeout_s;
} preferences_t;

typedef enum { BTN_NONE, BTN_UP, BTN_DOWN, BTN_OK } settings_key_t;
typedef enum { EDGE_PRESS, EDGE_HOLD, EDGE_RELEASE } settings_edge_t;
typedef struct { settings_key_t key; settings_edge_t edge; } settings_input_t;
typedef enum {
    UI_NONE, UI_OPEN, UI_CHANGE, UI_SAVE, UI_WAKE,
    GAME_PRESS, GAME_HOLD, GAME_RELEASE
} settings_result_t;

typedef struct {
    preferences_t value;
    uint32_t last_input;
    uint8_t selected, last_audible;
    bool open, asleep, save_error, defer_down;
    settings_key_t active;
} settings_t;

uint32_t settings_pack(preferences_t p);
void settings_init(settings_t *s, uint32_t packed, uint32_t now);
settings_result_t settings_input(settings_t *s, settings_input_t in, bool allow_open, uint32_t now);
void settings_saved(settings_t *s, bool success);
void settings_quick_mute(settings_t *s, bool mute);
bool settings_expire(settings_t *s, bool allow_idle, uint32_t now);
uint32_t settings_remaining(const settings_t *s, uint32_t now);
