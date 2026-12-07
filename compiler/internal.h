#ifndef CODEVERSE_INTERNAL_H
#define CODEVERSE_INTERNAL_H

#include "codeverse.h"

typedef void *yyscan_t;

typedef struct {
    CvAst *first;
    CvAst *last;
} CvList;

typedef struct {
    CvParseResult *result;
    CvAst *root;
    CvLanguage language;
    int line, column;
    bool sent_language;
    CvSpan comment_start;
    bool scanner_import;
    const char *scanner_name;
} CvContext;

void cv_diagnostic(CvContext *ctx, CvDiagnosticStage stage, CvSpan span,
                   const char *message);
CvAst *cv_node(CvContext *ctx, CvAstKind kind, CvSpan span);
CvList cv_append(CvList list, CvAst *node);
char *cv_copy(CvContext *ctx, const char *text, size_t length, CvSpan span);
char *cv_literal(CvContext *ctx, const char *text, size_t length, CvSpan span);
void cv_advance(CvContext *ctx, CvSpan *span, const char *text, size_t length);
bool cv_require_language(CvContext *ctx, CvLanguage language, CvSpan span,
                         const char *message);
CvAst *cv_printf(CvContext *ctx, const char *format, CvSpan format_span,
                 CvList arguments, CvSpan span);
bool cv_scanf(CvContext *ctx, const char *format, CvSpan format_span, CvList targets);

#endif
