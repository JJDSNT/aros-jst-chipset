/* What the scenes share: chance, clouds, letters and water. */
#include "light.h"

float level[HEIGHT][WIDTH];
UBYTE cover[HEIGHT][WIDTH];
float cloud[256][256];

float chance(void)
{
    static ULONG state = 77;
    state = state * 1103515245u + 12345u;
    return ((state >> 8) & 0xffff) / 65536.0f;
}

void light_prepare(void)
{
    static float grid[64][64];

    for (int cells = 4; cells <= 64; cells *= 2) {
        int size = 256 / cells;
        for (int y = 0; y < cells; y++)
            for (int x = 0; x < cells; x++)
                grid[y][x] = chance();
        for (int y = 0; y < 256; y++)
            for (int x = 0; x < 256; x++) {
                int gx = x / size, gy = y / size, nx = (gx + 1) % cells, ny = (gy + 1) % cells;
                float fx = smooth(0, 1, (float)(x % size) / size), fy = smooth(0, 1, (float)(y % size) / size);
                cloud[y][x] += mix(mix(grid[gy][gx], grid[gy][nx], fx), mix(grid[ny][gx], grid[ny][nx], fx), fy)
                    * 2 / cells;
            }
    }
    for (int y = 0; y < 256; y++)
        for (int x = 0; x < 256; x++)
            cloud[y][x] = smooth(0.28f, 0.72f, cloud[y][x]);
}

int letter_dot(char letter, int x, int y)
{
    static const struct { char letter; UBYTE rows[7]; } letters[] = {
        {'A', {14, 17, 17, 31, 17, 17, 17}}, {'B', {30, 17, 17, 30, 17, 17, 30}}, {'D', {30, 17, 17, 17, 17, 17, 30}},
        {'E', {31, 16, 16, 30, 16, 16, 31}}, {'F', {31, 16, 16, 30, 16, 16, 16}}, {'G', {14, 17, 16, 23, 17, 17, 14}},
        {'I', {14, 4, 4, 4, 4, 4, 14}}, {'L', {16, 16, 16, 16, 16, 16, 31}}, {'N', {17, 25, 25, 21, 19, 19, 17}},
        {'O', {14, 17, 17, 17, 17, 17, 14}}, {'P', {30, 17, 17, 30, 16, 16, 16}}, {'R', {30, 17, 17, 30, 20, 18, 17}},
        {'S', {15, 16, 16, 14, 1, 1, 30}}, {'T', {31, 4, 4, 4, 4, 4, 4}}, {'U', {17, 17, 17, 17, 17, 17, 14}},
    };
    if (x < 0 || x > 4 || y < 0 || y > 6)
        return 0;
    for (ULONG i = 0; i < sizeof(letters) / sizeof(letters[0]); i++)
        if (letters[i].letter == letter)
            return letters[i].rows[y] >> (4 - x) & 1;
    return 0;
}

void sea(float time, int line, float rough)
{
    for (int y = line; y < HEIGHT; y++) {
        float depth = y - line + 1, far = 60 / (depth + 4);
        for (int x = 0; x < WIDTH; x++) {
            if (cover[y][x])
                continue;
            float wave = sinf(x * 0.035f * far + depth * 0.9f - time * 1.7f) + sinf(x * 0.021f * far - depth * 0.63f + time * 1.3f)
                + 0.7f * sinf(x * 0.09f * far + depth * 1.9f + time * 2.6f);
            int sx = (int)clamp(x + wave * rough * (1 + depth * 0.09f), 0, WIDTH - 1);
            int sy = (int)clamp(line - 1 - depth * 0.85f + wave * rough * (2 + depth * 0.12f), 0, line - 1);
            level[y][x] += level[sy][sx] * (0.8f - depth * 0.003f) + (wave > 1.9f ? (wave - 1.9f) * 3 * rough : 0);
        }
    }
}
