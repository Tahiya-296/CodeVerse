#include "semantic.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>

typedef struct {
    CvAst nodes[128];
    size_t used;
} Fixture;

static CvAst *make_node(Fixture *fixture, CvAstKind kind, int line)
{
    assert(fixture->used < sizeof fixture->nodes / sizeof fixture->nodes[0]);
    CvAst *node = &fixture->nodes[fixture->used++];
    memset(node, 0, sizeof *node);
    node->kind = kind;
    node->span = (CvSpan){line, 1, line, 2};
    return node;
}

static CvAst *make_program(Fixture *fixture, CvAst **body)
{
    *body = make_node(fixture, CV_AST_BLOCK, 1);
    CvAst *root = make_node(fixture, CV_AST_PROGRAM, 1);
    root->as.program.language = CV_LANG_C;
    root->as.program.body = *body;
    return root;
}

static void append(CvAst **head, CvAst **tail, CvAst *node)
{
    if (!*head)
        *head = node;
    else
        (*tail)->next = node;
    *tail = node;
}

static CvAst *integer(Fixture *f, const char *value, int line)
{
    CvAst *n = make_node(f, CV_AST_INTEGER, line);
    n->as.text = value;
    return n;
}

static CvAst *floating(Fixture *f, const char *value, int line)
{
    CvAst *n = make_node(f, CV_AST_FLOAT, line);
    n->as.text = value;
    return n;
}

static CvAst *boolean(Fixture *f, int value, int line)
{
    CvAst *n = make_node(f, CV_AST_BOOL, line);
    n->as.boolean = value != 0;
    return n;
}

static CvAst *identifier(Fixture *f, const char *name, int line)
{
    CvAst *n = make_node(f, CV_AST_IDENTIFIER, line);
    n->as.text = name;
    return n;
}

static CvAst *binary(Fixture *f, CvOperator op, CvAst *left,
                     CvAst *right, int line)
{
    CvAst *n = make_node(f, CV_AST_BINARY, line);
    n->as.binary.op = op;
    n->as.binary.left = left;
    n->as.binary.right = right;
    return n;
}

static CvAst *unary(Fixture *f, CvOperator op, CvAst *operand, int line)
{
    CvAst *n = make_node(f, CV_AST_UNARY, line);
    n->as.unary.op = op;
    n->as.unary.operand = operand;
    return n;
}

static CvAst *declaration(Fixture *f, const char *name, CvType type,
                         CvAst *initializer, int line)
{
    CvAst *n = make_node(f, CV_AST_DECLARE, line);
    n->as.declaration.name = name;
    n->as.declaration.type = type;
    n->as.declaration.initializer = initializer;
    return n;
}

static CvAst *assignment(Fixture *f, const char *name, CvAst *value, int line)
{
    CvAst *n = make_node(f, CV_AST_ASSIGN, line);
    n->as.assignment.name = name;
    n->as.assignment.value = value;
    return n;
}

static CvAst *output(Fixture *f, CvAst *value, int line)
{
    CvAst *n = make_node(f, CV_AST_OUTPUT, line);
    n->as.output.items = value;
    n->as.output.newline = true;
    return n;
}

static CvAst *block(Fixture *f, CvAst *statements, int line)
{
    CvAst *n = make_node(f, CV_AST_BLOCK, line);
    n->as.block.statements = statements;
    return n;
}

static CvAst *for_loop(Fixture *f, CvAst *initializer, CvAst *condition,
                       CvAst *update, CvAst *body, int line)
{
    CvAst *n = make_node(f, CV_AST_FOR, line);
    n->as.for_statement.initializer = initializer;
    n->as.for_statement.condition = condition;
    n->as.for_statement.update = update;
    n->as.for_statement.body = body;
    return n;
}

static void expect_diagnostic(const SemanticResult *r, const char *code, int line)
{
    assert(r && !r->success && r->diagnostic_count == 1);
    assert(strcmp(r->diagnostics[0].code, code) == 0);
    assert(r->diagnostics[0].severity == SEM_ERROR);
    assert(r->diagnostics[0].line == line && r->diagnostics[0].column == 1);
}

