/* The tune on Paula's four channels: the sea, chords, a voice, and a bell that is also
 * the drum and the thunder of the storm. Every sample is computed. */
#include "farol.h"

#include <proto/chipset.h>

#include <math.h>

#define SEA        TUNE_RAM
#define SEA_SIZE   0x10000
#define MINOR      (SEA + SEA_SIZE)
#define CHORD_SIZE 0x8000
#define MAJOR      (MINOR + CHORD_SIZE)
#define BELL       (MAJOR + CHORD_SIZE)
#define BELL_SIZE  0x6000
#define VOICE      (BELL + BELL_SIZE)
#define VOICE_SIZE 64
#define SILENCE    (VOICE + VOICE_SIZE)
#define CLOCK      3546895.0f       /* Paula's, PAL */
#define TURN       6.2831853f

static void put(UBYTE *ram, ULONG at, float value)
{
    ram[at] = (UBYTE)(BYTE)(value < -127 ? -127 : value > 127 ? 127 : value);
}

static void channel(struct Chipset *chipset, ULONG n, ULONG at, ULONG bytes)
{
    WriteChipsetReg(chipset, CREG_AUDLC(n), at >> 16);
    WriteChipsetReg(chipset, CREG_AUDLC(n) + 2, at & 0xffff);
    WriteChipsetReg(chipset, CREG_AUDLEN(n), bytes / 2);
}

static void volume(struct Chipset *chipset, ULONG n, float value)
{
    WriteChipsetReg(chipset, CREG_AUDVOL(n), (UWORD)(value < 0 ? 0 : value > 64 ? 64 : value + 0.5f));
}

/* Eight harmonics of each note, twice, one cycle apart in the whole loop, so that they
 * drift slowly against each other. The root has one cycle in 128 samples. */
static void chord(UBYTE *ram, ULONG at, int third)
{
    const int notes[5] = {128, 256, third, 384, 512};
    const float loud[5] = {15, 12, 9, 10, 5};
    static float sum[CHORD_SIZE], sine[1024];

    for (int i = 0; i < 1024; i++)
        sine[i] = sinf(TURN * i / 1024);
    for (int i = 0; i < CHORD_SIZE; i++)
        sum[i] = 0;
    for (int note = 0; note < 5; note++)
        for (int twin = -1; twin <= 1; twin += 2)
            for (int harmonic = 1; harmonic <= 8; harmonic++) {
                ULONG step = (ULONG)((notes[note] + twin) * harmonic), phase = note * 5003 + harmonic * 777 + twin * 99;
                float amplitude = loud[note] / powf(harmonic, 1.45f);
                for (int i = 0; i < CHORD_SIZE; i++, phase += step)
                    sum[i] += amplitude * sine[phase % CHORD_SIZE / (CHORD_SIZE / 1024)];
            }
    for (int i = 0; i < CHORD_SIZE; i++)
        put(ram, at + i, sum[i] * 0.95f);
}

void tune_prepare(struct Chipset *chipset, UBYTE *ram)
{
    ULONG random = 1;
    float low = 0, lower = 0;

    /* Noise with little treble. Its end is mixed into its beginning, so that it has no seam. */
    for (int i = 0; i < SEA_SIZE + 4096; i++) {
        random = random * 1103515245u + 12345u;
        low += ((float)((random >> 16) & 255) - 127.5f - low) * 0.22f;
        lower += (low - lower) * 0.35f;
        float value = lower * 2.6f;
        if (i < 4096)
            put(ram, SEA + i, value * i / 4096);
        else if (i < SEA_SIZE)
            put(ram, SEA + i, value);
        else
            put(ram, SEA + i - SEA_SIZE, (BYTE)ram[SEA + i - SEA_SIZE] + value * (SEA_SIZE + 4096 - i) / 4096);
    }
    chord(ram, MINOR, 304);
    chord(ram, MAJOR, 322);
    for (int i = 0; i < VOICE_SIZE; i++) {
        float at = TURN * i / VOICE_SIZE;
        put(ram, VOICE + i, 78 * sinf(at) + 26 * sinf(2 * at + 0.4f) + 14 * sinf(3 * at + 1) + 7 * sinf(5 * at));
    }
    for (int i = 0; i < BELL_SIZE; i++) {               /* partials that are not in tune */
        static const float partial[5][3] = {{1, 46, 1.4f}, {2.02f, 30, 2.2f}, {2.74f, 22, 3.4f}, {4.1f, 16, 5}, {5.43f, 10, 7}};
        float value = 0, time = (float)i / BELL_SIZE;
        for (int k = 0; k < 5; k++)
            value += partial[k][1] * expf(-time * partial[k][2] * 2) * sinf(TURN * i * partial[k][0] / 32);
        put(ram, BELL + i, value * (1 - time));
    }
    channel(chipset, 0, SEA, SEA_SIZE);
    channel(chipset, 1, MINOR, CHORD_SIZE);
    channel(chipset, 2, VOICE, VOICE_SIZE);
    channel(chipset, 3, SILENCE, 4);
    for (ULONG n = 0; n < 4; n++) {
        WriteChipsetReg(chipset, CREG_AUDPER(n), 420);
        WriteChipsetReg(chipset, CREG_AUDVOL(n), 0);
    }
    WriteChipsetReg(chipset, CREG_DMACON, 0x800f);
}

