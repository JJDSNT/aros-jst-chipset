/* A lighthouse, a sea and one light at a time. All that is computed here is light; the
 * chipset gives it colour. */
#include "farol.h"

#include <math.h>
#include <string.h>

#define LAMP_X 226.0f
#define LAMP_Y 71.0f
#define STARS  90

static const UBYTE bayer[4][4] = {{0, 8, 2, 10}, {12, 4, 14, 6}, {3, 11, 1, 9}, {15, 7, 13, 5}};
static UBYTE dark[HEIGHT][WIDTH];
static struct { short x, y; float bright, phase; } stars[STARS];

static float clamp(float x, float low, float high) { return x < low ? low : x > high ? high : x; }
static float mix(float a, float b, float t) { return a + (b - a) * t; }
static float smooth(float from, float to, float x)
{
    x = clamp((x - from) / (to - from), 0, 1);
    return x * x * (3 - 2 * x);
}
static float night(float time) { return smooth(3, 22, time); }

/* The rock and the tower. */
static BOOL is_dark(int x, int y)
{
    float side = fabsf(x - LAMP_X);
    float rock = HORIZON + 5 - 25 * expf(-side * side / 900) - 7 * expf(-(x - 262.0f) * (x - 262.0f) / 260)
        - 1.6f * sinf(x * 0.31f) - 1.1f * sinf(x * 0.83f + 1);

    if (y >= rock && x > 150)
        return y < HORIZON + 5 + 2.5f * sinf(x * 0.17f) + (x > 170 ? (x - 170) * 0.05f : 0);
    if (y >= 80 && y < rock)
        return side <= 5 + (y - 80) * 0.07f;
    if (y >= 77 && y < 80)
        return side <= 8;                                       /* the gallery */
    if (y >= 65 && y < 77)
        return side >= 4 && side <= 5;                          /* glass between two posts */
    return y >= 58 && y < 65 && side <= 1 + (y - 58) * 0.8f;    /* the roof */
}

void scene_prepare(void)
{
    ULONG random = 77;

    for (int y = 0; y < HEIGHT; y++)
        for (int x = 0; x < WIDTH; x++)
            dark[y][x] = is_dark(x, y);
    for (int i = 0; i < STARS; i++) {
        random = random * 1103515245u + 12345u;
        stars[i].x = (random >> 8) % WIDTH;
        random = random * 1103515245u + 12345u;
        stars[i].y = (random >> 8) % (HORIZON - 14);
        stars[i].bright = 2 + (random >> 24) % 9;
        stars[i].phase = (random >> 16) % 63 * 0.1f;
    }
}

/* Haze lit by two opposite beams that turn about the lamp: for every fourth pixel, points
 * along the line of sight, closer together near the lamp's distance. */
#define FIELD_W (WIDTH / 4 + 2)
#define FIELD_H (HORIZON / 2 + 2)
#define DEPTHS  15

static void beam_field(float time, float field[FIELD_H][FIELD_W])
{
    float angle = time * 0.75f, on = smooth(9, 13, time);
    float bx = cosf(angle), bz = sinf(angle);

    memset(field, 0, sizeof(float) * FIELD_H * FIELD_W);
    if (on <= 0)
        return;
    for (int j = 0; j < FIELD_H; j++) {
        float y = j * 2 - LAMP_Y;
        for (int i = 0; i < FIELD_W; i++) {
            float x = i * 4 - LAMP_X, sum = 0;
            for (int k = 0; k < DEPTHS; k++) {
                float s = (k - (DEPTHS - 1) * 0.5f) / (DEPTHS / 2), z = s * fabsf(s) * 240;
                float scale = 1 + z / 420;                      /* farther things look smaller */
                float px = x * scale, py = y * scale;
                float along = px * bx + z * bz, distance2 = px * px + py * py + z * z + 30;
                float across2 = distance2 - along * along, reach = fabsf(along) + 10;
                sum += (0.08f + fabsf(s)) / (1 + across2 * 150 / (reach * reach)) / (1 + reach * 0.006f);
            }
            field[j][i] = sum * on * 9;
        }
    }
}

