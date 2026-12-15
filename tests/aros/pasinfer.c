/* E2 consumer path checks: Passarela package -> inference.library.
 *
 *   pasinfer language <alias> <direct path>
 *       Loads the package through pas_inf_load and generates greedily; loads
 *       the same file by its direct path and generates again. Both must
 *       give the golden SmolLM2 tokens of aros-inference E4 (scalar build).
 *   pasinfer piper <alias> <direct path> <binding>...
 *       Loads the Piper ORT package through pas_inf_load, reads the sample
 *       rate from the package's config file, renders every binding
 *       (<name>.in -> <name>.pcm), then renders it again from the direct
 *       path (<name>.direct.pcm). The outputs must be identical.
 *   pasinfer refused <alias>
 *       The engine reports the package unsupported: pas_inf_load fails with
 *       PAS_ENGINE and holds nothing.
 *
 * Every mode checks that the lease stays valid until pas_inf_release and
 * that both libraries can be expunged at the end (no lease, model or
 * catalog left). ROOT is PASSARELA:. */
#include <exec/execbase.h>
#include <exec/memory.h>
#include <proto/dos.h>
#include <proto/exec.h>
#include <proto/inference.h>
#include <proto/passarela.h>

#include <passarela/inference.h>

#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

struct Library *PassarelaBase, *InferenceBase;

#define CHECK(expr) do { if (!(expr)) { printf("E2 FAIL line %d\n", __LINE__); fflush(stdout); return 20; } } while (0)

static const char *const assess_names[] = {"unavailable", "supported", "unsupported", "unknown"};
static const char *const verdict_names[] = {"unknown", "fits", "insufficient", "busy"};

static void show(const char *label, const struct PasInfModel *m)
{
    const struct PasAssessment *a = &m->assessment;
    printf("%s file=%lu result=%s engine=%s %u.%u backend=%s profile=%s architecture=%s "
           "model_bytes=%llu session_bytes=%llu verdict=%s engine_status=%ld\n", label,
           (unsigned long)m->file_index, a->result < 4 ? assess_names[a->result] : "?",
           a->engine ? (const char *)a->engine : "-", (unsigned)a->engine_version,
           (unsigned)a->engine_revision, a->backend ? (const char *)a->backend : "-",
           a->profile ? (const char *)a->profile : "-",
           (a->flags & PAS_ASSESSED_METADATA) ? a->architecture : "-",
           (unsigned long long)a->model_bytes, (unsigned long long)a->session_bytes,
           a->verdict < 4 ? verdict_names[a->verdict] : "?", (long)m->engine_status);
    fflush(stdout);
}

static int expunged(const char *name)
{
    Forbid();
    int gone = FindName(&SysBase->LibList, (CONST_STRPTR)name) == NULL;
    Permit();
    return gone;
}

/* ---- language ---------------------------------------------------------- */

static const char prompt[] = "The capital of France is";
/* aros-inference tests/e4/integration-client.c, scalar build. */
static const ULONG golden[] = {
    7042, 30, 7042, 314, 260, 3995, 2240, 281, 4649, 284, 260, 1796, 29, 30489, 2240, 281
};
enum { TOKENS = sizeof(golden) / sizeof(golden[0]) };

static LONG take_partial(struct InfContext *context, const struct InfRequestID *id,
                         struct InfPartial *part, char *bytes, ULONG capacity)
{
    LONG status;
    while ((status = InfGetPartial(context, id, part, bytes, capacity)) == INF_EMPTY) {
        struct InfAsyncStatus state;
        if (InfPollRequest(context, id, &state) != INF_OK)
            return INF_EXECUTION_FAILED;
        if (state.phase == INF_ASYNC_TERMINAL)
            return InfGetPartial(context, id, part, bytes, capacity);
        Wait(InfCompletionSignal(context));
    }
    return status;
}

