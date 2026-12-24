/* Start MIDIHubSynth with a bank, wait until it is ready, run a command, and stop
 * the synthesizer again. For scripts/check-synth.py. */
#include <dos/dostags.h>
#include <proto/dos.h>
#include <proto/exec.h>
#include <stdio.h>
#include <string.h>

/* Its port exists while it can play. Stopped as MIDIHub.prefs does it. */
static BOOL synth(BOOL stop)
{
    Forbid();
    struct MsgPort *port = FindPort((CONST_STRPTR)"MIDIHub.Synth");
    if (port != NULL && stop)
        Signal(port->mp_SigTask, SIGBREAKF_CTRL_C);
    Permit();
    return port != NULL;
}

static BOOL wait_for(BOOL running, int seconds)
{
    for (int i = 0; i < seconds * 10 && synth(FALSE) != running; i++)
        Delay(5);
    return synth(FALSE) == running;
}

int main(int argc, char **argv)
{
    char command[512], line[256];
    const char *before = argc > 2 && strncmp(argv[2], "BEFORE=", 7) == 0 ? argv[2] + 7 : NULL;
    int first = before != NULL ? 3 : 2;     /* BEFORE=command runs when the synthesizer is ready */
    if (argc <= first)
        return 20;
    snprintf(command, sizeof(command), "C:MIDIHubSynth %s", argv[1]);
    BPTR input = Open((CONST_STRPTR)"NIL:", MODE_OLDFILE);
    BPTR output = Open((CONST_STRPTR)"SYS:midihub-synth.log", MODE_NEWFILE);
    if (!input || !output || SystemTags((CONST_STRPTR)command, SYS_Asynch, TRUE, SYS_Input, (IPTR)input,
            SYS_Output, (IPTR)output, NP_StackSize, 1048576, TAG_DONE) == -1) {
        puts("FAIL: MIDIHubSynth did not start");
        return 20;
    }
    BOOL ready = wait_for(TRUE, 60);
    LONG result = -1;
    if (ready) {
        command[0] = 0;
        for (int i = first; i < argc; i++) {
            BOOL quoted = strchr(argv[i], ' ') != NULL;
            size_t used = strlen(command);
            snprintf(command + used, sizeof(command) - used, quoted ? "\"%s\" " : "%s ", argv[i]);
        }
        Delay(50);
        if (before != NULL)
            SystemTags((CONST_STRPTR)before, TAG_DONE);
        result = SystemTags((CONST_STRPTR)command, NP_StackSize, 1048576, TAG_DONE);
        Delay(50);
        synth(TRUE);
    }
    BOOL stopped = wait_for(FALSE, 10);
    Delay(25);
    BPTR log = Open((CONST_STRPTR)"SYS:midihub-synth.log", MODE_OLDFILE);
    while (log && FGets(log, (STRPTR)line, sizeof(line)) != NULL)
        printf("synth: %s", line);
    if (log)
        Close(log);
    printf("command result %ld; synthesizer %s, %s\n", (long)result, ready ? "was ready" : "never ready",
        stopped ? "stopped" : "still running");
    puts(ready && stopped && result == 55 ? "SYNTH PASS" : "SYNTH FAIL");
    return 0;
}
