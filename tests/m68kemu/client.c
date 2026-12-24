#include <dos/var.h>
#include <proto/exec.h>
#include <proto/dos.h>
#include <proto/m68kemu.h>
#include <proto/graphics.h>
#include <proto/intuition.h>
#include <graphics/gfxbase.h>
#include <stdio.h>
#include <string.h>
#include <aros/libcall.h>
#include "chipset_frames.h"

struct Library *M68KEmuBase;

static BOOL loaded(void)
{
    Forbid();
    BOOL result = FindName(&SysBase->LibList, (CONST_STRPTR)"chipset.library") != NULL;
    Permit();
    return result;
}

static BOOL choose(const char *value)
{
    if (value == NULL) {
        DeleteVar((CONST_STRPTR)"M68KEMU_CHIPSET", GVF_LOCAL_ONLY);
        return TRUE;
    }
    return SetVar((CONST_STRPTR)"M68KEMU_CHIPSET", (CONST_STRPTR)value,
                  (LONG)strlen(value), GVF_LOCAL_ONLY);
}

static BOOL execute(const char *fixture, LONG expected, ULONG stack, BOOL hunk)
{
    char path[96];
    snprintf(path, sizeof(path), "SYS:Fixtures/%s", fixture);
    SetIoErr(0);
    LONG result;
    if (hunk) {
        BPTR segment = LoadSeg((CONST_STRPTR)path);
        if (!segment)
            return FALSE;
        result = RunHunk(segment, stack, NULL, 0);
        UnLoadSeg(segment);
    } else {
        result = RunFile((CONST_STRPTR)path, stack, NULL, 0);
    }
    LONG error = IoErr();
    BOOL ok = result == expected &&
        (expected != -1 || error == ERROR_INVALID_RESIDENT_LIBRARY);
    printf("M68K fixture=%s path=%s stack=%lu result=%ld expected=%ld ioerr=%ld %s\n",
        fixture, hunk ? "RunHunk" : "RunFile", (unsigned long)stack,
        (long)result, (long)expected, (long)error, ok ? "PASS" : "FAIL");
    return ok;
}

static BOOL arguments65(void)
{
    BPTR segment = LoadSeg((CONST_STRPTR)"SYS:Fixtures/readargs");
    if (!segment)
        return FALSE;
    UBYTE arguments[] = "payload K63\n";
    LONG result = RunCommand(segment, 65536, arguments, sizeof(arguments) - 1u);
    UnLoadSeg(segment);
    printf("M68K ARGUMENTS65 result=%ld expected=46 %s\n", (long)result, result == 46 ? "PASS" : "FAIL");
    return result == 46;
}

/* The native display while a 68k program has none: with the emulated chipset it
 * must stay as it was. Without it, LoadView(NULL) has always reached AROS. */
static BOOL takeover(BOOL selected)
{
    struct Screen *screen = LockPubScreen(NULL);
    if (screen == NULL)
        return FALSE;
    struct View *before = GfxBase->ActiView;
    BOOL ran = execute("takeover", 48, 0, FALSE);
    struct View *after = GfxBase->ActiView;
    RethinkDisplay();
    UnlockPubScreen(NULL, screen);
    BOOL ok = ran && before != NULL && after == (selected ? before : NULL);
    printf("M68K NATIVE VIEW selected=%d before=%d kept=%d %s\n", selected, before != NULL,
        after == before, ok ? "PASS" : "FAIL");
    return ok;
}

/* What a receiver is given while a program plays 1000 Hz on the left. */
static struct {
    struct ChipsetFrameSink sink;
    uint64_t time_cck, expected;    /* expected: hundredths of a sample */
    ULONG outputs, samples, crossings, backwards, right;
    int peak, last;
} heard;

