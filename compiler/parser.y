%require "2.7"
%define api.prefix "cv_parser_"
%define api.pure full
%error-verbose
%define parse.lac full
%locations
%parse-param {CvContext *ctx}
%parse-param {yyscan_t scanner}
%lex-param {CvContext *ctx}
%lex-param {yyscan_t scanner}
%expect 0

%code requires {
#include "internal.h"
#define CV_PARSER_LTYPE CvSpan
#define CV_PARSER_LTYPE_IS_DECLARED 1
#define CV_PARSER_LTYPE_IS_TRIVIAL 1
}

%code {
#include <stdio.h>
#include <string.h>

int cv_scan_lex(CV_PARSER_STYPE *value, CV_PARSER_LTYPE *location, yyscan_t scanner);

static int cv_parser_lex(CV_PARSER_STYPE *value, CV_PARSER_LTYPE *location,
                         CvContext *ctx, yyscan_t scanner)
{
    if (ctx->sent_language)
        return cv_scan_lex(value, location, scanner);
    ctx->sent_language = true;
    cv_advance(ctx, location, "", 0);
    switch (ctx->language) {
    case CV_LANG_C: return LANGUAGE_C;
    case CV_LANG_CPP: return LANGUAGE_CPP;
    case CV_LANG_JAVA: return LANGUAGE_JAVA;
    }
    return INVALID;
}

static void cv_parser_error(CvSpan *span, CvContext *ctx, yyscan_t scanner,
                            const char *message)
{
    (void)scanner;
    CvDiagnosticStage stage = strcmp(message, "memory exhausted") == 0
        ? CV_DIAGNOSTIC_RESOURCE : CV_DIAGNOSTIC_SYNTAX;
    const char prefix[] = "syntax error, ";
    if (strncmp(message, prefix, sizeof prefix - 1) == 0)
        message += sizeof prefix - 1;
    cv_diagnostic(ctx, stage, *span, message);
}

static bool require_name(CvContext *ctx, const char *actual, const char *expected,
                         CvSpan span, const char *message)
{
    if (strcmp(actual, expected) == 0)
        return true;
    cv_diagnostic(ctx, CV_DIAGNOSTIC_SYNTAX, span, message);
    return false;
}

static bool require_variable_name(CvContext *ctx, const char *name, CvSpan span)
{
    if (!ctx->scanner_name || strcmp(ctx->scanner_name, name) != 0)
        return true;
    cv_diagnostic(ctx, CV_DIAGNOSTIC_SYNTAX, span, "the Scanner variable is reserved for nextInt() calls");
    return false;
}

static bool require_header_line(CvContext *ctx, CvSpan header, CvSpan main_start)
{
    if (header.last_line < main_start.first_line)
        return true;
    cv_diagnostic(ctx, CV_DIAGNOSTIC_SYNTAX, main_start, "start main on a new line after #include");
    return false;
}

#define NODE(target, kind, span) do { \
    (target) = cv_node(ctx, (kind), (span)); \
    if (!(target)) YYABORT; \
} while (0)

#define BINARY(target, span, lhs, operator, rhs) do { \
    NODE(target, CV_AST_BINARY, span); \
    (target)->as.binary.op = (operator); \
    (target)->as.binary.left = (lhs); \
    (target)->as.binary.right = (rhs); \
} while (0)

#define UNARY(target, span, operator, value) do { \
    NODE(target, CV_AST_UNARY, span); \
    (target)->as.unary.op = (operator); \
    (target)->as.unary.operand = (value); \
} while (0)

#define TEXT_NODE(target, kind, span, value) do { \
    NODE(target, kind, span); \
    (target)->as.text = (value); \
} while (0)

#define REQUIRE_LANGUAGE(language, span, message) do { \
    if (!cv_require_language(ctx, (language), (span), (message))) YYABORT; \
} while (0)
}

%union {
    bool boolean;
    CvType type;
    const char *text;
    CvAst *node;
    CvList list;
}

