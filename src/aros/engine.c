/* Optional execution-engine adapter (ISSUE-0001 E2, decision D8).
 *
 * inference.library owns parsing, compatibility, estimates and admission
 * (aros-inference ADR 0002). This adapter asks it through the model query,
 * InfQueryModelFileA (library version 7), and translates the answer into
 * Passarela's engine-neutral assessment. inference.library is opened only for
 * the call: Passarela never depends on it, works without it, and does not
 * keep it in memory. Nothing is persisted. */

#define __INFERENCE_NOLIBBASE__
#include <dos/dos.h>
#include <exec/libraries.h>
#include <proto/dos.h>
#include <proto/exec.h>
#include <proto/inference.h>

#include <libraries/passarela.h>

#include "../core/core.h"
#include "engine.h"

static const char engine_name[] = "inference.library";

/* Passarela format tokens with an Inference file format. */
static ULONG engine_format(CONST_STRPTR format)
{
    if (format && !pas_alias_compare((const char *)format, "gguf"))
        return INF_FORMAT_GGUF_V3;
    if (format && !pas_alias_compare((const char *)format, "ort"))
        return INF_FORMAT_ORT;
    return 0;
}

static CONST_STRPTR backend_name(ULONG backend)
{
    switch (backend) {
    case INF_BACKEND_LLAMA_CPU:
        return (CONST_STRPTR) "llama.cpp CPU";
    case INF_BACKEND_ORT_CPU:
        return (CONST_STRPTR) "ONNX Runtime CPU";
    case INF_BACKEND_NCNN_CPU:
        return (CONST_STRPTR) "ncnn CPU";
    case INF_BACKEND_SNN_CPU:
        return (CONST_STRPTR) "SNN CPU";
    }
    return NULL;
}

static CONST_STRPTR unsupported_reason(LONG reason)
{
    if (reason == INF_MALFORMED)
        return (CONST_STRPTR) "the engine rejects the file as malformed";
    return (CONST_STRPTR) "the engine does not support this model or format";
}

static ULONG verdict(ULONG engine_verdict)
{
    switch (engine_verdict) {
    case INF_VERDICT_ADMIT:
        return PAS_VERDICT_FITS;
    case INF_VERDICT_INSUFFICIENT:
        return PAS_VERDICT_INSUFFICIENT;
    case INF_VERDICT_BUSY:
        return PAS_VERDICT_BUSY;
    }
    return PAS_VERDICT_UNKNOWN;
}

static void translate(const struct InfModelReport *r, struct PasAssessment *a)
{
    a->backend = backend_name(r->backend);
    switch (r->support) {
    case INF_SUPPORT_YES:
        a->result = PAS_ASSESS_SUPPORTED;
        a->reason = (CONST_STRPTR) "supported by the engine";
        break;
    case INF_SUPPORT_NO:
        a->result = PAS_ASSESS_UNSUPPORTED;
        a->reason = unsupported_reason(r->reason);
        break;
    default:
        a->result = PAS_ASSESS_UNKNOWN;
        a->reason = (CONST_STRPTR) "the engine can tell only when it loads the model";
        break;
    }
    if (r->backend == INF_BACKEND_LLAMA_CPU && r->support != INF_SUPPORT_NO)
        a->profile = (CONST_STRPTR)(r->flags & INF_REPORT_PROFILE_AVX2 ? "avx2" : "scalar");
    if (r->flags & INF_REPORT_METADATA) {
        pas_copy(a->architecture, r->architecture, sizeof(a->architecture));
        a->architecture[sizeof(a->architecture) - 1] = 0;
        a->tensor_bytes = r->tensor_bytes;
        a->vocabulary = r->vocabulary;
        a->layers = r->layers;
        a->embedding = r->embedding;
        a->heads = r->heads;
        a->kv_heads = r->kv_heads;
        a->flags |= PAS_ASSESSED_METADATA;
    }
    if ((r->flags & INF_REPORT_ESTIMATE) && r->resource == INF_RESOURCE_SYSTEM_MEMORY) {
        a->context_length = r->context_length;
        a->model_bytes = r->model_bytes;
        a->model_contiguous_bytes = r->model_contiguous_bytes;
        a->session_bytes = r->session_bytes;
        a->flags |= PAS_ASSESSED_ESTIMATE;
    }
    if (r->flags & INF_REPORT_CONDITION) {
        a->available_bytes = r->available_bytes;
        a->largest_free_bytes = r->largest_free_bytes;
        a->verdict = verdict(r->verdict);
        a->flags |= PAS_ASSESSED_CONDITION;
    }
}

LONG pas_engine_assess(CONST_STRPTR path, CONST_STRPTR format, struct PasAssessment *a)
{
    const ULONG size = a->size;
    for (ULONG i = 0; i < sizeof(*a); ++i)
        ((UBYTE *)a)[i] = 0;
    a->size = size;
    DateStamp(&a->time);
    struct Library *InferenceBase =
        OpenLibrary((CONST_STRPTR)engine_name, INF_MODEL_QUERY_VERSION);
    if (!InferenceBase) {
        a->result = PAS_ASSESS_UNAVAILABLE;
        a->reason = (CONST_STRPTR) "inference.library 7 or later is not available";
        return PAS_OK;
    }
    a->engine = (CONST_STRPTR)engine_name;
    a->engine_version = InferenceBase->lib_Version;
    a->engine_revision = InferenceBase->lib_Revision;
    const ULONG engine = engine_format(format);
    LONG status = PAS_OK;
    if (!engine) {
        a->result = PAS_ASSESS_UNKNOWN;
        a->reason = (CONST_STRPTR) "the file's format has no engine mapping";
    } else if (!path) {
        status = PAS_UNAVAILABLE;
    } else {
        struct InfModelReport report;
        report.size = sizeof(report);
        LONG answer = InfQueryModelFileA(INF_BACKEND_AUTO, engine, path, &report, NULL);
        if (answer == INF_OK)
            translate(&report, a);
        else if (answer == INF_INVALID)
            status = PAS_UNAVAILABLE; /* the engine cannot read the file */
        else if (answer == INF_NO_MEMORY)
            status = PAS_NO_MEMORY;
        else
            status = PAS_IO;
    }
    CloseLibrary(InferenceBase);
    return status;
}