static void test_declarations_and_resolution(void)
{
    Fixture f = {0}; CvAst *body; CvAst *root = make_program(&f, &body);
    CvAst *head = NULL, *tail = NULL;
    append(&head, &tail, declaration(&f, "n", CV_TYPE_INT, integer(&f, "7", 2), 2));
    append(&head, &tail, declaration(&f, "scale", CV_TYPE_FLOAT, floating(&f, "0.5", 3), 3));
    append(&head, &tail, declaration(&f, "ready", CV_TYPE_BOOL, boolean(&f, 1, 4), 4));
    CvAst *use = identifier(&f, "n", 5);
    append(&head, &tail, output(&f, use, 5));
    body->as.block.statements = head;

    SemanticResult *r = semantic_analyze(root);
    assert(r && r->success && r->diagnostic_count == 0);
    const SemanticAnnotation *a = semantic_get_annotation(r, use);
    assert(a && a->inferred_type == TYPE_INT && a->resolved_symbol_id > 0);
    const Symbol *s = semantic_get_symbol(r, a->resolved_symbol_id);
    assert(s && strcmp(s->name, "n") == 0 && s->data_type == TYPE_INT);
    assert(s->scope_id == 0 && r->symbol_count == 3 && r->scope_count == 1);
    semantic_result_dispose(r);
    puts("PASS typed declarations, annotations, and symbol resolution");
}

static void test_undeclared_and_redeclaration(void)
{
    Fixture f = {0}; CvAst *body; CvAst *root = make_program(&f, &body);
    CvAst *unknown = identifier(&f, "missing", 2);
    body->as.block.statements = output(&f, unknown, 2);
    SemanticResult *r = semantic_analyze(root);
    expect_diagnostic(r, "SEM001", 2);
    const SemanticAnnotation *a = semantic_get_annotation(r, unknown);
    assert(a && a->inferred_type == TYPE_ERROR && a->resolved_symbol_id == -1);
    semantic_result_dispose(r);

    memset(&f, 0, sizeof f); root = make_program(&f, &body);
    CvAst *head = NULL, *tail = NULL;
    append(&head, &tail, declaration(&f, "same", CV_TYPE_INT, NULL, 3));
    append(&head, &tail, declaration(&f, "same", CV_TYPE_FLOAT, NULL, 4));
    body->as.block.statements = head;
    r = semantic_analyze(root);
    expect_diagnostic(r, "SEM002", 4);
    semantic_result_dispose(r);
    puts("PASS undeclared identifiers and duplicate declarations");
}

static void test_nested_shadowing_and_scope_error(void)
{
    Fixture f = {0}; CvAst *body; CvAst *root = make_program(&f, &body);
    CvAst *head = NULL, *tail = NULL;
    append(&head, &tail, declaration(&f, "item", CV_TYPE_INT, NULL, 2));
    CvAst *ih = NULL, *it = NULL;
    append(&ih, &it, declaration(&f, "item", CV_TYPE_FLOAT, NULL, 4));
    CvAst *inner_use = identifier(&f, "item", 5);
    append(&ih, &it, output(&f, inner_use, 5));
    append(&head, &tail, block(&f, ih, 3));
    CvAst *outer_use = identifier(&f, "item", 7);
    append(&head, &tail, output(&f, outer_use, 7));
    body->as.block.statements = head;

    SemanticResult *r = semantic_analyze(root);
    assert(r && r->success && r->scope_count == 2);
    const SemanticAnnotation *inner = semantic_get_annotation(r, inner_use);
    const SemanticAnnotation *outer = semantic_get_annotation(r, outer_use);
    assert(inner && outer && inner->resolved_symbol_id != outer->resolved_symbol_id);
    assert(inner->inferred_type == TYPE_FLOAT && outer->inferred_type == TYPE_INT);
    semantic_result_dispose(r);

    memset(&f, 0, sizeof f); root = make_program(&f, &body);
    ih = NULL; it = NULL;
    append(&ih, &it, declaration(&f, "local", CV_TYPE_BOOL, NULL, 9));
    head = NULL; tail = NULL;
    append(&head, &tail, block(&f, ih, 8));
    CvAst *escaped = identifier(&f, "local", 11);
    append(&head, &tail, output(&f, escaped, 11));
    body->as.block.statements = head;
    r = semantic_analyze(root);
    expect_diagnostic(r, "SEM009", 11);
    semantic_result_dispose(r);
    puts("PASS nested scopes, shadowing, and out-of-scope use");
}

