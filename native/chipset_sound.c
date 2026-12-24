#include "chipset_sound.h"
#include "chipset_sound_queue.h"
#include "chipset_trace.h"

#include <devices/ahi.h>
#include <dos/dostags.h>
#include <exec/memory.h>
#include <proto/ahi.h>
#include <proto/dos.h>
#include <proto/exec.h>
#include <proto/timer.h>
#include <strings.h>

struct Device *TimerBase;
struct Library *AHIBase;

static uint32_t microseconds(void)
{
    struct EClockVal now;
    ULONG frequency = ReadEClock(&now);

    return (uint32_t)((((UQUAD)now.ev_hi << 32) | now.ev_lo) * 1000000 / frequency);
}

struct ChipsetSound {
    struct SoundQueue queue;
    struct Task *owner, *player;
    ULONG owner_signal, data_signal;    /* masks */
    const char *reason;
    BOOL silence;
    volatile BOOL quit, playing;
    LONG error;
    ULONG blocks, gaps;
    volatile uint32_t silent_time;      /* microseconds, see chipset_sound_silence() */
    int16_t samples[2][SOUND_BLOCK * 2];
};

/* Sound is queued behind the other request when that one is still out. AHI's
 * device follows one link only, so more than two requests would not play. */
static void send(struct ChipsetSound *shared, struct AHIRequest *request, int16_t *samples,
    struct AHIRequest *other)
{
    request->ahir_Std.io_Message.mn_Node.ln_Pri = 0;
    request->ahir_Std.io_Command = CMD_WRITE;
    request->ahir_Std.io_Data = samples;
    request->ahir_Std.io_Length = sizeof(shared->samples[0]);
    request->ahir_Std.io_Offset = 0;
    request->ahir_Type = AHIST_S16S;
    request->ahir_Frequency = SOUND_RATE;
    request->ahir_Volume = 0x10000;
    request->ahir_Position = 0x8000;
    request->ahir_Link = other;
    SendIO((struct IORequest *)request);
}

static void play(struct ChipsetSound *shared, struct MsgPort *port, struct AHIRequest *requests[2])
{
    BOOL out[2] = {FALSE, FALSE};
    uint32_t silent_since = 0;
    int next = 0;                       /* they are sent, and return, in turn */

    while (!shared->quit) {
        struct AHIRequest *done;

        Wait((1UL << port->mp_SigBit) | shared->data_signal);
        while ((done = (struct AHIRequest *)GetMsg(port)) != NULL) {
            out[done == requests[1]] = FALSE;
            if (done->ahir_Std.io_Error != 0)
                shared->error = done->ahir_Std.io_Error;
            sound_queue_block_played(&shared->queue, microseconds());
            shared->blocks++;
            TRACE('D', done == requests[1], sound_queue_waiting(&shared->queue));
        }
        if (shared->quit || shared->error != 0) {
            shared->playing = FALSE;
            continue;
        }
        if (shared->playing && !out[0] && !out[1]) {
            shared->playing = FALSE;
            shared->gaps++;
            silent_since = microseconds();
            TRACE('G', shared->gaps, sound_queue_waiting(&shared->queue));
        }
        if (!shared->playing) {
            if (sound_queue_waiting(&shared->queue) < SOUND_TARGET)
                continue;
            uint32_t now = microseconds();
            if (shared->gaps != 0)
                shared->silent_time += now - silent_since;
            sound_queue_block_started(&shared->queue, now);
            shared->playing = TRUE;
        }
        while (!out[next] && sound_queue_take(&shared->queue, shared->samples[next])) {
            send(shared, requests[next], shared->samples[next], out[!next] ? requests[!next] : NULL);
            out[next] = TRUE;
            TRACE('S', next, shared->queue.skipped);
            next = !next;
        }
    }
    /* The later one first: it may be waiting for the other. */
    for (int i = 0; i < 2; i++) {
        next = !next;
        if (out[next]) {
            AbortIO((struct IORequest *)requests[next]);
            WaitIO((struct IORequest *)requests[next]);
        }
    }
}

/* TRUE when some mode belongs to a driver that is heard. */
static BOOL audible(void)
{
    ULONG mode = AHI_INVALID_ID;

    while ((mode = AHI_NextAudioID(mode)) != (ULONG)AHI_INVALID_ID) {
        char driver[32] = "";
        AHI_GetAudioAttrs(mode, NULL, AHIDB_BufferLen, sizeof(driver),
            AHIDB_Driver, (IPTR)driver, TAG_DONE);
        if (driver[0] != 0 && strcasecmp(driver, "void") != 0)
            return TRUE;
    }
    return FALSE;
}

/* A block of silence shows whether the card plays, before the program starts. It
 * also takes the start: PulseAudio may need two seconds for it. */
static BOOL card_plays(struct ChipsetSound *shared, struct AHIRequest *request)
{
    send(shared, request, shared->samples[0], NULL);
    for (int i = 0; i < 5 * TICKS_PER_SECOND && !CheckIO((struct IORequest *)request); i++)
        Delay(1);
    if (!CheckIO((struct IORequest *)request))
        AbortIO((struct IORequest *)request);
    return WaitIO((struct IORequest *)request) == 0;
}

