/* ChipsetRun's sound output with synthetic sound: no m68kemu, Rigel or demo.
 * It needs an AHI mode, which may be the silent one that keeps time. */
#include <devices/ahi.h>
#include <proto/dos.h>
#include <proto/exec.h>
#include <stdio.h>
#include <string.h>

#include "chipset_sound.h"

static int failures;

#define CHECK(expr) do { \
    if (!(expr)) { \
        printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #expr); \
        failures++; \
    } \
} while (0)

static int16_t samples[2 * 1024];

static LONG ticks_now(void)
{
    struct DateStamp now;
    DateStamp(&now);
    return now.ds_Minute * 3000 + now.ds_Tick;
}

/* What a program at the right speed does: 1/50 second of sound at a time. */
static ULONG play(struct ChipsetSound *sound, ULONG ticks)
{
    ULONG rate = CHIPSET_SOUND_RATE, part = 0;
    LONG start = ticks_now();

    for (ULONG i = 1; i <= ticks; i++) {
        part += rate;
        rate = chipset_sound_write(sound, samples, part / 50);
        part %= 50;
        LONG ahead = start + (LONG)i - ticks_now();
        if (ahead > 0)
            Delay(ahead);
    }
    return rate;
}

/* Stops or starts the unit for every program, as another program might. */
static void control(UWORD command)
{
    struct MsgPort *port = CreateMsgPort();
    struct AHIRequest *request = (struct AHIRequest *)CreateIORequest(port, sizeof(*request));

    request->ahir_Version = 4;
    if (OpenDevice((CONST_STRPTR)AHINAME, AHI_DEFAULT_UNIT, (struct IORequest *)request, 0) == 0) {
        request->ahir_Std.io_Command = command;
        CHECK(DoIO((struct IORequest *)request) == 0);
        CloseDevice((struct IORequest *)request);
    } else {
        CHECK(!"ahi.device");
    }
    DeleteIORequest((struct IORequest *)request);
    DeleteMsgPort(port);
}

static void report(const char *name, const struct ChipsetSoundTotals *totals)
{
    printf("%s: %lu ms played, %lu gaps, %lu ms lost, %lu to %lu Hz, error %ld\n", name,
        (unsigned long)totals->played, (unsigned long)totals->gaps, (unsigned long)totals->dropped,
        (unsigned long)totals->lowest, (unsigned long)totals->highest, (long)totals->error);
}

static void test_steady(void)
{
    struct ChipsetSoundTotals totals;
    const char *reason;
    struct ChipsetSound *sound = chipset_sound_open(TRUE, &reason);

    if (sound == NULL) {
        printf("FAIL no sound: %s\n", reason);
        failures++;
        return;
    }
    play(sound, 300);
    chipset_sound_close(sound, &totals);
    report("steady", &totals);
    CHECK(totals.played >= 5600 && totals.played <= 6000);
    CHECK(totals.gaps == 0 && totals.dropped == 0 && totals.error == 0);
}

/* The card stands still. The program must not, and sound must come back. */
static void test_stalled(BOOL recover)
{
    struct ChipsetSoundTotals totals;
    const char *reason;
    struct ChipsetSound *sound = chipset_sound_open(TRUE, &reason);

    CHECK(sound != NULL);
    if (sound == NULL)
        return;
    play(sound, 25);
    control(CMD_STOP);
    LONG before = ticks_now();
    for (int i = 0; i < 200; i++)
        chipset_sound_write(sound, samples, 882);
    LONG took = ticks_now() - before;
    printf("4 seconds of sound handed over during a stall in %ld ticks\n", (long)took);
    CHECK(took < 25);
    if (recover) {
        control(CMD_START);
        play(sound, 100);
    }
    before = ticks_now();
    chipset_sound_close(sound, &totals);
    took = ticks_now() - before;
    report(recover ? "recovered" : "closed while stopped", &totals);
    CHECK(took < 50 && totals.dropped > 3000);
    CHECK(!recover || totals.played > 1500);
    /* Closed by its last user, the unit is gone, and with it the stop. */
}

int main(int argc, char **argv)
{
    if (argc == 2 && strcmp(argv[1], "missing") == 0) {
        const char *reason = NULL;
        CHECK(chipset_sound_open(FALSE, &reason) == NULL);
        CHECK(reason != NULL);
        printf("refused: %s\n", reason ? reason : "");
    } else {
        for (int i = 0; i < 2048; i++)
            samples[i] = (int16_t)((i / 2 % 64 - 32) * 100);
        test_steady();
        test_stalled(TRUE);
        test_stalled(FALSE);
        test_steady();
    }
    CHECK(FindTask((CONST_STRPTR)"ChipsetRun sound") == NULL);
    if (failures == 0)
        printf("SOUND PASS\n");
    return failures ? 20 : 0;
}
