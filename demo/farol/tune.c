/* The sea, two slow voices and a bell, on Paula's four channels. The samples are computed. */
#include "farol.h"

#include <proto/chipset.h>

#include <math.h>

#define SEA      TUNE_RAM
#define SEA_SIZE 0x10000
#define VOICE    (SEA + SEA_SIZE)
#define VOICE_SIZE 64
#define BELL     (VOICE + VOICE_SIZE)
#define BELL_SIZE 0x6000
#define SILENCE  (BELL + BELL_SIZE)
#define CLOCK    3546895.0f         /* Paula's, PAL */
#define TURN     6.2831853f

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
    for (int i = 0; i < VOICE_SIZE; i++) {
        float at = TURN * i / VOICE_SIZE;
        put(ram, VOICE + i, 74 * sinf(at) + 24 * sinf(2 * at + 0.4f) + 13 * sinf(3 * at + 1) + 6 * sinf(5 * at));
    }
    for (int i = 0; i < BELL_SIZE; i++) {               /* partials that are not in tune */
        static const float partial[5][3] = {{1, 46, 1.4f}, {2.02f, 30, 2.2f}, {2.74f, 22, 3.4f}, {4.1f, 16, 5}, {5.43f, 10, 7}};
        float value = 0, time = (float)i / BELL_SIZE;
        for (int k = 0; k < 5; k++)
            value += partial[k][1] * expf(-time * partial[k][2] * 2) * sinf(TURN * i * partial[k][0] / 32);
        put(ram, BELL + i, value * (1 - time));
    }
    channel(chipset, 0, SEA, SEA_SIZE);
    channel(chipset, 1, VOICE, VOICE_SIZE);
    channel(chipset, 2, VOICE, VOICE_SIZE);
    channel(chipset, 3, SILENCE, 4);
    WriteChipsetReg(chipset, CREG_AUDPER(0), 420);
    WriteChipsetReg(chipset, CREG_AUDPER(3), 300);
    for (ULONG n = 0; n < 4; n++)
        WriteChipsetReg(chipset, CREG_AUDVOL(n), 0);
    WriteChipsetReg(chipset, CREG_DMACON, 0x800f);
}

static UWORD period(float note, ULONG length)           /* a MIDI note, for one wave of length */
{
    return (UWORD)(CLOCK / (440 * powf(2, (note - 69) / 12) * length) + 0.5f);
}

void tune_frame(struct Chipset *chipset, float time)
{
    /* A minor, F, C, G with their ninths: root for one voice, a higher note for the other. */
    static const UBYTE roots[4] = {45, 41, 48, 43}, highs[8] = {64, 71, 60, 67, 64, 74, 62, 69};
    static const UBYTE bells[8] = {0, 76, 0, 72, 0, 79, 0, 74};
    static ULONG last = ~0u;
    ULONG bar = (ULONG)(time / 4.8f);
    float in = time / 4.8f - bar, swell = in < 0.25f ? in * 4 : in > 0.7f ? (1 - in) / 0.3f : 1;
    float loud = time < 4 ? time / 4 : 1;

    WriteChipsetReg(chipset, CREG_AUDVOL(0), (UWORD)(loud * (15 + 8 * sinf(time * 0.55f) + 4 * sinf(time * 0.91f))));
    WriteChipsetReg(chipset, CREG_AUDPER(1), period(roots[bar % 4] + 0.05f * sinf(time * 3), VOICE_SIZE));
    WriteChipsetReg(chipset, CREG_AUDVOL(1), (UWORD)(loud * swell * 30));
    WriteChipsetReg(chipset, CREG_AUDPER(2), period(highs[bar % 8] + 0.07f * sinf(time * 4.4f), VOICE_SIZE));
    WriteChipsetReg(chipset, CREG_AUDVOL(2), (UWORD)(time > 9 ? swell * 17 : 0));
    if (bar != last && bells[bar % 8] != 0) {
        UQUAD now;
        WriteChipsetReg(chipset, CREG_DMACON, 0x0008);
        GetChipsetAttr(chipset, CHIPSETA_Time, &now);
        RunChipset(chipset, 0, now + 2 * 640);          /* two samples, so that Paula lets go */
        channel(chipset, 3, BELL, BELL_SIZE);
        WriteChipsetReg(chipset, CREG_AUDPER(3), period(bells[bar % 8], 32));
        WriteChipsetReg(chipset, CREG_AUDVOL(3), 26);
        WriteChipsetReg(chipset, CREG_DMACON, 0x8008);
        RunChipset(chipset, 0, now + 4 * 640);
        channel(chipset, 3, SILENCE, 4);                /* what follows the bell */
    }
    last = bar;
}
