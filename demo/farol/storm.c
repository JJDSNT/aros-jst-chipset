/* On board, in the storm. The lamp comes and goes behind the waves. */
#include "light.h"

#include <stdlib.h>
#include <string.h>

#define TOP_LINE 112                    /* the horizon when the ship lies still */
#define COLUMNS  160
#define STEPS    96
#define TOWER_X  222

static const float strikes[] = {1.5f, 3, 3.5f, 4.25f, 5.5f, 6, 6.75f, 7.5f};     /* bars */

float lightning_last(float time)
{
    float last = 1000;
    for (ULONG i = 0; i < sizeof(strikes) / sizeof(strikes[0]); i++)
        if (time >= strikes[i] * BAR)
            last = time - strikes[i] * BAR;
    return last;
}

float lightning(float time)
{
    float since = lightning_last(time);
    if (since > 2)
        return 0;
    return clamp(expf(-since * 7) + 0.75f * expf(-(since - 0.17f) * (since - 0.17f) * 900) + 0.25f * expf(-since * 2.2f), 0, 1);
}

static float waves(float x, float z, float time)
{
    float a = sinf(z * 0.085f + x * 0.021f + time * 1.55f), b = sinf(z * 0.052f - x * 0.043f + time * 1.1f);
    float c = sinf(x * 0.13f + z * 0.11f + time * 2.1f), d = sinf(x * 0.21f - z * 0.24f + time * 2.9f);
    a = 1 - fabsf(a) * 1.25f;                               /* crests are sharper than troughs */
    return a * 9.5f + b * 7.5f + c * 1.9f + d * 0.8f;
}

static float roll_at(float time) { return 0.10f * sinf(time * 0.62f) + 0.035f * sinf(time * 1.37f); }
static float line_at(float time) { return TOP_LINE + 13 * sinf(time * 0.78f) + 4 * sinf(time * 1.9f); }

static void bolt(float time)
{
    int number = 0;
    float since = lightning_last(time), x;

    if (since > 0.34f)
        return;
    while (number < 8 && time >= strikes[number] * BAR)
        number++;
    x = 40 + number * 97 % 230;
    for (int y = 0; y < 128; y++) {
        x += (cloud[(y * 7) & 255][(number * 53 + y * 3) & 255] - 0.5f) * 7 + (y % 13 == number ? 5 : 0);
        for (int k = -9; k <= 9; k++) {
            int at = (int)x + k;
            if (at >= 0 && at < WIDTH)
                level[y][at] += (since < 0.08f || since > 0.13f ? 26.0f : 6.0f) / (1 + k * k * 1.6f);
        }
    }
}