%token LANGUAGE_C "C source" LANGUAGE_CPP "C++ source" LANGUAGE_JAVA "Java source"
%token C_HEADER "#include <stdio.h>" CPP_HEADER "#include <iostream>" DIRECTIVE "unsupported directive"
%token INT "int" VOID "void" RETURN "return" IF "if" ELSE "else" WHILE "while"
%token FLOAT_TYPE "float" BOOL_TYPE "bool" BOOLEAN_TYPE "boolean"
%token FOR "for" MAIN "main" PRINT "print" PRINTF "printf" SCANF "scanf"
%token PUBLIC "public" CLASS "class" STATIC "static" IMPORT "import" NEW "new"
%token UNSUPPORTED_KEYWORD "unsupported keyword" UNSUPPORTED_OPERATOR "unsupported operator"
%token EQ "==" NE "!=" LE "<=" GE ">=" SHIFT_OUT "<<" SHIFT_IN ">>" SCOPE "::"
%token AND "&&" OR "||"
%token INVALID "invalid token"
%token END 0 "end of input"
%token <text> IDENTIFIER "identifier" INTEGER "integer" FLOAT_LITERAL "float literal"
%token <boolean> BOOLEAN_LITERAL "boolean literal"
%token <text> STRING_LITERAL "string literal" CHAR_LITERAL "character literal"
%type <type> declaration_type
%type <text> name cpp_stream
%type <node> program_body native_program native_main educational_block block block_item
%type <node> declaration assignment for_initializer statement expression arithmetic optional_initializer
%type <node> c_output c_input c_target cpp_output cpp_input cpp_output_value cpp_target
%type <node> java_class java_main java_block java_output java_output_value assignment_value java_read
%type <list> block_items nonempty_block_items c_arguments c_targets cpp_output_items cpp_targets java_block_items

%nonassoc IF_WITHOUT_ELSE
%nonassoc ELSE
%left OR
%left AND
%left EQ NE
%left '<' '>' LE GE
%left '+' '-'
%left '*' '/' '%'
%right UNARY_PREFIX

%%

source:
    program_body {
        NODE(ctx->root, CV_AST_PROGRAM, @$);
        ctx->root->as.program.language = ctx->language;
        ctx->root->as.program.body = $1;
    }
;

program_body:
    LANGUAGE_C native_program { $$ = $2; }
  | LANGUAGE_CPP native_program { $$ = $2; }
  | LANGUAGE_JAVA java_import java_class { $$ = $3; }
  | LANGUAGE_JAVA educational_block { $$ = $2; }
;

native_program:
    native_main
  | native_header native_main {
        if (!require_header_line(ctx, @1, @2)) YYABORT;
        $$ = $2;
    }
  | educational_block
;

native_header:
    C_HEADER { REQUIRE_LANGUAGE(CV_LANG_C, @1, "#include <stdio.h> is available in C mode"); }
  | CPP_HEADER { REQUIRE_LANGUAGE(CV_LANG_CPP, @1, "#include <iostream> is available in C++ mode"); }
;

native_main:
    declaration_type MAIN '(' {
        if ($1 != CV_TYPE_INT) {
            cv_diagnostic(ctx, CV_DIAGNOSTIC_SYNTAX, @1, "main must have an int return type");
            YYABORT;
        }
    } main_parameters ')' block { $$ = $7; }
;

main_parameters:
    /* empty */
  | VOID { REQUIRE_LANGUAGE(CV_LANG_C, @1, "main(void) is available in C mode"); }
;

educational_block:
    block_items {
        NODE($$, CV_AST_BLOCK, @$);
        $$->as.block.statements = $1.first;
    }
;

java_import:
    /* empty */
  | IMPORT name '.' name '.' name ';' {
        if (!require_name(ctx, $2, "java", @2, "expected import java.util.Scanner;") ||
            !require_name(ctx, $4, "util", @4, "expected import java.util.Scanner;") ||
            !require_name(ctx, $6, "Scanner", @6, "expected import java.util.Scanner;"))
            YYABORT;
        ctx->scanner_import = true;
    }
