#include <stdbool.h>
#include <stdatomic.h>
#include "speaker.h"
#include "bsp_audio.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/task.h"

static const char *TAG = "pelican";
static QueueHandle_t pending;
static atomic_bool online;
static atomic_uint requested_volume = 70;

enum { WAKE, PREVIEW, STOP };
enum { RATE = 16000, BLOCKS = 14 }; // 70 ms, including a 5 ms attack

// Volume lives outside the one-slot queue. A volume wakeup can be dropped
// when another command is already pending, but never replace a pending stop.
static void post(unsigned command) {
    if (!atomic_load(&online)) return;
    if (command == WAKE) (void)xQueueSend(pending, &command, 0);
    else (void)xQueueOverwrite(pending, &command);
}

void speaker_preview(void) {
    if (atomic_load(&requested_volume)) post(PREVIEW);
}

void speaker_silence(void) { post(STOP); }

void speaker_set_volume(unsigned percent) {
    if (percent > 100) percent = 100;
    if (atomic_exchange(&requested_volume, percent) != percent)
        post(percent ? WAKE : STOP);
}

// One 800 Hz sine period. A short rise and squared decay keep the tone soft.
static void render_tone(int16_t *pcm, unsigned block) {
    static const int16_t sine[20] = {
        0, 1391, 2645, 3641, 4280, 4500, 4280, 3641, 2645, 1391,
        0, -1391, -2645, -3641, -4280, -4500, -4280, -3641, -2645, -1391
    };
    _Static_assert(BSP_AUDIO_FRAMES % 20 == 0, "whole cycles per block");
    for (int i = 0; i < BSP_AUDIO_FRAMES; ++i) {
        int left = (BLOCKS - block) * BSP_AUDIO_FRAMES - 1 - i;
        int gain = block ? 256 * left / ((BLOCKS - 1) * BSP_AUDIO_FRAMES)
                         : 256 * i / BSP_AUDIO_FRAMES;
        pcm[i] = sine[i % 20] * gain * gain / 65536;
    }
}

static void speaker_worker(void *arg) {
    (void)arg;
    unsigned block = BLOCKS;
    int16_t pcm[BSP_AUDIO_FRAMES];
    esp_err_t err = bsp_audio_init_speaker();
    unsigned applied = atomic_load(&requested_volume);
    if (err == ESP_OK) {
        bsp_audio_set_volume(applied);
        err = bsp_audio_set_format(RATE, 16, 1);
    }
    if (err == ESP_OK) {
        ESP_LOGI(TAG, "Speaker ready, %d Hz", RATE);
        atomic_store(&online, true);
        while (err == ESP_OK) {
            // A change during codec startup has no wakeup, so check before blocking.
            bool busy = block < BLOCKS || atomic_load(&requested_volume) != applied;
            unsigned command = 0;
            (void)xQueueReceive(pending, &command, busy ? 0 : portMAX_DELAY);
            unsigned volume = atomic_load(&requested_volume);
            if (volume != applied) {
                bsp_audio_set_volume(volume);
                applied = volume;
            }
            if (!volume) {
                block = BLOCKS;
                continue;
            }
            if (command == PREVIEW) block = 0;
            if (block == BLOCKS) continue;
            render_tone(pcm, block++);
            bool fading = command == STOP;
            if (fading) {
                for (int i = 0; i < BSP_AUDIO_FRAMES; ++i)
                    pcm[i] = pcm[i] * (BSP_AUDIO_FRAMES - 1 - i) / BSP_AUDIO_FRAMES;
                block = BLOCKS;
            }
            err = bsp_audio_write(pcm, sizeof(pcm));
        }
    }
    atomic_store(&online, false);
    ESP_LOGW(TAG, "Speaker off (%s)", esp_err_to_name(err));
    (void)bsp_audio_sleep();
    vTaskDelete(NULL);
}

void speaker_start(void) {
    if (pending) return;
    pending = xQueueCreate(1, sizeof(unsigned));
    if (pending && xTaskCreate(speaker_worker, "speaker", 5120, NULL,
                               tskIDLE_PRIORITY + 3, NULL) == pdPASS) return;
    if (pending) vQueueDelete(pending);
    pending = NULL;
    ESP_LOGW(TAG, "No memory for speaker");
}
