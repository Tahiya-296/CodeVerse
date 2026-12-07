#include "../tac.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>

static const char *stage1_source =
    "int value = 2; value = value + 3; print(value);";

static TacProgram *parse_analyze_generate(const char *text, CvLanguage language,
                                          CvParseResult *parsed,
                                          SemanticResult **semantic,
                                          TacDiagnostic *diagnostic)
{
    memset(parsed, 0, sizeof *parsed);
    assert(cv_parse(language, text, strlen(text), parsed));
    *semantic = semantic_analyze(parsed->root);
    assert(*semantic);
    TacProgram *program = NULL;
    assert(tac_generate(parsed, *semantic, &program, diagnostic) == TAC_STATUS_OK);
    assert(program);
    return program;
}

static void emit_listing(const char *marker, const char *text, CvLanguage language)
{
    CvParseResult parsed;
    SemanticResult *semantic;
    TacDiagnostic diagnostic;
    TacProgram *program = parse_analyze_generate(text, language, &parsed,
                                                  &semantic, &diagnostic);
    printf("%s_BEGIN\n", marker);
    assert(tac_program_write(stdout, program));
    printf("%s_END\n", marker);
    tac_program_dispose(program);
    semantic_result_dispose(semantic);
    cv_parse_result_dispose(&parsed);
}

