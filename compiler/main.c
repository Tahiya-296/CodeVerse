#include "codeverse.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#endif

static char *read_source(FILE *file, size_t *length)
{
    size_t capacity = 4096;
    char *source = malloc(capacity);
    *length = 0;
    while (source) {
        *length += fread(source + *length, 1, capacity - *length, file);
        if (ferror(file)) {
            free(source);
            return NULL;
        }
        if (feof(file))
            return source;
        if (capacity > (size_t)-1 / 2)
            break;
        capacity *= 2;
        char *larger = realloc(source, capacity);
        if (!larger)
            break;
        source = larger;
    }
    free(source);
    return NULL;
}

int main(int argc, char **argv)
{
    if (argc < 2 || argc > 3) {
        fputs("Usage: codeverse-parse <c|cpp|java> [file|-]\n", stderr);
        return 2;
    }
    CvLanguage language;
    if (strcmp(argv[1], "c") == 0)
        language = CV_LANG_C;
    else if (strcmp(argv[1], "cpp") == 0)
        language = CV_LANG_CPP;
    else if (strcmp(argv[1], "java") == 0)
        language = CV_LANG_JAVA;
    else {
        fprintf(stderr, "Unknown language '%s'. Use c, cpp, or java.\n", argv[1]);
        return 2;
    }

    const char *path = argc == 3 ? argv[2] : "-";
    FILE *file = strcmp(path, "-") == 0 ? stdin : fopen(path, "rb");
    if (!file) {
        perror(path);
        return 2;
    }
#ifdef _WIN32
    if (file == stdin && _setmode(0, _O_BINARY) == -1) {
        perror("stdin");
        return 2;
    }
#endif
    size_t length;
    char *source = read_source(file, &length);
    if (file != stdin)
        fclose(file);
    if (!source) {
        fputs("Could not read source.\n", stderr);
        return 2;
    }

    CvParseResult result;
    bool ok = cv_parse(language, source, length, &result);
    free(source);
    int exit_code = 0;
    if (ok) {
        printf("Parsed %s successfully.\n", argv[1]);
    } else {
        const CvDiagnostic *diagnostic = &result.diagnostic;
        const char *stage = diagnostic->stage == CV_DIAGNOSTIC_LEXICAL ? "lexical" :
                            diagnostic->stage == CV_DIAGNOSTIC_SYNTAX ? "syntax" : "parser";
        fprintf(stderr, "%s:%d:%d: %s error: %s\n", path, diagnostic->span.first_line,
                diagnostic->span.first_column, stage, diagnostic->message);
        exit_code = diagnostic->stage == CV_DIAGNOSTIC_LEXICAL ||
                    diagnostic->stage == CV_DIAGNOSTIC_SYNTAX ? 1 : 2;
    }
    cv_parse_result_dispose(&result);
    return exit_code;
}
