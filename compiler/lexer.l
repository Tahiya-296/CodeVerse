%option reentrant bison-bridge bison-locations noyywrap nodefault
%option nounput noinput never-interactive nounistd prefix="cv_scan_"
%option extra-type="CvContext *"
%x COMMENT

%{
#include "parser.h"
#define YYSTYPE CV_PARSER_STYPE
#define YYLTYPE CV_PARSER_LTYPE
#define YY_USER_ACTION cv_advance(yyextra, yylloc, yytext, (size_t)yyleng);
#define COPY_TOKEN(token) do { \
    yylval->text = cv_copy(yyextra, yytext, (size_t)yyleng, *yylloc); \
    return yylval->text ? (token) : INVALID; \
} while (0)
#define LITERAL_TOKEN(token) do { \
    yylval->text = cv_literal(yyextra, yytext, (size_t)yyleng, *yylloc); \
    return yylval->text ? (token) : INVALID; \
} while (0)
%}

NEWLINE    (\r\n|\r|\n)
STRING     \"([^"\\\r\n\x00]|\\[^\r\n\x00])*\"
CHARACTER  \'([^'\\\r\n\x00]|\\[^\r\n\x00])*\'
IDENT      [a-zA-Z_][a-zA-Z_0-9]*
EXPONENT   [eE][+-]?[0-9]+
DECIMAL_POINT ([0-9]+\.[0-9]*|\.[0-9]+)
FLOATING   ({DECIMAL_POINT}{EXPONENT}?|[0-9]+{EXPONENT})[fF]?
COMMON_KW  break|case|char|const|continue|default|do|double|enum|goto|long|short|switch|volatile
C_CPP_KW   auto|extern|inline|register|signed|sizeof|struct|typedef|union|unsigned
C_KW       _Alignas|_Alignof|_Atomic|_Bool|_Complex|_Generic|_Imaginary|_Noreturn|_Static_assert|_Thread_local|restrict
CPP_JAVA_KW catch|private|protected|this|throw|try
CPP_KW     alignas|alignof|and|and_eq|asm|bitand|bitor|char8_t|char16_t|char32_t|compl|concept|const_cast|consteval|constexpr|constinit|co_await|co_return|co_yield|decltype|delete|dynamic_cast|explicit|export|friend|mutable|namespace|noexcept|not|not_eq|nullptr|operator|or|or_eq|reinterpret_cast|requires|static_assert|static_cast|template|thread_local|typeid|typename|using|virtual|wchar_t|xor|xor_eq
JAVA_KW    _|abstract|assert|byte|extends|final|finally|implements|instanceof|interface|native|null|package|strictfp|super|synchronized|throws|transient

%%

[ \t\v\f]+                  { /* whitespace */ }
{NEWLINE}                    { /* newline */ }
"//"[^\r\n\x00]*             { /* line comment */ }
"/*"                         { yyextra->comment_start = *yylloc; BEGIN(COMMENT); }
<COMMENT>"*/"                { BEGIN(INITIAL); }
<COMMENT>[^*\r\n\x00]+       { /* block comment text */ }
<COMMENT>"*"                 { /* star inside a comment */ }
<COMMENT>{NEWLINE}           { /* newline inside a comment */ }
<COMMENT><<EOF>>             {
    CvSpan span = yyextra->comment_start;
    span.last_line = yyextra->line;
    span.last_column = yyextra->column;
    cv_diagnostic(yyextra, CV_DIAGNOSTIC_LEXICAL, span, "unterminated block comment");
    return INVALID;
}

