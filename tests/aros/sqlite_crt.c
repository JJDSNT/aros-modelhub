/* Test library CRT ownership adapted from aros-inference src/runtime/crt.c
 * (MIT, Copyright 2026 Jaime Dias). Keep the per-task CRT alive independently
 * of the first client and stop the owner before the test library expunges. */
#include <aros/symbolsets.h>
#include <dos/dos.h>
#include <dos/dosextens.h>
#include <dos/dostags.h>
#include <exec/ports.h>
#include <libraries/posixc.h>
#include <proto/dos.h>
#include <proto/exec.h>

struct PosixCBase *PosixCBase;
struct StdCBase *StdCBase;
struct StdCIOBase *StdCIOBase;

struct RuntimeMessage {
    struct Message message;
    BOOL ok;
};

static struct Process *runtime;

static void runtime_entry(void)
{
    struct Process *me = (struct Process *)FindTask(NULL);
    struct RuntimeMessage *start, *stop;

    WaitPort(&me->pr_MsgPort);
    start = (struct RuntimeMessage *)GetMsg(&me->pr_MsgPort);

    /* The instance's stdin, stdout and stderr: the library has no console. */
    BPTR input = Open((CONST_STRPTR)"NIL:", MODE_OLDFILE);
    BPTR output = Open((CONST_STRPTR)"NIL:", MODE_NEWFILE);
    BPTR old_input = SelectInput(input);
    BPTR old_output = SelectOutput(output);
    BPTR old_error = SelectErrorOutput(output);

    struct PosixCBase *posixc = input && output ?
        (struct PosixCBase *)OpenLibrary((CONST_STRPTR)"posixc.library", 0) : NULL;
    if (posixc && posixc->StdCBase && posixc->StdCIOBase) {
        PosixCBase = posixc;
        StdCBase = posixc->StdCBase;
        StdCIOBase = posixc->StdCIOBase;
        start->ok = TRUE;
        ReplyMsg(&start->message);

        WaitPort(&me->pr_MsgPort);
        stop = (struct RuntimeMessage *)GetMsg(&me->pr_MsgPort);
        PosixCBase = NULL;
        StdCBase = NULL;
        StdCIOBase = NULL;
    } else {
        start->ok = FALSE;
        stop = start;
    }
    if (posixc)
        CloseLibrary((struct Library *)posixc);
    SelectErrorOutput(old_error);
    SelectOutput(old_output);
    SelectInput(old_input);
    if (output)
        Close(output);
    if (input)
        Close(input);

    /* Forbid() lasts until this process is gone: the task waiting for the
     * reply runs again only once no code of the library is executing here. */
    Forbid();
    ReplyMsg(&stop->message);
}

/* Sends one message to the runtime process and waits for its reply. */
static BOOL runtime_call(void)
{
    struct MsgPort *port = CreateMsgPort();
    struct RuntimeMessage message = {0};
    if (!port)
        return FALSE;
    message.message.mn_Node.ln_Type = NT_MESSAGE;
    message.message.mn_ReplyPort = port;
    message.message.mn_Length = sizeof(message);
    PutMsg(&runtime->pr_MsgPort, &message.message);
    WaitPort(port);
    GetMsg(port);
    DeleteMsgPort(port);
    return message.ok;
}

static int runtime_start(struct ExecBase *sysbase)
{
    (void)sysbase;
    runtime = CreateNewProcTags(
        NP_Entry, (IPTR)runtime_entry, NP_Name, (IPTR)"passarela-e4-runtime",
        NP_StackSize, 65536, NP_CopyVars, (IPTR)FALSE,
        NP_Input, BNULL, NP_Output, BNULL, NP_Error, BNULL,
        NP_CloseInput, (IPTR)FALSE, NP_CloseOutput, (IPTR)FALSE, NP_CloseError, (IPTR)FALSE,
        TAG_DONE);
    if (!runtime)
        return FALSE;
    /* Detach it from its creator, the client task that happens to run the
     * library's init, before it opens anything: a per-task library opened
     * by a task with a parent links the new base to the parent's base
     * (genmodule's parent fallback), which is that client program's C
     * runtime instance again. Orphaned, the process has no parent. */
    ChildOrphan(GetETaskID(&runtime->pr_Task));
    if (!runtime_call()) {
        /* The process has replied under Forbid() and ended. */
        runtime = NULL;
        return FALSE;
    }
    return TRUE;
}

static void runtime_stop(struct ExecBase *sysbase)
{
    (void)sysbase;
    if (runtime) {
        runtime_call();
        runtime = NULL;
    }
}

/* Start before other library init callbacks and stop after their exit callbacks. */
ADD2INIT(runtime_start, -127);
ADD2EXIT(runtime_stop, -127);
