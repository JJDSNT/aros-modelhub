/* Consumer path helper, libpasinference.a (ISSUE-0001 E2). See
 * <passarela/inference.h>. Client code: it uses only the public APIs of
 * passarela.library and inference.library. */

#define __PASSARELA_NOLIBBASE__
#define __INFERENCE_NOLIBBASE__
#include <proto/exec.h>
#include <proto/inference.h>
#include <proto/passarela.h>

#include <passarela/inference.h>

#include <string.h>

static ULONG engine_format(CONST_STRPTR format)
{
    if (format && !strcmp((const char *)format, "gguf"))
        return INF_FORMAT_GGUF_V3;
    if (format && !strcmp((const char *)format, "ort"))
        return INF_FORMAT_ORT;
    return 0;
}

LONG pas_inf_find_file(struct Library *PassarelaBase, struct PasLease *lease, CONST_STRPTR role,
                       ULONG *index, struct PasFileInfo *info)
{
    if (!lease || !role || !index || !info)
        return PAS_INVALID;
    for (ULONG i = 0;; ++i) {
        LONG status = PasGetFileInfo(lease, i, info);
        if (status != PAS_OK)
            return status;
        if (info->role && !strcmp((const char *)info->role, (const char *)role)) {
            *index = i;
            return PAS_OK;
        }
    }
}

/* The first weights file with an engine format, else the only file with one. */
static LONG select_file(struct Library *PassarelaBase, struct PasLease *lease, ULONG *index,
                        struct PasFileInfo *selected)
{
    ULONG candidates = 0;
    for (ULONG i = 0;; ++i) {
        struct PasFileInfo info = {sizeof(info)};
        LONG status = PasGetFileInfo(lease, i, &info);
        if (status == PAS_NOT_FOUND)
            break;
        if (status != PAS_OK)
            return status;
        if (!engine_format(info.format))
            continue;
        if (info.role && !strcmp((const char *)info.role, "weights")) {
            *index = i;
            *selected = info;
            return PAS_OK;
        }
        if (!candidates++) {
            *index = i;
            *selected = info;
        }
    }
    return candidates == 1 ? PAS_OK : PAS_NOT_FOUND;
}

LONG pas_inf_load(struct Library *PassarelaBase, struct Library *InferenceBase,
                  struct PasCatalog *catalog, CONST_STRPTR name, ULONG resolve_flags,
                  struct PasInfModel *result)
{
    if (!PassarelaBase || !InferenceBase || !result)
        return PAS_INVALID;
    memset(result, 0, sizeof(*result));
    result->engine_status = INF_OK;
    struct PasLease *lease = NULL;
    LONG status = PasResolve(catalog, name, resolve_flags, NULL, &lease);
    if (status != PAS_OK)
        return status;
    struct PasFileInfo file = {sizeof(file)};
    ULONG index = 0;
    status = select_file(PassarelaBase, lease, &index, &file);
    if (status == PAS_OK && !file.path)
        status = PAS_UNAVAILABLE;
    if (status == PAS_OK) {
        result->assessment.size = sizeof(result->assessment);
        status = PasAssess(lease, index, NULL, &result->assessment);
    }
    if (status == PAS_OK && result->assessment.result == PAS_ASSESS_UNSUPPORTED)
        status = PAS_ENGINE;
    if (status == PAS_OK) {
        /* The assessment is advisory: admission at load time decides. */
        result->engine_status = InfLoadModelFile(INF_BACKEND_AUTO, engine_format(file.format),
                                                 file.path, &result->model);
        if (result->engine_status != INF_OK)
            status = PAS_ENGINE;
    }
    if (status != PAS_OK) {
        PasReleaseLease(lease);
        result->model = NULL;
        return status;
    }
    result->lease = lease;
    result->file_index = index;
    return PAS_OK;
}

void pas_inf_release(struct Library *PassarelaBase, struct Library *InferenceBase,
                     struct PasInfModel *model)
{
    if (!model)
        return;
    if (model->model)
        InfReleaseModel(model->model);
    model->model = NULL;
    if (model->lease)
        PasReleaseLease(model->lease);
    model->lease = NULL;
}
