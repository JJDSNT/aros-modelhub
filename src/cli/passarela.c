/* Passarela: minimal Shell command over passarela.library (ISSUE-0001 E1,
 * early CLI fixture ahead of MM10). Uses only the public API.
 *
 *   Passarela REGISTER <alias> <path>... [ROLES=r1,r2...] [FORMATS=f1,f2...]
 *            [MODALITY=] [LICENSE=] [PROVENANCE=]
 *
 * ROLES and FORMATS are comma lists aligned with the paths; an empty or
 * missing entry means role "other" and an inferred or unknown format.
 *   Passarela ALIAS <alias> TO=<alias|package id> [REPLACE]
 *   Passarela ROOTS
 *   Passarela LIST
 *   Passarela INFO <alias|package id> [HASH]
 *   Passarela RESOLVE <alias|package id> [HASH]
 *   Passarela VERIFY <alias|package id>
 *   Passarela ASSESS <alias|package id> [HASH]
 *
 * HASH verifies content integrity (rehash); VERIFY is RESOLVE HASH. ASSESS
 * resolves the package and asks the execution engine (inference.library 7
 * or later, when present) about each file.
 * ROOT=<path> selects another catalog root than PASSARELA:. CTRL-C cancels
 * hashing. Return code 0 on success, 5 when ASSESS finds no engine, 10 when
 * the package is unavailable, modified or fails verification, or ASSESS
 * reports a file unsupported, 20 on other errors. */

#include <dos/datetime.h>
#include <dos/dos.h>
#include <exec/types.h>
#include <proto/dos.h>
#include <proto/exec.h>
#include <proto/passarela.h>
#include <utility/hooks.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

struct Library *PassarelaBase;

static const char template[] =
    "ACTION/A,NAME,FILES/M,ROOT/K,ROLES/K,FORMATS/K,MODALITY/K,LICENSE/K,PROVENANCE/K,TO/K,HASH/S,REPLACE/S,CONVENTIONAL/S,PLACEMENT/K";
enum { A_ACTION, A_NAME, A_FILES, A_ROOT, A_ROLES, A_FORMATS, A_MODALITY, A_LICENSE, A_PROVENANCE, A_TO, A_HASH,
       A_REPLACE, A_CONVENTIONAL, A_PLACEMENT, A_COUNT };

static const char *const availability_names[] = {"unchecked", "unchanged", "modified", "missing",
                                                 "offline"};
static const char *const integrity_names[] = {"unverified", "verified", "mismatch"};
static const char *const evidence_names[] = {"unknown", "declared", "inferred"};
static const char *const assess_names[] = {"unavailable", "supported", "unsupported", "unknown"};
static const char *const verdict_names[] = {"unknown", "fits", "insufficient", "busy"};

static const char *name_of(const char *const *names, ULONG count, ULONG value)
{
    return value < count ? names[value] : "?";
}

static void hex(const UBYTE *digest, char *text)
{
    static const char digits[] = "0123456789abcdef";
    for (int i = 0; i < 32; ++i) {
        text[2 * i] = digits[digest[i] >> 4];
        text[2 * i + 1] = digits[digest[i] & 15];
    }
    text[64] = 0;
}

static int decode_placement(const char *text, struct PasPlacementId *id)
{
    if (!text || strlen(text) != 64)
        return FALSE;
    static const char digits[] = "0123456789abcdef";
    for (unsigned i = 0; i < sizeof(id->digest); ++i) {
        const char *high = strchr(digits, text[2 * i]);
        const char *low = strchr(digits, text[2 * i + 1]);
        if (!high || !low)
            return FALSE;
        id->digest[i] = (UBYTE)(((high - digits) << 4) | (low - digits));
    }
    return TRUE;
}

static int supports_placements(void)
{
    return PassarelaBase->lib_Version > 0 || PassarelaBase->lib_Revision >= 5;
}

static void date_text(const struct DateStamp *stamp, char *text, size_t size)
{
    if (!stamp->ds_Days && !stamp->ds_Minute && !stamp->ds_Tick) {
        snprintf(text, size, "never");
        return;
    }
    char day[LEN_DATSTRING], time[LEN_DATSTRING];
    struct DateTime dt = {*stamp, FORMAT_INT, 0, NULL, (STRPTR)day, (STRPTR)time};
    if (DateToStr(&dt))
        snprintf(text, size, "%s %s", day, time);
    else
        snprintf(text, size, "?");
}