"#"[ \t]*include[ \t]*"<stdio.h>"  { return C_HEADER; }
"#"[ \t]*include[ \t]*"<iostream>" { return CPP_HEADER; }
"#"                              { return DIRECTIVE; }
"int"                            { return INT; }
"float"                          { return FLOAT_TYPE; }
"bool"                           { if (yyextra->language != CV_LANG_JAVA) return BOOL_TYPE; COPY_TOKEN(IDENTIFIER); }
"boolean"                        { if (yyextra->language == CV_LANG_JAVA) return BOOLEAN_TYPE; COPY_TOKEN(IDENTIFIER); }
"true"                           { yylval->boolean = true; return BOOLEAN_LITERAL; }
"false"                          { yylval->boolean = false; return BOOLEAN_LITERAL; }
"void"                           { return VOID; }
"return"                         { return RETURN; }
"if"                             { return IF; }
"else"                           { return ELSE; }
"while"                          { return WHILE; }
"for"                            { return FOR; }
"main"                           { return MAIN; }
"print"                          { return PRINT; }
"printf"                         { return PRINTF; }
"scanf"                          { return SCANF; }
"public"                         { if (yyextra->language != CV_LANG_C) return PUBLIC; COPY_TOKEN(IDENTIFIER); }
"class"                          { if (yyextra->language != CV_LANG_C) return CLASS; COPY_TOKEN(IDENTIFIER); }
"static"                         { return STATIC; }
"import"                         { if (yyextra->language == CV_LANG_JAVA) return IMPORT; COPY_TOKEN(IDENTIFIER); }
"new"                            { if (yyextra->language != CV_LANG_C) return NEW; COPY_TOKEN(IDENTIFIER); }
{COMMON_KW}                      { return UNSUPPORTED_KEYWORD; }
"=="                             { return EQ; }
"!="                             { return NE; }
"<="                             { return LE; }
">="                             { return GE; }
"&&"                             { return AND; }
"||"                             { return OR; }
"<<"                             { return SHIFT_OUT; }
">>"                             { return SHIFT_IN; }
"::"                             { return SCOPE; }
"++"|"--"|"+="|"-="|"*="|"/="|"%="|"->"|"<<="|">>="|">>>"|">>>="|"&="|"|="|"^=" {
    return UNSUPPORTED_OPERATOR;
}
[=+*/%!<>(){};,&.\[\]-]          { return (unsigned char)yytext[0]; }
{C_CPP_KW}                       { if (yyextra->language != CV_LANG_JAVA) return UNSUPPORTED_KEYWORD; COPY_TOKEN(IDENTIFIER); }
{C_KW}                           { if (yyextra->language == CV_LANG_C) return UNSUPPORTED_KEYWORD; COPY_TOKEN(IDENTIFIER); }
{CPP_JAVA_KW}                    { if (yyextra->language != CV_LANG_C) return UNSUPPORTED_KEYWORD; COPY_TOKEN(IDENTIFIER); }
{CPP_KW}                        { if (yyextra->language == CV_LANG_CPP) return UNSUPPORTED_KEYWORD; COPY_TOKEN(IDENTIFIER); }
{JAVA_KW}                       { if (yyextra->language == CV_LANG_JAVA) return UNSUPPORTED_KEYWORD; COPY_TOKEN(IDENTIFIER); }
{IDENT}                          { COPY_TOKEN(IDENTIFIER); }
{FLOATING}                       { COPY_TOKEN(FLOAT_LITERAL); }
0[0-9]+|[0-9]+{IDENT}            {
    cv_diagnostic(yyextra, CV_DIAGNOSTIC_LEXICAL, *yylloc, "expected a decimal integer without a leading zero or suffix");
    return INVALID;
}
[0-9]+                           { COPY_TOKEN(INTEGER); }
{STRING}                         { LITERAL_TOKEN(STRING_LITERAL); }
{CHARACTER}                      { LITERAL_TOKEN(CHAR_LITERAL); }
\"([^"\\\r\n\x00]|\\[^\r\n\x00])*\\? {
    cv_diagnostic(yyextra, CV_DIAGNOSTIC_LEXICAL, *yylloc, "unterminated string literal");
    return INVALID;
}
\'([^'\\\r\n\x00]|\\[^\r\n\x00])*\\? {
    cv_diagnostic(yyextra, CV_DIAGNOSTIC_LEXICAL, *yylloc, "unterminated character literal");
    return INVALID;
}

<INITIAL,COMMENT>\x00        {
    cv_diagnostic(yyextra, CV_DIAGNOSTIC_LEXICAL, *yylloc, "unexpected NUL byte");
    return INVALID;
}
.                            {
    char message[64];
    unsigned int byte = (unsigned char)yytext[0];
    if (byte >= 32 && byte <= 126)
        snprintf(message, sizeof message, "unexpected character '%c'", (int)byte);
    else
        snprintf(message, sizeof message, "unexpected byte 0x%02X", byte);
    cv_diagnostic(yyextra, CV_DIAGNOSTIC_LEXICAL, *yylloc, message);
    return INVALID;
}
<<EOF>>                      { cv_advance(yyextra, yylloc, "", 0); return 0; }
%%
