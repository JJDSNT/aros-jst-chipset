/* Fog. The lamp is behind us, and its beam finds a ship. */
#include "light.h"

#include <stdlib.h>
#include <string.h>

#define WATER 176
#define FACES 96

struct Point { float x, y, z; };
static struct Face { struct Point corner[4]; } faces[FACES];
static int count;
static float body[HEIGHT][WIDTH];           /* how much light a face gives back; 0 is no ship */

static void face(struct Point a, struct Point b, struct Point c, struct Point d)
{
    if (count < FACES)
        faces[count++] = (struct Face){{a, b, c, d}};
}

static void box(float x0, float x1, float y0, float y1, float z, float narrow)
{
    struct Point p[8];
    for (int i = 0; i < 8; i++) {
        float in = i & 2 ? narrow : 1, middle = (x0 + x1) / 2;
        p[i] = (struct Point){middle + ((i & 1 ? x1 : x0) - middle) * in, i & 2 ? y1 : y0, (i & 4 ? z : -z) * in};
    }
    face(p[0], p[1], p[3], p[2]);
    face(p[5], p[4], p[6], p[7]);
    face(p[4], p[0], p[2], p[6]);
    face(p[1], p[5], p[7], p[3]);
    face(p[2], p[3], p[7], p[6]);
}

void fog_prepare(void)
{
    /* Along the hull, stern first: place, half width, height of the deck, how far the foot is drawn in. */
    static const float ribs[8][4] = {{-50, 7, 13, 5}, {-44, 10, 12, 1}, {-25, 11, 9.5f, 0}, {0, 11, 8.5f, 0}, {20, 10.5f, 9.5f, 0},
        {36, 8, 12, 2}, {47, 4, 15, 5}, {56, 0.4f, 18, 12}};

    for (int i = 0; i < 7; i++) {
        const float *a = ribs[i], *b = ribs[i + 1];
        float ax = a[0] + (i == 0 ? a[3] : 0), bx = b[0] - (i > 3 ? b[3] : 0), cx = a[0] - (i > 3 ? a[3] : 0);
        if (i == 0)
            cx = ax;
        for (int side = -1; side <= 1; side += 2) {
            struct Point low = {cx, -3, side * a[1] * 0.72f}, low2 = {bx, -3, side * b[1] * 0.72f};
            struct Point high = {a[0], a[2], side * a[1]}, high2 = {b[0], b[2], side * b[1]};
            if (side > 0)
                face(low, low2, high2, high);
            else
                face(low2, low, high, high2);
        }
        face((struct Point){a[0], a[2] - 1, a[1]}, (struct Point){b[0], b[2] - 1, b[1]}, (struct Point){b[0], b[2] - 1, -b[1]},
            (struct Point){a[0], a[2] - 1, -a[1]});
    }
    face((struct Point){-45, -3, -5}, (struct Point){-45, -3, 5}, (struct Point){-50, 13, 7}, (struct Point){-50, 13, -7});
    box(-40, -12, 9, 19, 7.5f, 1);          /* cabins, bridge, funnel, masts */
    box(-27, -14, 19, 26, 6, 0.95f);
    box(-38, -30, 19, 33, 3, 0.85f);
    box(-20.6f, -19.4f, 26, 46, 0.6f, 0.6f);
    box(21, 22.6f, 8, 44, 0.8f, 0.5f);
    box(8, 16, 8, 11, 5, 1);
    box(27, 33, 9, 12, 4, 1);
}

static struct Point turned[FACES][4];
static float depths[FACES];

static int farther(const void *a, const void *b)
{
    float d = depths[*(const UBYTE *)b] - depths[*(const UBYTE *)a];
    return d > 0 ? 1 : d < 0 ? -1 : 0;
}

/* One face, of four corners on the screen, between its left and right edges. */
static void fill(const struct Point p[4], float shade)
{
    float low = fminf(fminf(p[0].y, p[1].y), fminf(p[2].y, p[3].y)), high = fmaxf(fmaxf(p[0].y, p[1].y), fmaxf(p[2].y, p[3].y));

    for (int y = (int)clamp(ceilf(low - 0.5f), 0, HEIGHT); y < HEIGHT && y < high; y++) {
        float left = 1e6f, right = -1e6f;
        for (int i = 0; i < 4; i++) {
            const struct Point *a = &p[i], *b = &p[(i + 1) & 3];
            if ((a->y <= y) == (b->y <= y))
                continue;
            float x = a->x + (b->x - a->x) * (y - a->y) / (b->y - a->y);
            left = fminf(left, x);
            right = fmaxf(right, x);
        }
        for (int x = (int)clamp(floorf(left + 0.5f), 0, WIDTH); x < WIDTH && x <= right; x++)
            body[y][x] = shade;
    }
}