static void test_for_loop_scope(void)
{
    Fixture f = {0}; CvAst *body; CvAst *root = make_program(&f, &body);
    CvAst *head = NULL, *tail = NULL;
    CvAst *init = declaration(&f, "i", CV_TYPE_INT, integer(&f, "0", 2), 2);
    CvAst *cond = binary(&f, CV_OP_LT, identifier(&f, "i", 2), integer(&f, "3", 2), 2);
    CvAst *update = assignment(&f, "i", binary(&f, CV_OP_ADD,
        identifier(&f, "i", 2), integer(&f, "1", 2), 2), 2);
    CvAst *inside = identifier(&f, "i", 3);
    CvAst *loop_body = block(&f, output(&f, inside, 3), 3);
    append(&head, &tail, for_loop(&f, init, cond, update, loop_body, 2));
    CvAst *outside = identifier(&f, "i", 5);
    append(&head, &tail, output(&f, outside, 5));
    body->as.block.statements = head;
    SemanticResult *r = semantic_analyze(root);
    expect_diagnostic(r, "SEM009", 5);
    const SemanticAnnotation *a = semantic_get_annotation(r, inside);
    assert(a && a->inferred_type == TYPE_INT && a->resolved_symbol_id > 0);
    assert(r->scope_count == 3);
    semantic_result_dispose(r);
    puts("PASS for initializer/body visibility and loop-scope exit");
}

static void test_expression_operators(void)
{
    Fixture f = {0}; CvAst *body; CvAst *root = make_program(&f, &body);
    CvAst *head = NULL, *tail = NULL;
    append(&head, &tail, output(&f, binary(&f, CV_OP_ADD, integer(&f,"1",2), integer(&f,"2",2), 2), 2));
    append(&head, &tail, output(&f, binary(&f, CV_OP_MULTIPLY, floating(&f,"1.0",3), floating(&f,"2.0",3), 3), 3));
    append(&head, &tail, output(&f, binary(&f, CV_OP_REMAINDER, integer(&f,"5",4), integer(&f,"2",4), 4), 4));
    append(&head, &tail, output(&f, binary(&f, CV_OP_LT, integer(&f,"1",5), integer(&f,"2",5), 5), 5));
    append(&head, &tail, output(&f, binary(&f, CV_OP_EQ, boolean(&f,1,6), boolean(&f,0,6), 6), 6));
    append(&head, &tail, output(&f, binary(&f, CV_OP_AND, boolean(&f,1,7), unary(&f,CV_OP_NOT,boolean(&f,0,7),7), 7), 7));
    body->as.block.statements = head;
    SemanticResult *r = semantic_analyze(root);
    assert(r && r->success); semantic_result_dispose(r);

    memset(&f, 0, sizeof f); root = make_program(&f, &body);
    body->as.block.statements = output(&f, binary(&f,CV_OP_ADD,boolean(&f,1,8),integer(&f,"1",8),8), 8);
    r = semantic_analyze(root); expect_diagnostic(r,"SEM005",8); semantic_result_dispose(r);
    memset(&f, 0, sizeof f); root = make_program(&f, &body);
    body->as.block.statements = output(&f, binary(&f,CV_OP_EQ,integer(&f,"1",9),floating(&f,"1.0",9),9), 9);
    r = semantic_analyze(root); expect_diagnostic(r,"SEM006",9); semantic_result_dispose(r);
    memset(&f, 0, sizeof f); root = make_program(&f, &body);
    body->as.block.statements = output(&f, binary(&f,CV_OP_OR,boolean(&f,1,10),integer(&f,"0",10),10), 10);
    r = semantic_analyze(root); expect_diagnostic(r,"SEM007",10); semantic_result_dispose(r);
    memset(&f, 0, sizeof f); root = make_program(&f, &body);
    body->as.block.statements = output(&f, binary(&f, CV_OP_REMAINDER,
        floating(&f, "4.0", 11), floating(&f, "2.0", 11), 11), 11);
    r = semantic_analyze(root); expect_diagnostic(r, "SEM005", 11); semantic_result_dispose(r);
    memset(&f, 0, sizeof f); root = make_program(&f, &body);
    body->as.block.statements = output(&f, binary(&f, CV_OP_LT,
        boolean(&f, 1, 12), boolean(&f, 0, 12), 12), 12);
    r = semantic_analyze(root); expect_diagnostic(r, "SEM006", 12); semantic_result_dispose(r);
    memset(&f, 0, sizeof f); root = make_program(&f, &body);
    body->as.block.statements = output(&f, unary(&f, CV_OP_POSITIVE,
        boolean(&f, 1, 13), 13), 13);
    r = semantic_analyze(root); expect_diagnostic(r, "SEM005", 13); semantic_result_dispose(r);
    memset(&f, 0, sizeof f); root = make_program(&f, &body);
    body->as.block.statements = output(&f, unary(&f, CV_OP_NOT,
        integer(&f, "1", 14), 14), 14);
    r = semantic_analyze(root); expect_diagnostic(r, "SEM007", 14); semantic_result_dispose(r);
    puts("PASS float remainder, bool ordering, and invalid unary operands");
    puts("PASS arithmetic, relational, equality, and logical type rules");
}

