/* Passarela: native Zune/MUI viewer of the local model catalog (E3).
 *
 * Lists the packages of the catalog through passarela.library (name,
 * format, modality, size, status), shows the details of the selected one
 * (files, roles, digests, license, provenance, quick-check states) and,
 * on demand, the engine's assessment (PasAssess: compatibility and
 * resource estimate, when inference.library is present). Conventional mode
 * also offers verification and explicit administration of a selected root.
 * No lease is held between actions or on quit.
 *
 * Usage: Passarela [SELECT=<alias|id>] [ASSESS]
 *   SELECT  selects that package after the first refresh
 *   ASSESS  assesses the selected package after the first refresh */
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <dos/dos.h>
#include <exec/memory.h>
#include <libraries/mui.h>
#include <libraries/passarela.h>
#include <proto/dos.h>
#include <proto/exec.h>
#include <proto/intuition.h>
#include <proto/muimaster.h>
#include <proto/passarela.h>
#include <proto/utility.h>

struct Library *PassarelaBase;

static const char version[] __attribute__((used)) = "$VER: Passarela 0.3 (13.12.2026)";

#define ID_REFRESH 1
#define ID_ASSESS 2
#define ID_SELECT 3
#define ID_VERIFY 4
#define ID_UNREGISTER 5
#define ID_DELETE 6
#define ID_PLACEMENT 7
#define ID_FORGET 8
#define ID_DISCOVER 9
#define ID_REGISTER_FILE 10
#define ID_DELETE_FILE 11
#define ID_DEMO 12

struct Row {
    char name[72];
    char format[48];
    char modality[32];
    char size[24];
    char status[24];
    char key[129];  /* alias, else the hex id */
    struct PasPlacementId placement;
    BOOL has_placement;
    char *details;  /* details text, AllocVec'd */
};

static struct Row *rows;
static ULONG row_count;

static Object *app, *window, *list, *details, *message, *refresh_button, *assess_button;
static Object *verify_button, *unregister_button, *delete_button, *placement_button, *forget_button;
static Object *pages, *discovered_list, *alias_input, *discovery_button, *register_file_button;
static Object *delete_file_button, *statistics, *demo_button;
static BOOL statistics_demo;

static const char *const page_titles[] = {"Model details", "Discovered files", "Execution statistics", NULL};
static CONST_STRPTR selected_root;
static BOOL conventional;

static LONG open_catalog(struct PasCatalog **catalog)
{
    struct TagItem tags[] = {
        {selected_root ? PASA_Root : TAG_IGNORE, (IPTR)selected_root},
        {PASA_Conventional, conventional},
        {TAG_DONE, 0}
    };
    return PasOpenCatalog(tags, catalog);
}

static BOOL supports_conventional_admin(void)
{
    return PassarelaBase->lib_Version > 0 || PassarelaBase->lib_Revision >= 8;
}

static LONG resolve_row(struct PasCatalog *catalog, const struct Row *row, ULONG flags,
                        struct PasLease **lease)
{
    if (row->has_placement && selected_root)
        return PasResolveAt(catalog, (CONST_STRPTR)row->key, &row->placement, flags, NULL, lease);
    return PasResolve(catalog, (CONST_STRPTR)row->key, flags, NULL, lease);
}

/* ---- text helpers ---- */

struct Text {
    char *data;
    size_t used, capacity;
};

static void text_add(struct Text *t, const char *format, ...)
{
    va_list args;
    for (;;) {
        size_t room = t->capacity - t->used;
        va_start(args, format);
        int n = t->data ? vsnprintf(t->data + t->used, room, format, args) : -1;
        va_end(args);
        if (n >= 0 && (size_t)n < room) {
            t->used += (size_t)n;
            return;
        }
        size_t capacity = t->capacity ? t->capacity * 2 : 4096;
        while (n >= 0 && capacity - t->used <= (size_t)n)
            capacity *= 2;
        char *data = AllocVec(capacity, MEMF_ANY);
        if (!data)
            return;
        if (t->data) {
            memcpy(data, t->data, t->used + 1);
            FreeVec(t->data);
        } else {
            data[0] = 0;
        }
        t->data = data;
        t->capacity = capacity;
    }
}

static void hex(const UBYTE *digest, char *out)
{
    static const char digits[] = "0123456789abcdef";
    for (int i = 0; i < 32; ++i) {
        out[2 * i] = digits[digest[i] >> 4];
        out[2 * i + 1] = digits[digest[i] & 15];
    }
    out[64] = 0;
}

