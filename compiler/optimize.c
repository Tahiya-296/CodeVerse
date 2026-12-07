#include "tac_internal.h"

size_t tac_program_optimize(TacProgram *program)
{
    if (!program) return 0;
    size_t folded = 0;
    for (size_t i = 0; i < program->count; ++i) {
        Instruction *instruction = &program->items[i];
        if (instruction->kind != I_BINARY ||
            instruction->left.kind != O_INTEGER ||
            instruction->right.kind != O_INTEGER)
            continue;

        int32_t result;
        // Leave operations that would fail for the runtime to report if reached.
        if (tac_checked_binary(instruction->op, (int32_t)instruction->left.value,
                               (int32_t)instruction->right.value, &result) != TAC_RUNTIME_OK)
            continue;

        *instruction = (Instruction){I_MOVE, 0, instruction->dst, {O_INTEGER, result}, {0}};
        ++folded;
    }
    return folded;
}
