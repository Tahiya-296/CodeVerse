#include "../tac.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>

static const char *source = "int value = 2; value = value + 3; print(value);";

static TacProgram *generate(const char *text, CvLanguage language,
                            TacStatus *status, TacDiagnostic *diagnostic)
{
    CvParseResult parsed = {0};
    assert(cv_parse(language, text, strlen(text), &parsed));
    SemanticResult *semantic = semantic_analyze(parsed.root);
    assert(semantic);
    TacProgram *program = NULL;
    *status = tac_generate(&parsed, semantic, &program, diagnostic);
    semantic_result_dispose(semantic);
    cv_parse_result_dispose(&parsed);
    return program;
}

static void test_language_modes(void)
{
    const CvLanguage languages[] = {CV_LANG_C, CV_LANG_CPP, CV_LANG_JAVA};
    for (int i = 0; i < 3; ++i) {
        TacStatus status;
        TacDiagnostic diagnostic;
        TacProgram *program = generate(source, languages[i], &status, &diagnostic);
        assert(status == TAC_STATUS_OK && program);
        assert(tac_program_instruction_count(program) == 5);
        printf("TAC_LANG_%d_BEGIN\n", i);
        assert(tac_program_write(stdout, program));
        printf("TAC_LANG_%d_END\n", i);
        tac_program_dispose(program);
    }
    puts("PASS TAC order in C, C++, and Java modes");
}

static void test_shadow_slots(void)
{
    static const char source_text[] =
        "int x=1; { int x=2; x=x+3; } x=x+4; print(x);";
    CvParseResult parsed = {0};
    assert(cv_parse(CV_LANG_C, source_text, strlen(source_text), &parsed));
    SemanticResult *semantic = semantic_analyze(parsed.root);
    assert(semantic && semantic->success);

    const CvAst *outer_declaration = parsed.root->as.program.body->as.block.statements;
    const CvAst *inner_block = outer_declaration->next;
    const CvAst *inner_declaration = inner_block->as.block.statements;
    const CvAst *inner_assignment = inner_declaration->next;
    const CvAst *outer_assignment = inner_block->next;
    const CvAst *inner_read = inner_assignment->as.assignment.value->as.binary.left;
    const CvAst *outer_read = outer_assignment->as.assignment.value->as.binary.left;

    const SemanticAnnotation *outer_decl_a = semantic_get_annotation(semantic, outer_declaration);
    const SemanticAnnotation *inner_decl_a = semantic_get_annotation(semantic, inner_declaration);
    const SemanticAnnotation *inner_assign_a = semantic_get_annotation(semantic, inner_assignment);
    const SemanticAnnotation *inner_read_a = semantic_get_annotation(semantic, inner_read);
    const SemanticAnnotation *outer_assign_a = semantic_get_annotation(semantic, outer_assignment);
    const SemanticAnnotation *outer_read_a = semantic_get_annotation(semantic, outer_read);
    assert(outer_decl_a && inner_decl_a && inner_assign_a && inner_read_a &&
           outer_assign_a && outer_read_a);
    int outer_id = outer_decl_a->target_symbol_id;
    int inner_id = inner_decl_a->target_symbol_id;
    assert(outer_id > 0 && inner_id > 0 && outer_id != inner_id);
    assert(inner_assign_a->target_symbol_id == inner_id);
    assert(inner_read_a->resolved_symbol_id == inner_id);
    assert(outer_assign_a->target_symbol_id == outer_id);
    assert(outer_read_a->resolved_symbol_id == outer_id);

    TacProgram *program = NULL;
    TacDiagnostic diagnostic;
    assert(tac_generate(&parsed, semantic, &program, &diagnostic) == TAC_STATUS_OK);
    assert(program && tac_program_instruction_count(program) == 9);
    puts("TAC_SHADOW_BEGIN");
    assert(tac_program_write(stdout, program));
    puts("TAC_SHADOW_END");
    tac_program_dispose(program);
    semantic_result_dispose(semantic);
    cv_parse_result_dispose(&parsed);
    puts("PASS shadow bindings: inner use/write and post-block outer use/write");
}

static void expect_failure(const char *text, CvLanguage language,
                           TacStatus expected, int expected_line)
{
    TacStatus status;
    TacDiagnostic diagnostic;
    TacProgram *program = generate(text, language, &status, &diagnostic);
    assert(status == expected);
    assert(program == NULL);
    assert(diagnostic.status == expected && diagnostic.message[0]);
    assert(diagnostic.span.first_line == expected_line);
}

static void test_failures(void)
{
    expect_failure("int x=1; x=true;", CV_LANG_C,
                   TAC_STATUS_SEMANTIC_FAILED, 1);
    expect_failure("int x=1; if(x<2) print(x);", CV_LANG_C,
                   TAC_STATUS_UNSUPPORTED_NODE, 1);
    expect_failure("int x;", CV_LANG_C,
                   TAC_STATUS_UNINITIALIZED_DECLARATION, 1);
    expect_failure("int x=x+1;", CV_LANG_C,
                   TAC_STATUS_SELF_REFERENCING_INITIALIZER, 1);
    expect_failure("int x=2147483648;", CV_LANG_C,
                   TAC_STATUS_INTEGER_RANGE, 1);
    expect_failure("int x=-2147483649;", CV_LANG_C,
                   TAC_STATUS_INTEGER_RANGE, 1);
    expect_failure("System.out.println(\"text\");", CV_LANG_JAVA,
                   TAC_STATUS_UNSUPPORTED_NODE, 1);
    /* A failure after valid statements must not return the emitted prefix. */
    expect_failure("int x=1; x=x+1; return x;", CV_LANG_C,
                   TAC_STATUS_UNSUPPORTED_NODE, 1);
    puts("PASS semantic, unsupported, initialization, range, and atomic failure cases");
}

static void test_signed_boundaries_and_missing_binding(void)
{
    static const char boundary_source[] =
        "int low=-2147483648; int high=+2147483647; print(low);";
    TacStatus status;
    TacDiagnostic diagnostic;
    TacProgram *program = generate(boundary_source, CV_LANG_C, &status, &diagnostic);
    assert(status == TAC_STATUS_OK && program);
    puts("TAC_BOUNDS_BEGIN");
    assert(tac_program_write(stdout, program));
    puts("TAC_BOUNDS_END");
    tac_program_dispose(program);

    static const char binding_source[] = "int x=1; x=2;";
    CvParseResult parsed = {0};
    assert(cv_parse(CV_LANG_C, binding_source, strlen(binding_source), &parsed));
    SemanticResult *semantic = semantic_analyze(parsed.root);
    assert(semantic && semantic->success);
    const CvAst *assignment = parsed.root->as.program.body->as.block.statements->next;
    SemanticAnnotation *annotation = (SemanticAnnotation *)semantic_get_annotation(
        semantic, assignment);
    assert(annotation);
    annotation->target_symbol_id = -1;
    program = NULL;
    status = tac_generate(&parsed, semantic, &program, &diagnostic);
    assert(status == TAC_STATUS_MISSING_BINDING && program == NULL);
    semantic_result_dispose(semantic);
    cv_parse_result_dispose(&parsed);
    puts("PASS signed 32-bit boundaries and missing bindings");
}

int main(void)
{
    test_language_modes();
    test_shadow_slots();
    test_failures();
    test_signed_boundaries_and_missing_binding();
    puts("PASS all TAC Stage 1 tests");
    return 0;
}
