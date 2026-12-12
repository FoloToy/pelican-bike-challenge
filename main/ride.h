#pragma once

#include <stdbool.h>
#include <stdint.h>

typedef enum { RIDE_UP, RIDE_DOWN, RIDE_OK } ride_key_t;
enum { RIDE_GEARS = 5, RIDE_DEFAULT = 3 };

typedef struct {
    uint64_t travel;    // Millionths of a screen pixel along the road.
    uint64_t active_us;
    int speed;          // Pixels per second.
    int speed_fraction; // In 1/2500 px/s.
    int gear;           // 1 ... RIDE_GEARS, retained through pause.
    bool paused;
} ride_t;

void ride_init(ride_t *ride);
void ride_press(ride_t *ride, ride_key_t key);
void ride_advance(ride_t *ride, uint32_t elapsed_us);