static IPTR progress_entry(struct Hook *hook, APTR object, APTR message)
{
    (void)hook;
    (void)object;
    (void)message; /* struct PasProgress */
    return (SetSignal(0, SIGBREAKF_CTRL_C) & SIGBREAKF_CTRL_C) != 0;
}

static struct Hook progress_hook = {{NULL, NULL}, (HOOKFUNC)progress_entry, NULL, NULL};

static int fail(LONG status)
{
    printf("status %s\n", (const char *)PasStatusText(status));
    return status == PAS_UNAVAILABLE || status == PAS_MODIFIED || status == PAS_INTEGRITY ? RETURN_ERROR
                                                                                    : RETURN_FAIL;
}

/* Splits a comma list in place into at most count entries; returns the
 * number of entries, or count + 1 when there are more. */
static ULONG split_list(char *list, char **entries, ULONG count)
{
    ULONG n = 0;
    while (list) {
        char *comma = strchr(list, ',');
        if (comma)
            *comma++ = 0;
        if (n == count)
            return count + 1;
        entries[n++] = *list ? list : NULL;
        list = comma;
    }
    return n;
}

static int do_register(struct PasCatalog *catalog, IPTR *args)
{
    STRPTR *items = (STRPTR *)args[A_FILES];
    ULONG count = 0;
    while (items && items[count])
        ++count;
    if (!args[A_NAME] || !count) {
        printf("REGISTER needs an alias and at least one file\n");
        return RETURN_FAIL;
    }
    struct PasFileSpec *files = calloc(count, sizeof(*files));
    char **roles = calloc(count, sizeof(*roles)), **formats = calloc(count, sizeof(*formats));
    char *role_list = args[A_ROLES] ? strdup((const char *)args[A_ROLES]) : NULL;
    char *format_list = args[A_FORMATS] ? strdup((const char *)args[A_FORMATS]) : NULL;
    int rc = RETURN_OK;
    if (!files || !roles || !formats || (args[A_ROLES] && !role_list) ||
        (args[A_FORMATS] && !format_list))
        rc = RETURN_FAIL;
    else if (split_list(role_list, roles, count) > count ||
             split_list(format_list, formats, count) > count) {
        printf("more ROLES or FORMATS entries than files\n");
        rc = RETURN_FAIL;
    }
    if (rc == RETURN_OK) {
        for (ULONG i = 0; i < count; ++i) {
            files[i].size = sizeof(files[i]);
            files[i].path = items[i];
            files[i].role = (CONST_STRPTR)roles[i];
            files[i].format = (CONST_STRPTR)formats[i];
        }
        struct PasPackageSpec spec = {sizeof(spec), (CONST_STRPTR)args[A_NAME],
                                     (CONST_STRPTR)args[A_MODALITY], (CONST_STRPTR)args[A_LICENSE],
                                     (CONST_STRPTR)args[A_PROVENANCE], count, files};
        struct PasPackageId id;
        const LONG status = PasRegister(catalog, &spec, &progress_hook, &id);
        if (status == PAS_OK) {
            char text[65];
            hex(id.digest, text);
            printf("registered %s %s\n", (const char *)args[A_NAME], text);
        } else {
            rc = fail(status);
        }
    }
    free(format_list);
    free(role_list);
    free(formats);
    free(roles);
    free(files);
    return rc;
}

static int do_alias(struct PasCatalog *catalog, IPTR *args)
{
    if (!args[A_NAME] || !args[A_TO]) {
        printf("ALIAS needs an alias and TO=<alias|package id>\n");
        return RETURN_FAIL;
    }
    struct PasLease *lease;
    LONG status = PasResolve(catalog, (CONST_STRPTR)args[A_TO], PAS_RESOLVE_ANY_STATE, NULL, &lease);
    if (status != PAS_OK)
        return fail(status);
    struct PasPackageInfo info = {sizeof(info)};
    status = PasGetPackageInfo(lease, &info);
    if (status == PAS_OK)
        status = PasSetAlias(catalog, (CONST_STRPTR)args[A_NAME], &info.id,
                            args[A_REPLACE] ? PAS_ALIAS_REPLACE : 0);
    PasReleaseLease(lease);
    if (status != PAS_OK)
        return fail(status);
    char text[65];
    hex(info.id.digest, text);
    printf("alias %s %s\n", (const char *)args[A_NAME], text);
    return RETURN_OK;
}

