/* The sound queue against a simulated emulation and sound card. */
#include "chipset_sound_queue.h"

#include <stdio.h>
#include <stdlib.h>

static int failures;

#define CHECK(expr) do { \
    if (!(expr)) { \
        printf("FAIL %s:%d: %s\n", __func__, __LINE__, #expr); \
        failures++; \
    } \
} while (0)

static struct SoundQueue queue;
static int16_t block[SOUND_BLOCK * 2];

struct Result {
    unsigned gaps, order_errors;
    uint32_t low, high;     /* rates in the last half */
    double unplayed;        /* average in the last half, frames */
};

/* `speed` is how fast the emulation runs, `card` how fast the sound card does,
 * 1 being right. Video frames arrive up to `jitter` seconds late. */
static struct Result simulate(double seconds, double speed, double card, double jitter)
{
    struct Result result = {.low = UINT32_MAX};
    double frame_time = 0, frame_due = 0, block_end = 0, produced = 0;
    unsigned out = 0, frame = 0, samples = 0;
    int16_t input[2 * 1024], next = 0, expected = 0;
    uint32_t rate = SOUND_RATE;
    int playing = 0, started = 0;

    srand(3);
    sound_queue_reset(&queue);
    while (frame_time < seconds) {
        if (out > 0 && block_end <= frame_time) {   /* a block was played */
            double now = block_end;
            sound_queue_block_played(&queue, (uint32_t)(int64_t)(now * 1e6));
            out--;
            block_end = now + SOUND_BLOCK / (SOUND_RATE * card);
            if (out == 0) {
                playing = 0;
                result.gaps++;
            }
        } else {                                    /* a video frame is ready */
            unsigned count;
            produced += rate / 50.0;
            count = (unsigned)produced;
            produced -= count;
            for (unsigned i = 0; i < count; i++) {
                input[i * 2] = next;
                input[i * 2 + 1] = (int16_t)~next;
                next++;
            }
            sound_queue_write(&queue, input, count);
            if (playing)
                rate = sound_queue_steer(&queue, (uint32_t)(int64_t)(frame_time * 1e6));
            if (frame_time > seconds / 2) {
                if (rate < result.low) result.low = rate;
                if (rate > result.high) result.high = rate;
                result.unplayed += queue.written - queue.played -
                    (SOUND_BLOCK - (block_end - frame_time) * SOUND_RATE * card);
                samples++;
            }
            if (out == 0 && !playing && sound_queue_waiting(&queue) >= SOUND_TARGET)
                sound_queue_block_started(&queue, (uint32_t)(int64_t)(frame_time * 1e6));
            frame_due = ++frame / (50.0 * speed);
            if (out == 0)
                block_end = frame_time + SOUND_BLOCK / (SOUND_RATE * card);
            frame_time = frame_due + jitter * rand() / RAND_MAX;
        }
        if (!playing && sound_queue_waiting(&queue) >= SOUND_TARGET)
            playing = started = 1;
        while (playing && out < 2 && sound_queue_take(&queue, block)) {
            out++;
            for (unsigned i = 0; i < SOUND_BLOCK; i++, expected++)
                if (block[i * 2] != expected || block[i * 2 + 1] != (int16_t)~expected)
                    result.order_errors++;
        }
    }
    CHECK(started);
    result.unplayed /= samples;
    return result;
}

static void test_in_step(void)
{
    static const struct { double speed, card, jitter; } cases[] = {
        {1, 1, 0}, {1, 1, 0.020}, {1, 1.0005, 0.020}, {1, 0.9995, 0.020},
        {0.988, 1, 0.020}, {0.998, 1.002, 0.020}, {1.01, 1, 0.020}
    };
    for (unsigned i = 0; i < sizeof(cases) / sizeof(cases[0]); i++) {
        struct Result r = simulate(120, cases[i].speed, cases[i].card, cases[i].jitter);
        double right = SOUND_RATE * cases[i].card / cases[i].speed;

        printf("speed %.4f card %.4f jitter %2.0f ms: gaps %u, rate %u..%u for %.0f, %.0f ms unplayed\n",
            cases[i].speed, cases[i].card, cases[i].jitter * 1000, r.gaps, r.low, r.high, right,
            r.unplayed * 1000 / SOUND_RATE);
        CHECK(r.gaps == 0 && r.order_errors == 0 && queue.dropped == 0 && queue.skipped == 0);
        /* Under a tenth of a semitone from the right pitch, and never wandering. */
        CHECK(r.low > right * 0.995 && r.high < right * 1.005);
        CHECK(r.unplayed > SOUND_TARGET - 300 && r.unplayed < SOUND_TARGET + 300);
    }
}

/* Far too slow for sound: gaps, but in order and within the limits. */
static void test_too_slow(void)
{
    struct Result r = simulate(60, 0.8, 1, 0);
    CHECK(r.gaps > 10 && r.order_errors == 0);
    CHECK(queue.highest <= SOUND_RATE * 41 / 40 && queue.lowest >= SOUND_RATE * 39 / 40);
}

/* The card stands still: the writer goes on, and old sound is not played late. */
static void test_card_stands_still(void)
{
    static int16_t input[2 * 882];
    unsigned i;

    sound_queue_reset(&queue);
    for (i = 0; i < 500; i++) {
        for (unsigned k = 0; k < 882; k++)
            input[k * 2] = input[k * 2 + 1] = (int16_t)i;
        sound_queue_write(&queue, input, 882);
        CHECK(sound_queue_steer(&queue, i * 20000u) >= SOUND_RATE * 39 / 40);
    }
    CHECK(sound_queue_waiting(&queue) == SOUND_QUEUE);
    CHECK(queue.dropped == 500 * 882 - SOUND_QUEUE);
    CHECK(sound_queue_take(&queue, block));
    CHECK(queue.skipped > 0 && sound_queue_waiting(&queue) == SOUND_TARGET - 2 * SOUND_BLOCK);
    CHECK(queue.written - queue.played == SOUND_TARGET - SOUND_BLOCK);
    unsigned skipped = queue.skipped;
    CHECK(sound_queue_take(&queue, block) && !sound_queue_take(&queue, block));
    CHECK(queue.skipped == skipped);
    /* And it learned nothing about the card's speed from this. */
    CHECK(queue.drift > -60000 && queue.drift < 60000);
}

int main(void)
{
    test_in_step();
    test_too_slow();
    test_card_stands_still();
    if (failures == 0)
        printf("PASS sound queue\n");
    return failures != 0;
}
