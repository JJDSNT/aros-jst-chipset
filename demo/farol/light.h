#ifndef FAROL_LIGHT_H
#define FAROL_LIGHT_H

#include "farol.h"

#include <math.h>

#define PI 3.14159265f

struct Colour { float r, g, b; };           /* 0 to 15 */
struct Shade { struct Colour base, middle, light, dark; };

/* The scene being made: light in each pixel, and whether something dark is before it. */
extern float level[HEIGHT][WIDTH];
extern UBYTE cover[HEIGHT][WIDTH];
extern float cloud[256][256];               /* 0 to 1, without seams */

static inline float clamp(float x, float low, float high) { return x < low ? low : x > high ? high : x; }
static inline float mix(float a, float b, float t) { return a + (b - a) * t; }
static inline float smooth(float from, float to, float x)
{
    x = clamp((x - from) / (to - from), 0, 1);
    return x * x * (3 - 2 * x);
}
static inline struct Colour between(struct Colour a, struct Colour b, float t)
{
    return (struct Colour){mix(a.r, b.r, t), mix(a.g, b.g, t), mix(a.b, b.b, t)};
}
static inline float cloud_at(float x, float y)
{
    int xi = (int)floorf(x), yi = (int)floorf(y);
    float fx = x - xi, fy = y - yi;
    return mix(mix(cloud[yi & 255][xi & 255], cloud[yi & 255][(xi + 1) & 255], fx),
        mix(cloud[(yi + 1) & 255][xi & 255], cloud[(yi + 1) & 255][(xi + 1) & 255], fx), fy);
}

void light_prepare(void);
float chance(void);                         /* 0 to 1, the same in every run */
int letter_dot(char letter, int x, int y);  /* capital letters, 5 by 7 */
/* The water from line down gives back what is above it. rough: 1 is a quiet sea. */
void sea(float time, int line, float rough);

struct Coast {
    float time, night, sun_y, lamp, angle, title, haze, stars, gulls, ship_x;
};
void coast_prepare(void);
void coast_light(const struct Coast *coast);
void coast_shade(const struct Coast *coast, int y, BOOL dawn, struct Shade *shade);
void signal_stars(float time, float bright);

void fog_prepare(void);
void fog_light(float time);
void fog_shade(float time, int y, struct Shade *shade);

void storm_light(float time);
void storm_shade(float time, int y, struct Shade *shade);
void storm_rain(float time, struct Picture *picture);

#endif