static void size_text(UQUAD bytes, char *out, size_t size)
{
    if (bytes >= 1024ULL * 1024 * 1024)
        snprintf(out, size, "%.2f GiB", bytes / (1024.0 * 1024 * 1024));
    else if (bytes >= 1024 * 1024)
        snprintf(out, size, "%.1f MiB", bytes / (1024.0 * 1024));
    else if (bytes >= 1024)
        snprintf(out, size, "%.1f KiB", bytes / 1024.0);
    else
        snprintf(out, size, "%llu B", (unsigned long long)bytes);
}

static const char *s(CONST_STRPTR value)
{
    return value ? (const char *)value : "-";
}

static const char *const evidence_names[] = {"unknown", "declared", "inferred"};
static const char *const availability_names[] = {"unchecked", "unchanged", "modified", "missing", "offline"};
static const char *const integrity_names[] = {"unverified", "verified", "mismatch"};
static const char *const assess_names[] = {"unavailable", "supported", "unsupported", "unknown"};
static const char *const verdict_names[] = {"unknown", "fits", "insufficient memory", "busy"};

static const char *name_of(const char *const *names, ULONG count, ULONG value)
{
    return value < count ? names[value] : "?";
}

/* ---- catalog ---- */

static void free_rows(void)
{
    for (ULONG i = 0; i < row_count; ++i)
        FreeVec(rows[i].details);
    FreeVec(rows);
    rows = NULL;
    row_count = 0;
}

/* Fills a row from a lease. The status is the worst quick-check state of
 * the package's files; the strict verdict of the library is shown too. */
static void describe(struct PasLease *lease, struct Row *row)
{
    struct PasPackageInfo info = {sizeof(info)};
    struct Text t = {0};
    char digest[65], amount[24];
    ULONG worst = PAS_AVAIL_UNCHANGED;

    if (PasGetPackageInfo(lease, &info) != PAS_OK) {
        strcpy(row->status, "unreadable");
        return;
    }
    snprintf(row->modality, sizeof(row->modality), "%s", s(info.modality));
    size_text(info.total_bytes, row->size, sizeof(row->size));
    hex(info.id.digest, digest);

    text_add(&t, "\33b%s\33n\n", row->name);
    text_add(&t, "Package id: %s\n", digest);
    text_add(&t, "Modality: %s (%s)\n", s(info.modality), name_of(evidence_names, 3, info.modality_evidence));
    text_add(&t, "License: %s (%s)\n", s(info.license), name_of(evidence_names, 3, info.license_evidence));
    text_add(&t, "Provenance: %s\n", s(info.provenance));
    text_add(&t, "Source: %s\n", s(info.source));
    text_add(&t, "Files: %lu, %llu bytes\n", (unsigned long)info.file_count,
             (unsigned long long)info.total_bytes);

    row->format[0] = 0;
    for (ULONG i = 0; i < info.file_count; ++i) {
        struct PasFileInfo f = {sizeof(f)};
        if (PasGetFileInfo(lease, i, &f) != PAS_OK)
            break;
        hex(f.sha256, digest);
        size_text(f.bytes, amount, sizeof(amount));
        text_add(&t, "\n\33b%lu. %s\33n\n", (unsigned long)i + 1, s(f.name));
        text_add(&t, "   Role: %s   Format: %s (%s)   Size: %s\n", s(f.role), s(f.format),
                 name_of(evidence_names, 3, f.format_evidence), amount);
        text_add(&t, "   SHA-256: %s\n", digest);
        text_add(&t, "   Path: %s\n", s(f.path));
        text_add(&t, "   State: %s   Integrity: %s (last: %s)\n",
                 name_of(availability_names, 5, f.availability),
                 name_of(integrity_names, 3, f.integrity),
                 name_of(integrity_names, 3, f.last_integrity));
        if (f.format && !strstr(row->format, (const char *)f.format)) {
            size_t used = strlen(row->format);
            snprintf(row->format + used, sizeof(row->format) - used, "%s%s",
                     used ? ", " : "", (const char *)f.format);
        }
        if (f.availability == PAS_AVAIL_MISSING || f.availability == PAS_AVAIL_OFFLINE)
            worst = f.availability;
        else if (f.availability == PAS_AVAIL_MODIFIED && worst == PAS_AVAIL_UNCHANGED)
            worst = PAS_AVAIL_MODIFIED;
    }
    if (worst == PAS_AVAIL_UNCHANGED)
        strcpy(row->status, "available");
    else
        snprintf(row->status, sizeof(row->status), "%s", name_of(availability_names, 5, worst));
    text_add(&t, "\nLibrary verdict: %s\n", (const char *)PasStatusText(PasGetLeaseStatus(lease)));
    if (conventional && supports_conventional_admin()) {
        struct PasLeaseOrigin origin = {.size = sizeof(origin)};
        if (PasGetLeaseOrigin(lease, &origin) == PAS_OK) {
            char token[65];
            row->has_placement = TRUE;
            row->placement = origin.placement;
            hex(origin.placement.digest, token);
            text_add(&t, "Catalog root: %s\nPlacement: %s\n", s(origin.root), token);
        }
    }
    row->details = t.data;
}