void storm_light(float time)
{
    float flash = lightning(time), roll = roll_at(time), line = line_at(time), height = 17 + 5 * sinf(time * 0.78f + 0.4f);
    float angle = PI * time / BAR + PI / 2, bx = cosf(angle), facing = powf(fabsf(sinf(angle)), 30);
    float tower_y = line + (TOWER_X - 160) * roll - 21, wild = smooth(0, 14, time);

    memset(cover, 0, sizeof(cover));
    for (int y = 0; y < HEIGHT; y++) {
        for (int x = 0; x < WIDTH; x++) {
            float turned = y - (x - 160) * roll, up = clamp((line - turned) / TOP_LINE, 0, 1.3f);
            if (up <= 0) {
                level[y][x] = 0;
                continue;
            }
            float persp = 26 / (up + 0.32f);
            float heavy = cloud_at((x - 160) * persp * 0.022f + time * 9 + 100, persp * 2.4f + time * 5);
            float light = (1 - heavy) * 2.6f * (0.35f + up) + flash * (2 + heavy * heavy * 11);
            float dx = x - TOWER_X, dy = y - tower_y, spread = 1.5f + fabsf(dx) * 0.10f;
            float side = dx * bx > 0 ? 1 : 0.8f;
            light += side * fabsf(bx) * 6.5f * expf(-dy * dy / (spread * spread)) / (1 + fabsf(dx) * 0.012f);
            light += (0.25f + facing) * 380 / (dx * dx + dy * dy + 26);
            level[y][x] = light;
        }
    }
    for (int y = 0; y < 24; y++)
        for (int x = -2; x <= 2; x++) {
            int py = (int)tower_y + y - 1;
            if (abs(x) <= 1 + y / 12 && !(y < 3 && x == 0) && py >= 0 && py < HEIGHT)
                cover[py][TOWER_X + x] = 1;
        }
    bolt(time);
    /* The sea from near to far: each step may rise above what is before it. */
    for (int column = 0; column < COLUMNS; column++) {
        int top = HEIGHT;
        float z = 6, last = 0, tilt = (column * 2 - 160) * roll;
        for (int step = 0; step < STEPS && top > 0; step++, z *= 1.041f) {
            float x = (column - 80) * z * 0.0125f, h = waves(x, z + time * 13, time) * (0.55f + 0.6f * wild) * smooth(0, 34, z);
            int y = (int)(line + tilt + (height - h) * 108 / z);
            if (step > 0 && y < top) {
                float slope = (h - last) / (z * 0.041f), far = z / 290;
                float crest = clamp((h - 8.5f) * 0.4f, 0, 1) * (0.4f + cloud_at(x * 6, z * 5 + time * 40));
                float gleam = expf(-powf((column * 2 - TOWER_X) / (10 + 50 / (1 + far * 6)), 2)) * (0.3f + facing * 2.2f) * (slope < -0.12f);
                float froth = cloud_at(x * 9 + 40, (z + time * 13) * 3.1f);
                float light = 1.7f + slope * -3.2f + crest * 7 + froth * froth * (1.8f + wild * 1.6f) + gleam * 5 + flash * (3 + crest * 6 - slope * 4) + far * 0.9f;
                if (y < 0)
                    y = 0;
                for (int line_y = top - 1; line_y >= y; line_y--) {
                    float deep = (line_y - y) * 0.05f;
                    level[line_y][column * 2] = level[line_y][column * 2 + 1] = clamp(light - (deep > 1.6f ? 1.6f : deep), 0, 14);
                    cover[line_y][column * 2] = cover[line_y][column * 2 + 1] = 0;
                }
                top = y;
            }
            last = h;
        }
    }
}

void storm_shade(float time, int y, struct Shade *shade)
{
    float flash = lightning(time), down = clamp(y / 150.0f, 0, 1);
    struct Colour lit = {5.5f, 5, 8.5f};

    shade->base = between((struct Colour){0.4f, 0.5f, 1.2f}, (struct Colour){0.2f, 1.2f, 1.8f}, down);
    shade->base = between(shade->base, lit, flash * 0.5f);
    shade->middle = between((struct Colour){3, 4.4f, 5}, (struct Colour){9, 8.6f, 12.5f}, flash);
    shade->light = between((struct Colour){15, 14, 10}, (struct Colour){15, 15, 15}, flash);
    shade->dark = (struct Colour){0, 0, 0.3f};
}

/* Eight sprites, somewhere else in each picture, full of falling water. */
void storm_rain(float time, struct Picture *picture)
{
    float much = smooth(2, 9, time) * (1 - smooth(7.2f * BAR, 8 * BAR, time));
    ULONG seed = (ULONG)(time * 50) * 2654435761u + 9;

    picture->raining = much > 0;
    picture->rain_colour = lightning(time) > 0.3f ? 0xeef : 0x688;
    if (!picture->raining)
        return;
    memset(picture->rain, 0, sizeof(picture->rain));
    for (int i = 0; i < 8; i++) {
        seed = seed * 1103515245u + 12345u;
        picture->rain_x[i] = i * 40 + (seed >> 16) % 28;
        for (int drop = 0; drop < (int)(much * 9); drop++) {
            seed = seed * 1103515245u + 12345u;
            int y = (seed >> 9) % HEIGHT, x = (seed >> 24) % 11, length = 9 + (seed >> 20) % 11;
            for (int k = 0; k < length && y + k < HEIGHT; k++)
                picture->rain[i][y + k] |= 0x8000 >> (x + 4 - k / 4);
        }
    }
}
