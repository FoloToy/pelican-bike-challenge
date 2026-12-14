#include "settings.h"

static const uint16_t limits[] = {15, 30, 60, 120, 300, 0};
enum { LIMITS = sizeof(limits) / sizeof(limits[0]) };

static int timeout_index(unsigned seconds) {
    for (int i = 0; i < LIMITS; ++i)
        if (limits[i] == seconds) return i;
    return -1;
}

// A single versioned NVS word avoids partial updates and struct padding.
uint32_t settings_pack(preferences_t p) {
    return 0xa1000000u | ((uint32_t)p.brightness << 16) |
           ((uint32_t)p.volume << 8) | (unsigned)timeout_index(p.timeout_s);
}

void settings_init(settings_t *s, uint32_t packed, uint32_t now) {
    *s = (settings_t){ .value = {80, 70, 60}, .last_input = now };
    unsigned b = packed >> 16 & 255u, v = packed >> 8 & 255u, i = packed & 255u;
    if ((packed >> 24) == 0xa1 && b >= 10 && b <= 100 && b % 10 == 0 &&
        v <= 100 && v % 10 == 0 && i < LIMITS) {
        s->value = (preferences_t){b, v, limits[i]};
    }
    s->last_audible = s->value.volume ? s->value.volume : 70;
}

void settings_quick_mute(settings_t *s, bool mute) {
    if (s->value.volume) s->last_audible = s->value.volume;
    s->value.volume = mute ? 0 : s->last_audible;
}

uint32_t settings_remaining(const settings_t *s, uint32_t now) {
    if (!s->value.timeout_s || s->asleep) return UINT32_MAX;
    uint32_t limit = 1000u * s->value.timeout_s;
    uint32_t elapsed = now - s->last_input;
    return elapsed < limit ? limit - elapsed : 0;
}

bool settings_expire(settings_t *s, bool allow_idle, uint32_t now) {
    if (!s->open && !allow_idle) s->last_input = now;
    if (settings_remaining(s, now)) return false;
    s->active = BTN_NONE;
    s->asleep = true;
    return true;
}

static void adjust(settings_t *s, int step) {
    preferences_t *p = &s->value;
    if (s->selected == 2) {
        int i = timeout_index(p->timeout_s) + step;
        if (i >= 0 && i < LIMITS) p->timeout_s = limits[i];
        return;
    }
    uint8_t *field = s->selected == 0 ? &p->brightness : &p->volume;
    int n = *field + 10 * step;
    if (n >= (s->selected == 0 ? 10 : 0) && n <= 100) *field = n;
    if (p->volume) s->last_audible = p->volume;
}

settings_result_t settings_input(settings_t *s, settings_input_t in, bool allow_open, uint32_t now) {
    if (in.edge == EDGE_PRESS) {
        s->last_input = now;
        if (s->asleep) {
            // Drop the complete wake gesture including the long and release events.
            s->asleep = false;
            s->active = BTN_NONE;
            return UI_WAKE;
        }
        s->active = in.key;
        s->defer_down = !s->open && allow_open && in.key == BTN_DOWN;
        if (!s->open) return s->defer_down ? UI_NONE : GAME_PRESS;
        if (in.key == BTN_OK) return UI_NONE;
        adjust(s, in.key == BTN_UP ? 1 : -1);
        s->save_error = false;
        return UI_CHANGE;
    }

    if (s->asleep || s->active == BTN_NONE || s->active != in.key) return UI_NONE;
    s->active = BTN_NONE;  // A long press also consumes the following release.
    s->last_input = now;
    if (s->open) {
        if (in.key != BTN_OK) return UI_NONE;
        if (in.edge == EDGE_HOLD) return UI_SAVE;
        s->selected = (s->selected + 1u) % 3u;
        return UI_CHANGE;
    }
    if (s->defer_down) {
        if (!allow_open) return UI_NONE;
        if (in.edge == EDGE_RELEASE) return GAME_PRESS;
        s->open = true;
        s->selected = 0;
        s->save_error = false;
        return UI_OPEN;
    }
    return in.edge == EDGE_HOLD ? GAME_HOLD : GAME_RELEASE;
}

void settings_saved(settings_t *s, bool success) {
    // Retry once on a second hold, then allow session-only play if NVS is unavailable.
    if (success || s->save_error) s->open = false;
    s->save_error = !success && s->open;
}