static void test_stage1_order_all_languages(void)
{
    const CvLanguage languages[] = {CV_LANG_C, CV_LANG_CPP, CV_LANG_JAVA};
    for (int i = 0; i < 3; ++i) {
        CvParseResult parsed;
        SemanticResult *semantic;
        TacDiagnostic diagnostic;
        TacProgram *program = parse_analyze_generate(stage1_source, languages[i],
                                                      &parsed, &semantic,
                                                      &diagnostic);
        assert(tac_program_instruction_count(program) == 5);
        printf("TAC_LANG_%d_BEGIN\n", i);
        assert(tac_program_write(stdout, program));
        printf("TAC_LANG_%d_END\n", i);
        tac_program_dispose(program);
        semantic_result_dispose(semantic);
        cv_parse_result_dispose(&parsed);
    }
    puts("PASS Stage 1 TAC order in C, C++, and Java modes");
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

static void test_if_all_languages(void)
{
    static const char text[] =
        "int x=0; if (true) x=1; else x=2; print(x);";
    const CvLanguage languages[] = {CV_LANG_C, CV_LANG_CPP, CV_LANG_JAVA};
    for (int i = 0; i < 3; ++i) {
        char marker[32];
        snprintf(marker, sizeof marker, "TAC_IF_LANG_%d", i);
        emit_listing(marker, text, languages[i]);
    }
    puts("PASS wrapper-free if/else in C, C++, and Java modes");
}

static void test_if_without_else_and_zero_iteration_while(void)
{
    static const char text[] =
        "int x=0; if(false) x=1; while(false) { x=x+1; } print(x);";
    emit_listing("TAC_ZERO_WHILE", text, CV_LANG_C);
    puts("PASS if without else and zero-iteration while");
}

static void test_for_update_order(void)
{
    static const char text[] =
        "int i=0; for(i=0; i<2; i=i+1) { print(i); } print(i);";
    emit_listing("TAC_FOR_ORDER", text, CV_LANG_C);
    puts("PASS for initializer/condition/body/update order");
}

static void test_nested_loops_and_shadow_bindings(void)
{
    static const char text[] =
        "int i=9; for(int i=0; i<1; i=i+1) {"
        " for(int i=0; i<1; i=i+1) { i=i+1; }"
        " } i=i+1; print(i);";
    CvParseResult parsed = {0};
    assert(cv_parse(CV_LANG_C, text, strlen(text), &parsed));
    SemanticResult *semantic = semantic_analyze(parsed.root);
    assert(semantic && semantic->success);
    const CvAst *outer_decl = parsed.root->as.program.body->as.block.statements;
    const CvAst *outer_for = outer_decl->next;
    const CvAst *outer_loop_decl = outer_for->as.for_statement.initializer;
    const CvAst *inner_for = outer_for->as.for_statement.body->as.block.statements;
    const CvAst *inner_loop_decl = inner_for->as.for_statement.initializer;
    const CvAst *inner_body_assign = inner_for->as.for_statement.body->as.block.statements;
    const CvAst *post_loop_assign = outer_for->next;
    const SemanticAnnotation *outer_a = semantic_get_annotation(semantic, outer_decl);
    const SemanticAnnotation *outer_loop_a = semantic_get_annotation(semantic, outer_loop_decl);
    const SemanticAnnotation *inner_loop_a = semantic_get_annotation(semantic, inner_loop_decl);
    const SemanticAnnotation *inner_body_a = semantic_get_annotation(semantic, inner_body_assign);
    const SemanticAnnotation *outer_update_a = semantic_get_annotation(
        semantic, outer_for->as.for_statement.update);
    const SemanticAnnotation *post_loop_a = semantic_get_annotation(semantic, post_loop_assign);
    assert(outer_a && outer_loop_a && inner_loop_a && inner_body_a &&
           outer_update_a && post_loop_a);
    assert(outer_a->target_symbol_id != outer_loop_a->target_symbol_id);
    assert(outer_loop_a->target_symbol_id != inner_loop_a->target_symbol_id);
    assert(inner_body_a->target_symbol_id == inner_loop_a->target_symbol_id);
    assert(outer_update_a->target_symbol_id == outer_loop_a->target_symbol_id);
    assert(post_loop_a->target_symbol_id == outer_a->target_symbol_id);

    TacProgram *program = NULL;
    TacDiagnostic diagnostic;
    assert(tac_generate(&parsed, semantic, &program, &diagnostic) == TAC_STATUS_OK);
    assert(program);
    puts("TAC_NESTED_LOOPS_BEGIN");
    assert(tac_program_write(stdout, program));
    puts("TAC_NESTED_LOOPS_END");
    tac_program_dispose(program);
    semantic_result_dispose(semantic);
    cv_parse_result_dispose(&parsed);
    puts("PASS nested loops use distinct semantic slots");
}

static void test_short_circuit_conditions(void)
{
    emit_listing("TAC_FALSE_AND", "int x=1; if(false && (x<2)) x=3; print(x);", CV_LANG_C);
    emit_listing("TAC_TRUE_OR", "int x=1; if(true || (x<2)) x=3; print(x);", CV_LANG_C);
    emit_listing("TAC_TRUE_AND", "int x=1; if(true && (x<2)) x=3; print(x);", CV_LANG_C);
    emit_listing("TAC_FALSE_OR", "int x=1; if(false || (x<2)) x=3; print(x);", CV_LANG_C);
    emit_listing("TAC_NOT", "int x=1; if(!(x<2)) x=3; print(x);", CV_LANG_C);
    puts("PASS short-circuit skip/reach paths and logical NOT");
}

static void test_comparison_operators(void)
{
    static const char text[] =
        "int x=1; if(x<2) x=2; if(x<=2) x=3; if(x>0) x=4;"
        " if(x>=4) x=5; if(x==5) x=6; if(x!=7) x=7; print(x);";
    emit_listing("TAC_COMPARISONS", text, CV_LANG_C);
    puts("PASS all integer comparison operators");
}

static void expect_failure(const char *text, CvLanguage language,
                           TacStatus expected, int expected_line)
{
    CvParseResult parsed = {0};
    assert(cv_parse(language, text, strlen(text), &parsed));
    SemanticResult *semantic = semantic_analyze(parsed.root);
    assert(semantic);
    TacStatus status;
    TacDiagnostic diagnostic;
    TacProgram *program = NULL;
    status = tac_generate(&parsed, semantic, &program, &diagnostic);
    assert(status == expected && program == NULL);
    assert(diagnostic.status == expected && diagnostic.message[0]);
    assert(diagnostic.span.first_line == expected_line);
    semantic_result_dispose(semantic);
    cv_parse_result_dispose(&parsed);
}

static void test_failure_paths(void)
{
    expect_failure("int x=1; x=true;", CV_LANG_C,
                   TAC_STATUS_SEMANTIC_FAILED, 1);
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
    /* A failure after valid statements must discard the generated prefix. */
    expect_failure("int x=1; x=x+1; return x;", CV_LANG_C,
                   TAC_STATUS_UNSUPPORTED_NODE, 1);

    CvParseResult parsed = {0};
    static const char binding_source[] = "int x=1; x=2;";
    assert(cv_parse(CV_LANG_C, binding_source, strlen(binding_source), &parsed));
    SemanticResult *semantic = semantic_analyze(parsed.root);
    assert(semantic && semantic->success);
    const CvAst *assignment = parsed.root->as.program.body->as.block.statements->next;
    SemanticAnnotation *a = (SemanticAnnotation *)semantic_get_annotation(semantic, assignment);
    assert(a);
    a->target_symbol_id = -1;
    TacDiagnostic diagnostic;
    TacProgram *program = NULL;
    assert(tac_generate(&parsed, semantic, &program, &diagnostic) ==
           TAC_STATUS_MISSING_BINDING);
    assert(program == NULL);
    semantic_result_dispose(semantic);
    cv_parse_result_dispose(&parsed);
    puts("PASS semantic errors, unsupported nodes, missing bindings, and no partial TAC");
}

static void test_stage1_integer_boundaries(void)
{
    static const char text[] =
        "int low=-2147483648; int high=+2147483647; print(low);";
    emit_listing("TAC_BOUNDS", text, CV_LANG_C);
    puts("PASS signed 32-bit integer boundaries");
}

int main(void)
{
    test_stage1_order_all_languages();
    test_shadow_slots();
    test_if_all_languages();
    test_if_without_else_and_zero_iteration_while();
    test_for_update_order();
    test_nested_loops_and_shadow_bindings();
    test_short_circuit_conditions();
    test_comparison_operators();
    test_failure_paths();
    test_stage1_integer_boundaries();
    puts("PASS all TAC Stage 2 tests");
    return 0;
}
