/* ChipsetRun's way from serial words to CAMD, without a 68k program: "missing" when
 * there is no CAMD, "run" with ChipsetRun and the midi fixture. */
#include <devices/timer.h>
#include <dos/dostags.h>
#include <midi/camd.h>
#include <proto/camd.h>
#include <proto/dos.h>
#include <proto/exec.h>
#include <stdio.h>
#include <string.h>

#include "chipset_midi.h"

extern struct Library *CamdBase;        /* chipset_midi.c's, open while it runs */
static struct Device *test_timer;
#define __NOLIBBASE__
#define TimerBase test_timer
#include <proto/timer.h>

#define CLUSTER "chipset midi test"
#define BYTE_CCK 1130u                  /* ten bits at 31250 baud */

static int failures;

#define CHECK(expr) do { \
    if (!(expr)) { \
        printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #expr); \
        failures++; \
    } \
} while (0)

static uint32_t microseconds(void)
{
    struct EClockVal now;
    ULONG frequency = ReadEClock(&now);
    return (uint32_t)((((UQUAD)now.ev_hi << 32) | now.ev_lo) * 1000000 / frequency);
}

static struct { UBYTE bytes[4]; uint32_t when; } got[600];
static UBYTE sysex[2048];
static ULONG count, sysex_count, sysex_length;

static struct MidiNode *listen(struct MidiLink **link, BYTE bit)
{
    struct TagItem node_tags[] = {
        {MIDI_Name, (IPTR)"chipset midi test"}, {MIDI_MsgQueue, 1024}, {MIDI_SysExSize, 8192},
        {MIDI_RecvSignal, bit}, {TAG_DONE, 0}
    };
    struct TagItem link_tags[] = {
        {MLINK_Location, (IPTR)CLUSTER},
        {MLINK_EventMask, CMF_Channel | CMF_SysCom | CMF_SysEx | CMF_RealTime}, {TAG_DONE, 0}
    };
    struct MidiNode *node = CreateMidiA(node_tags);
    *link = node != NULL ? AddMidiLinkA(node, MLTYPE_Receiver, link_tags) : NULL;
    return node;
}

static void collect(struct MidiNode *node)
{
    MidiMsg message;
    while (GetMidi(node, &message)) {
        if (message.mm_Status == 0xf0) {
            ULONG length = QuerySysEx(node);
            sysex_count++;
            if (length <= sizeof(sysex))
                sysex_length = GetSysEx(node, sysex, length);
            else
                SkipSysEx(node);
        } else if (count < 600) {
            got[count].bytes[0] = message.mm_Status;
            got[count].bytes[1] = message.mm_Data1;
            got[count].bytes[2] = message.mm_Data2;
            got[count++].when = microseconds();
        }
    }
}

/* 300 notes over six seconds with uneven spaces, handed over once a frame. The frames come
 * in pairs, as they do from ChipsetRun. */
static void test_rhythm(struct ChipsetMidi *midi, struct MidiNode *node, ULONG signal, struct timerequest *timer)
{
    static struct { uint64_t time; } sent[300];
    struct ChipsetSerialWord words[64];
    const uint64_t frame = 71051;
    uint64_t due = frame;
    ULONG note = 0;

    for (ULONG i = 0; i < 300; i++) {
        sent[i].time = due + 3 * BYTE_CCK;
        due += 3 * BYTE_CCK + (i * 7919) % (100 * BYTE_CCK / 3);
    }
    uint32_t start = microseconds();
    BYTE priority = SetTaskPri(FindTask(NULL), 6);
    for (uint64_t now = frame; count < 300 && now < due + 60 * frame; now += frame) {
        ULONG words_now = 0;
        for (; note < 300 && sent[note].time <= now; note++)
            for (ULONG k = 0; k < 3; k++) {
                words[words_now].time_cck = sent[note].time - (2 - k) * BYTE_CCK;
                words[words_now].bits = 10;
                words[words_now++].word = 0x100 | (k == 0 ? 0x90 | note % 16 : k == 1 ? note % 128 : 1 + note % 127);
            }
        chipset_midi_write(midi, words, words_now, now);
        if (now / frame % 2 != 0)
            continue;
        for (;;) {      /* until this pair's time is over */
            int32_t left = (int32_t)(start + (uint32_t)(now * 1000000 / 3546895) - microseconds());
            if (left <= 0)
                break;
            timer->tr_node.io_Command = TR_ADDREQUEST;
            timer->tr_time.tv_secs = 0;
            timer->tr_time.tv_micro = left;
            SendIO(&timer->tr_node);
            while (!CheckIO(&timer->tr_node)) {
                Wait(signal | 1UL << timer->tr_node.io_Message.mn_ReplyPort->mp_SigBit);
                collect(node);
            }
            WaitIO(&timer->tr_node);
        }
    }
    SetTaskPri(FindTask(NULL), priority);
    CHECK(count == 300);
    int32_t least = INT32_MAX, most = INT32_MIN;
    ULONG wrong = 0;
    for (ULONG i = 0; i < count; i++) {
        int32_t delay = (int32_t)(got[i].when - start - (uint32_t)(sent[i].time * 1000000 / 3546895));
        wrong += got[i].bytes[0] != (0x90 | i % 16) || got[i].bytes[1] != i % 128 || got[i].bytes[2] != 1 + i % 127;
        if (i >= 20 && delay < least) least = delay;
        if (i >= 20 && delay > most) most = delay;
    }
    printf("300 notes: %lu wrong, delay from %ld to %ld microseconds\n", (unsigned long)wrong, (long)least, (long)most);
    CHECK(wrong == 0);
    /* A host that is busy may be late now and then; the rhythm must not follow the frames. */
    CHECK(most - least < 15000);
}

