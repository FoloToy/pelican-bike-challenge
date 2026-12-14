// Drive the actual worker deterministically at its idle waits and PCM writes.
#include <assert.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "speaker.h"
#include "bsp_audio.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/task.h"

static struct queue { unsigned items[8], count, capacity; } queue;
static void (*worker)(void *);
static unsigned volume, stage, blocks, polls;
static bool slept, deleted;
static int peak, tail;

int xTaskCreate(void (*run)(void *), const char *name, unsigned stack,
                void *arg, unsigned priority, void *out) {
    (void)name; (void)stack; (void)arg; (void)priority; (void)out;
    assert(!worker);
    worker = run;
    return pdPASS;
}
void vTaskDelete(void *task) { assert(!task); deleted = true; }

QueueHandle_t xQueueCreate(unsigned capacity, unsigned bytes) {
    assert(capacity <= 8 && bytes == sizeof(unsigned));
    queue.capacity = capacity;
    return &queue;
}
void vQueueDelete(QueueHandle_t q) { (void)q; assert(0); }

int xQueueSend(QueueHandle_t q, const void *item, unsigned wait) {
    assert(wait == 0);
    if (q->count == q->capacity) return 0;
    q->items[q->count++] = *(const unsigned *)item;
    return 1;
}
int xQueueReset(QueueHandle_t q) { q->count = 0; return 1; }
int xQueueOverwrite(QueueHandle_t q, const void *item) {
    assert(q->capacity == 1);
    xQueueReset(q);
    return xQueueSend(q, item, 0);
}

int xQueueReceive(QueueHandle_t q, void *item, unsigned wait) {
    assert(++polls < 100); // No idle spinning or silent stream.
    if (!q->count && wait == portMAX_DELAY) {
        switch (++stage) {
        case 1:
            assert(volume == 40 && blocks == 0);
            speaker_set_volume(101);
            assert(volume == 40); // The UI never touches the codec.
            break;
        case 2:
            assert(volume == 100 && blocks == 0);
            speaker_preview();
            break;
        case 3:
            assert(blocks >= 12 && blocks <= 18 && peak > 1000 && peak < 6000);
            assert(tail == 0);
            blocks = 0;
            speaker_preview();
            break;
        case 4:
            assert(volume == 0 && blocks == 2);
            speaker_preview();
            assert(!q->count);
            blocks = 0;
            speaker_set_volume(35);
            speaker_preview();
            break;
        case 5:
            assert(volume == 35 && blocks == 3 && tail == 0);
            speaker_preview();
            break;
        default: assert(0);
        }
        assert(q->count);
    }
    if (!q->count) return 0;
    *(unsigned *)item = q->items[0];
    memmove(q->items, q->items + 1, --q->count * sizeof(unsigned));
    return 1;
}

esp_err_t bsp_audio_init_speaker(void) { return ESP_OK; }
void bsp_audio_set_volume(uint8_t value) { volume = value; }
esp_err_t bsp_audio_set_format(uint32_t hz, uint8_t bits, uint8_t ch) {
    assert(hz == 16000 && bits == 16 && ch == 1 && volume == 20);
    speaker_set_volume(40); // A change during startup must survive the first wait.
    return ESP_OK;
}
esp_err_t bsp_audio_sleep(void) { slept = true; return ESP_OK; }
esp_err_t bsp_audio_write(const void *data, size_t bytes) {
    const int16_t *pcm = data;
    assert(volume > 0 && bytes == BSP_AUDIO_FRAMES * sizeof(*pcm));
    for (int i = 0; i < BSP_AUDIO_FRAMES; ++i)
        if (abs(pcm[i]) > peak) peak = abs(pcm[i]);
    tail = pcm[BSP_AUDIO_FRAMES - 1];
    ++blocks;
    if (stage == 2 && blocks == 1) speaker_set_volume(60);
    if (stage == 2 && blocks == 2) assert(volume == 60);
    if (blocks == 2 && (stage == 3 || stage == 4)) {
        for (int i = 0; i < 12; ++i) speaker_preview();
        if (stage == 3) speaker_set_volume(0); // Mute a full queue mid-tone.
        else speaker_silence(); // One final 5 ms fade.
    }
    return stage == 5 ? ESP_FAIL : ESP_OK;
}

int main(void) {
    speaker_set_volume(20);
    speaker_start();
    speaker_start();
    assert(worker);
    worker(NULL);
    assert(stage == 5 && deleted && slept);
    speaker_preview();
    assert(!queue.count);
    puts("Speaker worker volume, preview, interruption and shutdown PASS");
}