static int do_list(struct PasCatalog *catalog)
{
    struct PasEnumeration *list;
    LONG status = PasEnumerate(catalog, &list);
    if (status != PAS_OK)
        return fail(status);
    struct PasEntry entry = {sizeof(entry)};
    ULONG count = 0;
    for (ULONG i = 0; PasGetEntry(list, i, &entry) == PAS_OK; ++i, ++count) {
        char text[65];
        hex(entry.id.digest, text);
        printf("entry %s %s\n", entry.alias ? (const char *)entry.alias : "-", text);
    }
    printf("entries %lu\n", (unsigned long)count);
    PasFreeEnumeration(list);
    return RETURN_OK;
}

static void print_lease(struct PasLease *lease)
{
    struct PasPackageInfo info = {sizeof(info)};
    char text[65], when[64];
    if (PasGetPackageInfo(lease, &info) != PAS_OK)
        return;
    hex(info.id.digest, text);
    date_text(&info.registered, when, sizeof(when));
    printf("package %s\n", text);
    printf("alias %s\n", info.alias ? (const char *)info.alias : "-");
    if (PassarelaBase->lib_Version > 0 || PassarelaBase->lib_Revision >= 8) {
        struct PasLeaseOrigin origin = {.size = sizeof(origin)};
        if (PasGetLeaseOrigin(lease, &origin) == PAS_OK) {
            hex(origin.placement.digest, text);
            printf("root %s\nplacement %s\n", origin.root, text);
        }
    }
    printf("modality %s (%s)\n", (const char *)info.modality,
           name_of(evidence_names, 3, info.modality_evidence));
    printf("license %s (%s)\n", (const char *)info.license,
           name_of(evidence_names, 3, info.license_evidence));
    printf("provenance %s\n", info.provenance ? (const char *)info.provenance : "-");
    printf("source %s registered %s\n", (const char *)info.source, when);
    printf("files %lu bytes %llu\n", (unsigned long)info.file_count,
           (unsigned long long)info.total_bytes);
    for (ULONG i = 0; i < info.file_count; ++i) {
        struct PasFileInfo f = {sizeof(f)};
        if (PasGetFileInfo(lease, i, &f) != PAS_OK)
            break;
        hex(f.sha256, text);
        date_text(&f.last_verified, when, sizeof(when));
        printf("file %lu %s role=%s format=%s(%s) bytes=%llu sha256=%s\n", (unsigned long)i,
               (const char *)f.name, (const char *)f.role, (const char *)f.format,
               name_of(evidence_names, 3, f.format_evidence), (unsigned long long)f.bytes, text);
        printf("  path %s\n", f.path ? (const char *)f.path : "-");
        printf("  availability=%s integrity=%s last=%s verified-at=%s\n",
               name_of(availability_names, 5, f.availability),
               name_of(integrity_names, 3, f.integrity),
               name_of(integrity_names, 3, f.last_integrity), when);
    }
}

/* Resolves with every state reported, prints it, and fails with the strict
 * verdict of the library when a file is unavailable, modified or fails
 * verification. INFO only reports. */
