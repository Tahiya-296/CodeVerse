#include "codeverse.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>

static CvParseResult parse(CvLanguage language, const char *source)
{
    CvParseResult result;
    if (!cv_parse(language, source, strlen(source), &result))
        fprintf(stderr, "%d:%d: %s\n", result.diagnostic.span.first_line,
                result.diagnostic.span.first_column, result.diagnostic.message);
    assert(result.diagnostic.stage == CV_DIAGNOSTIC_NONE);
    assert(result.root && result.root->kind == CV_AST_PROGRAM && !result.root->next);
    assert(result.root->as.program.language == language);
    assert(result.root->as.program.body->kind == CV_AST_BLOCK);
    return result;
}

static const CvAst *statements(CvParseResult result)
{
    return result.root->as.program.body->as.block.statements;
}

static void expect_text(const CvAst *node, CvAstKind kind, const char *text)
{
    assert(node && node->kind == kind && strcmp(node->as.text, text) == 0);
}

static void test_c(void)
{
    char source[] =
        "#include <stdio.h>\r\n"
        "int main(void) {\r\n"
        "\tint x = 2 + 3 * -(4 % 2);\r\n"
        "\tint y;\r\n"
        "\tscanf(\"%d%d\", &x, &y);\r\n"
        "\tif (x < y == 1) if (x != 0) x = y; else { x = 0; }\r\n"
        "\twhile (x >= 1) x = x - 1;\r\n"
        "\tprintf(\"a=%d%%, b=%d\\n\", x, y);\r\n"
        "\treturn 0;\r\n"
        "}";
    CvParseResult result = parse(CV_LANG_C, source);
    memset(source, 0, sizeof source);
    const CvAst *x = statements(result);
    assert(x->kind == CV_AST_DECLARE && strcmp(x->as.declaration.name, "x") == 0);
    assert(x->span.first_line == 3 && x->span.first_column == 2);
    assert(x->span.last_line == 3 && x->span.last_column == 27);
    const CvAst *sum = x->as.declaration.initializer;
    assert(sum->kind == CV_AST_BINARY && sum->as.binary.op == CV_OP_ADD);
    expect_text(sum->as.binary.left, CV_AST_INTEGER, "2");
    const CvAst *product = sum->as.binary.right;
    assert(product->kind == CV_AST_BINARY && product->as.binary.op == CV_OP_MULTIPLY);
    const CvAst *negative = product->as.binary.right;
    assert(negative->kind == CV_AST_UNARY && negative->as.unary.op == CV_OP_NEGATIVE);
    assert(negative->as.unary.operand->as.binary.op == CV_OP_REMAINDER);

    const CvAst *y = x->next;
    assert(y->kind == CV_AST_DECLARE && !y->as.declaration.initializer);
    const CvAst *input = y->next;
    assert(input->kind == CV_AST_INPUT);
    const CvAst *target = input->as.input.targets;
    expect_text(target, CV_AST_IDENTIFIER, "x");
    expect_text(target->next, CV_AST_IDENTIFIER, "y");
    assert(!target->next->next);

    const CvAst *outer_if = input->next;
    assert(outer_if->kind == CV_AST_IF && !outer_if->as.conditional.else_branch);
    const CvAst *condition = outer_if->as.conditional.condition;
    assert(condition->as.binary.op == CV_OP_EQ && condition->as.binary.left->as.binary.op == CV_OP_LT);
    const CvAst *inner_if = outer_if->as.conditional.then_branch;
    assert(inner_if->kind == CV_AST_IF && inner_if->as.conditional.else_branch->kind == CV_AST_BLOCK);
    assert(inner_if->as.conditional.then_branch->kind == CV_AST_ASSIGN && !inner_if->next);
    const CvAst *loop = outer_if->next;
    assert(loop->kind == CV_AST_WHILE && loop->as.loop.condition->as.binary.op == CV_OP_GE);
    assert(loop->as.loop.body->kind == CV_AST_ASSIGN && !loop->as.loop.body->next);
    const CvAst *output = loop->next;
    assert(output->kind == CV_AST_OUTPUT && !output->as.output.newline);
    const CvAst *item = output->as.output.items;
    expect_text(item, CV_AST_TEXT, "a=");
    item = item->next;
    expect_text(item, CV_AST_IDENTIFIER, "x");
    item = item->next;
    expect_text(item, CV_AST_TEXT, "%");
    item = item->next;
    expect_text(item, CV_AST_TEXT, ", b=");
    item = item->next;
    expect_text(item, CV_AST_IDENTIFIER, "y");
    item = item->next;
    expect_text(item, CV_AST_TEXT, "\n");
    assert(!item->next);
    assert(output->next->kind == CV_AST_RETURN && !output->next->next);
    expect_text(output->next->as.return_statement.value, CV_AST_INTEGER, "0");
    cv_parse_result_dispose(&result);
    assert(!result.root && !result.storage);
    puts("PASS C AST shape, precedence, spans, ownership and normalized I/O");
}