static void test_sysex(struct ChipsetMidi *midi, struct MidiNode *node, uint64_t time)
{
    struct ChipsetSerialWord words[1003];
    for (ULONG i = 0; i < 1003; i++) {
        words[i].time_cck = time;
        words[i].bits = 10;
        words[i].word = 0x100 | (i == 0 ? 0xf0 : i == 1002 ? 0xf7 : i == 500 ? 0xf8 : i & 0x7f);
    }
    count = 0;
    chipset_midi_write(midi, words, 1003, time);
    Delay(20);
    collect(node);
    CHECK(sysex_count == 1 && sysex_length == 1002);
    CHECK(sysex[0] == 0xf0 && sysex[1001] == 0xf7 && sysex[499] == (499 & 0x7f) && sysex[500] == (501 & 0x7f));
    CHECK(count == 1 && got[0].bytes[0] == 0xf8);
}

static void test_direct(BYTE bit, struct timerequest *timer)
{
    struct ChipsetMidiTotals totals;
    struct MidiLink *link;
    const char *reason = "";
    BOOL heard = TRUE;
    struct ChipsetMidi *midi = chipset_midi_open((CONST_STRPTR)CLUSTER, 60, &heard, &reason);

    if (midi == NULL) {
        printf("FAIL not opened: %s\n", reason);
        failures++;
        return;
    }
    CHECK(!heard);
    struct MidiNode *node = listen(&link, bit);
    CHECK(node != NULL && link != NULL);
    test_rhythm(midi, node, 1UL << bit, timer);
    test_sysex(midi, node, 8 * 3546895ull);
    count = 0;
    /* CAMD stays open in this task while the other one ends. */
    struct Library *camd = OpenLibrary((CONST_STRPTR)"camd.library", 40);
    chipset_midi_close(midi, &totals);
    collect(node);
    CHECK(count == 32 && got[0].bytes[1] == 64 && got[1].bytes[1] == 123);     /* all 16 channels silenced */
    CHECK(totals.messages == 301 && totals.sysex == 1 && totals.lost == 0 && totals.stray == 0 && totals.cut == 0);
    DeleteMidi(node);
    CloseLibrary(camd);
    CHECK(FindTask((CONST_STRPTR)"ChipsetRun MIDI") == NULL);
}

/* The whole way, from a 68k program's SERDAT. */
static void test_program(BYTE bit)
{
    struct MidiLink *link;

    CamdBase = OpenLibrary((CONST_STRPTR)"camd.library", 40);
    CHECK(CamdBase != NULL);
    if (CamdBase == NULL)
        return;
    count = sysex_count = sysex_length = 0;
    struct MidiNode *node = listen(&link, bit);
    LONG result = SystemTags((CONST_STRPTR)"C:ChipsetRun MIDI \"" CLUSTER "\" SYS:Fixtures/midi",
        SYS_Input, (IPTR)Input(), SYS_Output, (IPTR)Output(), TAG_DONE);
    collect(node);
    CHECK(result == 54);
    CHECK(sysex_count == 1 && sysex_length == 300);
    for (ULONG i = 1; i < 299 && i < sysex_length; i++)
        CHECK(sysex[i] == (i & 0x7f));
    /* 64 notes in running status, each followed by a clock, and the two last messages */
    CHECK(count == 130);
    for (ULONG i = 0; i < 64 && i * 2 + 1 < count; i++) {
        CHECK(got[i * 2].bytes[0] == 0x90 && got[i * 2].bytes[1] == 0x20 + i && got[i * 2].bytes[2] == 0x40);
        CHECK(got[i * 2 + 1].bytes[0] == 0xf8);
    }
    printf("program: %lu messages, SysEx of %lu bytes\n", (unsigned long)count, (unsigned long)sysex_length);
    DeleteMidi(node);
    CloseLibrary(CamdBase);
}

int main(int argc, char **argv)
{
    BYTE bit = AllocSignal(-1);
    struct MsgPort *port = CreateMsgPort();
    struct timerequest *timer = (struct timerequest *)CreateIORequest(port, sizeof(*timer));

    if (argc > 1 && strcmp(argv[1], "missing") == 0) {
        const char *reason = "";
        BOOL heard;
        CHECK(chipset_midi_open((CONST_STRPTR)CLUSTER, 60, &heard, &reason) == NULL);
        printf("refused: %s\n", reason);
    } else {
        CHECK(OpenDevice((CONST_STRPTR)TIMERNAME, UNIT_MICROHZ, &timer->tr_node, 0) == 0);
        test_timer = timer->tr_node.io_Device;
        test_direct(bit, timer);
        test_program(bit);
        CloseDevice(&timer->tr_node);
    }
    DeleteIORequest(&timer->tr_node);
    DeleteMsgPort(port);
    FreeSignal(bit);
    if (failures == 0)
        printf("MIDI PASS\n");
    return failures ? 20 : 0;
}
