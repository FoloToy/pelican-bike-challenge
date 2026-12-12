// Feed the panel bytes to a rawvideo consumer. No display or IDF required.
#include <stdio.h>
#include <stdlib.h>
#include "scene.h"

int main(int argc, char **argv)
{
    ride_t r;
    ride_init(&r);
    int frames = argc > 1 ? atoi(argv[1]) : 1;
    for (int i = 0; i < frames; ++i) {
        if (argc > 2) {
            if (i == 125 || i == 180) ride_press(&r, RIDE_UP);
            if (i == 290 || i == 345) ride_press(&r, RIDE_DOWN);
            if (i == 390 || i == 440) ride_press(&r, RIDE_OK);
        }
        scene_t frame;
        scene_prepare(&frame, &r, 82);
        for (int y = 0; y < SCENE_H; y += 16) {
            uint16_t buf[SCENE_W * 16];
            scene_draw(&frame, buf, y, 16);
            if (fwrite(buf, 1, sizeof buf, stdout) != sizeof buf) return 1;
        }
        ride_advance(&r, 20000);
    }
    return 0;
}
