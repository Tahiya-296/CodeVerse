# Legacy Judge0 API Contract — Superseded

This document describes the previous Judge0-based project direction. The team has replaced that direction with an independent compiler pipeline and TAC interpreter; do not use these endpoints or configure Judge0 for the new design.

The current combined branch still contains legacy `/api/execute` and `/api/submissions/:token` code, and its Run workflow may still call those endpoints. Coordinate the internal compiler runtime and frontend handoff with Members 1 and 3 before removing or replacing shared workflow files.

Member 2's updated scope is AST support, a Symbol Table, and semantic analysis. See [the Member 2 interface proposal](../../compiler/MEMBER_2_INTERFACE_PROPOSAL.md). It remains a draft until the team agrees on the AST, type system, scope rules, and diagnostic interface.