static UWORD period(float note, ULONG length)           /* a MIDI note, for one wave of length */
{
    return (UWORD)(CLOCK / (440 * powf(2, (note - 69) / 12) * length) + 0.5f);
}

static void pass(struct Chipset *chipset, ULONG clocks)
{
    UQUAD now;
    GetChipsetAttr(chipset, CHIPSETA_Time, &now);
    RunChipset(chipset, 0, now + clocks);
}

/* Begins a sample now; what follows it is itself again, or silence. */
static void strike(struct Chipset *chipset, ULONG n, ULONG at, ULONG bytes, UWORD per, float loud, BOOL again)
{
    WriteChipsetReg(chipset, CREG_AUDVOL(n), 0);
    WriteChipsetReg(chipset, CREG_AUDPER(n), 124);      /* the old one ends its word sooner */
    WriteChipsetReg(chipset, CREG_DMACON, 1 << n);
    pass(chipset, 2600);
    channel(chipset, n, at, bytes);
    WriteChipsetReg(chipset, CREG_AUDPER(n), per);
    volume(chipset, n, loud);
    WriteChipsetReg(chipset, CREG_DMACON, 0x8000 | 1 << n);
    pass(chipset, 2 * per + 500);
    if (!again)
        channel(chipset, n, SILENCE, 4);
}

/* The chord of each bar: its root, and M where it is major. */
#define M 128
static const UBYTE chords[END_AT] = {
    45, 41 | M, 48 | M, 43 | M, 45, 41 | M, 48 | M, 40 | M,                 /* dusk */
    50, 45, 41 | M, 48 | M, 50, 45, 40 | M,                                 /* fog */
    45, 45, 41 | M, 41 | M, 50, 41 | M, 40 | M, 40 | M,                     /* storm */
    45, 41 | M, 48 | M, 43 | M, 41 | M, 48 | M, 50, 43 | M,                 /* signal */
    48 | M, 43 | M, 45, 41 | M, 48 | M, 43 | M, 41 | M, 48 | M, 48 | M      /* dawn */
};
/* The voice, eight notes in a bar. 0 lets the last one sound. */
static const UBYTE song[END_AT][8] = {
    [2] = {76, 0, 0, 74, 72, 0, 67, 0}, [3] = {71, 0, 0, 72, 74, 0, 0, 0}, [4] = {72, 0, 71, 0, 69, 0, 64, 0},
    [5] = {69, 0, 0, 0, 72, 0, 69, 0}, [6] = {67, 0, 0, 72, 76, 0, 74, 0}, [7] = {71, 0, 0, 0, 68, 0, 0, 0},
    [9] = {76, 0, 0, 0, 0, 0, 0, 0}, [10] = {77, 0, 76, 0, 72, 0, 0, 0}, [11] = {67, 0, 0, 0, 0, 0, 72, 0},
    [12] = {74, 0, 0, 0, 77, 0, 0, 0}, [13] = {76, 0, 0, 72, 69, 0, 0, 0}, [14] = {71, 0, 0, 0, 68, 0, 64, 0},
    [25] = {76, 0, 0, 74, 72, 0, 67, 0}, [27] = {69, 0, 0, 72, 77, 0, 76, 0}, [29] = {74, 0, 77, 0, 81, 0, 77, 0},
    [30] = {79, 0, 0, 0, 0, 0, 74, 0},
    [31] = {79, 0, 0, 76, 72, 0, 76, 0}, [32] = {74, 0, 0, 0, 71, 0, 74, 0}, [33] = {72, 0, 76, 0, 81, 0, 79, 0},
    [34] = {77, 0, 0, 76, 72, 0, 69, 0}, [35] = {76, 0, 0, 74, 72, 0, 67, 0}, [36] = {71, 0, 72, 0, 74, 0, 79, 0},
    [37] = {77, 0, 76, 0, 72, 0, 69, 0}, [38] = {72, 0, 0, 0, 0, 0, 0, 0}
};