/* Generates TOKENS tokens from the prompt; returns 1 on success. */
static int generate(struct InfModel *model, ULONG *tokens, char *text, size_t text_size)
{
    struct InfSession *session = NULL;
    struct InfContext *context = NULL;
    struct InfRequestID id;
    struct InfPartial part;
    struct InfAsyncStatus status;
    char bytes[256];
    int ok = 0;
    size_t used = 0;
    text[0] = 0;
    struct InfGeneration options = {sizeof(options), prompt, sizeof(prompt) - 1, TOKENS};
    if (InfCreateSession(model, &session, NULL) != INF_OK || InfCreateContext(&context) != INF_OK ||
        InfSubmitGenerationA(context, session, &options, &id) != INF_OK)
        goto done;
    for (ULONG i = 0; i < TOKENS; ++i) {
        if (take_partial(context, &id, &part, bytes, sizeof(bytes)) != INF_OK ||
            part.sequence != i + 1 || InfAckPartial(context, &id, part.sequence) != INF_OK)
            goto done;
        tokens[i] = part.element_id;
        if (used + part.bytes < text_size) {
            memcpy(text + used, bytes, part.bytes);
            used += part.bytes;
            text[used] = 0;
        }
    }
    while (InfGetCompletion(context, &status) == INF_EMPTY)
        Wait(InfCompletionSignal(context));
    ok = status.status == INF_OK && InfAckCompletion(context, &id) == INF_OK &&
         InfReleaseRequest(context, &id) == INF_OK;
done:
    if (context && InfCloseContext(context) != INF_OK)
        ok = 0;
    if (session && InfReleaseSession(session) != INF_OK)
        ok = 0;
    return ok;
}

static int language(struct PasCatalog *catalog, const char *alias, const char *direct)
{
    struct PasInfModel m;
    ULONG resolved[TOKENS], loaded[TOKENS];
    char text[512];
    LONG status = pas_inf_load(PassarelaBase, InferenceBase, catalog, (CONST_STRPTR)alias, 0, &m);
    show("language resolved", &m);
    CHECK(status == PAS_OK && m.model && m.lease);
    CHECK(m.assessment.result == PAS_ASSESS_SUPPORTED &&
          !strcmp(m.assessment.architecture, "llama") && m.assessment.verdict == PAS_VERDICT_FITS);
    /* The lease is held while the engine owns the model. */
    CHECK(PasGetLeaseStatus(m.lease) == PAS_OK);
    CHECK(generate(m.model, resolved, text, sizeof(text)));
    printf("language resolved text=\"%s\"\n", text);
    CHECK(PasGetLeaseStatus(m.lease) == PAS_OK);
    pas_inf_release(PassarelaBase, InferenceBase, &m);
    CHECK(!m.lease && !m.model);

    struct InfModel *model = NULL;
    CHECK(InfLoadModelFile(INF_BACKEND_AUTO, INF_FORMAT_GGUF_V3, (CONST_STRPTR)direct, &model) == INF_OK);
    CHECK(generate(model, loaded, text, sizeof(text)));
    CHECK(InfReleaseModel(model) == INF_OK);
    printf("language direct text=\"%s\"\n", text);
    for (ULONG i = 0; i < TOKENS; ++i) {
        printf("token %lu resolved=%lu direct=%lu golden=%lu\n", (unsigned long)i,
               (unsigned long)resolved[i], (unsigned long)loaded[i], (unsigned long)golden[i]);
        CHECK(resolved[i] == loaded[i] && resolved[i] == golden[i]);
    }
    puts("E2 LANGUAGE PASS");
    return 0;
}

/* ---- piper ------------------------------------------------------------- */

enum { SAMPLE_RATE = 22050, MAX_SAMPLES = SAMPLE_RATE * 20, MAX_IDS = 256 };
static float waveform[MAX_SAMPLES];
static int16_t pcm[MAX_SAMPLES];

/* Reads "sample_rate": <n> from the voice's JSON config. */
static long config_sample_rate(const char *path)
{
    static char text[16384];
    FILE *file = fopen(path, "rb");
    if (!file)
        return -1;
    size_t bytes = fread(text, 1, sizeof(text) - 1, file);
    fclose(file);
    text[bytes] = 0;
    const char *key = strstr(text, "\"sample_rate\"");
    if (!key || !(key = strchr(key, ':')))
        return -1;
    return strtol(key + 1, NULL, 10);
}

/* Renders one binding (aros-inference apps/piper-pcm.c format: three FP32
 * scales, then int64 phoneme IDs) to 16-bit PCM. */