static void player(void)
{
    struct ChipsetSound *shared = FindTask(NULL)->tc_UserData;
    struct MsgPort *port = CreateMsgPort();
    struct AHIRequest *requests[2] = {
        (struct AHIRequest *)CreateIORequest(port, sizeof(struct AHIRequest)),
        (struct AHIRequest *)CreateIORequest(port, sizeof(struct AHIRequest))
    };
    struct timerequest timer = {0};
    BYTE bit = AllocSignal(-1);

    if (port == NULL || requests[0] == NULL || requests[1] == NULL || bit < 0) {
        shared->reason = "no memory for the sound";
    } else if (OpenDevice((CONST_STRPTR)TIMERNAME, UNIT_VBLANK, &timer.tr_node, 0) != 0) {
        shared->reason = "timer.device could not be opened";
    } else {
        TimerBase = timer.tr_node.io_Device;
        requests[0]->ahir_Version = 4;
        if (OpenDevice((CONST_STRPTR)AHINAME, AHI_DEFAULT_UNIT, (struct IORequest *)requests[0], 0) != 0) {
            shared->reason = "ahi.device has no usable sound output; see the AHI preferences";
        } else {
            AHIBase = (struct Library *)requests[0]->ahir_Std.io_Device;
            *requests[1] = *requests[0];
            if (!shared->silence && !audible()) {
                shared->reason = "AHI has no sound card, only its silent mode";
            } else if (!card_plays(shared, requests[0])) {
                shared->reason = "AHI's sound output does not play";
            } else {
                shared->data_signal = 1UL << bit;
                shared->player = FindTask(NULL);
                Signal(shared->owner, shared->owner_signal);
                play(shared, port, requests);
            }
            CloseDevice((struct IORequest *)requests[0]);
        }
        CloseDevice(&timer.tr_node);
    }
    if (bit >= 0)
        FreeSignal(bit);
    DeleteIORequest((struct IORequest *)requests[1]);
    DeleteIORequest((struct IORequest *)requests[0]);
    DeleteMsgPort(port);
    /* The owner frees everything, this code included, once this process is gone. */
    Forbid();
    shared->player = NULL;
    Signal(shared->owner, shared->owner_signal);
}

struct ChipsetSound *chipset_sound_open(BOOL silence, const char **reason)
{
    struct ChipsetSound *shared = AllocVec(sizeof(*shared), MEMF_PUBLIC | MEMF_CLEAR);
    BYTE bit = AllocSignal(-1);

    *reason = "no memory for the sound";
    if (shared == NULL || bit < 0) {
        if (bit >= 0)
            FreeSignal(bit);
        FreeVec(shared);
        return NULL;
    }
    sound_queue_reset(&shared->queue);
    shared->owner = FindTask(NULL);
    shared->owner_signal = 1UL << bit;
    shared->silence = silence;
    shared->reason = "its process could not be started";
    /* Above the program and the window: it has little to do, but in time. */
    struct Process *process = CreateNewProcTags(
        NP_Entry, (IPTR)player,
        NP_Name, (IPTR)"ChipsetRun sound",
        NP_Priority, shared->owner->tc_Node.ln_Pri + 5,
        NP_StackSize, 65536,
        NP_UserData, (IPTR)shared,
        TAG_DONE);
    if (process != NULL)
        Wait(shared->owner_signal);
    if (shared->player == NULL) {
        *reason = shared->reason;
        FreeSignal(bit);
        FreeVec(shared);
        return NULL;
    }
    return shared;
}

ULONG chipset_sound_write(struct ChipsetSound *shared, const int16_t *frames, ULONG count)
{
    sound_queue_write(&shared->queue, frames, count);
    Signal(shared->player, shared->data_signal);
    return shared->playing ? sound_queue_steer(&shared->queue, microseconds()) : shared->queue.rate;
}

uint32_t chipset_sound_silence(const struct ChipsetSound *shared)
{
    return shared->silent_time;
}

BOOL chipset_sound_playing(const struct ChipsetSound *shared)
{
    return shared->playing;
}

void chipset_sound_close(struct ChipsetSound *shared, struct ChipsetSoundTotals *totals)
{
    /* A program's leftover signal must not pass for the player's. */
    SetSignal(0, shared->owner_signal);
    shared->quit = TRUE;
    Signal(shared->player, shared->data_signal);
    while (shared->player != NULL)
        Wait(shared->owner_signal);
    totals->played = shared->blocks * (SOUND_BLOCK * 1000 / SOUND_RATE);
    totals->gaps = shared->gaps;
    totals->dropped = (shared->queue.dropped + shared->queue.skipped) / (SOUND_RATE / 1000);
    totals->lowest = shared->queue.lowest;
    totals->highest = shared->queue.highest;
    totals->error = shared->error;
    FreeSignal(__builtin_ctz(shared->owner_signal));
    FreeVec(shared);
}
