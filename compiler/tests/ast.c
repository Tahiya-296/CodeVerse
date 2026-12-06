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
    assert(x->as.declaration.type == CV_TYPE_INT);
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
    assert(declaration->as.declaration.type == CV_TYPE_INT);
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

static void test_educational_program(CvLanguage language)
{
    char source[512];
    const char *boolean_type = language == CV_LANG_JAVA ? "boolean" : "bool";
    int length = snprintf(source, sizeof source,
        "// lesson\r\n"
        "int main = 0;\r\n"
        "float value = .5E+2f;\r\n"
        "%s active = true;\r\n"
        "for (int i = 0; !false && i < 3 || false; i = i + 1) {\r\n"
        "  if (active) print(value); else print(false);\r\n"
        "}\r\n"
        "for (main = 0; main != 1; main = main + 1) print(main);\r\n"
        "int print = 1;\r\n"
        "print(print);", boolean_type);
    assert(length > 0 && (size_t)length < sizeof source);
    CvParseResult result = parse(language, source);
    memset(source, 0, sizeof source);

    const CvAst *block = result.root->as.program.body;
    assert(block->span.first_line == 2 && block->span.first_column == 1);
    const CvAst *integer = block->as.block.statements;
    assert(integer->kind == CV_AST_DECLARE && integer->as.declaration.type == CV_TYPE_INT);
    expect_text(integer->as.declaration.initializer, CV_AST_INTEGER, "0");
    const CvAst *floating = integer->next;
    assert(floating->kind == CV_AST_DECLARE && floating->as.declaration.type == CV_TYPE_FLOAT);
    const CvAst *literal = floating->as.declaration.initializer;
    expect_text(literal, CV_AST_FLOAT, ".5E+2f");
    assert(literal->span.first_line == 3 && literal->span.first_column == 15);
    assert(literal->span.last_line == 3 && literal->span.last_column == 21);
    const CvAst *boolean = floating->next;
    assert(boolean->kind == CV_AST_DECLARE && boolean->as.declaration.type == CV_TYPE_BOOL);
    const CvAst *truth = boolean->as.declaration.initializer;
    assert(truth->kind == CV_AST_BOOL && truth->as.boolean);

    const CvAst *loop = boolean->next;
    assert(loop->kind == CV_AST_FOR);
    assert(loop->span.first_line == 5 && loop->span.first_column == 1);
    assert(loop->span.last_line == 7 && loop->span.last_column == 2);
    const CvAst *init = loop->as.for_statement.initializer;
    assert(init->kind == CV_AST_DECLARE && init->as.declaration.type == CV_TYPE_INT);
    assert(strcmp(init->as.declaration.name, "i") == 0 && !init->next);
    assert(init->span.first_column == 6 && init->span.last_column == 15);
    const CvAst *condition = loop->as.for_statement.condition;
    assert(condition->kind == CV_AST_BINARY && condition->as.binary.op == CV_OP_OR);
    const CvAst *disjunct = condition->as.binary.right;
    assert(disjunct->kind == CV_AST_BOOL && !disjunct->as.boolean);
    const CvAst *conjunction = condition->as.binary.left;
    assert(conjunction->kind == CV_AST_BINARY && conjunction->as.binary.op == CV_OP_AND);
    const CvAst *negation = conjunction->as.binary.left;
    assert(negation->kind == CV_AST_UNARY && negation->as.unary.op == CV_OP_NOT);
    assert(negation->as.unary.operand->kind == CV_AST_BOOL && !negation->as.unary.operand->as.boolean);
    const CvAst *comparison = conjunction->as.binary.right;
    assert(comparison->kind == CV_AST_BINARY && comparison->as.binary.op == CV_OP_LT);
    const CvAst *update = loop->as.for_statement.update;
    assert(update->kind == CV_AST_ASSIGN && strcmp(update->as.assignment.name, "i") == 0 && !update->next);
    assert(update->as.assignment.value->kind == CV_AST_BINARY && update->as.assignment.value->as.binary.op == CV_OP_ADD);
    const CvAst *body = loop->as.for_statement.body;
    assert(body->kind == CV_AST_BLOCK && !body->next);
    const CvAst *conditional = body->as.block.statements;
    assert(conditional->kind == CV_AST_IF && !conditional->next);
    const CvAst *output = conditional->as.conditional.then_branch;
    assert(output->kind == CV_AST_OUTPUT && output->as.output.newline);
    expect_text(output->as.output.items, CV_AST_IDENTIFIER, "value");
    assert(!output->as.output.items->next);
    output = conditional->as.conditional.else_branch;
    assert(output->kind == CV_AST_OUTPUT && output->as.output.newline);
    assert(output->as.output.items->kind == CV_AST_BOOL && !output->as.output.items->as.boolean);

    loop = loop->next;
    assert(loop->kind == CV_AST_FOR);
    assert(loop->as.for_statement.initializer->kind == CV_AST_ASSIGN);
    assert(loop->as.for_statement.body->kind == CV_AST_OUTPUT);
    assert(loop->next->kind == CV_AST_DECLARE && strcmp(loop->next->as.declaration.name, "print") == 0);
    output = loop->next->next;
    assert(output->kind == CV_AST_OUTPUT && !output->next);
    expect_text(output->as.output.items, CV_AST_IDENTIFIER, "print");

    cv_parse_result_dispose(&result);
    assert(!result.root && !result.storage && result.diagnostic.stage == CV_DIAGNOSTIC_NONE);
}

