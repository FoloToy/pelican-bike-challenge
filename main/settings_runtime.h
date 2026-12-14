#pragma once
#include "settings.h"
#include "bsp_button.h"
#include "nvs.h"

// Only the main task reads or changes this state. The button callback just
// decodes the three edges that the main task needs.
typedef struct {
    settings_t ui;
    nvs_handle_t storage;
    uint32_t saved, hint_since;
    int battery;
    bool buttons, refresh, panel_dirty, hint, hint_done, reveal;
} settings_runtime_t;

bool prefs_decode(bsp_btn_t key, bsp_btn_ev_t edge, settings_input_t *input);
void prefs_init(settings_runtime_t *r, const char *name, uint32_t now);
settings_result_t prefs_button(settings_runtime_t *r, settings_input_t in, bool eligible, uint32_t now);
void prefs_mute(settings_runtime_t *r, bool muted);
bool prefs_frame(settings_runtime_t *r, bool eligible, uint32_t now, int battery);
void prefs_strip(const settings_runtime_t *r, uint16_t *pixels, int y, int rows);
void prefs_presented(settings_runtime_t *r);
uint32_t prefs_wait_ms(const settings_runtime_t *r, uint32_t now);
