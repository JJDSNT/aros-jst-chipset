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

struct Library *M68KEmuBase;

int main(void)
{
    SIPTR values[2] = {0};
    struct RDArgs *args = ReadArgs((CONST_STRPTR)"FILE/A,ARGS/F", values, NULL);
    if (args == NULL) {
        PrintFault(IoErr(), (CONST_STRPTR)"ChipsetRun");
        return 20;
    }
    const char *tail = values[1] ? (const char *)values[1] : "";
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
        BOOL capable = M68KEmuBase->lib_NegSize >= 7 * LIB_VECTSIZE &&
            AROS_LC1(ULONG, ChipsetExperimentABI, AROS_LCA(ULONG, 1u, D0),
                struct Library *, M68KEmuBase, 7, M68kemu) == 0x43535001u;
        if (capable) {
            BPTR segment = LoadSeg((CONST_STRPTR)values[0]);
            if (segment) {
                IPTR hunk = 0;
                struct TagItem tags[] = {
                    {GSLI_68KHUNK, (IPTR)&hunk}, {TAG_DONE, 0}
                };
                if (GetSegListInfo(segment, tags) && hunk) {
                    /* DOS injects arguments into Input for native ReadArgs,
                     * then routes a 68k HUNK through m68kemu's RunHunk. */
                    result = RunCommand(segment, 65536, (STRPTR)arguments, length + 1u);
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