static void show_message(const char *text)
{
    set(message, MUIA_Text_Contents, (IPTR)text);
}

static void refresh(void)
{
    struct PasCatalog *catalog;
    struct PasEnumeration *enumeration;
    static char line[160];

    set(list, MUIA_List_Quiet, TRUE);
    DoMethod(list, MUIM_List_Clear);
    set(details, MUIA_Floattext_Text, (IPTR)"");
    free_rows();

    LONG status = open_catalog(&catalog);
    if (status == PAS_UNAVAILABLE) {
        show_message(conventional ? "\33cNo conventional catalog root is available." :
                                    "\33cNo catalog: the PASSARELA: assign is not available.");
        set(list, MUIA_List_Quiet, FALSE);
        return;
    }
    if (status != PAS_OK) {
        snprintf(line, sizeof(line), "\33cThe catalog cannot be opened: %s.",
                 (const char *)PasStatusText(status));
        show_message(line);
        set(list, MUIA_List_Quiet, FALSE);
        return;
    }
    status = PasEnumerate(catalog, &enumeration);
    if (status == PAS_OK) {
        struct PasEntry entry = {sizeof(entry)};
        ULONG count = 0;
        while (PasGetEntry(enumeration, count, &entry) == PAS_OK)
            ++count;
        rows = count ? AllocVec(sizeof(*rows) * count, MEMF_ANY | MEMF_CLEAR) : NULL;
        for (ULONG i = 0; rows && i < count && PasGetEntry(enumeration, i, &entry) == PAS_OK; ++i) {
            struct Row *row = &rows[row_count++];
            char digest[65];
            hex(entry.id.digest, digest);
            snprintf(row->key, sizeof(row->key), "%s", entry.alias ? (const char *)entry.alias : digest);
            snprintf(row->name, sizeof(row->name), "%s",
                     entry.alias ? (const char *)entry.alias : digest);
            if (!entry.alias)
                row->name[12] = 0;
            struct PasLease *lease;
            LONG resolved = PasResolve(catalog, (CONST_STRPTR)row->key, PAS_RESOLVE_ANY_STATE, NULL, &lease);
            if (resolved == PAS_OK) {
                describe(lease, row);
                PasReleaseLease(lease);
            } else {
                snprintf(row->status, sizeof(row->status), "%s", (const char *)PasStatusText(resolved));
            }
            DoMethod(list, MUIM_List_InsertSingle, (IPTR)row, MUIV_List_Insert_Bottom);
        }
        PasFreeEnumeration(enumeration);
        if (row_count == 0)
            show_message("\33cThe catalog is empty. Register packages with the Passarela command.");
        else {
            snprintf(line, sizeof(line), "\33c%lu package%s in %s", (unsigned long)row_count,
                     row_count == 1 ? "" : "s", selected_root ? s(selected_root) :
                     (conventional ? "MODELS:" : "PASSARELA:"));
            show_message(line);
        }
    } else {
        snprintf(line, sizeof(line), "\33cThe catalog cannot be listed: %s.", (const char *)PasStatusText(status));
        show_message(line);
    }
    PasCloseCatalog(catalog);
    set(list, MUIA_List_Quiet, FALSE);
}

static struct Row *selected(void)
{
    struct Row *row = NULL;
    DoMethod(list, MUIM_List_GetEntry, MUIV_List_GetEntry_Active, (IPTR)&row);
    return row;
}

