#include "parser.h"

#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct yy_buffer_state *CvScanBuffer;
int cv_scan_lex_init_extra(CvContext *ctx, yyscan_t *scanner);
CvScanBuffer cv_scan__scan_buffer(char *buffer, size_t size, yyscan_t scanner);
int cv_scan_lex_destroy(yyscan_t scanner);

struct CvAllocation {
    struct CvAllocation *next;
    void *data;
};

static void clear_storage(CvParseResult *result)
{
    while (result->storage) {
        struct CvAllocation *allocation = result->storage;
        result->storage = allocation->next;
        free(allocation->data);
        free(allocation);
    }
}

void cv_parse_result_dispose(CvParseResult *result)
{
    if (!result)
        return;
    clear_storage(result);
    *result = (CvParseResult){0};
}

void cv_diagnostic(CvContext *ctx, CvDiagnosticStage stage, CvSpan span,
                   const char *message)
{
    CvDiagnostic *diagnostic = &ctx->result->diagnostic;
    if (diagnostic->stage != CV_DIAGNOSTIC_NONE)
        return;
    diagnostic->stage = stage;
    diagnostic->span = span;
    snprintf(diagnostic->message, sizeof diagnostic->message, "%s", message);
}

static void *allocate(CvContext *ctx, size_t size, CvSpan span)
{
    struct CvAllocation *allocation = malloc(sizeof *allocation);
    void *data = calloc(1, size);
    if (!allocation || !data) {
        free(allocation);
        free(data);
        cv_diagnostic(ctx, CV_DIAGNOSTIC_RESOURCE, span, "out of memory");
        return NULL;
    }
    allocation->data = data;
    allocation->next = ctx->result->storage;
    ctx->result->storage = allocation;
    return data;
}

CvAst *cv_node(CvContext *ctx, CvAstKind kind, CvSpan span)
{
    CvAst *node = allocate(ctx, sizeof *node, span);
    if (node) {
        node->kind = kind;
        node->span = span;
    }
    return node;
}

CvList cv_append(CvList list, CvAst *node)
{
    if (list.last)
        list.last->next = node;
    else
        list.first = node;
    list.last = node;
    return list;
}

char *cv_copy(CvContext *ctx, const char *text, size_t length, CvSpan span)
{
    char *copy = allocate(ctx, length + 1, span);
    if (copy)
        memcpy(copy, text, length);
    return copy;
}

char *cv_literal(CvContext *ctx, const char *text, size_t length, CvSpan span)
{
    char *decoded = allocate(ctx, length - 1, span);
    if (!decoded)
        return NULL;

    size_t written = 0;
    for (size_t i = 1; i < length - 1; ++i) {
        char character = text[i];
        if (character == '\\') {
            switch (text[++i]) {
            case 'n': character = '\n'; break;
            case 'r': character = '\r'; break;
            case 't': character = '\t'; break;
            case '\\': case '\'': case '"': character = text[i]; break;
            default:
                cv_diagnostic(ctx, CV_DIAGNOSTIC_LEXICAL, span, "unsupported escape sequence in literal");
                return NULL;
            }
        }
        decoded[written++] = character;
    }
    if (text[0] == '\'' && written != 1) {
        cv_diagnostic(ctx, CV_DIAGNOSTIC_LEXICAL, span, "expected one byte in character literal");
        return NULL;
    }
    return decoded;
}

void cv_advance(CvContext *ctx, CvSpan *span, const char *text, size_t length)
{
    span->first_line = ctx->line;
    span->first_column = ctx->column;
    for (size_t i = 0; i < length; ++i) {
        if (text[i] == '\r' || text[i] == '\n') {
            if (text[i] == '\r' && i + 1 < length && text[i + 1] == '\n')
                ++i;
            ++ctx->line;
            ctx->column = 1;
        } else {
            ++ctx->column;
        }
    }
    span->last_line = ctx->line;
    span->last_column = ctx->column;
}

bool cv_require_language(CvContext *ctx, CvLanguage language, CvSpan span,
                         const char *message)
{
    if (ctx->language == language)
        return true;
    cv_diagnostic(ctx, CV_DIAGNOSTIC_SYNTAX, span, message);
    return false;
}

