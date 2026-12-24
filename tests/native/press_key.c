/* Runs a command and presses a key while it runs, as a keyboard driver would.
 * Passes when the command was still running then, and ended soon after.
 *
 *   chipset-press-key SECONDS CODE COMMAND...      CODE is a raw key in hexadecimal */
#include <devices/input.h>
#include <dos/dostags.h>
#include <proto/dos.h>
#include <proto/exec.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static struct Task *owner;
static ULONG seconds, code;
static volatile BOOL pressed, finished;

static LONG ticks(void)
{
    struct DateStamp now;
    DateStamp(&now);
    return (now.ds_Minute * 60 * TICKS_PER_SECOND) + now.ds_Tick;
}

static void press(void)
{
    struct MsgPort *port = CreateMsgPort();
    struct IOStdReq *input = CreateIORequest(port, sizeof(*input));

    for (ULONG i = 0; i < seconds * TICKS_PER_SECOND && !finished; i++)
        Delay(1);
    if (!finished && OpenDevice((CONST_STRPTR)"input.device", 0, (struct IORequest *)input, 0) == 0) {
        for (UWORD up = 0; up <= IECODE_UP_PREFIX; up += IECODE_UP_PREFIX) {
            struct InputEvent event = {.ie_Class = IECLASS_RAWKEY, .ie_Code = code | up};
            input->io_Command = IND_WRITEEVENT;
            input->io_Data = &event;
            input->io_Length = sizeof(event);
            pressed = DoIO((struct IORequest *)input) == 0;
            Delay(5);
        }
        CloseDevice((struct IORequest *)input);
    }
    DeleteIORequest(input);
    DeleteMsgPort(port);
    /* This code is gone once the owner ends. */
    Forbid();
    Signal(owner, SIGBREAKF_CTRL_F);
}

int main(int argc, char **argv)
{
    char command[256] = "";

    if (argc < 4)
        return 20;
    owner = FindTask(NULL);
    seconds = strtoul(argv[1], NULL, 10);
    code = strtoul(argv[2], NULL, 16);
    for (int i = 3; i < argc; i++) {
        strncat(command, argv[i], sizeof(command) - strlen(command) - 2);
        strcat(command, " ");
    }
    SetSignal(0, SIGBREAKF_CTRL_F);
    LONG start = ticks();
    if (CreateNewProcTags(NP_Entry, (IPTR)press, NP_Name, (IPTR)"press key", NP_Priority, 2, TAG_DONE) == NULL)
        return 20;
    LONG result = SystemTags((CONST_STRPTR)command, SYS_Input, (IPTR)Input(), SYS_Output, (IPTR)Output(), TAG_DONE);
    LONG after = ticks() - start - (LONG)seconds * TICKS_PER_SECOND;
    finished = TRUE;
    BOOL running = pressed;
    Wait(SIGBREAKF_CTRL_F);
    printf("result %ld, %ld ms after the key\n", (long)result, (long)after * 20);
    printf("KEY %s\n", running && after < 5 * TICKS_PER_SECOND ? "PASS" : "FAIL");
    return 0;
}