static int render(struct InfSession *session, const char *input_path, const char *output_path)
{
    float scales[3];
    int64_t ids[MAX_IDS];
    FILE *input = fopen(input_path, "rb");
    if (!input)
        return 0;
    int header = fread(scales, sizeof(scales), 1, input) == 1;
    ULONG bytes = fread(ids, 1, sizeof(ids), input);
    int valid = header && bytes && bytes % sizeof(ids[0]) == 0 && fgetc(input) == EOF;
    fclose(input);
    if (!valid)
        return 0;
    int64_t count = bytes / sizeof(ids[0]);
    struct InfNamedTensor in[] = {
        {(CONST_STRPTR)"input", {{INF_ELEMENT_INT64, INF_LAYOUT_CONTIGUOUS, 2, {1, (ULONG)count}, bytes, 8},
                                ids, bytes}},
        {(CONST_STRPTR)"input_lengths", {{INF_ELEMENT_INT64, INF_LAYOUT_CONTIGUOUS, 1, {1}, 8, 8},
                                        &count, 8}},
        {(CONST_STRPTR)"scales", {{INF_ELEMENT_FP32, INF_LAYOUT_CONTIGUOUS, 1, {3}, sizeof(scales), 4},
                                 scales, sizeof(scales)}},
    };
    struct InfNamedTensor out = {
        (CONST_STRPTR)"output", {{INF_ELEMENT_FP32, INF_LAYOUT_CONTIGUOUS, 0, {0}, 0, 0},
                                 waveform, sizeof(waveform)}
    };
    struct InfTensorRequest request = {sizeof(request), 3, 1, in, &out};
    const struct InfTensorInfo *info = &out.tensor.info;
    if (InfRunTensorRequestA(session, &request) != INF_OK || info->rank != 4)
        return 0;
    ULONG samples = info->dimensions[3];
    if (!samples || samples > MAX_SAMPLES || info->bytes != samples * sizeof(float))
        return 0;
    for (ULONG i = 0; i < samples; ++i) {
        float sample = waveform[i];
        if (!isfinite(sample))
            return 0;
        sample = sample > 1 ? 1 : sample < -1 ? -1 : sample;
        sample *= 32767;
        pcm[i] = (int16_t)(sample < 0 ? sample - 0.5f : sample + 0.5f);
    }
    FILE *output = fopen(output_path, "wb");
    if (!output)
        return 0;
    size_t written = fwrite(pcm, sizeof(pcm[0]), samples, output);
    if (fclose(output) || written != samples)
        return 0;
    printf("pcm %s ids=%lld samples=%lu\n", output_path, (long long)count, (unsigned long)samples);
    return 1;
}

/* Renders every binding with the model; suffix names the output. */
static int render_all(struct InfModel *model, char **bindings, int count, const char *suffix)
{
    struct InfSession *session = NULL;
    if (InfCreateSession(model, &session, NULL) != INF_OK)
        return 0;
    int ok = 1;
    for (int i = 0; ok && i < count; ++i) {
        char output[256];
        size_t length = strlen(bindings[i]);
        ok = length > 3 && !strcmp(bindings[i] + length - 3, ".in") &&
             snprintf(output, sizeof(output), "%.*s%s", (int)(length - 3), bindings[i], suffix) <
                 (int)sizeof(output) &&
             render(session, bindings[i], output);
    }
    return InfReleaseSession(session) == INF_OK && ok;
}

static int same_file(const char *a, const char *b)
{
    static char x[65536], y[65536];
    FILE *fa = fopen(a, "rb"), *fb = fopen(b, "rb");
    int same = fa && fb;
    while (same) {
        size_t na = fread(x, 1, sizeof(x), fa), nb = fread(y, 1, sizeof(y), fb);
        same = na == nb && !memcmp(x, y, na);
        if (!na)
            break;
    }
    if (fa)
        fclose(fa);
    if (fb)
        fclose(fb);
    return same;
}

