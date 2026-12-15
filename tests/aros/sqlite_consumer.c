#include <libraries/passarela.h>
#include <proto/exec.h>
#include <proto/passarela.h>

struct Library *PassarelaBase;

int main(int argc, char **argv)
{
    if (argc != 3)
        return 20;
    PassarelaBase = OpenLibrary((CONST_STRPTR)"passarela.library", 0);
    if (!PassarelaBase)
        return 20;
    LONG status = PasProbeSqlite((CONST_STRPTR)argv[1], (CONST_STRPTR)argv[2]);
    CloseLibrary(PassarelaBase);
    return status;
}
