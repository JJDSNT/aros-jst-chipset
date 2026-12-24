/* What to do with the sound after a gap: a model of five answers, on the real queue
 * and controller. ChipsetRun has the first and, as an experiment, the last. See
 * docs/evidence/sound/gaps.md and recovery.md.
 *
 *   cc -O2 -Inative tests/host/sound_recovery_model.c native/chipset_sound_queue.c -lm
 *
 * First one late frame, in the middle of 30 seconds; then the harder cases, for two
 * minutes. A PAL frame costs 17 ms to make, and
 * AHI reports the end of its two linked blocks on a grid of 20 ms, as measured. */
#include "chipset_sound_queue.h"

#include <math.h>
#include <stdio.h>

#define FRAME (1000.0 * 71051.5 / 3546895.0)
#define MOST (1u << 22)
enum { CUT_WHEN_LATE, CUT_AT_ONCE, NEVER_CUT, GIVE_UP_TIME, GIVE_UP_LATENESS, GIVE_UP_BOTH, POLICIES };
static const char *const names[] = {
    "cut what waits over 150 ms (today)", "cut the length of the silence at once",
    "never cut, catch up by the rate", "give up the silent time",
    "give up what is still late when sound returns", "both (experiment)"};

/* Frames are late by late ms every so often, or cost more for a while. */
struct Scenario {
    const char *name;
    int seconds, late;
    double every, until;        /* seconds between late frames, and the last */
    double cost, from, to;      /* a frame's cost in ms between two seconds */
    double card;                /* the card's speed */
    double stops, stopped;      /* second at which the card stops, and ms */
};

static double made[MOST];       /* the emulated time of each sample */
static int16_t none[4000][2], block[SOUND_BLOCK][2];

static void simulate(const struct Scenario *s, int policy, double phase, double *result)
{
    static struct SoundQueue queue;
    double start = 0, emulated = 0, rate = SOUND_RATE, rest = 0, next_frame = 0;
    double silent_since = -1, given_up = 0, debt = 0, usual = 0, end[2] = {0, 0};
    uint32_t written = 0, taken = 0, next = 0, counted = 0;
    bool playing = false, out[2] = {false, false}, stopped = false;
    double next_late = 8000, last = 0;
    uint32_t lasts = 0;

    sound_queue_reset(&queue);
    for (double now = 0; now < s->seconds * 1000.0; now += 0.25) {
        if (now >= next_frame) {
            double samples = FRAME / 1000 * rate + rest, cost = now >= s->from * 1000 && now < s->to * 1000 ? s->cost : 17;
            uint32_t count = (uint32_t)samples;
            rest = samples - count;
            uint32_t before = queue.written;
            sound_queue_write(&queue, none[0], count);
            for (uint32_t i = 0; i < queue.written - before; i++)   /* a full queue drops the rest */
                made[written++ % MOST] = emulated + FRAME * i / count;
            emulated += FRAME;
            if (playing)
                rate = sound_queue_steer(&queue, (uint32_t)(now * 1000));
            if (s->late != 0 && now > next_late) {
                next_late = s->every != 0 && now < s->until * 1000 ? now + s->every * 1000 : 1e12;
                cost += s->late;
            }
            /* As keep_time() in ChipsetRun. */
            double ahead = start + emulated - now;
            if (ahead < -100) {
                if (!playing)       /* counted already */
                    given_up -= ahead;
                result[6] -= ahead;
                start = now - emulated;
                ahead = 0;
            }
            if (sound_queue_waiting(&queue) * 1000.0 / SOUND_RATE > result[7])
                result[7] = sound_queue_waiting(&queue) * 1000.0 / SOUND_RATE;
            next_frame = now + (ahead > 0 ? ahead : 0) + cost;
        }
        if (fmod(now + phase, 20) >= 0.25)
            continue;
        if (s->stopped != 0 && now >= s->stops * 1000 && now < s->stops * 1000 + s->stopped) {
            if (!stopped)
                end[0] += s->stopped, end[1] += s->stopped;
            stopped = true;
            continue;
        }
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
            if ((policy == GIVE_UP_TIME || policy == GIVE_UP_BOTH) && silence > given_up)
                start += silence - given_up, result[6] += silence - given_up;
            if (policy == CUT_AT_ONCE)
                debt = silence;
            /* The queue is as full as it should be, so nothing is to be caught up. */
            if ((policy == GIVE_UP_LATENESS || policy == GIVE_UP_BOTH) && now > start + emulated) {
                result[6] += now - start - emulated;
                start = now - emulated;
            }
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
            if (now > s->seconds * 1000.0 - 3000)
                last += lag, lasts++;
            taken += SOUND_BLOCK;
            end[next] = begins + SOUND_BLOCK * 1000.0 / SOUND_RATE / s->card;
            if (!playing)
                sound_queue_block_started(&queue, (uint32_t)(now * 1000));
            out[next] = playing = true;
            next = !next;
        }
    }
    result[3] += queue.dropped * 1000.0 / SOUND_RATE;
    result[8] = fmax(result[8], lasts != 0 ? fabs(last / lasts - usual / counted) : 0);
}

