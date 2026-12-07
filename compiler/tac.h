#ifndef CODEVERSE_TAC_H
#define CODEVERSE_TAC_H

#include "semantic.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdio.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct TacProgram TacProgram;

typedef enum {
    TAC_STATUS_OK,
    TAC_STATUS_INVALID_ARGUMENT,
    TAC_STATUS_PARSE_FAILED,
    TAC_STATUS_SEMANTIC_FAILED,
    TAC_STATUS_MISSING_BINDING,
    TAC_STATUS_UNSUPPORTED_NODE,
    TAC_STATUS_UNINITIALIZED_DECLARATION,
    TAC_STATUS_SELF_REFERENCING_INITIALIZER,
    TAC_STATUS_INTEGER_RANGE,
    TAC_STATUS_OUT_OF_MEMORY
} TacStatus;

typedef struct {
    TacStatus status;
    CvSpan span;
    char message[256];
} TacDiagnostic;

/* parse_result and semantic must both describe a successful analysis of the
   same AST. They remain caller-owned and must live until this returns. */
TacStatus tac_generate(const CvParseResult *parse_result,
                       const SemanticResult *semantic,
                       TacProgram **out, TacDiagnostic *diagnostic);
void tac_program_dispose(TacProgram *program);
size_t tac_program_instruction_count(const TacProgram *program);
/* Writes the readable listing; returns false on stream error or bad arguments. */
bool tac_program_write(FILE *stream, const TacProgram *program);

#ifdef __cplusplus
}
#endif
#endif
