/* What to do with the sound after a gap: a model of four answers, on the real queue
 * and controller. Nothing here is used by ChipsetRun. See docs/evidence/sound/gaps.md.
 *
 *   cc -O2 -Inative tests/host/sound_recovery_model.c native/chipset_sound_queue.c -lm
 *
 * One frame is late, in the middle of 30 seconds. A PAL frame costs 17 ms to make, and
 * AHI reports the end of its two linked blocks on a grid of 20 ms, as measured. */
#include "chipset_sound_queue.h"

#include <math.h>
#include <stdio.h>

#define FRAME (1000.0 * 71051.5 / 3546895.0)
#define MOST (1u << 22)
enum { CUT_WHEN_LATE, CUT_AT_ONCE, NEVER_CUT, GIVE_UP_TIME, POLICIES };
static const char *const names[] = {
    "cut what waits over 150 ms (today)", "cut the length of the silence at once",
    "never cut, catch up by the rate", "give up the silent time"};

static double made[MOST];       /* the emulated time of each sample */
static int16_t none[4000][2], block[SOUND_BLOCK][2];

static void simulate(int late, int policy, double phase, double *result)
{
    static struct SoundQueue queue;
    double start = 0, emulated = 0, rate = SOUND_RATE, rest = 0, next_frame = 0;
    double silent_since = -1, given_up = 0, debt = 0, usual = 0, end[2] = {0, 0};
    uint32_t written = 0, taken = 0, next = 0, counted = 0;
    bool playing = false, out[2] = {false, false}, delayed = false;

    sound_queue_reset(&queue);
    for (double now = 0; now < 30000; now += 0.25) {
        if (now >= next_frame) {
            double samples = FRAME / 1000 * rate + rest, cost = 17;
            uint32_t count = (uint32_t)samples;
            rest = samples - count;
            for (uint32_t i = 0; i < count; i++)
                made[written++ % MOST] = emulated + FRAME * i / count;
            emulated += FRAME;
            sound_queue_write(&queue, none[0], count);
            if (playing)
                rate = sound_queue_steer(&queue, (uint32_t)(now * 1000));
            if (!delayed && now > 8000) {
                delayed = true;
                cost += late;
            }
            /* As keep_time() in ChipsetRun. */
            double ahead = start + emulated - now;
            if (ahead < -100) {
                given_up -= ahead;
                start = now - emulated;
            }
            next_frame = now + (ahead > cost ? ahead : cost);
        }
        if (fmod(now + phase, 20) >= 0.25)
            continue;
        for (int i = 0; i < 2; i++)
            if (out[i] && now >= end[i] - 1e-6) {
                out[i] = false;
                sound_queue_block_played(&queue, (uint32_t)(now * 1000));
            }
        if (playing && !out[0] && !out[1]) {
            playing = false;
            silent_since = now;
            result[0]++;
        }
        if (!playing && sound_queue_waiting(&queue) < SOUND_TARGET)
            continue;
        if (!playing && silent_since >= 0) {
            double silence = now - silent_since;
            result[1] += silence;
            /* keep_time() may have given up some of it already. */
            if (policy == GIVE_UP_TIME && silence > given_up)
                start += silence - given_up;
            if (policy == CUT_AT_ONCE)
                debt = silence;
            given_up = 0;
            silent_since = -1;
        }
        while (!out[next] && sound_queue_waiting(&queue) >= SOUND_BLOCK) {
            uint32_t waiting = sound_queue_waiting(&queue), cut = 0;
            if (policy == CUT_AT_ONCE && debt > 0 && waiting > SOUND_TARGET) {
                cut = (uint32_t)fmin(waiting - SOUND_TARGET, debt * SOUND_RATE / 1000);
                debt -= cut * 1000.0 / SOUND_RATE;
                queue.taken += cut;
                queue.played += cut;
            }
            if (policy == NEVER_CUT) {
                queue.taken += SOUND_BLOCK;
            } else {
                uint32_t before = queue.skipped;
                sound_queue_take(&queue, block[0]);
                cut += queue.skipped - before;
            }
            taken += cut;
            result[2] += cut > 0;
            result[3] += cut * 1000.0 / SOUND_RATE;
            double begins = out[!next] ? fmax(end[!next], now) : now;
            double lag = begins - start - made[taken % MOST];   /* the picture follows start + time */
            if (now > 6000 && now < 7900) {
                usual += lag;
                counted++;
            } else if (now > 8000) {
                double off = fabs(lag - usual / counted);
                result[4] = fmax(result[4], off);
                if (off > 25)
                    result[5] = fmax(result[5], now - 8000);
            }
            taken += SOUND_BLOCK;
            end[next] = begins + SOUND_BLOCK * 1000.0 / SOUND_RATE;
            if (!playing)
                sound_queue_block_started(&queue, (uint32_t)(now * 1000));
            out[next] = playing = true;
            next = !next;
        }
    }
}

int main(void)
{
    printf("late ms  gaps  silent ms  cuts  cut ms  worst sound-picture ms  over 25 ms for ms  policy\n");
    for (int late = 60; late <= 240; late += 60)
        for (int policy = 0; policy < POLICIES; policy++) {
            double result[6] = {0};
            int trials = 0;
            for (double phase = 0; phase < 20; phase += 1.75, trials++)
                simulate(late, policy, phase, result);
            printf("%7d %5.1f %10.0f %5.1f %7.0f %23.0f %18.0f  %s\n", late, result[0] / trials,
                result[1] / trials, result[2] / trials, result[3] / trials, result[4], result[5], names[policy]);
        }
    return 0;
}