static int do_resolve(struct PasCatalog *catalog, IPTR *args, ULONG flags, int report_only)
{
    if (!args[A_NAME]) {
        printf("a package alias or id is required\n");
        return RETURN_FAIL;
    }
    struct PasLease *lease;
    LONG status;
    if (args[A_PLACEMENT]) {
        struct PasPlacementId placement;
        if (!supports_placements())
            return fail(PAS_UNSUPPORTED);
        if (!decode_placement((const char *)args[A_PLACEMENT], &placement))
            return fail(PAS_INVALID);
        status = PasResolveAt(catalog, (CONST_STRPTR)args[A_NAME], &placement,
                              flags | PAS_RESOLVE_ANY_STATE, &progress_hook, &lease);
    } else {
        status = PasResolve(catalog, (CONST_STRPTR)args[A_NAME], flags | PAS_RESOLVE_ANY_STATE,
                            &progress_hook, &lease);
    }
    if (status != PAS_OK)
        return fail(status);
    print_lease(lease);
    status = report_only ? PAS_OK : PasGetLeaseStatus(lease);
    PasReleaseLease(lease);
    if (status != PAS_OK)
        return fail(status);
    printf("status %s\n", report_only ? "ok" : "resolved");
    return RETURN_OK;
}

static void print_assessment(ULONG index, CONST_STRPTR name, const struct PasAssessment *a)
{
    char when[64];
    date_text(&a->time, when, sizeof(when));
    printf("assess %lu %s result=%s\n", (unsigned long)index, (const char *)name,
           name_of(assess_names, 4, a->result));
    printf("  reason %s\n", (const char *)a->reason);
    if (a->engine)
        printf("  engine %s %u.%u backend=%s profile=%s at %s\n", (const char *)a->engine,
               (unsigned)a->engine_version, (unsigned)a->engine_revision,
               a->backend ? (const char *)a->backend : "-",
               a->profile ? (const char *)a->profile : "-", when);
    if (a->flags & PAS_ASSESSED_METADATA)
        printf("  metadata architecture=%s tensor_bytes=%llu vocabulary=%llu layers=%lu "
               "embedding=%lu heads=%lu kv_heads=%lu\n", a->architecture,
               (unsigned long long)a->tensor_bytes, (unsigned long long)a->vocabulary,
               (unsigned long)a->layers, (unsigned long)a->embedding, (unsigned long)a->heads,
               (unsigned long)a->kv_heads);
    if (a->flags & PAS_ASSESSED_ESTIMATE)
        printf("  estimate context=%lu model_bytes=%llu contiguous_bytes=%llu session_bytes=%llu\n",
               (unsigned long)a->context_length, (unsigned long long)a->model_bytes,
               (unsigned long long)a->model_contiguous_bytes,
               (unsigned long long)a->session_bytes);
    if (a->flags & PAS_ASSESSED_CONDITION)
        printf("  condition available_bytes=%llu largest_free_bytes=%llu verdict=%s\n",
               (unsigned long long)a->available_bytes, (unsigned long long)a->largest_free_bytes,
               name_of(verdict_names, 4, a->verdict));
}

/* Asks the engine about every file of a resolved package. The lease keeps
 * the files resolved while the engine reads them. */
static int do_assess(struct PasCatalog *catalog, IPTR *args)
{
    if (!args[A_NAME]) {
        printf("a package alias or id is required\n");
        return RETURN_FAIL;
    }
    struct PasLease *lease;
    LONG status = PasResolve(catalog, (CONST_STRPTR)args[A_NAME],
                            args[A_HASH] ? PAS_RESOLVE_VERIFY : 0, &progress_hook, &lease);
    if (status != PAS_OK)
        return fail(status);
    struct PasPackageInfo info = {sizeof(info)};
    int rc = RETURN_OK;
    status = PasGetPackageInfo(lease, &info);
    for (ULONG i = 0; status == PAS_OK && i < info.file_count; ++i) {
        struct PasFileInfo f = {sizeof(f)};
        struct PasAssessment a = {sizeof(a)};
        status = PasGetFileInfo(lease, i, &f);
        if (status == PAS_OK)
            status = PasAssess(lease, i, NULL, &a);
        if (status != PAS_OK)
            break;
        print_assessment(i, f.name, &a);
        if (a.result == PAS_ASSESS_UNSUPPORTED)
            rc = RETURN_ERROR;
        else if (a.result == PAS_ASSESS_UNAVAILABLE && rc == RETURN_OK)
            rc = RETURN_WARN;
    }
    PasReleaseLease(lease);
    if (status != PAS_OK)
        return fail(status);
    printf("status assessed\n");
    return rc;
}

