
#include <proto/dos.h>
#include <dos/dosextens.h>
#include <proto/exec.h>
#include <stdio.h>
#include <string.h>
int main(int argc, char **argv) {
    ((struct Process *)FindTask(NULL))->pr_WindowPtr = (APTR)-1;
    const char *file = "SYS:Libs/inference.library";
    if (argc != 2) return 20;
    printf("loader step %s started\n", argv[1]);
    fflush(stdout);
    if (!strcmp(argv[1], "read")) {
        puts("before Open"); fflush(stdout); BPTR input = Open((CONST_STRPTR)file, MODE_OLDFILE);
        puts("after Open"); fflush(stdout); if (!input) return 20;
        static char buffer[32768];
        long total = 0, n;
        n = Read(input, buffer, 64); printf("first read=%ld\n", n); fflush(stdout); total = n;
        Close(input);
        printf("read=%ld end=%ld\n", total, n);
        return n < 0 ? 20 : 0;
    }
    if (!strcmp(argv[1], "segment")) {
        BPTR segment = LoadSeg((CONST_STRPTR)file);
        printf("segment=%d\n", segment != 0);
        if (segment) UnLoadSeg(segment);
        return segment ? 0 : 20;
    }
    struct Library *library = OpenLibrary((CONST_STRPTR)"inference.library", 0);
    printf("library=%d\n", library != NULL);
    if (library) CloseLibrary(library);
    return library ? 0 : 20;
}