static void test_cpp(void)
{
    CvParseResult result = parse(CV_LANG_CPP,
        "#include <iostream>\n"
        "int main() { std::cin >> x >> y; std::cout << \"hello\" << (x < y) << '\\n'; }");
    const CvAst *input = statements(result);
    assert(input->kind == CV_AST_INPUT);
    expect_text(input->as.input.targets, CV_AST_IDENTIFIER, "x");
    expect_text(input->as.input.targets->next, CV_AST_IDENTIFIER, "y");
    assert(!input->as.input.targets->next->next);
    const CvAst *output = input->next;
    assert(output->kind == CV_AST_OUTPUT && !output->as.output.newline && !output->next);
    const CvAst *item = output->as.output.items;
    expect_text(item, CV_AST_TEXT, "hello");
    const CvAst *comparison = item->next;
    assert(comparison->kind == CV_AST_BINARY && comparison->as.binary.op == CV_OP_LT);
    expect_text(comparison->next, CV_AST_TEXT, "\n");
    assert(!comparison->next->next);
    cv_parse_result_dispose(&result);
    puts("PASS C++ AST shape and normalized stream I/O");
}

static void test_java(void)
{
    CvParseResult result = parse(CV_LANG_JAVA,
        "import java.util.Scanner;\n"
        "public class Main { public static void main(String[] args) {\n"
        "Scanner keyboard = new Scanner(System.in);\n"
        "int n = keyboard.nextInt(); n = keyboard.nextInt();\n"
        "System.out.println(n); return; } }");
    const CvAst *declaration = statements(result);
    assert(declaration->kind == CV_AST_DECLARE && declaration->span.first_line == 4);
    assert(strcmp(declaration->as.declaration.name, "n") == 0);
    assert(declaration->as.declaration.initializer->kind == CV_AST_READ_INT);
    const CvAst *assignment = declaration->next;
    assert(assignment->kind == CV_AST_ASSIGN && assignment->as.assignment.value->kind == CV_AST_READ_INT);
    const CvAst *output = assignment->next;
    assert(output->kind == CV_AST_OUTPUT && output->as.output.newline);
    expect_text(output->as.output.items, CV_AST_IDENTIFIER, "n");
    assert(!output->as.output.items->next);
    const CvAst *return_statement = output->next;
    assert(return_statement->kind == CV_AST_RETURN && !return_statement->as.return_statement.value);
    assert(!return_statement->next);
    cv_parse_result_dispose(&result);
    puts("PASS Java AST shape, Scanner lowering and println newline");
}

static void test_failure(void)
{
    const char source[] = "int main() {\r\t/* header\n */ return \0; }";
    CvParseResult result;
    assert(!cv_parse(CV_LANG_C, source, sizeof source - 1, &result));
    assert(!result.root && !result.storage);
    assert(result.diagnostic.stage == CV_DIAGNOSTIC_LEXICAL);
    assert(result.diagnostic.span.first_line == 3 && result.diagnostic.span.first_column == 12);
    assert(strcmp(result.diagnostic.message, "unexpected NUL byte") == 0);
    cv_parse_result_dispose(&result);
    cv_parse_result_dispose(&result);
    assert(!cv_parse(CV_LANG_C, NULL, 0, &result));
    assert(result.diagnostic.stage == CV_DIAGNOSTIC_ARGUMENT && !result.root);
    cv_parse_result_dispose(&result);
    result = parse(CV_LANG_C, "int main() {}");
    assert(!statements(result));
    cv_parse_result_dispose(&result);
    puts("PASS failed parse cleanup, original diagnostic, disposal and subsequent parse");
}

int main(void)
{
    test_c();
    test_cpp();
    test_java();
    test_failure();
    return 0;
}
