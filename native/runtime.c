/* AROS C runtime bases are per task. A resident provider must not borrow the
 * first CLI command's bases: that command can finish while the library stays
 * resident. This process owns the provider's CRT until library expunge. */
#include <aros/symbolsets.h>
#include <dos/dosextens.h>
#include <dos/dostags.h>
#include <exec/ports.h>
#include <libraries/posixc.h>
#include <proto/dos.h>
#include <proto/exec.h>

struct PosixCBase *PosixCBase;
struct StdCBase *StdCBase;
struct StdCIOBase *StdCIOBase;

static struct Process *runtime_process;

struct RuntimeRequest {
    struct Message message;
    BOOL ready;
};

static void runtime_entry(void)
{
    struct Process *self = (struct Process *)FindTask(NULL);
    WaitPort(&self->pr_MsgPort);
    struct RuntimeRequest *request = (struct RuntimeRequest *)GetMsg(&self->pr_MsgPort);

    BPTR input = Open((CONST_STRPTR)"NIL:", MODE_OLDFILE);
    BPTR output = Open((CONST_STRPTR)"NIL:", MODE_NEWFILE);
    BPTR saved_input = SelectInput(input);
    BPTR saved_output = SelectOutput(output);
    BPTR saved_error = SelectErrorOutput(output);
    struct PosixCBase *owned = input && output ?
        (struct PosixCBase *)OpenLibrary((CONST_STRPTR)"posixc.library", 0) : NULL;

    if (owned != NULL && owned->StdCBase != NULL && owned->StdCIOBase != NULL) {
        PosixCBase = owned;
        StdCBase = owned->StdCBase;
        StdCIOBase = owned->StdCIOBase;
        request->ready = TRUE;
        ReplyMsg(&request->message);
        WaitPort(&self->pr_MsgPort);
        request = (struct RuntimeRequest *)GetMsg(&self->pr_MsgPort);
        PosixCBase = NULL;
        StdCBase = NULL;
        StdCIOBase = NULL;
    } else {
        request->ready = FALSE;
    }
    if (owned != NULL) {
        CloseLibrary((struct Library *)owned);
    }
    SelectErrorOutput(saved_error);
    SelectOutput(saved_output);
    SelectInput(saved_input);
    if (output) {
        Close(output);
    }
    if (input) {
        Close(input);
    }
    /* The waiting task can unload this segment only once this process ends. */
    Forbid();
    ReplyMsg(&request->message);
}

static BOOL runtime_request(void)
{
    struct MsgPort reply = {0};
    struct RuntimeRequest request = {0};
    reply.mp_Node.ln_Type = NT_MSGPORT;
    reply.mp_Flags = PA_SIGNAL;
    reply.mp_SigBit = SIGB_SINGLE;
    reply.mp_SigTask = FindTask(NULL);
    NewList(&reply.mp_MsgList);
    request.message.mn_Node.ln_Type = NT_MESSAGE;
    request.message.mn_ReplyPort = &reply;
    request.message.mn_Length = sizeof(request);
    SetSignal(0, SIGF_SINGLE);
    PutMsg(&runtime_process->pr_MsgPort, &request.message);
    WaitPort(&reply);
    GetMsg(&reply);
    SetSignal(0, SIGF_SINGLE);
    return request.ready;
}

static int runtime_start(struct ExecBase *exec)
{
    (void)exec;
    runtime_process = CreateNewProcTags(
        NP_Entry, (IPTR)runtime_entry,
        NP_Name, (IPTR)"chipset-runtime",
        NP_StackSize, 65536,
        NP_CopyVars, (IPTR)FALSE,
        NP_Input, BNULL, NP_Output, BNULL, NP_Error, BNULL,
        NP_CloseInput, (IPTR)FALSE,
        NP_CloseOutput, (IPTR)FALSE,
        NP_CloseError, (IPTR)FALSE,
        TAG_DONE);
    if (runtime_process == NULL) {
        return FALSE;
    }
    /* Prevent per-task library inheritance from the first consumer. */
    ChildOrphan(GetETaskID(&runtime_process->pr_Task));
    if (!runtime_request()) {
        runtime_process = NULL;
        return FALSE;
    }
    return TRUE;
}

static void runtime_stop(struct ExecBase *exec)
{
    (void)exec;
    if (runtime_process != NULL) {
        runtime_request();
        runtime_process = NULL;
    }
}

ADD2INIT(runtime_start, -127);
ADD2EXIT(runtime_stop, -127);
