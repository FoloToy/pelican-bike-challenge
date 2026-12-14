#pragma once
typedef struct queue *QueueHandle_t;
QueueHandle_t xQueueCreate(unsigned, unsigned);
void vQueueDelete(QueueHandle_t);
int xQueueSend(QueueHandle_t, const void *, unsigned);
int xQueueReset(QueueHandle_t);
int xQueueOverwrite(QueueHandle_t, const void *);
int xQueueReceive(QueueHandle_t, void *, unsigned);
