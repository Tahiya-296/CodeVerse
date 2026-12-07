# CodeVerse lexer and parser

The compiler front end parses one source buffer in C, C++, or Java mode and produces an AST V2 tree. All three modes use the same Flex lexer, Bison parser, and C interface. On a lexical or syntax error, the front end returns the first diagnostic with its source span.

## Build and test

Run this from the repository root with Node.js, Flex 2.6.4, Bison 2.7 or later, a C11 compiler, and an archiver available on `PATH`.

```text
node compiler/build.mjs --test
```

The command regenerates the lexer and parser, builds the library and CLI, and runs the CLI and AST tests. The script defaults to `win_flex` and `win_bison` on Windows, or `flex` and `bison` elsewhere. It uses `gcc` and `ar` by default. Set `FLEX`, `BISON`, `CC`, or `AR` to override a tool executable. Run without `--test` to build only. Generated files go into `compiler/build/`.

Use this command to check a file from Windows PowerShell.

```powershell
.\compiler\build\codeverse-parse.exe c .\example.c
```

The equivalent command on shells using Unix paths is `./compiler/build/codeverse-parse c ./example.c`. The language argument is `c`, `cpp`, or `java`. Use `-` or omit the file argument to parse stdin. The parser exits with 0 on success, 1 for a lexical or syntax error, or 2 for an invocation, file, or parser resource error. Diagnostics go to stderr.

## Supported syntax

Write statements directly in any of the three modes. This example uses the same source in C, C++, and Java.

```text
float step = 0.5;
for (int i = 0; i < 3 && !(i == 2); i = i + 1) {
    print(i * step);
}
```

- Declarations introduce one variable and may have an initializer. All modes support `int` and `float`. Use `bool` in C and C++ and `boolean` in Java. Both spellings map to `CV_TYPE_BOOL` in their respective modes.
- Expressions support decimal integers such as `42`, floating-point literals such as `0.5`, `.5`, `1.`, `2e-3`, and `0.5f`, Boolean literals `true` and `false`, identifiers matching `[A-Za-z_][A-Za-z0-9_]*`, and parentheses. Float literals require a decimal point or an exponent and accept an optional `f` or `F` suffix. Numeric literals preserve their source spelling.
- Operator precedence runs from unary `+`, `-`, and `!` through `*`, `/`, and `%`, then binary `+` and `-`, then `<`, `<=`, `>`, and `>=`, then `==` and `!=`, then `&&`, then `||`. Binary operators at the same precedence group from the left. Prefix operators nest from the right, so `!!x` means `!(!x)`.
- Statements include assignments, nested blocks, `if` with an optional `else`, `while`, `for`, and `return`. An unbraced body is one statement. Use a block to declare a variable inside a body. C and C++ use `return expression;`. Java uses `return;`.
- A `for` header requires an initializer, a condition, and an update. The initializer is a declaration or an assignment. The update is an assignment such as `i = i + 1`.
- `print(expression);` takes one expression and appends a newline in all three modes.

### Wrapped programs and native I/O

The existing wrapped forms also work. C accepts `int main(void)` or `int main()` with an optional `#include <stdio.h>` on a preceding line. C++ accepts `int main()` with an optional `#include <iostream>` on a preceding line. Java accepts `public class Main` with `public static void main(String[] args)` and permits a different parameter name.

- C output accepts a `printf` format string with plain text, `%%`, and one integer expression per `%d`. C input accepts `scanf` formats with one or more `%d` conversions and optional whitespace. Each conversion requires one `&identifier`.
- C++ accepts `std::cout <<` with one or more values, including arithmetic expressions, string literals, and single-byte character literals. Parenthesize binary comparison or logical expressions used as stream values. `std::cin >>` accepts one or more integer variable names.
- Java accepts `System.out.println` with one string literal or expression. For integer input, place `import java.util.Scanner;` before the class and `Scanner keyboard = new Scanner(System.in);` at the start of `main`. The Scanner name is user-chosen. Use the same name in `int n = keyboard.nextInt();` or `n = keyboard.nextInt();`.
- Line and block comments are supported. Literal escapes are `\n`, `\r`, `\t`, `\\`, `\'`, and `\"`.

### Current limitations

The subset excludes omitted `for` clauses, increment and decrement operators, compound assignments, general preprocessing, arrays outside the Java entry point, extra classes and functions, general method calls, and additional Scanner methods. Numeric forms such as hexadecimal integers or floats, integer literals with leading zeros or suffixes, and Java suffix-only floats such as `1f` are outside the grammar. String and character literals are limited to the native I/O forms described above. Member 2 owns scope resolution, type checking, numeric range checks, and initialization checks.

## AST V2 contract

`codeverse.h` defines `CV_AST_VERSION == 2`. The `cv_parse()` and `cv_parse_result_dispose()` signatures and existing node and operator enum values still apply. Rebuild downstream code against the V2 header and `libcodeverse.a` together because the `CvAst` layout changed. Update AST visitors to read `as.declaration.type` and handle `CV_AST_FLOAT`, `CV_AST_BOOL`, `CV_AST_FOR`, `CV_OP_AND`, `CV_OP_OR`, and `CV_OP_NOT`. Shared `print` uses the existing output visitor.

