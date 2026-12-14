// Pelican Ride. The main task owns the simulation, scene and LCD.
#include <stdatomic.h>
#include "bsp_battery.h"
#include "bsp_button.h"
#include "bsp_display.h"
#include "bsp_pins.h"
#include "esp_attr.h"
#include "esp_heap_caps.h"
#include "esp_lcd_panel_io.h"
#include "esp_lcd_panel_ops.h"
#include "esp_log.h"
#include "esp_memory_utils.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "settings_runtime.h"
#include "settings_view.h"
#include "speaker.h"
#include "key_guard.h"
#include "scene.h"

static const char *TAG = "pelican";
enum { STRIP_ROWS = 16, FRAME_MS = 20 };
_Static_assert(SCENE_W == BSP_LCD_W && SCENE_H == BSP_LCD_H, "art must fit the LCD");
_Static_assert(SCENE_H % STRIP_ROWS == 0, "send complete strips");

// C3's .bss is internal DRAM. Use word alignment here to avoid storing
// 15 KiB of initial zeroes in the flash image's .dram0.data segment.
static WORD_ALIGNED_ATTR uint16_t s_pixels[2][SCENE_W * STRIP_ROWS];
_Static_assert(sizeof(s_pixels[0]) % 4 == 0, "both DMA buffers must be aligned");
static scene_t s_scenes[2];
static settings_runtime_t prefs;
static StaticSemaphore_t s_dma_storage;
static SemaphoreHandle_t s_dma_done;

static bool IRAM_ATTR color_done(esp_lcd_panel_io_handle_t io,
                                 esp_lcd_panel_io_event_data_t *event, void *ctx) {
    (void)io;
    (void)event;
    BaseType_t wake = pdFALSE;
    xSemaphoreGiveFromISR((SemaphoreHandle_t)ctx, &wake);
    // IDF 5.5.3's SPI backend ignores the callback result. Yield here so
    // the next strip can start immediately, even between scheduler ticks.
    if (wake) portYIELD_FROM_ISR();
    return wake == pdTRUE;
}

static esp_err_t display_init(void) {
    if (!esp_ptr_dma_capable(s_pixels[0]) || !esp_ptr_dma_capable(s_pixels[1])) {
        return ESP_ERR_INVALID_STATE;
    }
    esp_err_t err = bsp_display_init();
    if (err != ESP_OK) return err;
    s_dma_done = xSemaphoreCreateBinaryStatic(&s_dma_storage);
    if (!s_dma_done) return ESP_ERR_NO_MEM;
    const esp_lcd_panel_io_callbacks_t cb = { .on_color_trans_done = color_done };
    return esp_lcd_panel_io_register_event_callbacks(bsp_display_io(), &cb, s_dma_done);
}

static esp_err_t wait_dma(void) {
    return xSemaphoreTake(s_dma_done, pdMS_TO_TICKS(100)) ? ESP_OK : ESP_ERR_TIMEOUT;
}

// Keep one transfer in flight. Swap buffers on submissions, not row indices,
// as any number of unchanged strips can be skipped between two writes.
static esp_err_t present(const scene_t *previous, const scene_t *current) {
    esp_lcd_panel_handle_t panel = bsp_display_panel();
    int slot = 0;
    bool pending = false;
    for (int y = 0; y < SCENE_H; y += STRIP_ROWS) {
        region_t rect;
        if (prefs.ui.open) {
            prefs_strip(&prefs, s_pixels[slot], y, STRIP_ROWS);
            rect = (region_t){0, y, SCENE_W, y + STRIP_ROWS};
        } else if (prefs.hint && y + STRIP_ROWS > SETTINGS_HINT_Y && y < SETTINGS_HINT_Y + 23) {
            scene_draw(current, s_pixels[slot], y, STRIP_ROWS);
            settings_hint(s_pixels[slot], y, STRIP_ROWS);
            rect = (region_t){0, y, SCENE_W, y + STRIP_ROWS};
        } else if (!scene_update(previous, current, s_pixels[slot], y, STRIP_ROWS, &rect)) {
            continue;
        }
        if (pending && wait_dma() != ESP_OK) return ESP_ERR_TIMEOUT;
        esp_err_t err = esp_lcd_panel_draw_bitmap(panel, rect.x0, rect.y0, rect.x1, rect.y1,
                                                  s_pixels[slot]);
        if (err != ESP_OK) return err;
        pending = true;
        slot ^= 1;
    }
    return pending ? wait_dma() : ESP_OK;
}

typedef struct {
    bool battery;
    int soc;
    settings_input_t input;
} event_t;

typedef struct {
    unsigned rate_tenths, overruns;
} frame_stats_t;

static QueueHandle_t s_events, s_stats;
static atomic_bool s_input_ready;
static key_guard_t s_key_guard;

static void on_key(bsp_btn_t btn, bsp_btn_ev_t ev, void *user) {
    (void)user;
    // Process release even if it arrives just before startup finishes.
    if (key_guard_consume(&s_key_guard, ev == BSP_BTN_RELEASE, esp_timer_get_time())) return;
    if (!s_input_ready) return;
    event_t event = {0};
    if (!prefs_decode(btn, ev, &event.input)) return;
    (void)xQueueSend(s_events, &event, 0);
}

static uint32_t millis(void) {
    return (uint32_t)(esp_timer_get_time() / 1000);
}