static void test_operators(void)
{
    const struct { const char *text; CvOperator op; } binary_cases[] = {
        {"+", CV_OP_ADD}, {"-", CV_OP_SUBTRACT}, {"*", CV_OP_MULTIPLY},
        {"/", CV_OP_DIVIDE}, {"%", CV_OP_REMAINDER},
        {"<", CV_OP_LT}, {">", CV_OP_GT}, {"<=", CV_OP_LE}, {">=", CV_OP_GE},
        {"==", CV_OP_EQ}, {"!=", CV_OP_NE}, {"&&", CV_OP_AND}, {"||", CV_OP_OR}
    };
    for (size_t i = 0; i < sizeof binary_cases / sizeof binary_cases[0]; ++i) {
        char source[32];
        snprintf(source, sizeof source, "print(a %s b);", binary_cases[i].text);
        CvParseResult result = parse(CV_LANG_C, source);
        const CvAst *expression = statements(result)->as.output.items;
        assert(expression->kind == CV_AST_BINARY && expression->as.binary.op == binary_cases[i].op);
        expect_text(expression->as.binary.left, CV_AST_IDENTIFIER, "a");
        expect_text(expression->as.binary.right, CV_AST_IDENTIFIER, "b");
        cv_parse_result_dispose(&result);
    }
    CvParseResult result = parse(CV_LANG_CPP, "print(!a == b || c || d && e && f);");
    const CvAst *root = statements(result)->as.output.items;
    assert(root->kind == CV_AST_BINARY && root->as.binary.op == CV_OP_OR);
    const CvAst *left_or = root->as.binary.left;
    assert(left_or->kind == CV_AST_BINARY && left_or->as.binary.op == CV_OP_OR);
    const CvAst *equality = left_or->as.binary.left;
    assert(equality->kind == CV_AST_BINARY && equality->as.binary.op == CV_OP_EQ);
    assert(equality->as.binary.left->kind == CV_AST_UNARY && equality->as.binary.left->as.unary.op == CV_OP_NOT);
    const CvAst *right_and = root->as.binary.right;
    assert(right_and->kind == CV_AST_BINARY && right_and->as.binary.op == CV_OP_AND);
    assert(right_and->as.binary.left->kind == CV_AST_BINARY && right_and->as.binary.left->as.binary.op == CV_OP_AND);
    cv_parse_result_dispose(&result);

    result = parse(CV_LANG_C, "print(+x); print(-x); print(!x); print(!!x);");
    const CvOperator unary_ops[] = {CV_OP_POSITIVE, CV_OP_NEGATIVE, CV_OP_NOT};
    const CvAst *statement = statements(result);
    for (size_t i = 0; i < sizeof unary_ops / sizeof unary_ops[0]; ++i) {
        assert(statement && statement->kind == CV_AST_OUTPUT);
        const CvAst *expression = statement->as.output.items;
        assert(expression->kind == CV_AST_UNARY && expression->as.unary.op == unary_ops[i]);
        expect_text(expression->as.unary.operand, CV_AST_IDENTIFIER, "x");
        statement = statement->next;
    }
    assert(statement && statement->kind == CV_AST_OUTPUT && !statement->next);
    const CvAst *outer_not = statement->as.output.items;
    assert(outer_not->kind == CV_AST_UNARY && outer_not->as.unary.op == CV_OP_NOT);
    const CvAst *inner_not = outer_not->as.unary.operand;
    assert(inner_not->kind == CV_AST_UNARY && inner_not->as.unary.op == CV_OP_NOT);
    expect_text(inner_not->as.unary.operand, CV_AST_IDENTIFIER, "x");
    cv_parse_result_dispose(&result);
    puts("PASS binary and unary operators, logical precedence and associativity, repeated negation");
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
    const char invalid_for[] = "float n = .5; for (int i = 0; ; i = i + 1) print(i);";
    assert(!cv_parse(CV_LANG_C, invalid_for, sizeof invalid_for - 1, &result));
    assert(!result.root && !result.storage && result.diagnostic.stage == CV_DIAGNOSTIC_SYNTAX);
    assert(result.diagnostic.span.first_line == 1 && result.diagnostic.span.first_column == 31);
    cv_parse_result_dispose(&result);
    cv_parse_result_dispose(&result);
    puts("PASS failed parse cleanup, original diagnostic, disposal and subsequent parse");
}

int main(void)
{
    test_c();
    test_cpp();
    test_java();
    test_educational_program(CV_LANG_C);
    test_educational_program(CV_LANG_CPP);
    test_educational_program(CV_LANG_JAVA);
    puts("PASS C, C++ and Java educational AST types, locations, loops, output and ownership");
    test_operators();
    test_failure();
    return 0;
}
