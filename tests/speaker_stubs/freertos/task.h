#pragma once
int xTaskCreate(void (*run)(void *), const char *, unsigned, void *, unsigned, void *);
void vTaskDelete(void *);