static void show_statistics(void)
{
    static char text[1440];
    struct Row *row = selected();
    snprintf(text, sizeof(text),
             "\33bExecution statistics\33n\n"
             "Model: %s\n\n"
             "%s\n\n"
             "Load time               %s\n"
             "First-token latency     %s\n"
             "Generation throughput   %s\n"
             "Peak working memory     %s\n"
             "Sessions completed      %s\n",
             row ? row->name : "No model selected",
             statistics_demo ? "DEMONSTRATION DATA - simulated example, not measured"
                             : "Unavailable - execution statistics are not collected in this release",
             statistics_demo ? "1.28 s" : "Unavailable",
             statistics_demo ? "184 ms" : "Unavailable",
             statistics_demo ? "12.4 tokens/s" : "Unavailable",
             statistics_demo ? "186 MiB" : "Unavailable",
             statistics_demo ? "12 (simulated)" : "Unavailable");
    set(statistics, MUIA_Floattext_Text, (IPTR)text);
}

static void show_selected(void)
{
    struct Row *row = selected();
    set(details, MUIA_Floattext_Text, (IPTR)(row && row->details ? row->details : ""));
    set(assess_button, MUIA_Disabled, row == NULL);
    set(verify_button, MUIA_Disabled, row == NULL);
    BOOL admin = row && conventional && selected_root && supports_conventional_admin();
    set(unregister_button, MUIA_Disabled, !admin);
    set(delete_button, MUIA_Disabled, !admin);
    set(placement_button, MUIA_Disabled, !admin);
    set(forget_button, MUIA_Disabled, !admin);
    show_statistics();
}

/* Asks the engine about every file of the selected package and appends
 * the answers to its details. */
static void assess(void)
{
    struct Row *row = selected();
    struct PasCatalog *catalog;
    if (!row || open_catalog(&catalog) != PAS_OK)
        return;
    set(app, MUIA_Application_Sleep, TRUE);
    struct PasLease *lease;
    struct Text t = {0};
    text_add(&t, "%s", row->details ? row->details : "");
    if (resolve_row(catalog, row, PAS_RESOLVE_ANY_STATE, &lease) == PAS_OK) {
        struct PasPackageInfo info = {sizeof(info)};
        PasGetPackageInfo(lease, &info);
        text_add(&t, "\n\33bCompatibility\33n\n");
        for (ULONG i = 0; i < info.file_count; ++i) {
            struct PasFileInfo f = {sizeof(f)};
            struct PasAssessment a = {sizeof(a)};
            PasGetFileInfo(lease, i, &f);
            LONG status = PasAssess(lease, i, NULL, &a);
            if (status != PAS_OK) {
                text_add(&t, "%s: %s\n", s(f.name), (const char *)PasStatusText(status));
                continue;
            }
            text_add(&t, "%s: \33b%s\33n, %s\n", s(f.name), name_of(assess_names, 4, a.result), s(a.reason));
            if (a.engine)
                text_add(&t, "   Engine: %s %u.%u, %s%s%s\n", s(a.engine), a.engine_version,
                         a.engine_revision, s(a.backend), a.profile ? " " : "", a.profile ? (const char *)a.profile : "");
            if (a.flags & PAS_ASSESSED_METADATA)
                text_add(&t, "   Model: %s, %lu layers, embedding %lu, %lu heads (%lu KV), vocabulary %llu\n",
                         a.architecture, (unsigned long)a.layers, (unsigned long)a.embedding,
                         (unsigned long)a.heads, (unsigned long)a.kv_heads, (unsigned long long)a.vocabulary);
            if (a.flags & PAS_ASSESSED_ESTIMATE) {
                char model[24], session[24];
                size_text(a.model_bytes, model, sizeof(model));
                size_text(a.session_bytes, session, sizeof(session));
                text_add(&t, "   Estimate: model %s, session %s", model, session);
                if (a.context_length)
                    text_add(&t, " at context %lu", (unsigned long)a.context_length);
                text_add(&t, "\n");
            }
            if (a.flags & PAS_ASSESSED_CONDITION) {
                char available[24];
                size_text(a.available_bytes, available, sizeof(available));
                text_add(&t, "   Now: %s free, verdict \33b%s\33n\n", available, name_of(verdict_names, 4, a.verdict));
            }
        }
        PasReleaseLease(lease);
    }
    PasCloseCatalog(catalog);
    if (t.data) {
        FreeVec(row->details);
        row->details = t.data;
    }
    show_selected();
    set(app, MUIA_Application_Sleep, FALSE);
}