1. Include `codeverse.h` and link `compiler/build/libcodeverse.a` after the semantic analyzer's source or object files. Use `-Icompiler` when compiling from the repository root.
2. Map the selected language to `CV_LANG_C`, `CV_LANG_CPP`, or `CV_LANG_JAVA`. Call `cv_parse(language, source, byte_length, &result)` with a fresh `CvParseResult`. Pass the exact source byte count, excluding a terminating NUL. The source buffer is needed only during the call.
3. If parsing fails, read `result.diagnostic.stage`, `span`, and `message` before disposal. The front end frees the partial tree and leaves `result.root` null.
4. If parsing succeeds, read `result.root->as.program.language` and start traversal at `result.root->as.program.body`. Both wrapper-free and wrapped programs have a `CV_AST_BLOCK` body. Walk `as.block.statements` using `next` and check each node's `kind` before reading its payload.
5. Keep one owning `CvParseResult` per parse. Its nodes and strings are borrowed read-only by downstream passes. Store semantic data separately. Call `cv_parse_result_dispose(&result)` when the last pass has finished using the AST, or after reading the diagnostic on failure. Disposal frees the owned allocations and clears the result, which can then be reused.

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
| `CV_AST_PROGRAM` | `as.program.language` holds the selected mode and `as.program.body` points to the top-level block. |
| `CV_AST_BLOCK` | `as.block.statements` is the head of a source-ordered list. It is null for an empty block. |
| `CV_AST_DECLARE` | `as.declaration` holds `name`, an optional `initializer`, and `type` (`CV_TYPE_INT`, `CV_TYPE_FLOAT`, or `CV_TYPE_BOOL`). |
| `CV_AST_ASSIGN` | `as.assignment` holds the target name and value expression. |
| `CV_AST_IF`, `CV_AST_WHILE` | `as.conditional` holds the condition and branches, with a nullable else branch. `as.loop` holds the condition and body. An unbraced body is a single statement. |
| `CV_AST_FOR` | `as.for_statement` holds `initializer`, `condition`, `update`, and `body`. The initializer is a declaration or assignment. The update is an assignment. All four children are required. |
| `CV_AST_RETURN` | `as.return_statement.value` holds the native return expression or null for Java. |
| `CV_AST_OUTPUT` | `as.output.items` is an ordered list of text nodes and expressions, printed without separators. Append a newline when `as.output.newline` is true. Shared `print` has one expression item and sets `newline` to true. C format substitutions and C++ stream values are already ordered. |
| `CV_AST_INPUT` | `as.input.targets` lists the C or C++ integer destination identifiers in read order. |
| `CV_AST_READ_INT` | A Java Scanner read used as an initializer or assignment value. This expression produces one integer and carries no payload. |
| `CV_AST_BINARY`, `CV_AST_UNARY` | `as.binary` holds `op`, `left`, and `right`. `as.unary` holds `op` and `operand`. Logical AND and OR use `CV_OP_AND` and `CV_OP_OR` on binary nodes. Logical NOT uses `CV_OP_NOT` on a unary node. |
| `CV_AST_INTEGER`, `CV_AST_FLOAT` | `as.text` holds the NUL-terminated source spelling. The node kind identifies the literal type. |
| `CV_AST_BOOL` | `as.boolean` holds a C `bool` value. |
| `CV_AST_IDENTIFIER`, `CV_AST_TEXT` | `as.text` holds NUL-terminated identifier spelling or decoded literal text. |

`next` links block statements, output items, and input targets. Visit expression operands and control-flow subtrees through their named fields.

`CvSpan` uses half-open source ranges. The start is inclusive and the end is the position immediately after the covered text. Lines and columns start at 1. Columns count bytes, tabs count as one column, and CRLF counts as one newline. A parenthesized expression's span includes its parentheses. C output text split from a format string shares the span of that string token.

## Files

| File | Purpose |
| --- | --- |
| `lexer.l` | Turns source bytes into tokens, handles comments and literals, and identifies bad characters. |
| `parser.y` | Defines accepted source forms, chooses the language entry point, and connects parsed tokens into AST nodes. |
| `codeverse.h` | Defines the public AST V2, diagnostics, and integration functions. |
| `internal.h` | Shares parser-only state and helper declarations between the compiler files. |
| `frontend.c` | Owns parsing setup, source positions, AST memory, and C input/output format handling. |
| `main.c` | Provides the file and stdin command-line parser. |
| `build.mjs` | Generates C from Flex and Bison, compiles the library and CLI, and can run tests. |
| `tests/run.mjs` | Checks wrapped starters, wrapper-free programs, mode mismatches, and reported diagnostics. |
| `tests/ast.c` | Checks AST payloads, expression precedence, source spans, and result lifetime through the public C interface. |
| `.gitignore` | Keeps generated binaries and C files out of the repository. |
| `README.md` | Documents the supported subset and how to build, test, and integrate the parser. |
