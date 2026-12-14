#include "settings_runtime.h"
#include "settings_view.h"
#include "speaker.h"
#include "bsp_display.h"
#include "esp_lcd_panel_ops.h"
#include "esp_log.h"
#include "nvs_flash.h"

enum { HINT_MS = 2800 };
static const char *TAG = "settings";

bool prefs_decode(bsp_btn_t key, bsp_btn_ev_t edge, settings_input_t *in) {
    switch (edge) {
        case BSP_BTN_PRESS:   in->edge = EDGE_PRESS; break;
        case BSP_BTN_LONG:    in->edge = EDGE_HOLD; break;
        case BSP_BTN_RELEASE: in->edge = EDGE_RELEASE; break;
        default: return false;  // Never consume delayed CLICK/DOUBLE on a new page.
    }
    switch (key) {
        case BSP_BTN_UP:   in->key = BTN_UP; break;
        case BSP_BTN_DOWN: in->key = BTN_DOWN; break;
        case BSP_BTN_OK:   in->key = BTN_OK; break;
        default: return false;
    }
    return true;
}

void prefs_init(settings_runtime_t *r, const char *name, uint32_t now) {
    *r = (settings_runtime_t){.reveal = true, .buttons = true, .battery = -1, .hint_since = now};
    uint32_t word = 0;
    if (nvs_flash_init() == ESP_OK && nvs_open(name, NVS_READWRITE, &r->storage) == ESP_OK) {
        if (nvs_get_u32(r->storage, "settings_v1", &word) != ESP_OK) word = 0;
    } else {
        // Never erase NVS on a read or version error. It may contain scores.
        ESP_LOGW(TAG, "Storage unavailable, using session defaults");
    }
    settings_init(&r->ui, word, now);
    r->saved = settings_pack(r->ui.value);
    speaker_set_volume(r->ui.value.volume);
}

static bool save(settings_runtime_t *r) {
    uint32_t word = settings_pack(r->ui.value);
    if (word == r->saved) return true;
    if (!r->storage || nvs_set_u32(r->storage, "settings_v1", word) != ESP_OK ||
        nvs_commit(r->storage) != ESP_OK) {
        ESP_LOGW(TAG, "Preferences not saved");
        return false;
    }
    r->saved = word;
    return true;
}

static void panel_power(bool on) {
    if (esp_lcd_panel_disp_on_off(bsp_display_panel(), on) != ESP_OK)
        ESP_LOGW(TAG, "Panel power command failed");
}

settings_result_t prefs_button(settings_runtime_t *r, settings_input_t in, bool eligible, uint32_t now) {
    settings_t *ui = &r->ui;
    settings_result_t result = settings_input(ui, in, eligible, now);
    if (result == UI_WAKE) {
        panel_power(true);
        r->refresh = r->panel_dirty = r->reveal = true;
    } else if (result == UI_OPEN) {
        speaker_silence();
        r->panel_dirty = true;
    } else if (result == UI_CHANGE) {
        r->panel_dirty = true;
        if (in.edge == EDGE_PRESS && ui->selected == 0)
            bsp_display_backlight(ui->value.brightness);
        if (in.edge == EDGE_PRESS && ui->selected == 1) {
            speaker_set_volume(ui->value.volume);
            if (ui->value.volume) speaker_preview();
        }
    } else if (result == UI_SAVE) {
        settings_saved(ui, save(r));
        r->refresh = r->panel_dirty = true;
        speaker_silence();
    }
    return result;
}

void prefs_mute(settings_runtime_t *r, bool muted) {
    settings_quick_mute(&r->ui, muted);
    speaker_set_volume(r->ui.value.volume);
}

bool prefs_frame(settings_runtime_t *r, bool eligible, uint32_t now, int battery) {
    if (r->buttons && settings_expire(&r->ui, eligible, now)) {
        // Called between frames, with no outstanding LCD DMA.
        speaker_silence();
        bsp_display_backlight(0);
        panel_power(false);
    }
    if (r->ui.asleep) return false;
    if (battery != r->battery) {
        r->battery = battery;
        r->panel_dirty = true;
    }
    // Only the startup artwork reserves space for this hint.
    if (!eligible || r->ui.open || now - r->hint_since >= HINT_MS) r->hint_done = true;
    bool hint = r->buttons && !r->hint_done;
    if (hint != r->hint) r->refresh = true;
    r->hint = hint;
    return !r->ui.open || r->panel_dirty;
}

void prefs_strip(const settings_runtime_t *r, uint16_t *pixels, int y, int rows) {
    const preferences_t *p = &r->ui.value;
    settings_draw(pixels, y, rows, r->ui.selected, p->brightness,
                  p->volume, p->timeout_s, r->ui.save_error);
    settings_battery(pixels, y, rows, r->battery);
}

void prefs_presented(settings_runtime_t *r) {
    if (r->reveal) bsp_display_backlight(r->ui.value.brightness);
    r->refresh = r->panel_dirty = r->reveal = false;
}

uint32_t prefs_wait_ms(const settings_runtime_t *r, uint32_t now) {
    uint32_t wait = r->buttons ? settings_remaining(&r->ui, now) : UINT32_MAX;
    if (r->hint) {
        uint32_t age = now - r->hint_since;
        uint32_t left = age < HINT_MS ? HINT_MS - age : 0;
        if (left < wait) wait = left;
    }
    return wait;
}
