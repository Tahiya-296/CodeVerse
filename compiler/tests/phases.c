#include "target.h"

#include <assert.h>
#include <string.h>

static TacProgram *compile(const char *source)
{
    CvParseResult parsed = {0};
    assert(cv_parse(CV_LANG_C, source, strlen(source), &parsed));
    SemanticResult *semantic = semantic_analyze(parsed.root);
    assert(semantic && semantic->success);

    TacProgram *tac = NULL;
    TacDiagnostic diagnostic;
    assert(tac_generate(&parsed, semantic, &tac, &diagnostic) == TAC_STATUS_OK);
    assert(tac);
    semantic_result_dispose(semantic);
    cv_parse_result_dispose(&parsed);
    return tac;
}

static void check_execution(const TacProgram *tac, const char *name, const char *variant,
                            TacRuntimeStatus expected, const char *message)
{
    printf("%s_%s_BEGIN\n", name, variant);
    TacRuntimeDiagnostic diagnostic;
    assert(tac_program_execute(tac, stdout, &diagnostic) == expected);
    assert(diagnostic.status == expected);
    assert(strcmp(diagnostic.message, message) == 0);
    printf("%s_%s_END\n", name, variant);
}

static void check_optimization(const char *name, const char *source, size_t folds,
                               TacRuntimeStatus expected, const char *message)
{
    TacProgram *tac = compile(source);
    check_execution(tac, name, "BEFORE", expected, message);
    size_t count = tac_program_instruction_count(tac);
    assert(tac_program_optimize(tac) == folds);
    assert(tac_program_instruction_count(tac) == count);
    assert(tac_program_optimize(tac) == 0);
    check_execution(tac, name, "AFTER", expected, message);

    if (strcmp(name, "CONSTANTS") == 0) {
        TargetProgram *target = NULL;
        TacRuntimeDiagnostic diagnostic;
        assert(target_program_generate(tac, &target, &diagnostic) == TAC_RUNTIME_OK);
        puts("FOLDED_TARGET_BEGIN");
        assert(target_program_write(stdout, target));
        puts("FOLDED_TARGET_END");
        target_program_dispose(target);
    }
    tac_program_dispose(tac);
}

static void check_target(const char *name, const char *source)
{
    TacProgram *tac = compile(source);
    TargetProgram *target = NULL;
    TacRuntimeDiagnostic diagnostic;
    assert(target_program_generate(tac, &target, &diagnostic) == TAC_RUNTIME_OK);
    assert(target);
    tac_program_dispose(tac);

    printf("%s_LIST_BEGIN\n", name);
    assert(target_program_write(stdout, target));
    printf("%s_LIST_END\n", name);
    printf("%s_OUTPUT_BEGIN\n", name);
    assert(target_program_execute(target, stdout, &diagnostic) == TAC_RUNTIME_OK);
    printf("%s_OUTPUT_END\n", name);
    target_program_dispose(target);
}

int main(void)
{
    check_optimization("CONSTANTS",
                       "print(2+3); print(8-3); print(2*3); print(-7/2);"
                       "print(-7%2); print(-2147483648%-1);",
                       6, TAC_RUNTIME_OK, "");
    check_optimization("VARIABLE", "int x=2; print(x+3);", 0, TAC_RUNTIME_OK, "");
    check_optimization("ZERO", "print(7); print(1/0);", 0,
                       TAC_RUNTIME_DIVISION_BY_ZERO, "division by zero");
    check_optimization("MOD_ZERO", "print(7); print(1%0);", 0,
                       TAC_RUNTIME_DIVISION_BY_ZERO, "remainder by zero");
    check_optimization("OVERFLOW", "print(7); print(2147483647+1);", 0,
                       TAC_RUNTIME_OVERFLOW, "signed 32-bit integer overflow");
    check_optimization("DIV_OVERFLOW", "print(7); print(-2147483648/-1);", 0,
                       TAC_RUNTIME_OVERFLOW, "signed 32-bit integer overflow");
    check_optimization("SHORT_CIRCUIT",
                       "if(false && (1/0<1)) print(99); print(2+3);",
                       1, TAC_RUNTIME_OK, "");

    check_target("LOOP", "int x=0; while(x<2) { x=x+1; } if(false) print(99); print(x);");
    check_target("END_JUMP", "if(false) print(1);");
    return 0;
}