static void test_conditions_and_mismatches(void)
{
    Fixture f = {0}; CvAst *body; CvAst *root = make_program(&f, &body);
    CvAst *head = NULL, *tail = NULL;
    append(&head, &tail, declaration(&f,"loopvar",CV_TYPE_INT,integer(&f,"0",2),2));
    CvAst *if_node = make_node(&f, CV_AST_IF, 3);
    if_node->as.conditional.condition = integer(&f,"1",3);
    if_node->as.conditional.then_branch = output(&f,integer(&f,"0",3),3);
    if_node->as.conditional.else_branch = output(&f,integer(&f,"2",3),3);
    append(&head,&tail,if_node);
    CvAst *while_node = make_node(&f,CV_AST_WHILE,4);
    while_node->as.loop.condition = floating(&f,"1.0",4);
    while_node->as.loop.body = output(&f,integer(&f,"0",4),4);
    append(&head,&tail,while_node);
    CvAst *init = assignment(&f,"loopvar",integer(&f,"0",5),5);
    CvAst *update = assignment(&f,"loopvar",integer(&f,"1",5),5);
    append(&head,&tail,for_loop(&f,init,integer(&f,"1",5),update,
                                 output(&f,integer(&f,"0",5),5),5));
    append(&head,&tail,declaration(&f,"bad_init",CV_TYPE_INT,floating(&f,"0.5",6),6));
    append(&head,&tail,declaration(&f,"target",CV_TYPE_INT,NULL,7));
    append(&head,&tail,assignment(&f,"target",boolean(&f,1,8),8));
    body->as.block.statements=head;
    SemanticResult *r=semantic_analyze(root);
    assert(r && !r->success && r->diagnostic_count==5);
    const char *codes[]={"SEM008","SEM008","SEM008","SEM003","SEM004"};
    for(int i=0;i<5;++i) assert(strcmp(r->diagnostics[i].code,codes[i])==0);
    semantic_result_dispose(r);
    puts("PASS BOOL conditions and initializer/assignment mismatches");
}

static void test_print_and_api_arguments(void)
{
    Fixture f={0}; CvAst *body; CvAst *root=make_program(&f,&body);
    CvAst *i=integer(&f,"4",2), *fl=floating(&f,"4.0",3), *b=boolean(&f,1,4);
    CvAst *head=NULL,*tail=NULL;
    append(&head,&tail,output(&f,i,2)); append(&head,&tail,output(&f,fl,3));
    append(&head,&tail,output(&f,b,4)); body->as.block.statements=head;
    SemanticResult *r=semantic_analyze(root);
    assert(r && r->success);
    assert(semantic_get_annotation(r,i)->inferred_type==TYPE_INT);
    assert(semantic_get_annotation(r,fl)->inferred_type==TYPE_FLOAT);
    assert(semantic_get_annotation(r,b)->inferred_type==TYPE_BOOL);
    assert(semantic_get_annotation(r,NULL)==NULL);
    assert(semantic_get_annotation(NULL,i)==NULL);
    assert(semantic_get_symbol(r,-1)==NULL && semantic_get_symbol(r,999)==NULL);
    assert(semantic_get_symbol(NULL,1)==NULL);
    semantic_result_dispose(r); semantic_result_dispose(NULL);
    assert(semantic_analyze(NULL)==NULL);
    puts("PASS print types, annotation/symbol APIs, and invalid arguments");
}

int main(void)
{
    test_declarations_and_resolution();
    test_undeclared_and_redeclaration();
    test_nested_shadowing_and_scope_error();
    test_for_loop_scope();
    test_expression_operators();
    test_conditions_and_mismatches();
    test_print_and_api_arguments();
    puts("PASS all Semantic Analysis tests using AST V2 public structures");
    return 0;
}