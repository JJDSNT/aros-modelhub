#include <dos/dos.h>
#include <dos/dosextens.h>
#include <proto/dos.h>
#include <proto/dos64.h>
#include <proto/exec.h>
#include <stdio.h>
int main(void)
{
    struct Process *me = (struct Process *)FindTask(NULL);
    me->pr_WindowPtr = (APTR)-1;
    BPTR l = Lock((CONST_STRPTR)"NoSuchVolume:x", SHARED_LOCK);
    printf("lock-missing-volume lock=%p ioerr=%ld\n", (void *)l, (long)IoErr());
    l = Lock((CONST_STRPTR)"SYS:no-such-file", SHARED_LOCK);
    printf("lock-missing-file ioerr=%ld\n", (long)IoErr());
    BPTR f = Open((CONST_STRPTR)"SYS:Large/large.bin", MODE_OLDFILE);
    printf("open=%p\n", (void *)f);
    if (f) {
        printf("GetFileSize64=%lld\n", (long long)GetFileSize64(f));
        printf("Seek64 end=%lld\n", (long long)Seek64(f, 0, OFFSET_END));
        printf("GetFilePosition64=%lld\n", (long long)GetFilePosition64(f));
        struct FileInfoBlock *fib = AllocDosObject(DOS_FIB, NULL);
        if (ExamineFH(f, fib))
            printf("fib_Size=%lu\n", (unsigned long)fib->fib_Size);
        Close(f);
    }
    return 0;
}
