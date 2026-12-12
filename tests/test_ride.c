#include "ride.h"
#include <assert.h>

enum { FRAME_US = 20000 };

static void check_timing(void)
{
    ride_t ride;
    ride_init(&ride);
    assert(!ride.paused && ride.gear == RIDE_DEFAULT && ride.speed > 0);
    assert(ride.active_us == 0 && ride.travel == 0);

    // Fractional pixels must survive irregular frame times and long sessions.
    const int speed = ride.speed;
    uint64_t elapsed = 0;
    while (elapsed <= UINT32_MAX) {
        const uint32_t dt = (elapsed & 1) ? FRAME_US - 999 : FRAME_US + 999;
        elapsed += dt;
        ride_advance(&ride, dt);
        assert(ride.active_us == elapsed);
        assert(ride.travel == elapsed * speed);
    }
}

static void check_gears(void)
{
    ride_t ride;
    ride_init(&ride);
    for (int direction = 1; direction >= -1; direction -= 2) {
        const int limit = direction > 0 ? RIDE_GEARS : 1;
        const ride_key_t key = direction > 0 ? RIDE_UP : RIDE_DOWN;
        const int initial = ride.speed;
        for (int i = 0; i <= RIDE_GEARS; ++i) {
            const int previous = ride.gear;
            ride_press(&ride, key);
            assert(ride.gear == (previous == limit ? limit : previous + direction));
        }
        assert(ride.gear == limit && ride.speed == initial);

        // The first step should be partway to the new cruising speed.
        ride_advance(&ride, FRAME_US);
        const int first = ride.speed;
        for (int frame = 0; frame < 100; ++frame) {
            const ride_t before = ride;
            ride_advance(&ride, FRAME_US);
            assert(ride.travel > before.travel && ride.speed > 0);
            assert((ride.speed - before.speed) * direction >= 0);
        }
        assert((first - initial) * direction > 0);
        assert((ride.speed - first) * direction > 0);
    }
}

// A delayed frame can span both the acceleration and cruise phases.
static void check_frame_rate_independence(void)
{
    ride_t steps;
    ride_init(&steps);
    ride_t single = steps;
    const ride_key_t shifts[] = {RIDE_UP, RIDE_DOWN};
    for (unsigned i = 0; i < sizeof shifts / sizeof shifts[0]; ++i) {
        ride_press(&steps, shifts[i]);
        ride_press(&single, shifts[i]);
        const int slices = 30;
        const uint32_t dt = FRAME_US - 123;
        for (int j = 0; j < slices; ++j) ride_advance(&steps, dt);
        ride_advance(&single, slices * dt);
        assert(steps.speed == single.speed && steps.speed_fraction == single.speed_fraction);
        // Integrating one slice rounds down by less than a millionth of a pixel.
        assert(steps.travel <= single.travel);
        assert(single.travel - steps.travel <= (uint64_t)slices * (i + 1));
    }
}

static void check_pause(void)
{
    ride_t ride;
    ride_init(&ride);
    ride_advance(&ride, FRAME_US);
    const ride_t before = ride;
    ride_press(&ride, RIDE_OK);
    ride_press(&ride, RIDE_UP);
    assert(ride.paused && ride.gear == RIDE_DEFAULT + 1);
    ride_advance(&ride, UINT32_MAX);
    assert(ride.active_us == before.active_us && ride.travel == before.travel);
    assert(ride.speed == before.speed);
    ride_press(&ride, RIDE_DOWN);
    ride_press(&ride, RIDE_OK);
    assert(!ride.paused && ride.gear == RIDE_DEFAULT);
    ride_advance(&ride, FRAME_US);
    assert(ride.active_us == before.active_us + FRAME_US);
    assert(ride.travel == before.travel + (uint64_t)before.speed * FRAME_US);
}

int main(void)
{
    check_timing();
    check_gears();
    check_frame_rate_independence();
    check_pause();
    return 0;
}