static void ship(float time)
{
    static UBYTE order[FACES];
    float yaw = -0.95f + time * 0.047f, roll = 0.055f * sinf(time * 1.1f), pitch = 0.035f * sinf(time * 0.83f + 1);
    float cy = cosf(yaw), sy = sinf(yaw), away = 205 - time * 2.2f, along = 46 - time * 2.6f;

    memset(body, 0, sizeof(body));
    for (int i = 0; i < count; i++) {
        depths[i] = 0;
        order[i] = i;
        for (int k = 0; k < 4; k++) {
            struct Point p = faces[i].corner[k];
            float y = p.y + p.x * pitch + p.z * roll + 1.4f * sinf(time * 0.9f);
            turned[i][k] = (struct Point){p.x * cy - p.z * sy + along, y, p.x * sy + p.z * cy + away};
            depths[i] += turned[i][k].z;
        }
    }
    qsort(order, count, 1, farther);
    for (int n = 0; n < count; n++) {
        const struct Point *t = turned[order[n]];
        struct Point u = {t[1].x - t[0].x, t[1].y - t[0].y, t[1].z - t[0].z}, v = {t[3].x - t[0].x, t[3].y - t[0].y, t[3].z - t[0].z};
        struct Point normal = {u.y * v.z - u.z * v.y, u.z * v.x - u.x * v.z, u.x * v.y - u.y * v.x}, flat[4];
        float size = sqrtf(normal.x * normal.x + normal.y * normal.y + normal.z * normal.z) + 0.001f;
        float towards = fabsf(normal.z * 0.86f + normal.x * 0.3f - normal.y * 0.42f) / size;
        for (int k = 0; k < 4; k++)
            flat[k] = (struct Point){160 + t[k].x * 330 / t[k].z, WATER - t[k].y * 330 / t[k].z, 0};
        fill(flat, 0.16f + 0.84f * towards);
    }
}

void fog_light(float time)
{
    static float shaft[WIDTH + 96];
    float turn = time / BAR - floorf(time / BAR), at = -90 + 560 * turn, clear = smooth(0, 14, time);

    ship(time);
    for (int x = 0; x < WIDTH + 96; x++) {
        float d = (x - 48 - at) / 44;
        shaft[x] = expf(-d * d) + 0.35f * expf(-d * d * 0.12f);
    }
    memset(cover, 0, sizeof(cover));
    memset(level, 0, sizeof(level));
    for (int y = 0; y < WATER; y++) {
        float slant = (y - 128) * 0.3f, low = smooth(0, WATER, y);
        for (int x = 0; x < WIDTH; x++) {
            float near = cloud_at(x * 0.42f + time * 7, y * 0.8f + time * 0.6f), far = cloud_at(x * 0.23f - time * 2.4f + 90, y * 0.5f);
            float fog = (0.25f + 0.75f * near) * (0.4f + 0.6f * far) * (0.65f + 0.35f * low), beam = shaft[(int)(x + 48 - slant)];
            float light = beam * fog * 10.5f + fog * 1.1f;
            if (body[y][x] > 0)
                light = light * mix(0.62f, 0.3f, clear) + body[y][x] * beam * (9 + 5 * clear) + 0.15f;
            level[y][x] = light;
        }
    }
    /* The lamp in the ship's bridge has been seen before the ship. */
    float lx = 160 + (46 - time * 2.6f - 17 * cosf(-0.95f + time * 0.047f)) * 330 / (205 - time * 2.2f), ly = WATER - 41;
    for (int y = -12; y <= 12; y++)
        for (int x = -16; x <= 16; x++) {
            int px = (int)lx + x, py = (int)ly + y;
            if (px >= 0 && px < WIDTH)
                level[py][px] += fmaxf(0, 34.0f / (x * x + y * y + 3) - 0.1f);
        }
    sea(time, WATER, 0.8f);
}

void fog_shade(float time, int y, struct Shade *shade)
{
    float down = (float)y / HEIGHT;
    (void)time;
    shade->base = (struct Colour){0.2f, 0.6f + down * 0.6f, 1.5f + down};
    shade->middle = (struct Colour){3.8f, 6.3f, 7.4f};
    shade->light = (struct Colour){14.4f, 15, 12.4f};
    shade->dark = (struct Colour){0, 0, 0.6f};
    if (y >= WATER) {
        shade->base.b *= 0.75f;
        shade->middle = (struct Colour){2, 5, 6.2f};
        shade->light = (struct Colour){11, 13.5f, 11.6f};
    }
}