static BOOL listen(void *opaque, const struct ChipsetOutput *output)
{
    (void)opaque;
    heard.outputs++;
    heard.backwards += output->time_cck <= heard.time_cck;
    heard.expected += (output->time_cck - heard.time_cck) * heard.sink.sound_rate / 35469;
    heard.time_cck = output->time_cck;
    heard.samples += output->sound_frames;
    for (ULONG i = 0; i < output->sound_frames; i++) {
        int level = output->sound[i * 2];
        heard.crossings += heard.last < 0 && level >= 0;
        heard.last = level;
        if (level > heard.peak)
            heard.peak = level;
        heard.right |= output->sound[i * 2 + 1] != 0;
    }
    heard.sink.sound_rate = heard.outputs % 2 ? 44200 : 44000;
    return TRUE;
}

static BOOL sound(ULONG rate)
{
    memset(&heard, 0, sizeof(heard));
    heard.sink.task = FindTask(NULL);
    heard.sink.output = listen;
    heard.sink.sound_rate = rate;
    AROS_LC2(ULONG, ChipsetExperimentFrames,
        AROS_LCA(APTR, &heard.sink, A0), AROS_LCA(ULONG, TRUE, D0),
        struct Library *, M68KEmuBase, 8, M68kemu);
    BOOL ran = execute("sound", rate == 1 ? -1 : 51, 0, FALSE);
    AROS_LC2(ULONG, ChipsetExperimentFrames,
        AROS_LCA(APTR, &heard.sink, A0), AROS_LCA(ULONG, FALSE, D0),
        struct Library *, M68KEmuBase, 8, M68kemu);
    printf("M68K SOUND outputs=%lu samples=%lu expected=%lu crossings=%lu peak=%d right=%lu\n",
        (unsigned long)heard.outputs, (unsigned long)heard.samples, (unsigned long)(heard.expected / 100),
        (unsigned long)heard.crossings, heard.peak, (unsigned long)heard.right);
    if (rate <= 1)
        return ran && heard.samples == 0 && (rate == 0) == (heard.outputs > 0);
    LONG missing = (LONG)(heard.expected / 100) - (LONG)heard.samples;
    return ran && heard.backwards == 0 && heard.outputs >= 49 && missing >= -4 && missing <= 4 &&
        heard.crossings >= 970 && heard.crossings <= 1002 && heard.right == 0 &&
        heard.peak > 5000 && heard.peak < 7000;
}

/* Twenty keys pressed and released at once: more than the sink holds, and more
 * than the chipset does.
 * The program returns 53 when they arrived in order through its interrupt. */
static ULONG keys_sent;

static BOOL type(void *opaque, const struct ChipsetOutput *output)
{
    (void)opaque;
    while (keys_sent < 40 && heard.sink.key_count < sizeof(heard.sink.keys)) {
        heard.sink.keys[heard.sink.key_count++] = (keys_sent / 2 + 0x20) | (keys_sent & 1 ? 0x80 : 0);
        keys_sent++;
    }
    return output->time_cck < 10 * 3546895ull;
}

static BOOL keyboard(void)
{
    memset(&heard, 0, sizeof(heard));
    keys_sent = 0;
    heard.sink.task = FindTask(NULL);
    heard.sink.output = type;
    AROS_LC2(ULONG, ChipsetExperimentFrames,
        AROS_LCA(APTR, &heard.sink, A0), AROS_LCA(ULONG, TRUE, D0),
        struct Library *, M68KEmuBase, 8, M68kemu);
    BOOL ran = execute("keyboard", 53, 0, FALSE);
    AROS_LC2(ULONG, ChipsetExperimentFrames,
        AROS_LCA(APTR, &heard.sink, A0), AROS_LCA(ULONG, FALSE, D0),
        struct Library *, M68KEmuBase, 8, M68kemu);
    printf("M68K KEYBOARD sent=%lu left=%lu\n", (unsigned long)keys_sent, (unsigned long)heard.sink.key_count);
    return ran && keys_sent == 40 && heard.sink.key_count == 0;
}

