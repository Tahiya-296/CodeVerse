#include "tac_internal.h"

#include <inttypes.h>
#include <stdlib.h>

static TacRuntimeStatus report(TacRuntimeDiagnostic *diagnostic,
                               TacRuntimeStatus status, const char *message)
{
    if (diagnostic) {
        diagnostic->status = status;
        snprintf(diagnostic->message, sizeof diagnostic->message, "%s", message);
    }
    return status;
}

TacRuntimeStatus target_program_generate(const TacProgram *tac, TargetProgram **out,
                                         TacRuntimeDiagnostic *diagnostic)
{
    if (out) *out = NULL;
    if (!tac || !out || tac->next_label < 0)
        return report(diagnostic, TAC_RUNTIME_INVALID_PROGRAM, "invalid TAC for target generation");

    size_t label_count = (size_t)tac->next_label;
    if (label_count > SIZE_MAX / sizeof(size_t) ||
        tac->count > SIZE_MAX / sizeof(TargetInstruction))
        return report(diagnostic, TAC_RUNTIME_OUT_OF_MEMORY, "target program is too large");

    size_t *labels = label_count ? malloc(label_count * sizeof *labels) : NULL;
    TargetProgram *program = calloc(1, sizeof *program);
    if (program && tac->count)
        program->items = malloc(tac->count * sizeof *program->items);

    TacRuntimeStatus status = TAC_RUNTIME_INVALID_PROGRAM;
    const char *message;
    if ((label_count && !labels) || !program || (tac->count && !program->items)) {
        status = TAC_RUNTIME_OUT_OF_MEMORY;
        message = "not enough memory for target instructions";
        goto failed;
    }

    for (size_t i = 0; i < label_count; ++i)
        labels[i] = SIZE_MAX;

    // Pass one counts executable instructions and records each label's address.
    size_t address = 0;
    for (size_t i = 0; i < tac->count; ++i) {
        const Instruction *instruction = &tac->items[i];
        if (instruction->kind != I_LABEL) {
            ++address;
            continue;
        }
        Operand label = instruction->dst;
        if (label.kind != O_LABEL || label.value < 0 || (uint64_t)label.value >= label_count) {
            message = "TAC contains an invalid label definition";
            goto failed;
        }
        if (labels[(size_t)label.value] != SIZE_MAX) {
            message = "TAC contains a duplicate label definition";
            goto failed;
        }
        labels[(size_t)label.value] = address;
    }

    // Pass two discards the labels and replaces jump labels with addresses.
    for (size_t i = 0; i < tac->count; ++i) {
        const Instruction *instruction = &tac->items[i];
        TargetInstruction target = {
            .op = instruction->op, .dst = instruction->dst,
            .left = instruction->left, .right = instruction->right
        };
        switch (instruction->kind) {
        case I_LABEL: continue;
        case I_DECLARE: target.code = T_DECLARE; break;
        case I_MOVE: target.code = T_MOVE; break;
        case I_BINARY: target.code = T_BINARY; break;
        case I_NEGATE: target.code = T_NEGATE; break;
        case I_PRINT: target.code = T_PRINT; break;
        case I_JUMP:
        case I_BRANCH: {
            Operand label = instruction->dst;
            if (label.kind != O_LABEL || label.value < 0 ||
                (uint64_t)label.value >= label_count || labels[(size_t)label.value] == SIZE_MAX) {
                message = "TAC jump references an undefined label";
                goto failed;
            }
            target.code = instruction->kind == I_JUMP ? T_JUMP : T_BRANCH;
            target.address = labels[(size_t)label.value];
            target.dst = (Operand){0};
            break;
        }
        default:
            message = "TAC contains an unsupported instruction";
            goto failed;
        }
        program->items[program->count++] = target;
    }

    free(labels);
    *out = program;
    return report(diagnostic, TAC_RUNTIME_OK, "");

failed:
    free(labels);
    target_program_dispose(program);
    return report(diagnostic, status, message);
}

void target_program_dispose(TargetProgram *program)
{
    if (program) {
        free(program->items);
        free(program);
    }
}

static bool write_operand(FILE *stream, Operand operand)
{
    switch (operand.kind) {
    case O_SYMBOL: return fprintf(stream, " s%" PRId64, operand.value) >= 0;
    case O_TEMP: return fprintf(stream, " t%" PRId64, operand.value) >= 0;
    case O_INTEGER: return fprintf(stream, " #%" PRId64, operand.value) >= 0;
    case O_LABEL: return false;
    }
    return false;
}

static const char *binary_mnemonic(int op)
{
    switch (op) {
    case '+': return "ADD";
    case '-': return "SUB";
    case '*': return "MUL";
    case '/': return "DIV";
    case '%': return "MOD";
    default: return NULL;
    }
}

bool target_program_write(FILE *stream, const TargetProgram *program)
{
    if (!stream || !program) return false;

    static const char *const branches[] = {"", "BEQ", "BNE", "BLT", "BLE", "BGT", "BGE"};
    for (size_t i = 0; i < program->count; ++i) {
        const TargetInstruction *x = &program->items[i];
        if (fprintf(stream, "%zu ", i) < 0) return false;
        bool ok = false;
        switch (x->code) {
        case T_DECLARE:
            ok = fputs("DECL", stream) >= 0 && write_operand(stream, x->dst);
            break;
        case T_MOVE:
            ok = fputs("MOV", stream) >= 0 && write_operand(stream, x->dst) &&
                 write_operand(stream, x->left);
            break;
        case T_BINARY: {
            const char *mnemonic = binary_mnemonic(x->op);
            ok = mnemonic && fputs(mnemonic, stream) >= 0 && write_operand(stream, x->dst) &&
                 write_operand(stream, x->left) && write_operand(stream, x->right);
            break;
        }
        case T_NEGATE:
            ok = fputs("NEG", stream) >= 0 && write_operand(stream, x->dst) &&
                 write_operand(stream, x->left);
            break;
        case T_PRINT:
            ok = fputs("PRINT", stream) >= 0 && write_operand(stream, x->left);
            break;
        case T_JUMP:
            ok = fprintf(stream, "JMP @%zu", x->address) >= 0;
            break;
        case T_BRANCH:
            ok = x->op >= 1 && x->op <= 6 && fputs(branches[x->op], stream) >= 0 &&
                 write_operand(stream, x->left) && write_operand(stream, x->right) &&
                 fprintf(stream, " @%zu", x->address) >= 0;
            break;
        }
        if (!ok || fputc('\n', stream) == EOF) return false;
    }
    return !ferror(stream);
}
