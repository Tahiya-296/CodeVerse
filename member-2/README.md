# Member 2 — Symbol Table and Semantic Analysis

Member 2 implements the Symbol Table, scope-aware identifier lookup, semantic type checking, diagnostics, and annotations for the CodeVerse AST V2 compiler. The AST stays read-only. TAC generation and interpretation belong to Member 3.

## Public API

Include `compiler/semantic.h` and `compiler/symbol_table.h`.

- `semantic_analyze(const CvAst *root)` checks an AST V2 program and returns a `SemanticResult`, or `NULL` for an invalid root or allocation failure.
- `semantic_result_dispose(SemanticResult *result)` frees the result's owned memory.
- `semantic_get_annotation(result, node)` finds an expression's inferred type and resolved symbol ID.
- `semantic_get_symbol(result, symbol_id)` finds the result-owned symbol by unique ID.

The SymbolTable begins with global scope ID 0. Nested blocks and for loops get distinct scope IDs. Lookup searches the current scope, then each registered parent. A nested declaration may shadow a parent declaration; declaring the same name twice in one scope is an error.

## Type rules

The analyzer uses `TYPE_INT`, `TYPE_FLOAT`, and `TYPE_BOOL`, plus `TYPE_ERROR` to limit cascading errors. Arithmetic requires matching numeric types; remainder requires integers. Ordered comparisons require matching numeric types. Equality allows matching int, float, or bool operands. Logical operators and conditions require bool. Initializer and assignment types must match exactly. Output accepts any valid expression type. No implicit conversions are performed.

## Diagnostics

| Code | Meaning |
|---|---|
| SEM001 | Identifier is not declared |
| SEM002 | Name is declared more than once in the same scope |
| SEM003 | Initializer type does not match declaration |
| SEM004 | Assignment value type does not match target |
| SEM005 | Invalid arithmetic operation |
| SEM006 | Invalid relational or equality operation |
| SEM007 | Invalid logical operation |
| SEM008 | Condition is not bool |
| SEM009 | Identifier is outside its visible scope or the AST scope form is invalid |

Diagnostics use the first line and column of the relevant AST span. AST V2 has no separate span for declaration names or assignment targets, so those diagnostics use the containing node span and do not claim token-level precision.

## Memory ownership

The caller owns the AST through `CvParseResult`. `SemanticResult` owns its symbol and scope arrays, copied symbol names, annotations array, and copied diagnostic strings. Annotation entries borrow their AST node pointers. Keep the parse result alive while annotations or later AST passes are using those pointers, then dispose the semantic result before disposing the parse result. The SymbolTable owns its arrays and symbol-name copies; call `symbol_table_dispose` after use.

## Tests

Focused semantic tests construct fixtures from the actual public `CvAst` V2 structs and use the real SymbolTable. They test semantic traversal and do not test source parsing.

From the repository root, compile and run them with a C11 compiler:

```powershell
New-Item -ItemType Directory -Force compiler\build | Out-Null
gcc -std=c11 -Wall -Wextra -Werror -pedantic -Icompiler `
  compiler\symbol_table.c compiler\semantic.c compiler\tests\semantic.c `
  -o compiler\build\semantic-test.exe
.\compiler\build\semantic-test.exe
```

The parser's complete AST V2 suite is separate and runs with `node compiler/build.mjs --test`. It requires Bison 2.7 or later, Flex, a C11 compiler, and an archiver. Parser tests need a compatible Bison version.