void tune_frame(struct Chipset *chipset, float time)
{
    static ULONG last_bar = ~0u, last_step = ~0u;
    static float note = 0, since = 0, last_thunder = 1000;
    ULONG bar = (ULONG)(time / BAR), step = (ULONG)(time / (BAR / 8));
    if (bar >= END_AT)
        bar = END_AT - 1;
    float in = time / BAR - bar, loud = time < 4 ? time / 4 : 1;
    BOOL storm = bar >= STORM_AT && bar < SIGNAL_AT, signal = bar >= SIGNAL_AT && bar < DAWN_AT, new_step = step != last_step;
    int root = chords[bar] & 127, third = chords[bar] & M ? 4 : 3;

    if (bar == END_AT - 1)
        loud = in < 0.2f ? 1 - in * 5 : 0;              /* the picture goes out, and the sea with it */

    /* the sea, and in the storm the wind */
    float swell = 0.5f + 0.5f * sinf(time * 1.309f), wind = storm ? fminf(1, (time - STORM_AT * BAR) / 9) : 0;
    volume(chipset, 0, loud * (11 + 9 * swell + wind * (18 + 12 * sinf(time * 0.83f))));
    WriteChipsetReg(chipset, CREG_AUDPER(0), (UWORD)(430 - wind * (150 + 90 * sinf(time * 0.61f) + 30 * sinf(time * 1.7f))));

    /* chords; in the storm they beat */
    if (bar != last_bar)
        strike(chipset, 1, chords[bar] & M ? MAJOR : MINOR, CHORD_SIZE, period(root, 128), 0, TRUE);
    float shape = in < 0.12f ? in / 0.12f : in > 0.86f ? (1 - in) / 0.14f : 1;
    if (storm) {
        float beat = time / (BAR / 16) - (ULONG)(time / (BAR / 16));
        shape = shape < 0.4f ? 0.4f : shape;
        shape *= 0.35f + 0.65f * expf(-beat * 3);
    }
    volume(chipset, 1, loud * shape * (storm ? 46 : signal ? 27 : 36));

    /* the voice; it says the ship's Morse as well */
    if (new_step && song[bar][step % 8] != 0) {
        note = song[bar][step % 8];
        since = time;
    }
    if (signal && bar - SIGNAL_AT < 6 && ship_lamp(time - SIGNAL_AT * BAR) > 0) {
        WriteChipsetReg(chipset, CREG_AUDPER(2), period(81, VOICE_SIZE));
        volume(chipset, 2, 24);
    } else if (storm) {
        static const BYTE figure[8] = {0, 7, 12, 1, 12, 7, 1, 7};
        ULONG fast = (ULONG)(time / (BAR / 32));
        float beat = time / (BAR / 32) - fast;
        int up = figure[fast % 8];
        WriteChipsetReg(chipset, CREG_AUDPER(2), period(root + 24 + (up == 1 ? 12 + third : up), VOICE_SIZE));
        volume(chipset, 2, (13 + 10 * wind) * expf(-beat * 1.3f));
    } else if (note > 0 && !(signal && song[bar][0] == 0)) {
        float age = time - since;
        WriteChipsetReg(chipset, CREG_AUDPER(2), period(note + 0.09f * sinf(time * 31) * fminf(1, age * 1.4f), VOICE_SIZE));
        volume(chipset, 2, loud * fminf(1, age * 14 + 0.2f) * 30 * expf(-age * 0.85f));
    } else {
        volume(chipset, 2, 0);
    }

    /* bell, drum, thunder */
    float thunder = storm ? lightning_last(time - STORM_AT * BAR) : 1000;
    if (thunder < last_thunder && thunder < 1)
        strike(chipset, 3, SEA + 0x5000, 0x5000, 1500, 64, TRUE);
    else if (storm && thunder > 2.6f && new_step && (step % 8 == 0 || step % 8 == 3 || step % 8 == 6))
        strike(chipset, 3, BELL, 0x1800, period(33, 32), 60, FALSE);
    else if (!storm && bar != last_bar)
        strike(chipset, 3, BELL, BELL_SIZE, period(root + (bar & 1 ? 24 : 31), 32), bar == END_AT - 1 ? 34 : 24, FALSE);
    if (thunder <= 2.6f)
        volume(chipset, 3, 64 * expf(-thunder * 1.1f) * (0.75f + 0.25f * sinf(thunder * 23)));
    last_thunder = thunder;
    last_bar = bar;
    last_step = step;
}