int main(void)
{
    printf("late ms  gaps  silent ms  cuts  cut ms  worst sound-picture ms  over 25 ms for ms  policy\n");
    for (int late = 60; late <= 150; late += 30)
        for (int policy = 0; policy < POLICIES; policy++) {
            struct Scenario one = {.seconds = 30, .late = late, .card = 1};
            double result[9] = {0};
            int trials = 0;
            for (double phase = 0; phase < 20; phase += 1.75, trials++)
                simulate(&one, policy, phase, result);
            printf("%7d %5.1f %10.0f %5.1f %7.0f %23.0f %18.0f  %s\n", late, result[0] / trials,
                result[1] / trials, result[2] / trials, result[3] / trials, result[4], result[5], names[policy]);
        }

    static const struct Scenario scenarios[] = {
        {"60 ms late every 5 s", 120, 60, 5, 100, 17, 0, 0, 1, 0, 0},
        {"120 ms late every second", 120, 120, 1, 100, 17, 0, 0, 1, 0, 0},
        {"120 ms late every 0.3 s for 30 s", 120, 120, .3, 38, 17, 0, 0, 1, 0, 0},
        {"24 ms a frame for 30 s", 120, 0, 0, 0, 24, 10, 40, 1, 0, 0},
        {"21 ms a frame for 60 s", 120, 0, 0, 0, 21, 10, 70, 1, 0, 0},
        {"card stops for 200 ms", 60, 0, 0, 0, 17, 0, 0, 1, 20, 200},
        {"card stops for 4 s", 60, 0, 0, 0, 17, 0, 0, 1, 20, 4000},
        {"card 1% fast, 90 ms late every 5 s", 120, 90, 5, 100, 17, 0, 0, 1.01, 0, 0},
        {"card 1% slow, 90 ms late every 5 s", 120, 90, 5, 100, 17, 0, 0, .99, 0, 0},
    };
    static const int compared[] = {CUT_WHEN_LATE, GIVE_UP_TIME, GIVE_UP_LATENESS, GIVE_UP_BOTH};
    printf("\n gaps  silent ms  lost ms  behind ms  most waiting ms  apart: worst, at the end (ms)  policy\n");
    for (unsigned i = 0; i < sizeof(scenarios) / sizeof(scenarios[0]); i++) {
        printf("%s\n", scenarios[i].name);
        for (unsigned p = 0; p < 4; p++) {
            double result[9] = {0};
            int trials = 0;
            for (double phase = 0; phase < 20; phase += 5.25, trials++)
                simulate(&scenarios[i], compared[p], phase, result);
            printf("%5.1f %10.0f %8.0f %10.0f %16.0f %14.0f %14.0f  %s\n", result[0] / trials, result[1] / trials,
                result[3] / trials, result[6] / trials, result[7], result[4], result[8], names[compared[p]]);
        }
    }
    return 0;
}