CvAst *cv_printf(CvContext *ctx, const char *format, CvSpan format_span,
                 CvList arguments, CvSpan span)
{
    CvList items = {0};
    CvAst *argument = arguments.first;
    const char *cursor = format;
    while (*cursor) {
        if (cursor[0] == '%' && cursor[1] == 'd') {
            if (!argument) {
                cv_diagnostic(ctx, CV_DIAGNOSTIC_SYNTAX, format_span, "printf needs one expression for each %d");
                return NULL;
            }
            CvAst *item = argument;
            /* The printf argument list is owned by this action and becomes the output list. */
            argument = (CvAst *)argument->next;
            item->next = NULL;
            items = cv_append(items, item);
            cursor += 2;
            continue;
        }

        const char *start = cursor;
        size_t length;
        if (*cursor == '%') {
            if (cursor[1] != '%') {
                cv_diagnostic(ctx, CV_DIAGNOSTIC_SYNTAX, format_span, "printf supports only %d and %%");
                return NULL;
            }
            length = 1;
            cursor += 2;
        } else {
            length = strcspn(cursor, "%");
            cursor += length;
        }
        CvAst *item = cv_node(ctx, CV_AST_TEXT, format_span);
        if (!item)
            return NULL;
        item->as.text = cv_copy(ctx, start, length, format_span);
        if (!item->as.text)
            return NULL;
        items = cv_append(items, item);
    }
    if (argument) {
        cv_diagnostic(ctx, CV_DIAGNOSTIC_SYNTAX, format_span, "printf has more expressions than %d conversions");
        return NULL;
    }
    CvAst *output = cv_node(ctx, CV_AST_OUTPUT, span);
    if (output)
        output->as.output.items = items.first;
    return output;
}

bool cv_scanf(CvContext *ctx, const char *format, CvSpan format_span, CvList targets)
{
    const CvAst *target = targets.first;
    bool missing_target = false;
    for (const char *cursor = format; *cursor;) {
        if (strchr(" \t\r\n", *cursor)) {
            ++cursor;
            continue;
        }
        if (cursor[0] != '%' || cursor[1] != 'd') {
            cv_diagnostic(ctx, CV_DIAGNOSTIC_SYNTAX, format_span, "scanf supports only %d conversions and whitespace");
            return false;
        }
        if (target)
            target = target->next;
        else
            missing_target = true;
        cursor += 2;
    }
    if (!target && !missing_target)
        return true;
    cv_diagnostic(ctx, CV_DIAGNOSTIC_SYNTAX, format_span, "scanf needs one &identifier for each %d");
    return false;
}

bool cv_parse(CvLanguage language, const char *source, size_t length,
              CvParseResult *result)
{
    if (!result)
        return false;
    *result = (CvParseResult){0};
    CvSpan start = {1, 1, 1, 1};
    CvContext ctx = {.result = result, .language = language, .line = 1, .column = 1};
    if (!source || (language != CV_LANG_C && language != CV_LANG_CPP &&
                    language != CV_LANG_JAVA)) {
        cv_diagnostic(&ctx, CV_DIAGNOSTIC_ARGUMENT, start, "expected a language and a source buffer");
        return false;
    }
    if (length > INT_MAX - 2) {
        cv_diagnostic(&ctx, CV_DIAGNOSTIC_RESOURCE, start, "source exceeds the scanner size limit");
        return false;
    }

    char *buffer = calloc(length + 2, 1);
    yyscan_t scanner = NULL;
    if (!buffer || cv_scan_lex_init_extra(&ctx, &scanner) != 0) {
        cv_diagnostic(&ctx, CV_DIAGNOSTIC_RESOURCE, start, "could not initialize the lexer");
        free(buffer);
        return false;
    }
    memcpy(buffer, source, length);
    CvScanBuffer scan_buffer = cv_scan__scan_buffer(buffer, length + 2, scanner);
    int status = 1;
    if (scan_buffer)
        status = cv_parser_parse(&ctx, scanner);
    else
        cv_diagnostic(&ctx, CV_DIAGNOSTIC_RESOURCE, start, "could not load source into the lexer");
    cv_scan_lex_destroy(scanner);
    free(buffer);

    if (status == 0 && ctx.root && result->diagnostic.stage == CV_DIAGNOSTIC_NONE) {
        result->root = ctx.root;
        return true;
    }
    clear_storage(result);
    return false;
}
