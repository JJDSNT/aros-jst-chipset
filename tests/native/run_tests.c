/* Run each line of a file as a command, one after another, each in a process
 * of its own.
 *
 * Commands started from one Shell run in the Shell's own process. A library
 * left resident by a finished command can then hand that command's C runtime
 * base to the next one, which crashes (AROS #2100). It happens without m68kemu
 * or chipset.library, so the tests avoid it rather than fail because of it. */
#include <dos/dostags.h>
#include <proto/dos.h>
#include <string.h>

int main(int argc, char **argv)
{
    char line[512];
    if (argc != 2)
        return 20;
    BPTR list = Open((CONST_STRPTR)argv[1], MODE_OLDFILE);
    if (!list)
        return 20;
    while (FGets(list, (STRPTR)line, sizeof(line)) != NULL) {
        line[strcspn(line, "\n")] = 0;
        BPTR input = Open((CONST_STRPTR)"NIL:", MODE_OLDFILE);
        BPTR output = Open((CONST_STRPTR)"NIL:", MODE_NEWFILE);
        if (input && output)
            SystemTags((CONST_STRPTR)line, SYS_Input, (IPTR)input, SYS_Output, (IPTR)output,
                NP_StackSize, 1048576, TAG_DONE);
        if (input)
            Close(input);
        if (output)
            Close(output);
    }
    Close(list);
    return 0;
}
