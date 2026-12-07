#ifndef CODEVERSE_SEMANTIC_H
#define CODEVERSE_SEMANTIC_H

#include "codeverse.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    TYPE_INT,
    TYPE_FLOAT,
    TYPE_BOOL,
    TYPE_ERROR
} DataType;

typedef struct {
    int symbol_id;
    char *name;
    DataType data_type;
    int scope_id;
    int declaration_line;
} Symbol;

typedef struct {
    int scope_id;
    int parent_scope_id;
    int depth;
} Scope;

typedef struct {
    const CvAst *node;
    DataType inferred_type;
    int resolved_symbol_id;
    /* Set for declaration/assignment nodes; otherwise -1. */
    int target_symbol_id;
} SemanticAnnotation;

typedef enum {
    SEM_ERROR,
    SEM_WARNING
} DiagnosticSeverity;

typedef struct {
    char *code;
    DiagnosticSeverity severity;
    char *message;
    int line;
    int column;
} SemanticDiagnostic;

typedef struct {
    int success;

    Symbol *symbols;
    int symbol_count;

    Scope *scopes;
    int scope_count;

    SemanticAnnotation *annotations;
    int annotation_count;

    SemanticDiagnostic *diagnostics;
    int diagnostic_count;
} SemanticResult;

/*
 * Analyze an AST V2 program. The returned result owns its arrays and copied
 * strings, but only borrows AST node pointers. Keep the AST alive until all
 * annotations and other AST consumers are finished. Returns NULL on allocation
 * failure.
 */
SemanticResult *semantic_analyze(const CvAst *root);

/* Release the result and its owned arrays/strings; never frees AST nodes. */
void semantic_result_dispose(SemanticResult *result);

/* Look up semantic metadata by the original AST node pointer or symbol ID. */
const SemanticAnnotation *semantic_get_annotation(
    const SemanticResult *result, const CvAst *node);
const Symbol *semantic_get_symbol(const SemanticResult *result, int symbol_id);

#ifdef __cplusplus
}
#endif

#endif