;

java_class:
    PUBLIC CLASS name {
        if (!require_name(ctx, $3, "Main", @3, "expected public class Main")) YYABORT;
    } '{' java_main '}' { $$ = $6; }
;

java_main:
    PUBLIC STATIC VOID MAIN '(' name '[' ']' name ')' {
        if (!require_name(ctx, $6, "String", @6, "expected a String[] parameter for Java main"))
            YYABORT;
    } java_block { $$ = $12; }
;

java_block:
    '{' java_block_items '}' {
        NODE($$, CV_AST_BLOCK, @$);
        $$->as.block.statements = $2.first;
    }
;

java_block_items:
    /* empty */ { $$ = (CvList){0}; }
  | java_scanner block_items { $$ = $2; }
  | block_item block_items {
        $1->next = $2.first;
        $$ = (CvList){$1, $2.last ? $2.last : $1};
    }
;

java_scanner:
    name name '=' NEW name '(' name '.' name ')' ';' {
        if (!require_name(ctx, $1, "Scanner", @1, "expected a Scanner declaration") ||
            !require_name(ctx, $5, "Scanner", @5, "expected new Scanner(System.in)") ||
            !require_name(ctx, $7, "System", @7, "expected new Scanner(System.in)") ||
            !require_name(ctx, $9, "in", @9, "expected new Scanner(System.in)"))
            YYABORT;
        if (!ctx->scanner_import) {
            cv_diagnostic(ctx, CV_DIAGNOSTIC_SYNTAX, @1, "Scanner setup requires import java.util.Scanner;");
            YYABORT;
        }
        ctx->scanner_name = $2;
    }
;

block:
    '{' block_items '}' {
        NODE($$, CV_AST_BLOCK, @$);
        $$->as.block.statements = $2.first;
    }
;

block_items:
    /* empty */ { $$ = (CvList){0}; }
  | nonempty_block_items
;

nonempty_block_items:
    block_item { $$ = cv_append((CvList){0}, $1); }
  | nonempty_block_items block_item { $$ = cv_append($1, $2); }
;

block_item:
    statement
  | declaration ';' { $$ = $1; $$->span = @$; }
;

declaration:
    declaration_type name optional_initializer {
        if (!require_variable_name(ctx, $2, @2)) YYABORT;
        NODE($$, CV_AST_DECLARE, @$);
        $$->as.declaration.type = $1;
        $$->as.declaration.name = $2;
        $$->as.declaration.initializer = $3;
    }
;

declaration_type:
    INT { $$ = CV_TYPE_INT; }
  | FLOAT_TYPE { $$ = CV_TYPE_FLOAT; }
  | BOOL_TYPE { $$ = CV_TYPE_BOOL; }
  | BOOLEAN_TYPE { $$ = CV_TYPE_BOOL; }
;

optional_initializer:
    /* empty */ { $$ = NULL; }
  | '=' assignment_value { $$ = $2; }
;

assignment_value:
    expression
  | java_read
;

assignment:
    name '=' assignment_value {
        if (!require_variable_name(ctx, $1, @1)) YYABORT;
        NODE($$, CV_AST_ASSIGN, @$);
        $$->as.assignment.name = $1;
        $$->as.assignment.value = $3;
    }
;

for_initializer:
    declaration
  | assignment
;

