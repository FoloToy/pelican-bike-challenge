#include "ride.h"

// Raise or lower velocity by 1 px/s every 2500 us (400 px/s²).
enum { STEP_US = 2500 };
static const int speeds[RIDE_GEARS] = {120, 180, 240, 305, 380};

void ride_init(ride_t *r)
{
    *r = (ride_t){ .speed = speeds[RIDE_DEFAULT - 1], .gear = RIDE_DEFAULT };
}

void ride_press(ride_t *r, ride_key_t key)
{
    switch (key) {
    case RIDE_UP:   if (r->gear < RIDE_GEARS) ++r->gear; break;
    case RIDE_DOWN: if (r->gear > 1) --r->gear; break;
    case RIDE_OK:   r->paused = !r->paused; break;
    }
}

void ride_advance(ride_t *r, uint32_t elapsed_us)
{
    if (r->paused) return;
    r->active_us += elapsed_us;
    const int target = speeds[r->gear - 1];
    int v = r->speed * STEP_US + r->speed_fraction;
    int delta = target * STEP_US - v;
    if (delta) {
        // Integrate the ramp and any remaining constant-speed time separately.
        // Even a late frame therefore lands both wheels at the right distance.
        uint32_t ramp = delta > 0 ? delta : -delta;
        if (ramp > elapsed_us) ramp = elapsed_us;
        int end = v + (delta > 0 ? (int)ramp : -(int)ramp);
        r->travel += (uint64_t)(v + end) * ramp / (2 * STEP_US);
        r->speed = end / STEP_US;
        r->speed_fraction = end % STEP_US;
        elapsed_us -= ramp;
    }
    r->travel += (uint64_t)target * elapsed_us;
}
