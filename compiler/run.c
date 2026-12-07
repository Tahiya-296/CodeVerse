#include "tac.h"

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#endif

static int parse_language(const char *arg, CvLanguage *language)
{
    if (strcmp(arg, "c") == 0) *language = CV_LANG_C;
    else if (strcmp(arg, "cpp") == 0) *language = CV_LANG_CPP;
    else if (strcmp(arg, "java") == 0) *language = CV_LANG_JAVA;
    else return 0;
    return 1;
}

static char *read_source(size_t *length)
{
    size_t capacity = 4096;
    size_t used = 0;
    char *source = malloc(capacity);
    if (!source) return NULL;
    for (;;) {
        if (used == capacity) {
            if (capacity > SIZE_MAX / 2) { free(source); return NULL; }
            size_t next = capacity * 2;
            char *grown = realloc(source, next);
            if (!grown) { free(source); return NULL; }
            source = grown;
            capacity = next;
        }
        size_t count = fread(source + used, 1, capacity - used, stdin);
        used += count;
        if (count == 0) {
            if (ferror(stdin)) { free(source); return NULL; }
            break;
        }
    }
    *length = used;
    return source;
}

int main(int argc, char **argv)
{
    CvLanguage language;
    if (argc != 2 || !parse_language(argv[1], &language)) {
        fprintf(stderr, "usage: codeverse-run <c|cpp|java>\n");
        return 1;
    }
#ifdef _WIN32
    if (_setmode(_fileno(stdout), _O_BINARY) == -1) {
        fputs("runtime error: could not set stdout mode\n", stderr);
        return 2;
    }
#endif
    size_t source_length = 0;
    char *source = read_source(&source_length);
    if (!source) {
        fprintf(stderr, "source input error: could not read stdin\n");
        return 1;
    }

    CvParseResult parsed = {0};
    if (!cv_parse(language, source, source_length, &parsed)) {
        fprintf(stderr, "syntax error at %d:%d: %s\n",
                parsed.diagnostic.span.first_line,
                parsed.diagnostic.span.first_column,
                parsed.diagnostic.message[0] ? parsed.diagnostic.message :
                                               "source could not be parsed");
        free(source);
        cv_parse_result_dispose(&parsed);
        return 1;
    }
    free(source);

    SemanticResult *semantic = semantic_analyze(parsed.root);
    if (!semantic) {
        fprintf(stderr, "semantic error: not enough memory for analysis\n");
        cv_parse_result_dispose(&parsed);
        return 1;
    }
    if (!semantic->success) {
        for (int i = 0; i < semantic->diagnostic_count; ++i) {
            const SemanticDiagnostic *d = &semantic->diagnostics[i];
            fprintf(stderr, "semantic error %s at %d:%d: %s\n",
                    d->code ? d->code : "SEM",
                    d->line, d->column,
                    d->message ? d->message : "semantic analysis failed");
        }
        semantic_result_dispose(semantic);
        cv_parse_result_dispose(&parsed);
        return 1;
    }

    TacProgram *program = NULL;
    TacDiagnostic tac_diagnostic;
    TacStatus tac_status = tac_generate(&parsed, semantic, &program,
                                        &tac_diagnostic);
    if (tac_status != TAC_STATUS_OK) {
        fprintf(stderr, "TAC error at %d:%d: %s\n",
                tac_diagnostic.span.first_line,
                tac_diagnostic.span.first_column,
                tac_diagnostic.message[0] ? tac_diagnostic.message :
                                            "TAC generation failed");
        semantic_result_dispose(semantic);
        cv_parse_result_dispose(&parsed);
        return 1;
    }

    tac_program_optimize(program);
    TacRuntimeDiagnostic runtime_diagnostic;
    TacRuntimeStatus runtime_status = tac_program_execute(
        program, stdout, &runtime_diagnostic);
    tac_program_dispose(program);
    semantic_result_dispose(semantic);
    cv_parse_result_dispose(&parsed);
    if (runtime_status != TAC_RUNTIME_OK) {
        fprintf(stderr, "runtime error: %s\n",
                runtime_diagnostic.message[0] ? runtime_diagnostic.message :
                                                "TAC execution failed");
        return 2;
    }
    return 0;
}
