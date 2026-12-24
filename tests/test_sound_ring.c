/* The experimental sound ring against a mixer that works in passes. */
#include "chipset_sound_ring.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define PASS 882u
static int failures;
#define CHECK(expr) do { if (!(expr)) { printf("FAIL %s:%d: %s\n", __func__, __LINE__, #expr); failures++; } } while (0)

static struct SoundRing ring;
static int16_t next;

static void write_frames(uint32_t count)
{
    static int16_t input[SOUND_QUEUE * 2];
    for (uint32_t i = 0; i < count; i++) {
        next = next == INT16_MAX ? 1 : next + 1;     /* 0 is silence */
        input[i * 2] = next;
        input[i * 2 + 1] = (int16_t)-next;
    }
    sound_ring_write(&ring, input, count);
}

/* Takes passes; returns samples of silence, and checks that the rest is in order. */
static uint32_t passes(unsigned number, int16_t *last)
{
    static int16_t out[PASS * 2];
    uint32_t silent = 0;
    while (number-- > 0) {
        sound_ring_take(&ring, out, PASS);
        for (uint32_t i = 0; i < PASS; i++) {
            CHECK(out[i * 2] == -out[i * 2 + 1]);
            if (out[i * 2] == 0) {
                silent++;
            } else {
                CHECK(*last == 0 || out[i * 2] > *last || out[i * 2] < 1000);
                *last = out[i * 2];
            }
        }
    }
    return silent;
}

static void start(void)
{
    sound_ring_reset(&ring);
    next = 0;
    for (int i = 0; i < 5; i++)
        write_frames(PASS);
}

static void test_bursts(void)
{
    int16_t last = 0;
    start();
    for (int i = 0; i < 1000; i++) {            /* four passes in a row, then none */
        if (i % 4 == 0)
            CHECK(passes(4, &last) == 0);
        write_frames(PASS);
    }
    CHECK(ring.gaps == 0 && ring.dropped == 0);
}

static void test_short_delay_costs_only_what_is_missing(void)
{
    int16_t last = 0;
    start();
    CHECK(passes(6, &last) == PASS);            /* 100 ms were there, 120 were taken */
    for (int i = 0; i < 6; i++)                 /* the program catches up */
        write_frames(PASS);
    CHECK(ring.gaps == 1 && ring.silent == PASS && ring.dropped == PASS);
    CHECK(ring.written - ring.position == SOUND_TARGET);
    CHECK(passes(5, &last) == 0 && last == (int16_t)(11 * PASS));
}

static void test_program_that_does_not_catch_up(void)
{
    int16_t last = 0;
    start();
    passes(8, &last);
    for (int i = 0; i < 50; i++) {
        write_frames(PASS);
        passes(1, &last);
    }
    CHECK(ring.gaps <= 2);
    CHECK(passes(1, &last) == 0);
}

static void test_long_stop_is_silent(void)
{
    int16_t last = 0;
    start();
    CHECK(passes(100, &last) == 95 * PASS);     /* nothing is played twice */
    write_frames(PASS);
    write_frames(PASS);
    CHECK(ring.written - ring.position <= SOUND_LATE);
}

static void test_card_stands_still(void)
{
    int16_t last = 0;
    start();
    for (int i = 0; i < 50; i++) {
        write_frames(PASS);
        CHECK(ring.written - ring.position <= SOUND_LATE);
    }
    CHECK(ring.dropped > 0);
    CHECK(passes(4, &last) == 0);
}

/* A mixer that reads the memory itself, as ahi.device does: it goes on while the
 * writer still believes in an older position. Whatever it hears must be the sample that
 * belongs there, or silence; never one from an earlier round, nor half of a new one. */
static void test_shared_memory(void)
{
    uint32_t mixed = 0, reported = 0, produced = 0, wrong = 0, heard = 0;
    int owed = 5;

    sound_ring_reset(&ring);
    srand(7);
    for (int i = 0; i < 100000; i++) {              /* over half an hour of sound */
        static int16_t input[PASS * 2];
        int burst = rand() % 50 == 0 ? rand() % 10 : rand() % 4 == 0 ? 2 : rand() % 2;
        for (; owed > 0; owed--) {                  /* a late program catches up */
            sound_ring_moved(&ring, reported);
            for (uint32_t k = 0; k < PASS; k++)     /* its value tells its place, never 0 */
                input[k * 2] = input[k * 2 + 1] = (int16_t)(1 + (ring.written + k) % 32749u);
            uint32_t place = ring.written, dropped = ring.dropped;
            sound_ring_write(&ring, input, PASS);
            produced += PASS;
            if (ring.dropped != dropped || ring.written != place + PASS)
                break;                              /* moved: values no longer tell places */
        }
        if (owed > 0) {                             /* start again, wherever the counters are */
            uint32_t at = mixed;
            sound_ring_reset(&ring);
            ring.written = ring.cleared = ring.position = reported = at;
            owed = 5;
            continue;
        }
        CHECK(ring.written - reported <= SOUND_LATE);
        CHECK(ring.written - mixed <= SOUND_QUEUE || (int32_t)(ring.written - mixed) < 0);
        for (uint32_t k = 0; k < (uint32_t)burst * PASS; k++, mixed++) {
            int16_t value = ring.frames[mixed % SOUND_QUEUE][0];
            wrong += value != 0 && value != (int16_t)(1 + mixed % 32749u);
            heard += value != 0;
        }
        owed += burst;
        if (rand() % 3 != 0)                        /* else the writer learns of it later */
            reported = mixed;
    }
    CHECK(wrong == 0);
    CHECK(heard > 50000000u);
    printf("shared memory: %u samples heard, %u wrong\n", heard, wrong);
}

static void test_counters_wrap(void)
{
    int16_t last = 0;
    sound_ring_reset(&ring);
    ring.written = ring.cleared = ring.position = UINT32_MAX - 3000u;
    next = 0;
    for (int i = 0; i < 5; i++)
        write_frames(PASS);
    for (int i = 0; i < 40; i++) {
        CHECK(passes(1, &last) == 0);
        write_frames(PASS);
    }
    CHECK(ring.gaps == 0);
}

int main(void)
{
    test_bursts();
    test_short_delay_costs_only_what_is_missing();
    test_program_that_does_not_catch_up();
    test_long_stop_is_silent();
    test_card_stands_still();
    test_shared_memory();
    test_counters_wrap();
    puts(failures ? "sound ring: FAIL" : "sound ring: PASS");
    return failures != 0;
}
