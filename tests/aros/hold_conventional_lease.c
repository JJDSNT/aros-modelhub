#include <libraries/passarela.h>
#include <proto/dos.h>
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
    struct TagItem tags[] = {{PASA_Root, (IPTR)argv[1]}, {PASA_Conventional, TRUE}, {TAG_DONE, 0}};
    struct PasCatalog *catalog = NULL;
    struct PasLease *lease = NULL;
    LONG status = PasOpenCatalog(tags, &catalog);
    if (status == PAS_OK)
        status = PasResolve(catalog, (CONST_STRPTR)argv[2], 0, NULL, &lease);
    if (status == PAS_OK) {
        BPTR marker = Open((CONST_STRPTR)"RAM:passarela-lease-held", MODE_NEWFILE);
        if (marker)
            Close(marker);
        Delay(250);
        PasReleaseLease(lease);
    }
    if (catalog)
        PasCloseCatalog(catalog);
    CloseLibrary(PassarelaBase);
    return status == PAS_OK ? 0 : 20;
}