// Both initial gauge setup and a stalled USB reader can take longer than
// one frame. Run these operations below the priority of the display task.
static void monitor_task(void *arg) {
    (void)arg;
    esp_err_t err = bsp_battery_init();
    bool gauge = err == ESP_OK || err == ESP_ERR_TIMEOUT;
    if (!gauge) ESP_LOGW(TAG, "Battery unavailable: %s", esp_err_to_name(err));
    speaker_start();
    int last = -1;
    while (s_input_ready) {
        if (gauge) {
            int soc = bsp_battery_soc();
            if (soc != last) {
                const event_t event = { .battery = true, .soc = soc };
                if (xQueueSend(s_events, &event, 0) == pdTRUE) last = soc;
            }
        }
        frame_stats_t stats;
        if (xQueueReceive(s_stats, &stats, pdMS_TO_TICKS(15000)) == pdTRUE) {
            ESP_LOGI(TAG, "%u.%u fps, %u late, min heap %u B, largest block %u B",
                     stats.rate_tenths / 10, stats.rate_tenths % 10, stats.overruns,
                     (unsigned)heap_caps_get_minimum_free_size(MALLOC_CAP_INTERNAL),
                     (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL));
        }
    }
    vTaskDelete(NULL);
}

static void inputs_start(void) {
    // Ignore a button held through power-on until its first release.
    key_guard_arm(&s_key_guard, esp_timer_get_time(), 10000000);
    esp_err_t err = bsp_button_init(on_key, NULL);
    if (err == ESP_OK) {
        key_guard_sync_released(&s_key_guard, bsp_button_read_mv() >= BSP_BTN_MV_RELEASED_MIN);
    } else {
        prefs.buttons = false;  // Do not enter a state the player cannot wake.
        ESP_LOGW(TAG, "Buttons unavailable, autoplay only: %s", esp_err_to_name(err));
    }
    s_input_ready = true;
    s_stats = xQueueCreate(1, sizeof(frame_stats_t));
    if (s_stats && xTaskCreate(monitor_task, "monitor", 4096, NULL,
                               tskIDLE_PRIORITY + 1, NULL) != pdPASS) {
        vQueueDelete(s_stats);
        s_stats = NULL;
    }
    if (!s_stats) ESP_LOGW(TAG, "No memory for battery and frame statistics");
}

static void process_button(ride_t *world, settings_input_t in) {
    settings_result_t result = prefs_button(&prefs, in, true, millis());
    if (result != GAME_PRESS) return;
    ride_press(world, in.key == BTN_UP ? RIDE_UP : in.key == BTN_DOWN ? RIDE_DOWN : RIDE_OK);
    speaker_preview();
}

static esp_err_t animate(void) {
    prefs_init(&prefs, "pelican_ui", millis());
    ride_t ride;
    ride_init(&ride);
    int battery = -1;
    scene_t *previous = NULL;
    scene_t *current = &s_scenes[0];
    TickType_t tick = xTaskGetTickCount();
    int64_t last = esp_timer_get_time();
    int64_t window = last;
    unsigned frames = 0, overruns = 0;

    for (;;) {
        bool visible = prefs_frame(&prefs, true, millis(), battery);
        if (visible) {
            if (!prefs.ui.open) {
                scene_prepare(current, &ride, battery);
            }
            esp_err_t err = present(prefs.refresh ? NULL : previous, current);
            if (err != ESP_OK) return err;
            prefs_presented(&prefs);
            if (!s_input_ready) {
                inputs_start();
                tick = xTaskGetTickCount();
                window = last = esp_timer_get_time();
            }
            if (!prefs.ui.open) {
                previous = current;
                current = current == &s_scenes[0] ? &s_scenes[1] : &s_scenes[0];
            }
        }

        event_t event;
        bool queued = false;
        if (prefs.ui.asleep || prefs.ui.open || ride.paused) {
            // Block until a key, a status update or the next idle deadline.
            uint32_t wait = prefs_wait_ms(&prefs, millis());
            TickType_t ticks = wait == UINT32_MAX ? portMAX_DELAY : pdMS_TO_TICKS(wait);
            queued = xQueueReceive(s_events, &event, ticks) == pdTRUE;
            tick = xTaskGetTickCount();
            window = last = esp_timer_get_time();
            frames = overruns = 0;
        } else {
            if (!xTaskDelayUntil(&tick, pdMS_TO_TICKS(FRAME_MS))) {
                // Missed a deadline. Don't replay old frames or starve IDLE.
                ++overruns;
                vTaskDelay(1);
                tick = xTaskGetTickCount();
            }
            const int64_t now = esp_timer_get_time();
            ride_advance(&ride, (uint32_t)(now - last));
            last = now;
            ++frames;
            if (now - window >= 10000000) {
                frame_stats_t stats = {
                    .rate_tenths = (unsigned)(frames * 10000000ULL / (now - window)),
                    .overruns = overruns,
                };
                if (s_stats) (void)xQueueOverwrite(s_stats, &stats);
                window = now;
                frames = overruns = 0;
            }
        }
        while (queued || xQueueReceive(s_events, &event, 0) == pdTRUE) {
            queued = false;
            if (event.battery) battery = event.soc;
            else process_button(&ride, event.input);
        }
    }
}

void app_main(void) {
    s_events = xQueueCreate(16, sizeof(event_t));
    if (!s_events) {
        ESP_LOGE(TAG, "No memory for input queue");
        return;
    }
    vTaskPrioritySet(NULL, tskIDLE_PRIORITY + 2);
    esp_err_t err = display_init();
    if (err == ESP_OK) err = animate();
    // On a transfer failure, never reuse a potentially DMA-owned buffer.
    // Both buffers and the ISR semaphore remain valid for a late completion.
    s_input_ready = false;
    ESP_LOGE(TAG, "LCD stopped: %s", esp_err_to_name(err));
}