static void next_placement(void)
{
    struct Row *row = selected();
    struct PasCatalog *catalog;
    if (!row || open_catalog(&catalog) != PAS_OK)
        return;
    struct PasPlacements placements = {.size = sizeof(placements)};
    LONG status = PasGetPlacements(catalog, (CONST_STRPTR)row->key, &placements);
    if (status == PAS_OK && placements.count < 2)
        show_message("This package has one location.");
    if (status == PAS_OK && placements.count >= 2) {
        ULONG next = 0;
        for (ULONG i = 0; i < placements.count; ++i) {
            if (!memcmp(placements.ids[i].digest, row->placement.digest, sizeof(row->placement.digest))) {
                next = (i + 1) % placements.count;
                break;
            }
        }
        struct PasLease *lease;
        status = PasResolveAt(catalog, (CONST_STRPTR)row->key, &placements.ids[next],
                              PAS_RESOLVE_ANY_STATE, NULL, &lease);
        if (status == PAS_OK) {
            FreeVec(row->details);
            row->details = NULL;
            row->format[0] = 0;
            describe(lease, row);
            PasReleaseLease(lease);
            show_selected();
            DoMethod(list, MUIM_List_Redraw, MUIV_List_Redraw_Active);
        }
    }
    PasCloseCatalog(catalog);
    if (status != PAS_OK)
        show_message((const char *)PasStatusText(status));
}

static void administer(IPTR action)
{
    struct Row *row = selected();
    struct PasCatalog *catalog;
    if (!row || open_catalog(&catalog) != PAS_OK)
        return;
    struct PasLease *lease;
    ULONG flags = PAS_RESOLVE_ANY_STATE | (action == ID_VERIFY ? PAS_RESOLVE_VERIFY : 0);
    LONG status = resolve_row(catalog, row, flags, &lease);
    if (status == PAS_OK && action == ID_VERIFY) {
        FreeVec(row->details);
        row->details = NULL;
        row->format[0] = 0;
        describe(lease, row);
        status = PasGetLeaseStatus(lease);
        PasReleaseLease(lease);
        show_selected();
    } else if (status == PAS_OK) {
        struct PasPackageInfo package = {.size = sizeof(package)};
        struct PasLeaseOrigin origin = {.size = sizeof(origin)};
        status = PasGetPackageInfo(lease, &package);
        if (status == PAS_OK && (action == ID_DELETE || action == ID_FORGET))
            status = PasGetLeaseOrigin(lease, &origin);
        struct Text prompt = {0};
        char alias[sizeof(row->key)];
        snprintf(alias, sizeof(alias), "%s", s(package.alias));
        if (status == PAS_OK && action == ID_DELETE) {
            text_add(&prompt, "Permanently delete files from this placement?\nShared files will be preserved.\n\n");
            for (ULONG i = 0; i < package.file_count; ++i) {
                struct PasFileInfo file = {.size = sizeof(file)};
                if (PasGetFileInfo(lease, i, &file) == PAS_OK)
                    text_add(&prompt, "%s\n", s(file.path));
            }
        } else if (status == PAS_OK && action == ID_FORGET) {
            text_add(&prompt, "Forget this location if a file is confirmed missing?\n"
                              "Files and other locations will be preserved.");
        } else if (status == PAS_OK) {
            text_add(&prompt, "Remove the catalog registration for %s?\nThe files will be preserved.", alias);
        }
        PasReleaseLease(lease);
        if (status == PAS_OK && prompt.data) {
            IPTR request_args[] = {(IPTR)prompt.data};
            const char *button = action == ID_DELETE ? "Delete|Cancel" :
                                 action == ID_FORGET ? "Forget|Cancel" : "Unregister|Cancel";
            if (MUI_RequestA(app, window, 0, (STRPTR)"Passarela", (STRPTR)button,
                             (STRPTR)"%s", request_args) == 1) {
                if (action == ID_DELETE)
                    status = PasDeletePlacement(catalog, &package.id, &origin.placement);
                else if (action == ID_FORGET)
                    status = PasForgetMissingPlacement(catalog, (CONST_STRPTR)alias, &origin.placement);
                else
                    status = PasUnregister(catalog, (CONST_STRPTR)alias);
                refresh();
            }
        }
        FreeVec(prompt.data);
    }
    PasCloseCatalog(catalog);
    if (status != PAS_OK)
        show_message((const char *)PasStatusText(status));
}

static IPTR add_discovered(struct Hook *hook, APTR object, APTR message)
{
    (void)hook;
    (void)object;
    const struct PasDiscoveredFile *candidate = message;
    DoMethod(discovered_list, MUIM_List_InsertSingle, (IPTR)candidate->path, MUIV_List_Insert_Bottom);
    return (SetSignal(0, 0) & SIGBREAKF_CTRL_C) != 0;
}

