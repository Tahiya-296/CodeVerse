#ifndef CODEVERSE_H
#define CODEVERSE_H

#include <stdbool.h>
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

#define CV_AST_VERSION 2

typedef enum { CV_LANG_C, CV_LANG_CPP, CV_LANG_JAVA } CvLanguage;

/* Zero is reserved for an uninitialized declaration type. */
typedef enum {
    CV_TYPE_INT = 1, CV_TYPE_FLOAT, CV_TYPE_BOOL
} CvType;

typedef struct {
    int first_line, first_column;
    int last_line, last_column;
} CvSpan;

typedef enum {
    CV_AST_PROGRAM, CV_AST_BLOCK, CV_AST_DECLARE, CV_AST_ASSIGN,
    CV_AST_IF, CV_AST_WHILE, CV_AST_RETURN, CV_AST_OUTPUT, CV_AST_INPUT,
    CV_AST_BINARY, CV_AST_UNARY, CV_AST_INTEGER, CV_AST_IDENTIFIER,
    CV_AST_TEXT, CV_AST_READ_INT,
    CV_AST_FLOAT, CV_AST_BOOL, CV_AST_FOR
} CvAstKind;

typedef enum {
    CV_OP_ADD, CV_OP_SUBTRACT, CV_OP_MULTIPLY, CV_OP_DIVIDE, CV_OP_REMAINDER,
    CV_OP_EQ, CV_OP_NE, CV_OP_LT, CV_OP_LE, CV_OP_GT, CV_OP_GE,
    CV_OP_POSITIVE, CV_OP_NEGATIVE,
    CV_OP_AND, CV_OP_OR, CV_OP_NOT
} CvOperator;

typedef struct CvAst CvAst;
struct CvAst {
    CvAstKind kind;
    CvSpan span;
    const CvAst *next;
    union {
        struct { CvLanguage language; const CvAst *body; } program;
        struct { const CvAst *statements; } block;
        struct {
            const char *name;
            const CvAst *initializer;
            CvType type;
        } declaration;
        struct { const char *name; const CvAst *value; } assignment;
        struct { const CvAst *condition, *then_branch, *else_branch; } conditional;
        struct { const CvAst *condition, *body; } loop;
        struct { const CvAst *value; } return_statement;
        struct { const CvAst *items; bool newline; } output;
        struct { const CvAst *targets; } input;
        struct { CvOperator op; const CvAst *left, *right; } binary;
        struct { CvOperator op; const CvAst *operand; } unary;
        const char *text; /* Integer and float spelling, identifier, or decoded output text. */
        bool boolean; /* CV_AST_BOOL */
        struct {
            const CvAst *initializer; /* Declaration or assignment. */
            const CvAst *condition; /* Required expression. */
            const CvAst *update; /* Assignment. */
            const CvAst *body;
        } for_statement;
    } as;
};

typedef enum {
    CV_DIAGNOSTIC_NONE, CV_DIAGNOSTIC_LEXICAL, CV_DIAGNOSTIC_SYNTAX,
    CV_DIAGNOSTIC_RESOURCE, CV_DIAGNOSTIC_ARGUMENT
} CvDiagnosticStage;

typedef struct {
    CvDiagnosticStage stage;
    CvSpan span;
    char message[256];
} CvDiagnostic;

struct CvAllocation;
typedef struct {
    const CvAst *root;
    CvDiagnostic diagnostic;
    struct CvAllocation *storage;
} CvParseResult;

/* Pass a fresh result or one already disposed. The source only needs to live
   through this call. Use length in bytes, excluding any terminating NUL. */
bool cv_parse(CvLanguage language, const char *source, size_t length,
              CvParseResult *result);
void cv_parse_result_dispose(CvParseResult *result);

#ifdef __cplusplus
}
#endif

#endif
