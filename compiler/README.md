# CodeVerse lexer and parser

The compiler front end parses one source buffer as C, C++, or Java. All three modes use the same Flex lexer, Bison parser, and C AST interface. The parser recognizes a beginner-level subset and returns the first lexical or syntax error with its source location.

## Build and test

Run this from the repository root with Node.js, Flex 2.6.4, Bison 2.7 or later, a C11 compiler, and an archiver available on `PATH`.

```text
node compiler/build.mjs --test
```

The script defaults to `win_flex` and `win_bison` on Windows, or `flex` and `bison` elsewhere. It uses `gcc` and `ar` by default. Set `FLEX`, `BISON`, `CC`, or `AR` to override a tool executable. Run without `--test` to build only. Generated files go into `compiler/build/`.

Use this command to check a file from Windows PowerShell.

```powershell
.\compiler\build\codeverse-parse.exe c .\example.c
```

The equivalent command on shells using Unix paths is `./compiler/build/codeverse-parse c ./example.c`. The language argument is `c`, `cpp`, or `java`. Use `-` or omit the file argument to parse stdin. The parser exits with 0 on success, 1 for a lexical or syntax error, or 2 for an invocation, file, or parser resource error. Diagnostics go to stderr.

## Supported syntax

- One entry point per file. C uses `int main(void)` or `int main()`, C++ uses `int main()`, and Java uses `public class Main` containing `public static void main(String[] args)`. Java permits a different parameter name.
- C optionally starts with `#include <stdio.h>`. C++ optionally starts with `#include <iostream>`. The parser recognizes these header lines as part of the source structure.
- Blocks, single-variable `int` declarations with optional initialization, assignments, `if`/`else`, `while`, and `return`. C and C++ return an expression. Java supports `return;`. Use braces for a declaration inside an `if` or `while` body.
- Decimal integer literals, identifiers matching `[A-Za-z_][A-Za-z0-9_]*`, parentheses, unary `+` and `-`, arithmetic `+`, `-`, `*`, `/`, `%`, and comparisons `==`, `!=`, `<`, `<=`, `>`, `>=`. The parser keeps integer spelling for Member 2 to check against the chosen language's range and type rules.
- C output accepts a `printf` format string with plain text, `%%`, and one integer expression per `%d`. C input accepts `scanf` formats with one or more `%d` conversions and optional whitespace. Each conversion requires one `&identifier`.
- C++ accepts `std::cout <<` with one or more expressions, string literals, or single-byte character literals. Parenthesize comparisons used as stream values. `std::cin >>` accepts one or more integer variable names.
- Java accepts `System.out.println` with one string literal or expression. For integer input, place `import java.util.Scanner;` before the class and `Scanner keyboard = new Scanner(System.in);` at the start of `main`. The Scanner name is user-chosen. Use the same name in `int n = keyboard.nextInt();` or `n = keyboard.nextInt();`.
- Line and block comments are supported. Literal escapes are `\n`, `\r`, `\t`, `\\`, `\'`, and `\"`.

The grammar is limited to the forms above. General preprocessing, arrays outside the Java entry point, extra classes and functions, general method calls, additional Scanner methods, and other numeric or character encodings are outside the subset. The parser constructs the AST. Member 2 owns scope, undeclared variables, type compatibility, initialization checks, and other semantic rules.

## Member 2 AST contract

The repository contained no confirmed compiler AST contract. `codeverse.h` defines the provisional `CV_AST_VERSION == 1` contract. Confirm this contract with both members before depending on it across branches. Any later breaking change needs an explicit agreement, a version change, and an update to the integration tests.

1. Include `codeverse.h` and link `compiler/build/libcodeverse.a` after the semantic analyzer's source or object files. Use `-Icompiler` when compiling from the repository root.
2. Map the selected language to `CV_LANG_C`, `CV_LANG_CPP`, or `CV_LANG_JAVA`. Call `cv_parse(language, source, byte_length, &result)` with a fresh `CvParseResult`. Pass the exact source byte count, excluding a terminating NUL. The source buffer is needed only during the call.
3. If parsing fails, read `result.diagnostic.stage`, `span`, and `message`. `result.root` is null. Return the diagnostic before running semantic analysis.
4. If parsing succeeds, read `result.root->as.program.language` and start semantic traversal at `result.root->as.program.body`. The body is a `CV_AST_BLOCK`. Visit its `as.block.statements` using `next` for sibling statements. Switch on each node's `kind` before reading the matching `as` member.
5. Treat the tree and strings as read-only. Keep semantic data in Member 2's structures. Use one owning result for each parse, then call `cv_parse_result_dispose(&result)` when finished, including on failure. The call releases the entire tree and its strings. Keep the result alive for as long as another pass needs those pointers. A result may be reused after disposal.