static void discover_models(void)
{
    struct PasCatalog *catalog;
    DoMethod(discovered_list, MUIM_List_Clear);
    if (!conventional || !supports_conventional_admin()) {
        show_message("File discovery is available in conventional mode.");
        return;
    }
    LONG status = open_catalog(&catalog);
    if (status == PAS_OK) {
        struct Hook hook = {.h_Entry = (HOOKFUNC)add_discovered};
        status = PasDiscoverConventional(catalog, &hook);
        PasCloseCatalog(catalog);
    }
    if (status == PAS_OK)
        show_message("Discovered paths are candidates. Select one to register or delete it.");
    else
        show_message((const char *)PasStatusText(status));
}

static void administer_discovered(BOOL remove)
{
    CONST_STRPTR path = NULL;
    DoMethod(discovered_list, MUIM_List_GetEntry, MUIV_List_GetEntry_Active, (IPTR)&path);
    if (!path) {
        show_message("Select a discovered file first.");
        return;
    }
    struct PasCatalog *catalog;
    LONG status = open_catalog(&catalog);
    if (status != PAS_OK) {
        show_message((const char *)PasStatusText(status));
        return;
    }
    if (remove) {
        IPTR arguments[] = {(IPTR)path};
        if (MUI_RequestA(app, window, 0, (STRPTR)"Delete discovered file",
                         (STRPTR)"Delete|Cancel", (STRPTR)"Permanently delete %s?", arguments) == 1) {
            status = PasDeleteDiscovered(catalog, path);
        } else {
            status = PAS_CANCELED;
        }
    } else if (!selected_root) {
        show_message("Choose a physical catalog with ROOT= before registering.");
        PasCloseCatalog(catalog);
        return;
    } else {
        IPTR alias = 0;
        GetAttr(MUIA_String_Contents, alias_input, &alias);
        if (!alias || !*(const char *)alias) {
            show_message("Enter a catalog alias for the file.");
            PasCloseCatalog(catalog);
            return;
        }
        struct PasFileSpec file = {.size = sizeof(file), .path = path,
                                   .role = (CONST_STRPTR)"weights"};
        struct PasPackageSpec package = {.size = sizeof(package), .alias = (CONST_STRPTR)alias,
                                         .file_count = 1, .files = &file};
        struct PasPackageId id;
        status = PasRegister(catalog, &package, NULL, &id);
    }
    PasCloseCatalog(catalog);
    if (status == PAS_OK) {
        refresh();
        discover_models();
        show_selected();
    } else if (status != PAS_CANCELED) {
        show_message((const char *)PasStatusText(status));
    }
}

/* ---- list display ---- */

/* MUIA_List_DisplayHook: object is the column array, message the entry
 * (NULL for the title row). */
static IPTR display_function(struct Hook *hook, APTR object, APTR message)
{
    char **columns = object;
    struct Row *row = message;
    (void)hook;
    if (!row) {
        columns[0] = "\33bName";
        columns[1] = "\33bFormat";
        columns[2] = "\33bModality";
        columns[3] = "\33bSize";
        columns[4] = "\33bStatus";
    } else {
        columns[0] = row->name;
        columns[1] = row->format[0] ? row->format : "-";
        columns[2] = row->modality[0] ? row->modality : "-";
        columns[3] = row->size[0] ? row->size : "-";
        columns[4] = row->status;
    }
    return 0;
}

static struct Hook display_hook = {{NULL, NULL}, (HOOKFUNC)display_function, NULL, NULL};