static int list_model_roots(void)
{
    if (PassarelaBase->lib_Version == 0 && PassarelaBase->lib_Revision < 3)
        return fail(PAS_UNSUPPORTED);
    struct PasModelRoots *roots = calloc(1, sizeof(*roots));
    if (!roots)
        return fail(PAS_NO_MEMORY);
    roots->size = sizeof(*roots);
    LONG status = PasGetModelRoots(roots);
    if (status == PAS_OK) {
        for (ULONG i = 0; i < roots->count; ++i) {
            const struct PasModelRoot *root = &roots->roots[i];
            if (root->status == PAS_OK)
                printf("%s%s\n", root->path,
                       root->flags & PAS_MODEL_ROOT_READ_ONLY ? " (read-only volume)" : "");
            else
                printf("%s\n", PasStatusText(root->status));
        }
    }
    free(roots);
    return status == PAS_OK ? RETURN_OK : fail(status);
}

static int list_placements(struct PasCatalog *catalog, CONST_STRPTR name)
{
    if (!supports_placements())
        return fail(PAS_UNSUPPORTED);
    struct PasPlacements placements = {.size = sizeof(placements)};
    LONG status = PasGetPlacements(catalog, name, &placements);
    if (status != PAS_OK)
        return fail(status);
    for (ULONG i = 0; i < placements.count; ++i) {
        char digest[65];
        hex(placements.ids[i].digest, digest);
        printf("placement %s\n", digest);
    }
    return RETURN_OK;
}

static int forget_missing(struct PasCatalog *catalog, IPTR *args)
{
    struct PasPlacementId placement;
    if (!supports_placements())
        return fail(PAS_UNSUPPORTED);
    if (!decode_placement((const char *)args[A_PLACEMENT], &placement))
        return fail(PAS_INVALID);
    LONG status = PasForgetMissingPlacement(catalog, (CONST_STRPTR)args[A_NAME], &placement);
    return status == PAS_OK ? RETURN_OK : fail(status);
}

static IPTR print_discovered(struct Hook *hook, APTR object, APTR message)
{
    (void)hook;
    (void)object;
    const struct PasDiscoveredFile *candidate = message;
    printf("%s format=%s\n", candidate->path, candidate->format);
    return (SetSignal(0, 0) & SIGBREAKF_CTRL_C) != 0;
}

static int discover(struct PasCatalog *catalog)
{
    if (PassarelaBase->lib_Version == 0 && PassarelaBase->lib_Revision < 6)
        return fail(PAS_UNSUPPORTED);
    struct Hook visitor = {.h_Entry = (HOOKFUNC)print_discovered};
    LONG status = PasDiscoverConventional(catalog, &visitor);
    return status == PAS_OK ? RETURN_OK : fail(status);
}

static BOOL confirm_delete(void)
{
    char answer[32];
    printf("Type DELETE to permanently remove the listed files. Shared files are preserved.\n");
    fflush(stdout);
    if (!fgets(answer, sizeof(answer), stdin))
        return FALSE;
    return !strcmp(answer, "DELETE\n") || !strcmp(answer, "DELETE\r\n");
}

static int delete_conventional(struct PasCatalog *catalog, IPTR *args, BOOL discovered)
{
    if (PassarelaBase->lib_Version == 0 && PassarelaBase->lib_Revision < 7)
        return fail(PAS_UNSUPPORTED);
    if (!args[A_NAME])
        return fail(PAS_INVALID);
    if (discovered) {
        BPTR lock = Lock((CONST_STRPTR)args[A_NAME], SHARED_LOCK);
        UBYTE physical[PAS_MODEL_ROOT_PATH_BYTES];
        BOOL named = lock && NameFromLock(lock, physical, sizeof(physical));
        if (lock)
            UnLock(lock);
        if (!named)
            return fail(PAS_UNAVAILABLE);
        printf("Discovered file: %s\n", physical);
        if (!confirm_delete())
            return fail(PAS_CANCELED);
        LONG status = PasDeleteDiscovered(catalog, physical);
        return status == PAS_OK ? RETURN_OK : fail(status);
    }

    struct PasPlacementId placement;
    if (!decode_placement((const char *)args[A_PLACEMENT], &placement))
        return fail(PAS_INVALID);
    struct PasLease *lease;
    LONG status = PasResolveAt(catalog, (CONST_STRPTR)args[A_NAME], &placement,
                               PAS_RESOLVE_ANY_STATE, NULL, &lease);
    if (status != PAS_OK)
        return fail(status);
    struct PasPackageInfo info = {sizeof(info)};
    status = PasGetPackageInfo(lease, &info);
    if (status == PAS_OK)
        print_lease(lease);
    PasReleaseLease(lease);
    if (status != PAS_OK)
        return fail(status);
    if (!confirm_delete())
        return fail(PAS_CANCELED);
    status = PasDeletePlacement(catalog, &info.id, &placement);
    return status == PAS_OK ? RETURN_OK : fail(status);
}

