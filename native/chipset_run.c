/* Explicit opt-in for one unmodified 68k executable and its guest context.
 * The native command owns its local variables; the invoking Shell is untouched. */
#include <dos/rdargs.h>
#include <dos/var.h>
#include <dos/dostags.h>
#include <aros/libcall.h>
#include <proto/dos.h>
#include <proto/exec.h>
#include <proto/m68kemu.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "chipset_window.h"

struct Library *M68KEmuBase;

struct Playback {
    struct ChipsetWindow *window;
    LONG start, due;    /* ticks, 50 a second: one for each PAL frame */
    BOOL started;
};

static LONG ticks_now(void)
{
    struct DateStamp now;
    DateStamp(&now);
    return ((now.ds_Days % 365) * 1440 + now.ds_Minute) * 60 * TICKS_PER_SECOND + now.ds_Tick;
}

/* Hands the frame over, then holds a program that is ahead of a PAL Amiga. One
 * that fell behind goes on from there: it does not hurry to catch up. */
static BOOL play_frame(void *opaque, const struct ChipsetFrame *frame)
{
    struct Playback *playback = opaque;
    LONG now = ticks_now();

    if (!playback->started) {
        playback->started = TRUE;
        playback->start = playback->due = now;
    }
    if (!chipset_window_frame(playback->window, frame))
        return FALSE;
    LONG ahead = ++playback->due - now;
    if (ahead < 0 || ahead > TICKS_PER_SECOND)
        playback->due = now;
    else if (ahead > 1 && FindTask(NULL)->tc_Node.ln_Type == NT_PROCESS)
        Delay(ahead - 1);
    return TRUE;
}

/* The program does not start without the window that was asked for. */
static LONG run_in_window(BPTR segment, CONST_STRPTR title, STRPTR arguments, ULONG length)
{
    const char *reason;
    struct ChipsetWindow *window = chipset_window_open(title, &reason);
    if (window == NULL) {
        printf("ChipsetRun: %s\n", reason);
        return 20;
    }
    struct Playback playback = {.window = window};
    struct ChipsetFrameSink sink = {
        .task = FindTask(NULL), .opaque = &playback, .frame = play_frame
    };
    AROS_LC2(ULONG, ChipsetExperimentFrames,
        AROS_LCA(APTR, &sink, A0), AROS_LCA(ULONG, TRUE, D0),
        struct Library *, M68KEmuBase, 8, M68kemu);
    LONG result = RunCommand(segment, 65536, arguments, length);
    LONG saved_error = IoErr();
    LONG elapsed = playback.started ? ticks_now() - playback.start : 0;
    AROS_LC2(ULONG, ChipsetExperimentFrames,
        AROS_LCA(APTR, &sink, A0), AROS_LCA(ULONG, FALSE, D0),
        struct Library *, M68KEmuBase, 8, M68kemu);
    struct ChipsetWindowTotals totals;
    chipset_window_close(window, &totals);
    printf("ChipsetRun: %lu frames received, %lu presented, %ld seconds%s\n",
        (unsigned long)totals.received, (unsigned long)totals.presented, (long)(elapsed / TICKS_PER_SECOND), totals.closed ? ", window closed" : "");
    if (totals.closed)
        result = 0;     /* ended on request; the program left no result */
    SetIoErr(saved_error);
    return result;
}

int main(void)
{
    SIPTR values[3] = {0};
    struct RDArgs *args = ReadArgs((CONST_STRPTR)"WINDOW/S,FILE/A,ARGS/F", values, NULL);
    if (args == NULL) {
        PrintFault(IoErr(), (CONST_STRPTR)"ChipsetRun");
        return 20;
    }
    const char *tail = values[2] ? (const char *)values[2] : "";
    size_t length = strlen(tail);
    char *arguments = malloc(length + 2u);
    if (arguments == NULL) {
        FreeArgs(args);
        return 20;
    }
    memcpy(arguments, tail, length);
    arguments[length] = '\n';
    arguments[length + 1u] = 0;
    LONG result = -1;
    BOOL selected = SetVar((CONST_STRPTR)"M68KEMU_CHIPSET", (CONST_STRPTR)"rigel", 5, GVF_LOCAL_ONLY) &&
        SetVar((CONST_STRPTR)"M68KEMU_CPU", (CONST_STRPTR)"interpreter", 11, GVF_LOCAL_ONLY);
    M68KEmuBase = selected ? OpenLibrary((CONST_STRPTR)"m68kemu.library", 1) : NULL;
    if (M68KEmuBase != NULL) {
        BOOL capable = M68KEmuBase->lib_NegSize >= 8 * LIB_VECTSIZE &&
            AROS_LC1(ULONG, ChipsetExperimentABI, AROS_LCA(ULONG, CHIPSET_EXPERIMENT_VERSION, D0),
                struct Library *, M68KEmuBase, 7, M68kemu) == CHIPSET_EXPERIMENT_MAGIC;
        if (capable) {
            BPTR segment = LoadSeg((CONST_STRPTR)values[1]);
            if (segment) {
                IPTR hunk = 0;
                struct TagItem tags[] = {
                    {GSLI_68KHUNK, (IPTR)&hunk}, {TAG_DONE, 0}
                };
                if (GetSegListInfo(segment, tags) && hunk) {
                    /* DOS injects arguments into Input for native ReadArgs,
                     * then routes a 68k HUNK through m68kemu's RunHunk. */
                    result = values[0] ?
                        run_in_window(segment, (CONST_STRPTR)FilePart((CONST_STRPTR)values[1]),
                            (STRPTR)arguments, length + 1u) :
                        RunCommand(segment, 65536, (STRPTR)arguments, length + 1u);
                } else {
                    printf("ChipsetRun: FILE must be a 68k HUNK executable\n");
                }
                LONG saved_error = IoErr();
                UnLoadSeg(segment);
                SetIoErr(saved_error);
            }
            if (result == -1)
                PrintFault(IoErr(), (CONST_STRPTR)"ChipsetRun");
        } else {
            printf("ChipsetRun: m68kemu.library has no matching chipset experiment interface\n");
        }
        CloseLibrary(M68KEmuBase);
    } else {
        PrintFault(IoErr(), (CONST_STRPTR)"ChipsetRun: m68kemu.library");
    }
    DeleteVar((CONST_STRPTR)"M68KEMU_CHIPSET", GVF_LOCAL_ONLY);
    DeleteVar((CONST_STRPTR)"M68KEMU_CPU", GVF_LOCAL_ONLY);
    printf("CHIPSET RUN result=%ld\n", (long)result);
    free(arguments);
    FreeArgs(args);
    return result >= 0 && result <= 255 ? result : 20;
}
