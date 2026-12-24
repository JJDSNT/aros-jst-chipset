/* The lighthouse seen from the shore: at dusk, on the night of the signal and at dawn. */
#include "light.h"

#include <string.h>

#define LAMP_X 226.0f
#define LAMP_Y 71.0f
#define STARS  330
#define SHIP_LAMP_X 60
#define SHIP_LAMP_Y (HORIZON - 9)

static UBYTE land[HEIGHT][WIDTH];
static struct Star { float x, y, bright, phase; } stars[STARS];
#define ORION 9

/* The rock and the tower. */
static BOOL is_land(int x, int y)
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

void coast_prepare(void)
{
    /* Orion, with Rigel last: Betelgeuse, Bellatrix, the belt, the sword, Saiph. */
    static const struct Star orion[ORION] = {{88, 34, 9, 1}, {128, 40, 8, 2}, {103, 70, 7, 3}, {109, 67, 7, 4}, {115, 64, 7, 5},
        {107, 80, 4, 6}, {106, 87, 4, 0}, {94, 104, 7, 2}, {133, 98, 14, 1}};

    for (int y = 0; y < HEIGHT; y++)
        for (int x = 0; x < WIDTH; x++)
            land[y][x] = is_land(x, y);
    for (int i = 0; i < STARS; i++) {
        stars[i].x = chance() * WIDTH;
        stars[i].y = chance() * (HORIZON - 14);
        stars[i].bright = i < 100 ? 2 + chance() * 8 : 0.6f + chance() * 2;
        stars[i].phase = chance() * 44;
    }
    memcpy(stars, orion, sizeof(orion));
}

/* Haze lit by two opposite beams that turn about the lamp: for every fourth pixel, points
 * along the line of sight, closer together near the lamp's distance. */
#define FIELD_W (WIDTH / 4 + 2)
#define FIELD_H (HORIZON / 2 + 2)
#define DEPTHS  15
static float field[FIELD_H][FIELD_W];