static int piper(struct PasCatalog *catalog, const char *alias, const char *direct, char **bindings,
                 int count)
{
    struct PasInfModel m;
    LONG status = pas_inf_load(PassarelaBase, InferenceBase, catalog, (CONST_STRPTR)alias, 0, &m);
    show("piper resolved", &m);
    CHECK(status == PAS_OK && m.model && m.lease);
    CHECK(m.assessment.result == PAS_ASSESS_UNKNOWN && (m.assessment.flags & PAS_ASSESSED_ESTIMATE));
    struct PasFileInfo config = {sizeof(config)};
    ULONG index;
    CHECK(pas_inf_find_file(PassarelaBase, m.lease, (CONST_STRPTR) "config", &index, &config) == PAS_OK);
    long rate = config_sample_rate((const char *)config.path);
    printf("piper config %s sample_rate=%ld\n", (const char *)config.path, rate);
    CHECK(rate == SAMPLE_RATE);
    CHECK(render_all(m.model, bindings, count, ".pcm"));
    CHECK(PasGetLeaseStatus(m.lease) == PAS_OK);
    pas_inf_release(PassarelaBase, InferenceBase, &m);
    CHECK(!m.lease && !m.model);

    struct InfModel *model = NULL;
    CHECK(InfLoadModelFile(INF_BACKEND_AUTO, INF_FORMAT_ORT, (CONST_STRPTR)direct, &model) == INF_OK);
    CHECK(render_all(model, bindings, count, ".direct.pcm"));
    CHECK(InfReleaseModel(model) == INF_OK);
    for (int i = 0; i < count; ++i) {
        char a[256], b[256];
        size_t length = strlen(bindings[i]) - 3;
        snprintf(a, sizeof(a), "%.*s.pcm", (int)length, bindings[i]);
        snprintf(b, sizeof(b), "%.*s.direct.pcm", (int)length, bindings[i]);
        CHECK(same_file(a, b));
    }
    puts("E2 PIPER PASS");
    return 0;
}

static int refused(struct PasCatalog *catalog, const char *alias)
{
    struct PasInfModel m;
    LONG status = pas_inf_load(PassarelaBase, InferenceBase, catalog, (CONST_STRPTR)alias, 0, &m);
    show("refused", &m);
    CHECK(status == PAS_ENGINE && m.assessment.result == PAS_ASSESS_UNSUPPORTED && !m.model &&
          !m.lease && m.engine_status == INF_OK);
    puts("E2 REFUSED PASS");
    return 0;
}

int main(int argc, char **argv)
{
    CHECK(argc >= 3);
    PassarelaBase = OpenLibrary((CONST_STRPTR)PASSARELA_NAME, 0);
    InferenceBase = OpenLibrary((CONST_STRPTR) "inference.library", INF_MODEL_QUERY_VERSION);
    CHECK(PassarelaBase && InferenceBase);
    struct PasCatalog *catalog = NULL;
    struct TagItem options[] = {{PASA_Conventional, TRUE}, {TAG_DONE, 0}};
    BOOL conventional = argc > 3 && !strcmp(argv[argc - 1], "CONVENTIONAL");
    if (conventional)
        --argc;
    BOOL resident = argc > 3 && !strcmp(argv[argc - 1], "RESIDENT");
    if (resident)
        --argc;
    CHECK(PasOpenCatalog(conventional ? options : NULL, &catalog) == PAS_OK);
    int rc = 20;
    if (!strcmp(argv[1], "language") && argc == 4)
        rc = language(catalog, argv[2], argv[3]);
    else if (!strcmp(argv[1], "piper") && argc >= 5)
        rc = piper(catalog, argv[2], argv[3], argv + 4, argc - 4);
    else if (!strcmp(argv[1], "refused") && argc == 3)
        rc = refused(catalog, argv[2]);
    CHECK(PasCloseCatalog(catalog) == PAS_OK);
    if (!resident)
        RemLibrary(PassarelaBase);
    CloseLibrary(PassarelaBase);
    if (!resident)
        RemLibrary(InferenceBase);
    CloseLibrary(InferenceBase);
    if (resident) {
        CHECK(!expunged(PASSARELA_NAME) && !expunged("inference.library"));
        if (!rc)
            puts("E7 BOTH LIBRARIES RESIDENT");
        return rc;
    }
    /* Expunge succeeds only with no lease, catalog or model left. */
    CHECK(expunged(PASSARELA_NAME) && expunged("inference.library"));
    if (!rc)
        puts("E2 EXPUNGED PASS");
    return rc;
}
