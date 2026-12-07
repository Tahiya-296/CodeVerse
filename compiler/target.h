#ifndef CODEVERSE_TARGET_H
#define CODEVERSE_TARGET_H

#include "tac.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct TargetProgram TargetProgram;

/* Lower TAC to VM instructions. The result owns its instructions. */
TacRuntimeStatus target_program_generate(const TacProgram *tac, TargetProgram **out,
                                         TacRuntimeDiagnostic *diagnostic);
void target_program_dispose(TargetProgram *program);
bool target_program_write(FILE *stream, const TargetProgram *program);
TacRuntimeStatus target_program_execute(const TargetProgram *program, FILE *output,
                                        TacRuntimeDiagnostic *diagnostic);

#ifdef __cplusplus
}
#endif
#endif