static void beam_field(float angle, float on)
{
    float bx = cosf(angle), bz = sinf(angle);

    memset(field, 0, sizeof(field));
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

/* Letters in the haze: only the beam shows them. */
static float title_dot(int x, int y)
{
    static const char title[] = "FAROL";
    int column = (x - 18) / 6, row = (y - 34) / 6;
    if (x < 18 || y < 34 || column >= 30 || row >= 7)
        return 0;
    return letter_dot(title[column / 6], column % 6, row);
}

static void dark_shape(int x, int y)
{
    if (x >= 0 && x < WIDTH && y >= 0 && y < HEIGHT)
        cover[y][x] = 1;
}

/* The ship of the second scene, far away. */
static void far_ship(int at)
{
    static const UWORD rows[12] = {0x0100, 0x0100, 0x0104, 0x0104, 0x0144, 0x01c4, 0x03c4, 0x03e4, 0x8ff5, 0xffff, 0x7ffe, 0x3ffc};
    for (int y = 0; y < 12; y++)
        for (int x = 0; x < 16; x++)
            if (rows[y] >> (15 - x) & 1)
                dark_shape(at + x, HORIZON - 11 + y);
}

static void gulls(float time)
{
    for (int i = 0; i < 5; i++) {
        float x = 330 - time * (11 + i) - i * 23, y = 66 + i * 9 % 25 + 6 * sinf(time * 0.7f + i);
        float wing = sinf(time * 7 + i * 2) * 2.2f;
        for (int k = -5; k <= 5; k++)
            dark_shape((int)x + k, (int)(y - wing * (1 - fabsf(fabsf((float)k) - 3) / 3) + (k == 0)));
    }
}

void coast_light(const struct Coast *coast)
{
    float time = coast->time, dusk = 1 - coast->night;
    float facing = powf(fabsf(sinf(coast->angle)), 40) * coast->lamp;

    memcpy(cover, land, sizeof(cover));
    if (coast->ship_x > -20)
        far_ship((int)coast->ship_x);
    if (coast->gulls > 0)
        gulls(coast->gulls);
    beam_field(coast->angle, coast->lamp * coast->haze);
    for (int y = 0; y < HORIZON; y++) {
        const float *row = field[y / 2], *next = field[y / 2 + 1];
        float fy = (y & 1) * 0.5f, dy = y - coast->sun_y, ly = y - LAMP_Y;
        for (int x = 0; x < WIDTH; x++) {
            int i = x / 4;
            float fx = (x & 3) * 0.25f;
            float light = mix(mix(row[i], row[i + 1], fx), mix(next[i], next[i + 1], fx), fy);
            if (coast->title > 0)
                light += title_dot(x, y) * coast->title * fminf(light * 2.4f, 9);
            if (dusk > 0.01f) {
                float dx = x - 92, d2 = dx * dx + dy * dy;
                float streak = cloud_at(x * 0.35f + time * 0.9f, y * 2.3f);
                light += dusk * (d2 < 240 ? 13 : 1500 / (d2 + 130) + 220 / (dx * dx * 0.05f + dy * dy * 1.6f + 90)
                    + streak * streak * (1.2f + 900 / (dx * dx * 0.3f + dy * dy + 300)));
            }
            float lx = x - LAMP_X, l2 = lx * lx + ly * ly;
            light += facing * 2600 / (l2 + 90) + coast->lamp * 60 / (l2 * 2 + 12);
            level[y][x] = light;
        }
    }
    if (coast->stars > 0)
        signal_stars(coast->stars, 1);
    else
        signal_stars(-time, smooth(0.45f, 1, coast->night));
    memset(level[HORIZON], 0, sizeof(level[0]) * (HEIGHT - HORIZON));
    /* light that lies on the water under the lamp */
    for (int y = HORIZON; facing > 0.01f && y < HEIGHT; y++) {
        float depth = y - HORIZON + 1;
        for (int x = 0; x < WIDTH; x++) {
            float road = (x - LAMP_X) / (5 + depth * 0.35f);
            float glint = sinf(x * 2.1f / (1 + depth * 0.07f) + depth * 0.9f - time * 1.7f) + sinf(depth * 1.9f + time * 2.6f);
            level[y][x] = facing * 9 / (1 + road * road) * (glint > 0.1f);
        }
    }
    sea(time, HORIZON, 1);
}

/* Words that the stars form, each until the next begins. */
#define WORDS 6
static const struct { float at; const char *text; int left, top, pitch; } words[WORDS] = {
    {0, "", 0, 0, 1}, {2 * BAR, "AROS", 22, 34, 7}, {4 * BAR, "RIGEL", 16, 34, 6},
    {5.5f * BAR, "AGNUS\nDENISE\nPAULA", 40, 16, 4}, {6.9f * BAR, "BOA\nNOITE", 42, 24, 5}, {7.7f * BAR, "", 0, 0, 1}
};

static struct Star *word_places(int word)
{
    static struct Star places[WORDS][STARS];
    static BOOL made;

    for (int w = 0; !made && w < WORDS; w++) {
        int star = ORION, x = words[w].left, y = words[w].top;
        memcpy(places[w], stars, sizeof(stars));
        for (const char *at = words[w].text; *at != 0; at++) {
            if (*at == '\n') {
                x = words[w].left;
                y += words[w].pitch * 10;
                continue;
            }
            for (int dot = 0; dot < 35; dot++)
                if (letter_dot(*at, dot % 5, dot / 5) && star < STARS)
                    places[w][star++] = (struct Star){x + dot % 5 * words[w].pitch, y + dot / 5 * words[w].pitch, 12, 0};
            x += words[w].pitch * 6;
        }
    }
    made = TRUE;
    return places[word];
}

/* time within the signal, or negative for stars that stay where they are. */
void signal_stars(float time, float bright)
{
    int word = 0;

    while (word < WORDS - 1 && time >= words[word + 1].at)
        word++;
    const struct Star *to = word_places(word), *from = word_places(word > 0 ? word - 1 : 0);
    for (int i = 0; i < STARS; i++) {
        float delay = (i * 37 % 64) / 64.0f, t = word == 0 ? 1 : smooth(delay, delay + 1.6f, time - words[word].at);
        float bend = sinf(t * PI) * (i & 1 ? 9 : -9);
        int x = (int)(mix(from[i].x, to[i].x, t) + bend + 0.5f), y = (int)(mix(from[i].y, to[i].y, t) + bend * 0.6f + 0.5f);
        float light = mix(from[i].bright, to[i].bright, t);
        light *= bright * (0.8f + 0.2f * sinf(fabsf(time) * 2.3f + stars[i].phase));
        if (x < 1 || x >= WIDTH - 1 || y < 1 || y >= HORIZON - 1)
            continue;
        level[y][x] += light;
        if (light > 6) {
            level[y][x + 1] += light * 0.45f;
            level[y + 1][x] += light * 0.45f;
        }
        if (word > 0 && i >= ORION && light > 8.5f) {   /* part of a letter */
            level[y][x + 1] += light * 0.5f;
            level[y + 1][x] += light * 0.5f;
            level[y + 1][x + 1] += light * 0.7f;
        }
        if (light > 10.5f && i == ORION - 1)            /* Rigel */
            level[y - 1][x] += 4, level[y][x - 1] += 4;
    }
    if (time > 0 && ship_lamp(time) > 0) {
        for (int y = -14; y <= 7; y++)
            for (int x = -24; x <= 24; x++)
                level[SHIP_LAMP_Y + y][SHIP_LAMP_X + x] += fmaxf(0, 60 / (x * x + y * y * 1.5f + 4.0f) - 0.12f);
    }
}

/* The sky from its top to the horizon. */
static struct Colour sky(float height, float night, BOOL dawn)
{
    static const struct Colour day[2][4] = {
        {{1.2f, 1.2f, 4.6f}, {4.5f, 2, 6}, {11, 4, 4.6f}, {14.5f, 8.5f, 3}},
        {{3, 6, 11}, {6.5f, 8.5f, 12}, {13, 9.5f, 10.5f}, {15, 12, 8}}};
    static const struct Colour late[4] = {{0, 0, 1}, {0, 0.3f, 2}, {0.4f, 1, 3.2f}, {1.4f, 2, 4.4f}};
    float at = clamp(height, 0, 0.999f) * 3;
    int i = (int)at;
    return between(between(day[dawn][i], day[dawn][i + 1], at - i), between(late[i], late[i + 1], at - i), night);
}

void coast_shade(const struct Coast *coast, int y, BOOL dawn, struct Shade *shade)
{
    static const struct Colour sun[2] = {{15, 11, 4}, {15, 14, 10}}, lamp = {15, 14, 9.5f};
    struct Colour base;

    if (y < HORIZON) {
        base = sky((float)y / HORIZON, coast->night, dawn);
    } else {
        float depth = (float)(y - HORIZON) / (HEIGHT - HORIZON);
        base = sky(1 - depth * 0.9f, coast->night, dawn);
        base.r *= 0.55f - depth * 0.2f;
        base.g *= 0.62f - depth * 0.2f;
        base.b = base.b * (0.72f - depth * 0.2f) + 0.5f;
    }
    shade->base = base;
    shade->light = between(sun[dawn], lamp, coast->night);
    shade->middle = between(base, shade->light, 0.46f);
    shade->dark = (struct Colour){base.r * 0.08f, base.g * 0.08f, base.b * 0.16f};
}
