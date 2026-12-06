# Member 2 — AST, Symbol Table, and Semantic Analysis

The updated CodeVerse direction is an independent beginner-level compiler for C, C++, and Java. Judge0 and other external execution services are outside the new target architecture. The compiler pipeline is intended to use the parser's AST, perform semantic validation, generate TAC, and run it in the project's own interpreter.

## Responsibility

Member 2 owns these compiler modules:

- AST support, including a readable tree representation.
- A scoped Symbol Table for declarations, lookup, and data types.
- Semantic analysis for undeclared names, redeclarations, type mismatches, invalid assignments, and scope errors.
- Semantic diagnostics with source locations.
- Unit and integration checks for AST and semantic behavior.

Member 1 owns lexical and syntax analysis and the parser-to-AST construction interface. Member 3 owns TAC generation and the TAC interpreter. The public AST shape, supported declared types, scope rules, and diagnostic contract must be agreed across the team before implementation depends on them.

## Current repository state

The branch `integration/combined-compiler` contains Member 1's Flex/Bison front end under `compiler/`, including `compiler/codeverse.h` and parser AST tests. That header currently describes itself as a provisional AST v1 contract and asks both members to confirm it. The current parser subset declares `int` variables and supports `if`/`else`, `while`, integer arithmetic, comparisons, and language-specific print/input forms. It does not yet parse `for` loops, logical operators, or other declared variable types.

The proposed Member 2 interface and questions for team agreement are in [the interface proposal](../compiler/MEMBER_2_INTERFACE_PROPOSAL.md). No AST, Symbol Table, or semantic implementation is claimed complete until the team approves the shared contract and the modules are implemented and verified.

## Legacy Judge0 work

The repository history contains the previous Judge0/Vercel implementation. It belongs to the superseded project direction and must not be used as the new compiler execution path. The current combined branch still contains legacy API routes and a Run handler that calls them; coordinate their replacement with the frontend owners before removing those files so the shared workspace is not left in a broken intermediate state.

## Build and tests

The parser's documented checks require Node.js, Flex, Bison, a C11 compiler, and an archiver. From the repository root, its current parser test command is:

```sh
node compiler/build.mjs --test
```

Member 2-specific compiler tests will be added after the team agrees on the module interfaces and semantic rules. Parser checks do not verify semantic analysis or TAC execution.

## Integration requirements

- Keep parser AST nodes read-only; store inferred types and symbol metadata in Member 2-owned structures unless the team approves AST annotations.
- Return semantic diagnostics separately from lexical and syntax diagnostics.
- Do not change `compiler/codeverse.h` or other members' parser/frontend files without coordination.
- Do not invoke Judge0 or execute source code directly in the Node.js/Vercel service.
- Coordinate the frontend-to-compiler boundary and the shared test programs with Members 1 and 3.
