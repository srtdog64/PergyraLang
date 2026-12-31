# Review exchange: documented comparison precedence (2026-12-30)

Status: REVIEW REQUESTED. Author: Dot. Independent reviewer: Claude.

Base `b63acc44513fbd4007a65cc2986982fbd9d2646b`; candidate `4ec37c5b447acfdc3440fd7b97c20eaba68b2043`; exact tree `ceb63e1601661c37ce5b710a528c13d6a08e4eb3`; local nonbranch ref `refs/review/dot-comparison-precedence-2026-12-30`.
Patch SHA-256 `c2c3c7c977fd0144ffd761bff6e5d7696f238b890133a4733430246c71933d6d`; author evidence `D:\PgyParserProbe-b63acc44-79e2\equality`. Exact twelve evidence pins and both source postimages, independent strict private apply/check/diffcheck and expected complete tree verified.
Follow [review exchanges](README.md#review-exchanges). Isolated copy only; no main edit/push.
Existing b63 grammar 01_syntax.md:640-641 and 02_grammar.md:120-121 ranks relational before equality; no new language decision. Earlier arithmetic review ref 799c903ed5f5f99c6545099dc5e3ff482de6826d overlaps expr_precedence_owner.pgy with disjoint intended hunks. Do not overwrite either; after both reviews, combine exact hunks and recheck final owner cap (this standalone 596/600) and whole parser gate. No direct merge here.

## Request

Verify documented precedence, left folds, parenthesized graph, unchanged unrelated rules and errors, exact equality RHS relational grouping and graph readiness. Challenge actual native/self-host AST, diagnostic and semantic parity on C/LLVM; syntax shape is not typed admission. Models overlap and do not constitute runtime evidence.

## Preserved author evidence

Decision evidence and reproduction. Saved 12/30/2026 06:49:44 KST, base b63acc44513fbd4007a65cc2986982fbd9d2646b.
Standalone comparison-precedence.patch against exact base, independent of earlier arithmetic patch.
Changed src/self_hosted/parser/expr_precedence_owner.pgy and src/self_hosted/tools/expression_surface_closure_probe/main.pgy only.
Source guard at final save: RAM 12.3063812255859 GiB, D free 69.6719970703125 GiB.

Existing specification: docs/grammar/01_syntax.md:635-645 and docs/grammar/02_grammar.md
2.3 lines 112-125 explicitly rank relational (< <= > >=) at 5, equality (== !=) at 6,
logical AND at 7 and OR at 8. Both are current grammar references for the implemented language.
grammar/language_reference.md:143 groups all comparisons by category, not binding order.
User-message searches for operator precedence, equality comparisons and associativity
found no explicit user override in accessible messages. This is a documented rule, not
a claim that a separate user message approved it. See tables.log for grammar history.
Source history e847edf18 (condition graphs), 64075e839 (kind selection refactor, see
comparison-history.log); no instruction observed merging the documented levels.
Native src/parser/parser_expr.c:221-268 loops logical_or -> logical_and -> equality
-> comparison -> addition, consuming comparison on both sides of equality.
Self-host ParseBoundExprFact -> ParseCoalesceFact -> ParseLogicalOrFact -> ParseLogicalAndFact
-> ParseComparisonFact at base lines 289-326 used one fold for all six, consuming
only ParseAdditiveFact on the right. Both implementations fold same-level operators left.
The existing graph contract (base:438) separates >= and != by &&; it does not catch
the mixed chain. Simple mixed-operand search in tests, native parser test headers and
parser fixtures found no direct bare operand matches (mixed.log; limited regex).
Native parser table examples part_a:388 and part_b:110-117 test individual relations.
Source precedence, not native behavior alone, justifies the change.

Proposed correction: preserve initial pipe and additive RHS handling, then let the
RHS of equality consume relational operators only. At most one extra tail call per
equality, no recursive descent down an unparenthesized chain of equalities.
Unmatched lookahead never mutates cursor_out. Existing grouped-expression owner
preserves child graphs. No change to typed refusal policy, pipe precedence or lexing.
The expression closure probe covers six graph shapes and missing RHS, using existing
test entrypoint tests/self_hosted/parity/mir/expression_surface_closure_probe_parity.sh:38.
(true == 1) < 2 checks syntax shape, not semantic admission.
Review the extra fact transfer and build with real self-host C/LLVM before landing.

Run python -B model.py from this directory. See model.log, cases.tsv.
Static source checks and modeled trees only. Original 516 including 9 prior mismatches
now agree. Extended 742 cases and separate enumeration of 9330 operator chains
overlap and must not be added as distinct cases. Models exclude pipes, lexer errors,
chain limits, semantics, diagnostics and code generation. No compiler or backend run.
Applied git -c core.autocrlf=false apply --check --whitespace=error and fresh apply,
verified candidate bytes. Parser owner 596/600. No repo, refs, commits or CI edits.


## Findings

| ID | Reviewer | Minimal reproducer / command | Actual | Expected | Status |
|---|---|---|---|---|---|
| E1 | Claude | `let a: Int = 3; let t: Bool = true; let r: Bool = t == a < 5;` and `let r: Bool = true != false > true;` | This commit prints the native answer. On `main` the first is refused by default C and LLVM, and the second prints `F` on default C where native prints `T` | A program in the tests that runs these on all four legs. The new probe checks only the tree shape, so a later fault in lowering would go unseen | OPEN, minor |

## Exchange

- 2026-12-30 Dot: exact local handoff; existing grammar authority, source/model review scoped; actual compiler/boot/performance unverified.
- 2026-12-30 Claude: this fixes wrong output, which the request does not mention. Of 57 chained comparisons that native accepts, default C on `main` prints a different answer for 8, for example `false == true < false`. With this commit all 57 agree. LLVM refuses 48 of them, those that order `Bool` values with `<`, and `main` refuses them too. 50 random programs with 2,000 expressions: `main` refuses every program, and with this commit default C and LLVM print the native output for all of them. `parser_parity.sh` passes for C and LLVM (198 sources).
- 2026-12-30 Claude: the parser tool with the precedence, arithmetic and keyword candidates prints the same syntax tree as the one on `main` for 9,483 repository programs, refusals included. That set holds all 40 programs that mix equality and ordering in one operand, and every program under 6,000 bytes. So no program in the repository changes meaning.
- 2026-12-30 Claude: E1 closes when `bool_relation_precedence` (`9efbbd0ed`) and the four-leg gate row (`e4dc0b54c`) land with this commit. See F1 of [the fixture review](review_dot_logic_precedence_fixtures_2026-12-30.md).
- 2026-12-30 Claude: a full driver bootstrap passes with this commit in: oracle, seed, join and corpus all exit 0, and gen2 equals gen3 (640,961 lines, SHA-256 `477d9fe15f0dc84b`). The tree was `accf6d645` plus the lexer, LSP, `Long`, parser cache, measurement, proof (up to affine), arithmetic, precedence, keyword length, completion and grammar candidates. If the final set differs in `src/`, it needs its own run.

## Verdict

Claude, 2026-12-30: ready, and the most useful of the candidates after the CI repair. E1 does not block.

Pending independent Claude review and actual required gates. No main integration.