int main(void)
{
    IPTR args[A_COUNT] = {0};
    struct RDArgs *rd = ReadArgs((CONST_STRPTR)template, args, NULL);
    if (!rd) {
        PrintFault(IoErr(), (CONST_STRPTR) "Passarela");
        return RETURN_FAIL;
    }
    int rc = RETURN_FAIL;
    PassarelaBase = OpenLibrary((CONST_STRPTR)PASSARELA_NAME, 0);
    if (!PassarelaBase) {
        printf("cannot open %s\n", PASSARELA_NAME);
        FreeArgs(rd);
        return RETURN_FAIL;
    }
    const char *action = (const char *)args[A_ACTION];
    if (!strcasecmp(action, "ROOTS")) {
        rc = list_model_roots();
        CloseLibrary(PassarelaBase);
        FreeArgs(rd);
        return rc;
    }
    struct TagItem tags[] = {
        {args[A_ROOT] ? PASA_Root : TAG_IGNORE, args[A_ROOT]},
        {PASA_Conventional, args[A_CONVENTIONAL] != 0},
        {TAG_DONE, 0}
    };
    struct PasCatalog *catalog;
    LONG status = PasOpenCatalog(tags, &catalog);
    if (status != PAS_OK) {
        rc = fail(status);
    } else {
        if (!strcasecmp(action, "REGISTER"))
            rc = do_register(catalog, args);
        else if (!strcasecmp(action, "ALIAS"))
            rc = do_alias(catalog, args);
        else if (!strcasecmp(action, "UNREGISTER")) {
            if (PassarelaBase->lib_Version == 0 && PassarelaBase->lib_Revision < 4)
                rc = fail(PAS_UNSUPPORTED);
            else {
                LONG removed = PasUnregister(catalog, (CONST_STRPTR)args[A_NAME]);
                rc = removed == PAS_OK ? RETURN_OK : fail(removed);
            }
        } else if (!strcasecmp(action, "DISCOVER"))
            rc = discover(catalog);
        else if (!strcasecmp(action, "PLACEMENTS"))
            rc = list_placements(catalog, (CONST_STRPTR)args[A_NAME]);
        else if (!strcasecmp(action, "DELETE"))
            rc = delete_conventional(catalog, args, FALSE);
        else if (!strcasecmp(action, "DELETEFILE"))
            rc = delete_conventional(catalog, args, TRUE);
        else if (!strcasecmp(action, "FORGETMISSING"))
            rc = forget_missing(catalog, args);
        else if (!strcasecmp(action, "REFRESH"))
            rc = do_resolve(catalog, args, 0, 1);
        else if (!strcasecmp(action, "LIST"))
            rc = do_list(catalog);
        else if (!strcasecmp(action, "INFO"))
            rc = do_resolve(catalog, args, args[A_HASH] ? PAS_RESOLVE_VERIFY : 0, 1);
        else if (!strcasecmp(action, "RESOLVE"))
            rc = do_resolve(catalog, args, args[A_HASH] ? PAS_RESOLVE_VERIFY : 0, 0);
        else if (!strcasecmp(action, "VERIFY"))
            rc = do_resolve(catalog, args, PAS_RESOLVE_VERIFY, 0);
        else if (!strcasecmp(action, "ASSESS"))
            rc = do_assess(catalog, args);
        else
            printf("unknown action %s\n", action);
        PasCloseCatalog(catalog);
    }
    CloseLibrary(PassarelaBase);
    FreeArgs(rd);
    return rc;
}
