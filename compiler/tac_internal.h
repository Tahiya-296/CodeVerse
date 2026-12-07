#ifndef CODEVERSE_TAC_INTERNAL_H
#define CODEVERSE_TAC_INTERNAL_H

#include "target.h"
#include <stdint.h>

typedef enum { O_SYMBOL, O_TEMP, O_INTEGER, O_LABEL } OperandKind;
typedef struct { OperandKind kind; int64_t value; } Operand;

typedef enum { I_DECLARE, I_MOVE, I_BINARY, I_NEGATE, I_PRINT,
               I_LABEL, I_JUMP, I_BRANCH } InstructionKind;
typedef struct {
    InstructionKind kind;
    int op;
    Operand dst, left, right;
} Instruction;

struct TacProgram {
    Instruction *items;
    size_t count, capacity;
    int next_temp, next_label;
};

typedef enum { T_DECLARE, T_MOVE, T_BINARY, T_NEGATE, T_PRINT,
               T_JUMP, T_BRANCH } TargetOpcode;
typedef struct {
    TargetOpcode code;
    int op;
    Operand dst, left, right;
    size_t address;
} TargetInstruction;

struct TargetProgram {
    TargetInstruction *items;
    size_t count;
};

/* Use the same integer rules in the optimizer and interpreter. */
TacRuntimeStatus tac_checked_binary(int op, int32_t left, int32_t right,
                                    int32_t *result);

#endif
