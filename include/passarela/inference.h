#ifndef PASSARELA_INFERENCE_H
#define PASSARELA_INFERENCE_H

/* Consumer path from a Passarela package to inference.library (ISSUE-0001
 * E2, decision D8): resolve the alias to a lease, ask the engine, load the
 * leased file with InfLoadModelFile, run, then pas_inf_release releases
 * the model before the lease. If the caller creates sessions or submits
 * asynchronous work, finish and release them before calling pas_inf_release.
 *
 * Link with -lpasinference. The caller opens passarela.library and
 * inference.library (INF_E4_VERSION or later; the assessment needs
 * INF_MODEL_QUERY_VERSION) and passes the bases. */
#include <libraries/inference.h>
#include <libraries/passarela.h>

struct PasInfModel {
    struct PasLease *lease;     /* held until pas_inf_release */
    struct InfModel *model;
    ULONG file_index;           /* the package file that was loaded */
    struct PasAssessment assessment;
    LONG engine_status;         /* InfLoadModelFile result, INF_OK on success */
};

/* Resolves name (alias or package id) with resolve_flags, selects the file
 * to load (the first "weights" file with an engine format, or the only file
 * with one), assesses it, and loads it unless the engine reports it
 * unsupported. PAS_ENGINE when the engine refuses: see engine_status, or
 * assessment.result for a refusal before loading. On failure nothing is
 * held. */
LONG pas_inf_load(struct Library *PassarelaBase, struct Library *InferenceBase,
                  struct PasCatalog *catalog, CONST_STRPTR name, ULONG resolve_flags,
                  struct PasInfModel *result);

/* Finds the first file of the lease with the given role. */
LONG pas_inf_find_file(struct Library *PassarelaBase, struct PasLease *lease, CONST_STRPTR role,
                       ULONG *index, struct PasFileInfo *info);

/* Releases the model, then the lease. The caller must first release all
 * sessions and finish any asynchronous work retaining this model. */
void pas_inf_release(struct Library *PassarelaBase, struct Library *InferenceBase,
                     struct PasInfModel *model);

#endif
