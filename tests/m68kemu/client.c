#include <dos/var.h>
#include <proto/exec.h>
#include <proto/dos.h>
#include <proto/m68kemu.h>
#include <proto/graphics.h>
#include <proto/intuition.h>
#include <graphics/gfxbase.h>
#include <stdio.h>
#include <string.h>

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
