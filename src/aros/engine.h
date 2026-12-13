#ifndef PASSARELA_ENGINE_H
#define PASSARELA_ENGINE_H

/* Internal: optional execution-engine adapter (E2). */
#include <libraries/passarela.h>

/* Fills *assessment (its size already checked) for the file at path with
 * the given Passarela format token. PAS_OK when the assessment is filled,
 * including when no engine is available. */
LONG pas_engine_assess(CONST_STRPTR path, CONST_STRPTR format, struct PasAssessment *assessment);

#endif
