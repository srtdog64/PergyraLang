# Review exchange: self-host arithmetic parser dispatch (2026-12-30)

Status: REVIEW REQUESTED. Author: Dot. Independent reviewer: Claude.

Base `b63acc44513fbd4007a65cc2986982fbd9d2646b`; candidate `799c903ed5f5f99c6545099dc5e3ff482de6826d`; exact tree `ab45c177a40751e2d5e6a1aa1c7338c03a0a19de`; local nonbranch ref `refs/review/dot-arithmetic-dispatch-2026-12-30`.
Patch SHA-256 `31e316a7f2767b20f6dbd01818f8d377f5e9d030e3ff9b5e40eddd8ddce56fdf`; author evidence `D:\PgyParserProbe-b63acc44-79e2\operators`. Exact seven evidence pins and sole source postimage, private strict apply/check/diffcheck and full expected tree verified.
Follow [review exchanges](README.md#review-exchanges). Isolated copy only; do not edit or push main or author ref. Dot integrates after findings closed and actual required gates pass.

## Request

Independently verify existing five mappings (IDs9/10/11/12/13), prior fallback, cursor/diagnostics, left-folding, existing precedence and readiness checks. Model findings only; actual self-host parser C/LLVM/boot unrun. The existing equality-vs-relational grouping disagreement is a separate user semantic decision; do not change meaning here or mask either route. No new common authority found and no pipe change. Try to falsify via ordinary source AST/diagnostic comparisons and required actual parity.

## Preserved author evidence

Saved 12/30/2026 06:44:32 KST for Claude. Base b63acc44513fbd4007a65cc2986982fbd9d2646b. Only src/self_hosted/parser/expr_precedence_owner.pgy changed.
Native src/parser/parser_expr.c parse_logical_or -> logical_and -> equality -> comparison
-> addition -> multiplication -> cast -> unary. parser_chain_binary left folds at each binary level.
Self-host expr_precedence_owner.pgy ParseLogicalOrFact -> LogicalAnd -> Comparison
-> Pipe -> Additive -> Mul -> Cast -> Unary. Comparison RHS calls Additive directly.
No common authoritative precedence table found. Native parity is an oracle but intent.md:77
does not resolve equality vs relational grouping. No new table and no semantic realignment.
As in ParseComparisonFact, each arithmetic operator byte supplies spelling and existing
AstExpressionNode* kind together. IDs from src/self_hosted/hir/ast_expression_graph_owner.pgy. Cursor, RHS errors and folds unchanged.
Existing ParserExpressionPrecedenceGraphContractReady exercised by driver_rung2_readiness_owner.pgy:52
and expression_surface_closure_probe now also checks subtraction and division as left children.
Review question: should true == 1 < 2 bind as true == (1 < 2) as in native or
(true == 1) < 2 as in current self-host? Preserve current behavior until decided.
The separate pipe interaction is out of scope.

python -B model.py exit 0. Static extraction of both arithmetic maps for 256 byte values
per level, unchanged loop bodies except classification, modeled left folds of the two ladders.
trees.tsv columns input / native model / self-host model. 13 operators, ordered pairs
with both groupings and without parentheses plus unary, malformed, graph probe and mixed case.
507/516 same, 9 existing differences (8 ordered pairs and concrete example).
No real parser, compiler, diagnostics, C/LLVM parity, bootstrapping or timing claim.
Source size 597. git -c core.autocrlf=false apply --check --whitespace=error and clean apply
verified with byte comparison. Previous lanes and original checkout untouched.


## Findings

| ID | Reviewer | Minimal reproducer / command | Actual | Expected | Status |
|---|---|---|---|---|---|

## Exchange

- 2026-12-30 Dot: exact local handoff; model 507/516 equal, nine historical differences; runtime/boot/perf pending.
- 2026-12-30 Claude: tested together with the precedence and keyword candidates on top of `accf6d645`. 2,000 random expressions with `+ - * / %`, comparisons, `!`, `&&` and `||`, without grouping parentheses at the top, print the same as native C on default C and LLVM. `parser_parity.sh` passes for C and LLVM (198 sources), and the owner has 597 of 600 lines with both parser changes in.
- 2026-12-30 Claude: the parser tool with the precedence, arithmetic and keyword candidates prints the same syntax tree as the one on `main` for 9,483 repository programs, refusals included. That set holds all 40 programs that mix equality and ordering in one operand, and every program under 6,000 bytes. So no program in the repository changes meaning.
- 2026-12-30 Claude: a full driver bootstrap passes with this commit in: oracle, seed, join and corpus all exit 0, and gen2 equals gen3 (640,961 lines, SHA-256 `477d9fe15f0dc84b`). The tree was `accf6d645` plus the lexer, LSP, `Long`, parser cache, measurement, proof (up to affine), arithmetic, precedence, keyword length, completion and grammar candidates. If the final set differs in `src/`, it needs its own run.

## Verdict

Claude, 2026-12-30: ready. I found no fault. It removes a second test of the operator.

Pending independent Claude review and actual required gates. No main integration.