void scene_light(float time, UBYTE pixels[HEIGHT][WIDTH])
{
    static float field[FIELD_H][FIELD_W], level[HORIZON][WIDTH];
    float dusk = 1 - night(time), sun_x = 92, sun_y = 118 + time * 3.2f;
    float facing = powf(fabsf(sinf(time * 0.75f)), 40) * smooth(9, 13, time);

    beam_field(time, field);
    for (int y = 0; y < HORIZON; y++) {
        const float *row = field[y / 2], *next = field[y / 2 + 1];
        float fy = (y & 1) * 0.5f, dy = y - sun_y, ly = y - LAMP_Y;
        for (int x = 0; x < WIDTH; x++) {
            int i = x / 4;
            float fx = (x & 3) * 0.25f;
            float light = mix(mix(row[i], row[i + 1], fx), mix(next[i], next[i + 1], fx), fy);
            if (dusk > 0) {
                float dx = x - sun_x, d2 = dx * dx + dy * dy;
                light += dusk * (d2 < 240 ? 13 : 1500 / (d2 + 130) + 220 / (dx * dx * 0.05f + dy * dy * 1.6f + 90));
            }
            float lx = x - LAMP_X, l2 = lx * lx + ly * ly;
            light += facing * 2600 / (l2 + 90);
            level[y][x] = light;
        }
    }
    for (int i = 0; i < STARS; i++) {
        float bright = stars[i].bright * (0.75f + 0.25f * sinf(time * 2.3f + stars[i].phase * 7));
        level[stars[i].y][stars[i].x] += bright * smooth(0.45f, 1, night(time));
    }
    for (int y = 0; y < HEIGHT; y++) {
        float depth = y - HORIZON + 1;
        for (int x = 0; x < WIDTH; x++) {
            if (dark[y][x]) {
                pixels[y][x] = DARK;
                continue;
            }
            float light;
            if (y < HORIZON) {
                light = level[y][x];
            } else {
                /* The sea gives back the sky from a place that the waves move. */
                float far = 60 / (depth + 4);
                float wave = sinf(x * 0.035f * far + depth * 0.9f - time * 1.7f) + sinf(x * 0.021f * far - depth * 0.63f + time * 1.3f)
                    + 0.7f * sinf(x * 0.09f * far + depth * 1.9f + time * 2.6f);
                int sx = (int)clamp(x + wave * (1 + depth * 0.09f), 0, WIDTH - 1);
                int sy = (int)clamp(HORIZON - 1 - depth * 0.85f + wave * (2 + depth * 0.12f), 0, HORIZON - 1);
                light = level[sy][sx] * (0.8f - depth * 0.003f) + (wave > 1.9f ? (wave - 1.9f) * 3 : 0);
                /* light that lies on the water under the lamp and the sun */
                float road = (x - LAMP_X) / (5 + depth * 0.35f);
                light += facing * 9 / (1 + road * road) * (wave > 0.2f);
            }
            int step = (int)(light + bayer[y & 3][x & 3] * (1 / 16.0f));
            pixels[y][x] = step < 0 ? 0 : step > LEVELS - 1 ? LEVELS - 1 : step;
        }
    }
}

struct Colour { float r, g, b; };
static struct Colour between(struct Colour a, struct Colour b, float t)
{
    return (struct Colour){mix(a.r, b.r, t), mix(a.g, b.g, t), mix(a.b, b.b, t)};
}

/* The sky from its top to the horizon, at sunset and at night. */
static struct Colour sky(float height, float t)
{
    static const struct Colour sunset[4] = {{1.2f, 1.2f, 4.6f}, {4.5f, 2, 6}, {11, 4, 4.6f}, {14.5f, 8.5f, 3}};
    static const struct Colour late[4] = {{0, 0, 1}, {0, 0.3f, 2}, {0.4f, 1, 3.2f}, {1.4f, 2, 4.4f}};
    float at = clamp(height, 0, 0.999f) * 3;
    int i = (int)at;
    return between(between(sunset[i], sunset[i + 1], at - i), between(late[i], late[i + 1], at - i), t);
}

void scene_colours(float time, UWORD colours[HEIGHT][16])
{
    float t = night(time), fade = smooth(0, 3, time);
    struct Colour sun = {15, 11, 4}, lamp = {15, 14, 9.5f}, light = between(sun, lamp, t);

    for (int y = 0; y < HEIGHT; y++) {
        struct Colour base;
        /* Lines between two colours, each part of the colour in a turn of its own, so that
         * they make no stripes. */
        static const float turn[4] = {0.125f, 0.625f, 0.375f, 0.875f};
        float red = turn[y & 3], green = turn[(y + 1) & 3], blue = turn[(y + 2) & 3];
        if (y < HORIZON) {
            base = sky((float)y / HORIZON, t);
        } else {
            float depth = (float)(y - HORIZON) / (HEIGHT - HORIZON);
            base = sky(1 - depth * 0.9f, t);
            base.r *= 0.55f - depth * 0.2f;
            base.g *= 0.62f - depth * 0.2f;
            base.b = base.b * (0.72f - depth * 0.2f) + 0.5f;
        }
        for (int i = 0; i < 16; i++) {
            struct Colour c = i == DARK ? (struct Colour){base.r * 0.08f, base.g * 0.08f, base.b * 0.16f} :
                between(base, light, powf(i / (float)(LEVELS - 1), 1.15f));
            int r = (int)(c.r * fade + red), g = (int)(c.g * fade + green), b = (int)(c.b * fade + blue);
            colours[y][i] = (r > 15 ? 15 : r) << 8 | (g > 15 ? 15 : g) << 4 | (b > 15 ? 15 : b);
        }
    }
}
