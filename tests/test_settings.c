#include "settings.h"
#include <assert.h>
#include <stdio.h>

static settings_t s;
static uint32_t now;

static settings_result_t send(settings_key_t key, settings_edge_t edge) {
    return settings_input(&s, (settings_input_t){key, edge}, true, ++now);
}

static void tap(settings_key_t key) {
    send(key, EDGE_PRESS);
    send(key, EDGE_RELEASE);
}

static void open_page(void) {
    assert(send(BTN_DOWN, EDGE_PRESS) == UI_NONE);
    assert(send(BTN_DOWN, EDGE_HOLD) == UI_OPEN);
    assert(send(BTN_DOWN, EDGE_RELEASE) == UI_NONE);
    assert(s.open && s.selected == 0);
}

static void save_page(bool ok) {
    assert(send(BTN_OK, EDGE_PRESS) == UI_NONE);
    assert(send(BTN_OK, EDGE_HOLD) == UI_SAVE);
    settings_saved(&s, ok);
    assert(send(BTN_OK, EDGE_RELEASE) == UI_NONE);
}

int main(void) {
    settings_init(&s, 0, now);
    assert(s.value.brightness == 80 && s.value.volume == 70 && s.value.timeout_s == 60);
    assert(send(BTN_DOWN, EDGE_PRESS) == UI_NONE);
    assert(send(BTN_DOWN, EDGE_RELEASE) == GAME_PRESS);
    // A gameplay press acts on the same frame. A later pause cannot steal its hold.
    assert(settings_input(&s, (settings_input_t){BTN_DOWN, EDGE_PRESS}, false, now) == GAME_PRESS);
    assert(send(BTN_DOWN, EDGE_HOLD) == GAME_HOLD && !s.open);
    assert(send(BTN_DOWN, EDGE_RELEASE) == UI_NONE);
    open_page();
    for (int i = 0; i < 12; ++i) tap(BTN_DOWN);
    assert(s.value.brightness == 10);
    for (int i = 0; i < 12; ++i) tap(BTN_UP);
    assert(s.value.brightness == 100);
    tap(BTN_OK);
    for (int i = 0; i < 12; ++i) tap(BTN_UP);
    assert(s.value.volume == 100);
    for (int i = 0; i < 12; ++i) tap(BTN_DOWN);
    assert(s.value.volume == 0);
    tap(BTN_OK);
    tap(BTN_DOWN); tap(BTN_DOWN); tap(BTN_DOWN);
    assert(s.value.timeout_s == 15);
    unsigned limits[] = {15, 30, 60, 120, 300, 0};
    for (int i = 0; i < 6; ++i) {
        assert(s.value.timeout_s == limits[i]);
        settings_t loaded;
        settings_init(&loaded, settings_pack(s.value), now);
        assert(loaded.value.brightness == 100 && loaded.value.volume == 0);
        assert(loaded.value.timeout_s == limits[i] && !loaded.open);
        tap(BTN_UP);
    }
    assert(!s.value.timeout_s && !settings_expire(&s, true, now + 1000000000u));
    tap(BTN_OK); assert(s.selected == 0);
    save_page(false);
    assert(s.open && s.save_error);
    save_page(true);
    assert(!s.open && !s.save_error);
    open_page(); save_page(false); save_page(false);
    assert(!s.open);  // even permanent storage failure cannot trap a player
    settings_init(&s, 0xa1004602u, now);
    assert(s.value.brightness == 80);
    settings_init(&s, 0xa150ff02u, now);
    assert(s.value.volume == 70);
    settings_init(&s, 0xa15046ffu, now);
    assert(s.value.timeout_s == 60);
    settings_quick_mute(&s, true); assert(!s.value.volume);
    settings_quick_mute(&s, false); assert(s.value.volume == 70);
    now = UINT32_MAX - 3000;
    settings_init(&s, 0, now);
    assert(!settings_expire(&s, false, now += 61000));
    assert(!settings_expire(&s, true, now + 59999));
    assert(settings_expire(&s, true, now += 60000));
    assert(!settings_expire(&s, true, now));
    assert(send(BTN_DOWN, EDGE_PRESS) == UI_WAKE);
    assert(send(BTN_DOWN, EDGE_HOLD) == UI_NONE);
    assert(send(BTN_DOWN, EDGE_RELEASE) == UI_NONE && !s.asleep && !s.open);
    open_page(); tap(BTN_OK);
    assert(settings_expire(&s, true, now += 60000));
    assert(send(BTN_OK, EDGE_PRESS) == UI_WAKE);
    assert(send(BTN_OK, EDGE_HOLD) == UI_NONE);
    assert(send(BTN_OK, EDGE_RELEASE) == UI_NONE && s.open && s.selected == 1);
    puts("Settings controls, storage, idle and wake: PASS");
    return 0;
}