statement:
    block
  | assignment ';' { $$ = $1; $$->span = @$; }
  | IF '(' expression ')' statement %prec IF_WITHOUT_ELSE {
        NODE($$, CV_AST_IF, @$);
        $$->as.conditional.condition = $3;
        $$->as.conditional.then_branch = $5;
    }
  | IF '(' expression ')' statement ELSE statement {
        NODE($$, CV_AST_IF, @$);
        $$->as.conditional.condition = $3;
        $$->as.conditional.then_branch = $5;
        $$->as.conditional.else_branch = $7;
    }
  | WHILE '(' expression ')' statement {
        NODE($$, CV_AST_WHILE, @$);
        $$->as.loop.condition = $3;
        $$->as.loop.body = $5;
    }
  | FOR '(' for_initializer ';' expression ';' assignment ')' statement {
        NODE($$, CV_AST_FOR, @$);
        $$->as.for_statement.initializer = $3;
        $$->as.for_statement.condition = $5;
        $$->as.for_statement.update = $7;
        $$->as.for_statement.body = $9;
    }
  | PRINT '(' expression ')' ';' {
        NODE($$, CV_AST_OUTPUT, @$);
        $$->as.output.items = $3;
        $$->as.output.newline = true;
    }
  | RETURN expression ';' {
        if (ctx->language == CV_LANG_JAVA) {
            cv_diagnostic(ctx, CV_DIAGNOSTIC_SYNTAX, @2, "Java main has a void return type");
            YYABORT;
        }
        NODE($$, CV_AST_RETURN, @$);
        $$->as.return_statement.value = $2;
    }
  | RETURN ';' {
        REQUIRE_LANGUAGE(CV_LANG_JAVA, @1, "return from C or C++ main requires an integer expression");
        NODE($$, CV_AST_RETURN, @$);
    }
  | c_output
  | c_input
  | cpp_output
  | cpp_input
  | java_output
;

c_output:
    PRINTF '(' STRING_LITERAL c_arguments ')' ';' {
        REQUIRE_LANGUAGE(CV_LANG_C, @1, "printf is available in C mode");
        $$ = cv_printf(ctx, $3, @3, $4, @$);
        if (!$$) YYABORT;
    }
;

c_arguments:
    /* empty */ { $$ = (CvList){0}; }
  | c_arguments ',' expression { $$ = cv_append($1, $3); }
;

c_input:
    SCANF '(' STRING_LITERAL c_targets ')' ';' {
        REQUIRE_LANGUAGE(CV_LANG_C, @1, "scanf is available in C mode");
        if (!cv_scanf(ctx, $3, @3, $4)) YYABORT;
        NODE($$, CV_AST_INPUT, @$);
        $$->as.input.targets = $4.first;
    }
;

c_targets:
    ',' c_target { $$ = cv_append((CvList){0}, $2); }
  | c_targets ',' c_target { $$ = cv_append($1, $3); }
;

c_target:
    '&' name { TEXT_NODE($$, CV_AST_IDENTIFIER, @2, $2); }
;

cpp_stream:
    name SCOPE name {
        REQUIRE_LANGUAGE(CV_LANG_CPP, @$, "std::cout and std::cin are available in C++ mode");
        if (!require_name(ctx, $1, "std", @1, "expected std before '::'")) YYABORT;
        $$ = $3;
    }
;

cpp_output:
    cpp_stream cpp_output_items ';' {
        if (!require_name(ctx, $1, "cout", @1, "expected std::cout before '<<'")) YYABORT;
        NODE($$, CV_AST_OUTPUT, @$);
        $$->as.output.items = $2.first;
    }
;

cpp_output_items:
    SHIFT_OUT cpp_output_value { $$ = cv_append((CvList){0}, $2); }
  | cpp_output_items SHIFT_OUT cpp_output_value { $$ = cv_append($1, $3); }
;

cpp_output_value:
    arithmetic
  | STRING_LITERAL { TEXT_NODE($$, CV_AST_TEXT, @1, $1); }
  | CHAR_LITERAL { TEXT_NODE($$, CV_AST_TEXT, @1, $1); }
;

cpp_input:
    cpp_stream cpp_targets ';' {
        if (!require_name(ctx, $1, "cin", @1, "expected std::cin before '>>'")) YYABORT;
        NODE($$, CV_AST_INPUT, @$);
        $$->as.input.targets = $2.first;
    }
;

cpp_targets:
    SHIFT_IN cpp_target { $$ = cv_append((CvList){0}, $2); }
  | cpp_targets SHIFT_IN cpp_target { $$ = cv_append($1, $3); }
;

cpp_target:
    name { TEXT_NODE($$, CV_AST_IDENTIFIER, @1, $1); }