```c
#include "codeverse.h"
#include <stdio.h>

/* This is Member 2's entry point. */
int member2_analyze(const CvAst *program);

int check_source(CvLanguage language, const char *source, size_t length)
{
    CvParseResult result;
    if (!cv_parse(language, source, length, &result)) {
        const CvDiagnostic *error = &result.diagnostic;
        fprintf(stderr, "%d:%d %s\n", error->span.first_line,
                error->span.first_column, error->message);
        cv_parse_result_dispose(&result);
        return 1;
    }

    int status = member2_analyze(result.root);
    cv_parse_result_dispose(&result);
    return status;
}
```

For example, if `semantic_main.c` contains the analyzer and its own `main`, link it from the repository root with `gcc -std=c11 -Icompiler semantic_main.c compiler/build/libcodeverse.a -o semantic-check`. For C++, include the same header and use your C++ compiler as the linker driver.

| Node kind | Payload |
| --- | --- |
| `CV_AST_PROGRAM` | `as.program` holds the language and the main body. |
| `CV_AST_BLOCK` | `as.block.statements` is the head of a source-ordered list. It is null for an empty block. |
| `CV_AST_DECLARE` | `as.declaration` holds the integer variable name and a nullable initializer. |
| `CV_AST_ASSIGN` | `as.assignment` holds the target name and value expression. |
| `CV_AST_IF`, `CV_AST_WHILE` | `as.conditional` holds the condition and branches, with a nullable else branch. `as.loop` holds the condition and body. An unbraced body is a single statement. |
| `CV_AST_RETURN` | `as.return_statement.value` holds the native return expression or null for Java. |
| `CV_AST_OUTPUT` | `as.output.items` is an ordered list of text nodes and expressions. Insert no separators. Append a newline when `as.output.newline` is true. C format substitutions and C++ stream values are already ordered. |
| `CV_AST_INPUT` | `as.input.targets` lists the C or C++ integer destination identifiers in read order. |
| `CV_AST_READ_INT` | A Java Scanner read used as an initializer or assignment value. This expression produces one integer and carries no payload. |
| `CV_AST_BINARY`, `CV_AST_UNARY` | `as.binary` and `as.unary` hold the operator and operands. |
| `CV_AST_INTEGER`, `CV_AST_IDENTIFIER`, `CV_AST_TEXT` | `as.text` holds the decimal spelling, identifier, or decoded literal text. All strings end in NUL. |

`next` links block statements, output items, and input targets. Visit expression operands and control-flow subtrees through their named fields. Includes, the Java class and method wrapper, and Scanner setup are recognized source structure. They have no standalone AST nodes. An AST span starts at its first source byte and ends just after its last source byte. Line and column numbers start at 1. Columns count bytes, tabs count as one column, and CRLF counts as one newline. C output text split from a format string shares the span of that string token.

## Files

| File | Purpose |
| --- | --- |
| `lexer.l` | Turns source bytes into tokens, handles comments and literals, and identifies bad characters. |
| `parser.y` | Defines accepted source forms, chooses the language entry point, and connects parsed tokens into AST nodes. |
| `codeverse.h` | Defines the public AST, diagnostics, and functions for Member 2. |
| `internal.h` | Shares parser-only state and helper declarations between the compiler files. |
| `frontend.c` | Owns parsing setup, source positions, AST memory, and C input/output format handling. |
| `main.c` | Provides the file and stdin command-line parser. |
| `build.mjs` | Generates C from Flex and Bison, compiles the library and CLI, and can run tests. |
| `tests/run.mjs` | Checks all three exact frontend starters, selected-language behavior, and reported diagnostics. |
| `tests/ast.c` | Checks AST payloads, expression precedence, source spans, and result lifetime through the public C interface. |
| `.gitignore` | Keeps generated binaries and C files out of the repository. |
| `README.md` | Documents the supported subset and how to build, test, and integrate the parser. |
