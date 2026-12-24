/* One night at sea, told by one light: what is seen when, and in which colours. */
#include "light.h"

#include <string.h>

static const UBYTE bayer[4][4] = {{0, 8, 2, 10}, {12, 4, 14, 6}, {3, 11, 1, 9}, {15, 7, 13, 5}};

void script_prepare(void)
{
    light_prepare();
    coast_prepare();
    fog_prepare();
}

/* Morse: the ship says a word, then the stars write it. */
float ship_lamp(float time)
{
    static const struct { float at; const char *code; } said[] = {
        {1 * BAR, ".- .-. --- ..."}, {3 * BAR, ".-. .. --. . .-.."}, {5 * BAR, "--... ...--"}};
    for (int i = 0; i < 3; i++) {
        float unit = (time - said[i].at) / 0.112f;
        if (unit < 0 || time > said[i].at + BAR)
            continue;
        for (const char *at = said[i].code; *at != 0; at++) {
            float length = *at == '.' ? 1 : *at == '-' ? 3 : 2;
            if (unit < length)
                return *at != ' ';
            unit -= length + (*at != ' ');
            if (unit < 0)
                return 0;
        }
    }
    return 0;
}

static float lamp_angle(float time) { return PI * time / BAR + PI / 2; }

/* In the last bar the beam that draws the picture comes to rest: a line, a point, nothing. */
static void beam_rests(float time, struct Picture *picture)
{
    float open = 1 - smooth(0, 0.55f, time), wide = 1 - smooth(0.6f, 1.5f, time), glow = 1 - smooth(1.6f, 3.4f, time);
    int half = (int)(open * open * 170);

    for (int y = 0; y < HEIGHT; y++) {
        int away = y > HORIZON ? y - HORIZON : HORIZON - y;
        if (away > half)
            memset(picture->colours[y], 0, sizeof(picture->colours[y]));
    }
    if (half > 1)
        return;
    memset(picture->pixels[HORIZON], 0, 2 * WIDTH);
    for (int row = 0; row < 2; row++) {
        for (int x = 0; x < WIDTH; x++)
            if (fabsf(x - 159.5f) <= 1 + wide * 159)
                picture->pixels[HORIZON + row][x] = 1;
        picture->colours[HORIZON + row][0] = 0;
        picture->colours[HORIZON + row][1] = 0x111 * (UWORD)(15 * glow + 0.4f);
    }
}

void script_picture(float time, struct Picture *picture)
{
    float bar = time / BAR, fade = smooth(0, 3, time), in, flash;
    struct Coast coast = {.time = time, .angle = lamp_angle(time), .haze = 1, .ship_x = -100};
    int scene = bar < FOG_AT ? 0 : bar < STORM_AT ? 1 : bar < SIGNAL_AT ? 2 : bar < DAWN_AT ? 3 : 4;

    picture->raining = FALSE;
    /* The beam in our eyes, before and after a new scene. */
    flash = 0;
    static const UBYTE cuts[4] = {FOG_AT, STORM_AT, SIGNAL_AT, DAWN_AT};
    for (int i = 0; i < 4; i++) {
        float from = time - cuts[i] * BAR;
        flash = fmaxf(flash, from < 0 ? expf(from * 7) : expf(from * -2.6f));
    }
    if (scene == 0) {
        coast.night = smooth(3, 22, time);
        coast.sun_y = 118 + time * 3.2f;
        coast.lamp = smooth(9, 13, time);
        coast.title = smooth(18, 21, time) * (1 - smooth(33, 36, time));
        coast_light(&coast);
    } else if (scene == 1) {
        in = time - FOG_AT * BAR;
        fog_light(in);
    } else if (scene == 2) {
        in = time - STORM_AT * BAR;
        storm_light(in);
        storm_rain(in, picture);
    } else if (scene == 3) {
        in = time - SIGNAL_AT * BAR;
        coast.night = 1;
        coast.sun_y = 400;
        coast.lamp = 1 - smooth(0, 3, in);          /* the lamp waits while the ship speaks */
        coast.stars = in + 0.001f;
        coast.lamp += smooth(7 * BAR, 8 * BAR, in);
        coast.ship_x = 48;
        coast_light(&coast);
    } else {
        in = time - DAWN_AT * BAR;
        coast.night = 1 - smooth(1, 24, in);
        coast.sun_y = 186 - in * 2.1f;
        coast.lamp = 1 - smooth(16, 21, in);
        coast.haze = 1 - smooth(9, 20, in);
        coast.gulls = in > 17 ? in - 17 : 0;
        coast.ship_x = 48 + in * 2.2f;
        coast_light(&coast);
    }
    for (int y = 0; y < HEIGHT; y++)
        for (int x = 0; x < WIDTH; x++) {
            int step = (int)(level[y][x] + bayer[y & 3][x & 3] * (1 / 16.0f));
            picture->pixels[y][x] = cover[y][x] ? DARK : step < 0 ? 0 : step > LEVELS - 1 ? LEVELS - 1 : step;
        }
    for (int y = 0; y < HEIGHT; y++) {
        /* Lines between two colours, each part of the colour in a turn of its own, so that
         * they make no stripes. */
        static const float turn[4] = {0.125f, 0.625f, 0.375f, 0.875f};
        static const struct Colour blind = {15, 15, 13};
        float red = turn[y & 3], green = turn[(y + 1) & 3], blue = turn[(y + 2) & 3];
        struct Shade shade;
        if (scene == 1)
            fog_shade(time, y, &shade);
        else if (scene == 2)
            storm_shade(time - STORM_AT * BAR, y, &shade);
        else
            coast_shade(&coast, y, scene == 4, &shade);
        for (int i = 0; i < 16; i++) {
            float part = i / (float)(LEVELS - 1);
            struct Colour c = i == DARK ? shade.dark : part < 0.5f ? between(shade.base, shade.middle, part * 2) :
                between(shade.middle, shade.light, part * 2 - 1);
            c = between(c, blind, flash);
            int r = (int)(c.r * fade + red), g = (int)(c.g * fade + green), b = (int)(c.b * fade + blue);
            picture->colours[y][i] = (r > 15 ? 15 : r) << 8 | (g > 15 ? 15 : g) << 4 | (b > 15 ? 15 : b);
        }
    }
    if (bar >= END_AT - 1)
        beam_rests(time - (END_AT - 1) * BAR, picture);
}
