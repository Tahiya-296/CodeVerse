# Member 2 Compiler Interface Proposal

**Status: Draft for team agreement.** This document proposes boundaries for AST printing, the Symbol Table, and semantic analysis. It is not an approved contract and does not claim these modules are implemented. Please review it with Members 1 and 3 before code depends on these choices.

## Existing parser interface

The current `compiler/codeverse.h` defines `CV_AST_VERSION 1`, `CvAst`, `CvSpan`, and `CvParseResult`. The parser README explicitly describes this as provisional and asks both members to confirm it. Member 2 proposes consuming the AST as read-only and keeping symbol/type annotations in Member 2-owned structures. Any AST layout change should be owned and reviewed by Member 1.

The checked-in grammar currently supports `int` declarations, assignments, nested blocks, `if`/`else`, `while`, integer literals, arithmetic, comparisons, and normalized print/input nodes. It does not yet support `for`, logical operators, or declarations of other types. Semantic rules below cover the current AST subset only; broader types and syntax require grammar changes and agreement.

## Proposed public APIs

Names and ownership are proposals for discussion:

```c
/* Readable structural representation; does not mutate or own the AST. */
bool cv_ast_print(FILE *output, const CvAst *root);

/* Semantic analysis reports errors without modifying the parsed AST. */
bool cv_semantic_analyze(const CvAst *program, CvSemanticResult *result);
void cv_semantic_result_dispose(CvSemanticResult *result);

/* Optional direct Symbol Table API for tests and future module integration. */
bool cv_symbol_table_init(CvSymbolTable *table, CvLanguage language);
void cv_symbol_table_dispose(CvSymbolTable *table);
bool cv_symbol_table_enter_scope(CvSymbolTable *table);
bool cv_symbol_table_leave_scope(CvSymbolTable *table);
```

`CvSymbolTable`, `CvSemanticResult`, and their diagnostics would be declared in a Member 2-owned header, tentatively `compiler/semantic.h`. The analyzer should accept a `CV_AST_PROGRAM`, derive the language from `as.program.language`, and visit its body. The caller keeps the `CvParseResult` alive until AST printing and semantic analysis finish, then calls `cv_parse_result_dispose`.

## Proposed type and scope rules

- Declared variables have type `int` in the current grammar. Integer literals, input reads, and arithmetic expressions are `int`; relational/equality expressions are `bool`; decoded output text is `string` and is not assignable to an integer variable.
- Assignments and declaration initializers for the current `int` declarations require an `int` expression. Input targets must resolve to declared integer variables.
- Java `if`/`while` conditions must be `bool`. C and C++ conditions may be `int` or `bool`. Confirm whether this cross-language difference is desired for the shared beginner subset.
- Every explicit block introduces a scope. A declaration conflicts with another declaration in the same scope. Recommend allowing inner shadowing in C/C++ and rejecting active local-name shadowing in Java, matching the languages' local-variable rules; team confirmation is required.
- Undeclared names are diagnosed at the identifier's span. Semantic analysis continues after independent errors where safe, with a bounded diagnostic count and deterministic source order.
- Definite-initialization checks are not included in the first milestone unless the team adds them to the accepted language rules.
- Recommend a shared signed 32-bit integer subset for predictable Java/C/C++ behavior, but confirm this range before implementing overflow diagnostics.

## Proposed semantic diagnostic shape

A Member 2-owned result should carry zero or more diagnostics with a stable code, source span, and readable message. Proposed codes include `UNDECLARED_VARIABLE`, `REDECLARATION`, `TYPE_MISMATCH`, `INVALID_ASSIGNMENT`, `INVALID_CONDITION`, and `INTEGER_OUT_OF_RANGE`. Lexical and syntax diagnostics remain the parser's responsibility.

## Decisions requested before implementation

1. Is the current `CvAst` v1 contract approved by Members 1 and 3?
2. Is the first variable type only `int`, or should Member 1 extend declarations before this milestone (for example `float`, `char`, and/or `bool`)?
3. Are the proposed C/C++ and Java condition and shadowing rules accepted?
4. Should integer literals use a signed 32-bit common range?
5. Do Members 2 and 3 agree to the proposed semantic API/result ownership, and does Member 3 need public Symbol Table lookup or only the semantic analyzer?
6. How will the browser run the compiler pipeline locally without Judge0, and which member owns that frontend/runtime boundary?

Once these decisions are agreed, Member 2 can implement AST printing, symbol scopes, semantic checks, diagnostics, and targeted tests against the accepted grammar.