int main(int argc, char **argv)
{
    if (argc != 2)
        return 20;
    const char *mode = argv[1];
    M68KEmuBase = OpenLibrary((CONST_STRPTR)"m68kemu.library", 1);
    if (M68KEmuBase == NULL)
        return 20;
    DeleteVar((CONST_STRPTR)"M68KEMU_CPU", GVF_LOCAL_ONLY);
    choose(NULL);
    BOOL ok = TRUE;
    if (strcmp(mode, "default") == 0) {
        BOOL before = loaded();
        ok = execute("identity", 0, 0, FALSE) && execute("plain", 42, 0, FALSE) &&
            execute("plain", 42, 0, TRUE) &&
            /* 101: m68kemu by itself gives CPUSHA to the program's handler */
            execute("cacheflush", 101, 0, FALSE) &&
            /* 101: and keeps its own code at $100, dropping the program's writes */
            execute("lowmemory", 101, 0, FALSE) &&
            loaded() == before;
    } else if (strcmp(mode, "selected") == 0) {
        ok = choose("rigel") && arguments65() && execute("identity", 252, 0, FALSE) &&
            execute("identity", 252, 0, TRUE) && execute("blitter", 43, 0, FALSE) &&
            execute("copper", 44, 0, FALSE) && execute("irq", 45, 0, FALSE) &&
            execute("copper", 44, 65536, FALSE) &&
            execute("cacheflush", 49, 0, FALSE) &&
            execute("lowmemory", 50, 0, FALSE);
        choose(NULL);
        ok = execute("identity", 0, 0, FALSE) && ok;
    } else if (strcmp(mode, "view") == 0) {
        ok = choose("rigel") && execute("view", 47, 0, FALSE) && takeover(TRUE);
    } else if (strcmp(mode, "view-default") == 0) {
        /* Step 103: ActiView does not follow LoadView(NULL). This records what
         * m68kemu does by itself; the reference guest must agree. */
        ok = execute("view", 103, 0, FALSE) && takeover(FALSE);
    } else if (strcmp(mode, "sound") == 0) {
        ok = choose("rigel") && sound(44100) && sound(0) && sound(1);
    } else if (strcmp(mode, "keyboard") == 0) {
        ok = choose("rigel") && keyboard();
    } else if (strcmp(mode, "paula") == 0) {
        /* m68kemu's own bridge to audio.device. The reference must agree. */
        ok = execute("paula", 52, 0, FALSE);
    } else if (strcmp(mode, "arguments") == 0) {
        ok = arguments65();
    } else if (strcmp(mode, "missing") == 0 || strcmp(mode, "incompatible") == 0) {
        ok = choose("rigel") && execute("plain", -1, 0, FALSE) &&
            execute("plain", -1, 0, TRUE);
        choose(NULL);
        ok = execute("plain", 42, 0, FALSE) && ok;
    } else if (strcmp(mode, "invalid") == 0) {
        ok = choose("unrecognized") && execute("plain", -1, 0, FALSE);
        ok = choose("rigel-with-a-value-that-is-deliberately-too-long") &&
            execute("plain", -1, 0, FALSE) && ok;
        choose(NULL);
        ok = execute("plain", 42, 0, FALSE) && ok;
    } else if (strcmp(mode, "engine") == 0) {
        ok = SetVar((CONST_STRPTR)"M68KEMU_CPU", (CONST_STRPTR)"auto", 4, GVF_LOCAL_ONLY) &&
            choose("rigel") && execute("plain", -1, 0, FALSE);
        DeleteVar((CONST_STRPTR)"M68KEMU_CPU", GVF_LOCAL_ONLY);
        choose(NULL);
        ok = execute("plain", 42, 0, FALSE) && ok;
    } else {
        ok = FALSE;
    }
    choose(NULL);
    CloseLibrary(M68KEmuBase);
    printf("M68K INTEGRATION %s %s\n", mode, ok ? "PASS" : "FAIL");
    return ok ? 0 : 20;
}