int main(void)
{
    IPTR args[6] = {0};
    struct RDArgs *rd = ReadArgs((CONST_STRPTR)"SELECT/K,ASSESS/S,CONVENTIONAL/S,ROOT/K,STATS/S,DEMO/S",
                                args, NULL);
    if (!rd) {
        PrintFault(IoErr(), (CONST_STRPTR)"Passarela");
        return RETURN_FAIL;
    }
    PassarelaBase = OpenLibrary((CONST_STRPTR)PASSARELA_NAME, 0);
    if (!PassarelaBase) {
        PutStr((CONST_STRPTR)"Passarela: passarela.library is not available\n");
        FreeArgs(rd);
        return RETURN_FAIL;
    }

    conventional = args[2] != 0;
    selected_root = (CONST_STRPTR)args[3];
    statistics_demo = args[5] != 0;

    app = ApplicationObject,
        MUIA_Application_Title, (IPTR)"Passarela",
        MUIA_Application_Version, (IPTR)version,
        MUIA_Application_Description, (IPTR)"Local model catalog",
        MUIA_Application_Base, (IPTR)"PASSARELA",
        SubWindow, window = WindowObject,
            MUIA_Window_Title, (IPTR)"Passarela - local models",
            MUIA_Window_ID, MAKE_ID('P', 'A', 'S', '1'),
            MUIA_Window_Width, MUIV_Window_Width_Visible(80),
            MUIA_Window_Height, MUIV_Window_Height_Visible(80),
            WindowContents, VGroup,
                Child, message = TextObject,
                    TextFrame,
                    MUIA_Background, MUII_TextBack,
                    MUIA_Text_Contents, (IPTR)"",
                End,
                Child, ListviewObject,
                    MUIA_Weight, 40,
                    MUIA_Listview_List, list = ListObject,
                        InputListFrame,
                        MUIA_List_Title, TRUE,
                        MUIA_List_Format, (IPTR)"BAR,BAR,BAR,P=\33r BAR,",
                        MUIA_List_DisplayHook, (IPTR)&display_hook,
                    End,
                End,
                Child, pages = RegisterObject,
                    MUIA_Register_Titles, (IPTR)page_titles,
                    MUIA_Weight, 60,
                    Child, VGroup,
                        Child, ListviewObject,
                            MUIA_Listview_Input, FALSE,
                            MUIA_Listview_List, details = FloattextObject,
                                ReadListFrame,
                                MUIA_Floattext_Text, (IPTR)"",
                            End,
                        End,
                        Child, HGroup,
                            Child, refresh_button = SimpleButton("_Refresh"),
                            Child, assess_button = SimpleButton("_Assess compatibility"),
                            Child, verify_button = SimpleButton("_Verify checksum"),
                            Child, placement_button = SimpleButton("_Next location"),
                        End,
                        Child, HGroup,
                            Child, forget_button = SimpleButton("_Forget missing location"),
                            Child, unregister_button = SimpleButton("_Unregister"),
                            Child, delete_button = SimpleButton("_Delete files"),
                        End,
                    End,
                    Child, VGroup,
                        Child, ListviewObject,
                            MUIA_Listview_List, discovered_list = ListObject,
                                InputListFrame,
                                MUIA_List_ConstructHook, MUIV_List_ConstructHook_String,
                                MUIA_List_DestructHook, MUIV_List_DestructHook_String,
                            End,
                        End,
                        Child, HGroup,
                            Child, Label("Alias"),
                            Child, alias_input = StringObject,
                                StringFrame,
                                MUIA_String_MaxLen, 129,
                            End,
                            Child, register_file_button = SimpleButton("Register file"),
                        End,
                        Child, HGroup,
                            Child, discovery_button = SimpleButton("Refresh discovered files"),
                            Child, delete_file_button = SimpleButton("Delete selected file"),
                        End,
                    End,
                    Child, VGroup,
                        Child, ListviewObject,
                            MUIA_Listview_Input, FALSE,
                            MUIA_Listview_List, statistics = FloattextObject,
                                ReadListFrame,
                                MUIA_Floattext_Text, (IPTR)"",
                            End,
                        End,
                        Child, demo_button = SimpleButton("Toggle simulated example"),
                    End,
                End,
            End,
        End,
    End;

    if (!app) {
        PutStr((CONST_STRPTR)"Passarela: the window cannot be created\n");
        CloseLibrary(PassarelaBase);
        FreeArgs(rd);
        return RETURN_FAIL;
    }

    DoMethod(window, MUIM_Notify, MUIA_Window_CloseRequest, TRUE, (IPTR)app, 2,
             MUIM_Application_ReturnID, MUIV_Application_ReturnID_Quit);
    DoMethod(refresh_button, MUIM_Notify, MUIA_Pressed, FALSE, (IPTR)app, 2,
             MUIM_Application_ReturnID, ID_REFRESH);
    DoMethod(assess_button, MUIM_Notify, MUIA_Pressed, FALSE, (IPTR)app, 2,
             MUIM_Application_ReturnID, ID_ASSESS);
    DoMethod(verify_button, MUIM_Notify, MUIA_Pressed, FALSE, (IPTR)app, 2,
             MUIM_Application_ReturnID, ID_VERIFY);
    DoMethod(unregister_button, MUIM_Notify, MUIA_Pressed, FALSE, (IPTR)app, 2,
             MUIM_Application_ReturnID, ID_UNREGISTER);
    DoMethod(delete_button, MUIM_Notify, MUIA_Pressed, FALSE, (IPTR)app, 2,
             MUIM_Application_ReturnID, ID_DELETE);
    DoMethod(placement_button, MUIM_Notify, MUIA_Pressed, FALSE, (IPTR)app, 2,
             MUIM_Application_ReturnID, ID_PLACEMENT);
    DoMethod(forget_button, MUIM_Notify, MUIA_Pressed, FALSE, (IPTR)app, 2,
             MUIM_Application_ReturnID, ID_FORGET);
    DoMethod(discovery_button, MUIM_Notify, MUIA_Pressed, FALSE, (IPTR)app, 2,
             MUIM_Application_ReturnID, ID_DISCOVER);
    DoMethod(register_file_button, MUIM_Notify, MUIA_Pressed, FALSE, (IPTR)app, 2,
             MUIM_Application_ReturnID, ID_REGISTER_FILE);
    DoMethod(delete_file_button, MUIM_Notify, MUIA_Pressed, FALSE, (IPTR)app, 2,
             MUIM_Application_ReturnID, ID_DELETE_FILE);
    DoMethod(demo_button, MUIM_Notify, MUIA_Pressed, FALSE, (IPTR)app, 2,
             MUIM_Application_ReturnID, ID_DEMO);
    DoMethod(list, MUIM_Notify, MUIA_List_Active, MUIV_EveryTime, (IPTR)app, 2,
             MUIM_Application_ReturnID, ID_SELECT);
    set(assess_button, MUIA_Disabled, TRUE);
    BOOL discover_supported = conventional && supports_conventional_admin();
    set(discovery_button, MUIA_Disabled, !discover_supported);
    set(register_file_button, MUIA_Disabled, !discover_supported || !selected_root);
    set(delete_file_button, MUIA_Disabled, !discover_supported);

    set(window, MUIA_Window_Open, TRUE);
    IPTR opened = FALSE;
    GetAttr(MUIA_Window_Open, window, &opened);
    if (!opened) {
        PutStr((CONST_STRPTR)"Passarela: the window cannot be opened\n");
        MUI_DisposeObject(app);
        CloseLibrary(PassarelaBase);
        FreeArgs(rd);
        return RETURN_FAIL;
    }
    refresh();
    show_selected();
    if (args[0]) {
        for (ULONG i = 0; i < row_count; ++i)
            if (!strcmp(rows[i].key, (const char *)args[0]) || !strcmp(rows[i].name, (const char *)args[0]))
                set(list, MUIA_List_Active, i);
        show_selected();
        if (args[1])
            assess();
    }
    if (args[4])
        set(pages, MUIA_Group_ActivePage, 2);
    if (statistics_demo)
        PutStr((CONST_STRPTR)"E3 STATISTICS DEMONSTRATION\n");
    Printf((CONST_STRPTR)"E3 CATALOG ROWS %ld\n", (LONG)row_count);
    PutStr((CONST_STRPTR)"E3 WINDOW OPEN\n");
    Flush(Output());

    ULONG signals = 0;
    for (;;) {
        IPTR id = DoMethod(app, MUIM_Application_NewInput, (IPTR)&signals);
        if (id == (IPTR)MUIV_Application_ReturnID_Quit)
            break;
        if (id == ID_REFRESH) {
            refresh();
            show_selected();
        }
        else if (id == ID_ASSESS)
            assess();
        else if (id == ID_SELECT)
            show_selected();
        else if (id == ID_PLACEMENT)
            next_placement();
        else if (id == ID_VERIFY || id == ID_UNREGISTER || id == ID_DELETE || id == ID_FORGET)
            administer(id);
        else if (id == ID_DISCOVER)
            discover_models();
        else if (id == ID_REGISTER_FILE || id == ID_DELETE_FILE)
            administer_discovered(id == ID_DELETE_FILE);
        else if (id == ID_DEMO) {
            statistics_demo = !statistics_demo;
            show_statistics();
        }
        if (signals) {
            signals = Wait(signals | SIGBREAKF_CTRL_C);
            if (signals & SIGBREAKF_CTRL_C)
                break;
        }
    }

    set(window, MUIA_Window_Open, FALSE);
    MUI_DisposeObject(app);
    free_rows();
    CloseLibrary(PassarelaBase);
    FreeArgs(rd);
    PutStr((CONST_STRPTR)"E3 QUIT CLEAN\n");
    return RETURN_OK;
}