;

java_output:
    name '.' name '.' name '(' java_output_value ')' ';' {
        REQUIRE_LANGUAGE(CV_LANG_JAVA, @1, "System.out.println is available in Java mode");
        if (!require_name(ctx, $1, "System", @1, "expected System.out.println") ||
            !require_name(ctx, $3, "out", @3, "expected System.out.println") ||
            !require_name(ctx, $5, "println", @5, "expected System.out.println"))
            YYABORT;
        NODE($$, CV_AST_OUTPUT, @$);
        $$->as.output.items = $7;
        $$->as.output.newline = true;
    }
;

java_output_value:
    expression
  | STRING_LITERAL { TEXT_NODE($$, CV_AST_TEXT, @1, $1); }
;

java_read:
    name '.' name '(' ')' {
        REQUIRE_LANGUAGE(CV_LANG_JAVA, @1, "Scanner.nextInt() is available in Java mode");
        if (!require_name(ctx, $3, "nextInt", @3, "expected nextInt() for Scanner input"))
            YYABORT;
        if (!ctx->scanner_name || strcmp(ctx->scanner_name, $1) != 0) {
            cv_diagnostic(ctx, CV_DIAGNOSTIC_SYNTAX, @1, "nextInt() must use the Scanner declared at the start of main");
            YYABORT;
        }
        NODE($$, CV_AST_READ_INT, @$);
    }
;

name:
    IDENTIFIER
  | MAIN { $$ = "main"; }
  | PRINT { $$ = "print"; }
  | PRINTF { $$ = "printf"; }
  | SCANF { $$ = "scanf"; }
;

expression:
    arithmetic
  | expression OR expression  { BINARY($$, @$, $1, CV_OP_OR, $3); }
  | expression AND expression { BINARY($$, @$, $1, CV_OP_AND, $3); }
  | expression EQ expression  { BINARY($$, @$, $1, CV_OP_EQ, $3); }
  | expression NE expression  { BINARY($$, @$, $1, CV_OP_NE, $3); }
  | expression '<' expression { BINARY($$, @$, $1, CV_OP_LT, $3); }
  | expression LE expression  { BINARY($$, @$, $1, CV_OP_LE, $3); }
  | expression '>' expression { BINARY($$, @$, $1, CV_OP_GT, $3); }
  | expression GE expression  { BINARY($$, @$, $1, CV_OP_GE, $3); }
;

arithmetic:
    INTEGER { TEXT_NODE($$, CV_AST_INTEGER, @1, $1); }
  | FLOAT_LITERAL { TEXT_NODE($$, CV_AST_FLOAT, @1, $1); }
  | BOOLEAN_LITERAL {
        NODE($$, CV_AST_BOOL, @1);
        $$->as.boolean = $1;
    }
  | name {
        if (!require_variable_name(ctx, $1, @1)) YYABORT;
        TEXT_NODE($$, CV_AST_IDENTIFIER, @1, $1);
    }
  | '(' expression ')' { $$ = $2; $$->span = @$; }
  | '+' arithmetic %prec UNARY_PREFIX { UNARY($$, @$, CV_OP_POSITIVE, $2); }
  | '-' arithmetic %prec UNARY_PREFIX { UNARY($$, @$, CV_OP_NEGATIVE, $2); }
  | '!' arithmetic %prec UNARY_PREFIX { UNARY($$, @$, CV_OP_NOT, $2); }
  | arithmetic '+' arithmetic { BINARY($$, @$, $1, CV_OP_ADD, $3); }
  | arithmetic '-' arithmetic { BINARY($$, @$, $1, CV_OP_SUBTRACT, $3); }
  | arithmetic '*' arithmetic { BINARY($$, @$, $1, CV_OP_MULTIPLY, $3); }
  | arithmetic '/' arithmetic { BINARY($$, @$, $1, CV_OP_DIVIDE, $3); }
  | arithmetic '%' arithmetic { BINARY($$, @$, $1, CV_OP_REMAINDER, $3); }
;

%%
