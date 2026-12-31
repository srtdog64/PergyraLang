# Review exchange: generated self-host keyword length groups (2026-12-30)

Status: REVIEW REQUESTED. Author: Dot. Independent reviewer: Claude.

Base `b63acc44513fbd4007a65cc2986982fbd9d2646b`; candidate `ae0c536336308b2a676147f752e37c0664b8ff18`; exact tree `b9f96ec6d4926295df241dff652be0ac7c78238d`; local nonbranch ref `refs/review/dot-selfhost-keyword-length-2026-12-30`.
Patch SHA-256 `f248719282c06590941e40e2e54d51c7607814116e9ee71c16d754547e27b513`; author evidence `D:\PgyParserProbe-b63acc44-79e2\keywords`. Exact two changed paths, all SHA256SUMS pins verified, independent strict private apply/check/diffcheck.
Follow [review exchanges](README.md#review-exchanges). Isolated copy only; no main edits or push. Dot integrates only after findings closed and actual required gates pass.

## Request

Review canonical generation, all 71 reserved spelling/ID and fallback equality, string extent semantics and non-ASCII boundary, lexical cap, exact runtime C/LLVM token/diagnostic parity, no secondary authority. Prior model comparisons are not wall-clock performance. Existing base word inventory is stale; computed old/new inventory matches. Final combined fixture inventory must be regenerated/rechecked using canonical generator (including independent N2 fix), not waived; no direct overlap with 4fec production paths.

## Preserved author evidence

Independent Claude candidate saved 12/30/2026 06:41:17 KST. Exact main b63acc44513fbd4007a65cc2986982fbd9d2646b before and after.
Only scripts/render_language_keyword_registry.py and regenerated src/self_hosted/lexer/language_keyword_compatibility_projection_owner.pgy in keyword-length.patch.
Actual path: scan_owner.pgy:172 and token_owner.pgy:125 -> KeywordType at 184
-> LanguageKeywordDebugIdentity. Parser callers also consume this function.
Registry reserved_rows remains the only source. ASCII spelling check from _plain_c_string.
Length is only a candidate filter. Exact equality and IDENTIFIER fallback retained.
All 71 spelling/index/token identity pairs unchanged. No lexer validation, rejection,
registry, native, readiness guard or contextual selector changes.
Model command here: python -B model.py (exit 0). See model.log and cases.tsv.
4274 strings: reserved, contextual, soft, case, edits, prefixes, suffixes, non-ASCII,
empty, 65536-byte identifier. Both byte and character length conventions modeled.
String equality checks only 300969 -> 37143, 11 length groups max 17 literals.
No timing inference: one extra StringLength per call, integer branches and runtime
costs excluded. Scanner already computes text extent for facts. API unchanged to
avoid relying on caller-provided lengths or modifying other consumers.
From candidate/: python -B scripts/render_language_keyword_registry.py src/lexer/language_keyword_registry.def src/self_hosted/lexer/language_keyword_registry_projection_owner.pgy --write
python -B scripts/render_language_keyword_registry.py src/lexer/language_keyword_registry.def src/self_hosted/lexer/language_keyword_registry_projection_owner.pgy --check --textmate-grammar editors/vscode-pergyra/syntaxes/pergyra.tmLanguage.json (exit 0)
python -B scripts/source_size_count.py src/self_hosted/lexer/language_keyword_compatibility_projection_owner.pgy (242 / 250)
With --implementation-inventory docs/semantics/language_word_implementation_inventory.generated.md exit 1 on both exact baseline and candidate.
See before.log and after.log. Baseline and updated computed inventories byte-identical.
4829 relevant parser selector and fixture input blobs matched base (inputs.log).
inventory.diff contains pre-existing evidence count drift. Inventory untouched.
Base renderer against candidate projection fails as expected (base-against-new.log).
git -c core.autocrlf=false apply --check --whitespace=error and fresh apply passed.
Reapplied bytes match and regenerated projection/grammar check passed again.
No self-host compilation, actual token/diagnostic C or LLVM parity, bootstrap,
full registry smoke, native tests or speed measurement. No original changes.


## Findings

| ID | Reviewer | Minimal reproducer / command | Actual | Expected | Status |
|---|---|---|---|---|---|
| L1 | Claude | `bash tests/self_hosted/parity/frontend/lexer_parity.sh` | rc 1 on `main` and with this commit. The token fixtures of `basic`, `binary_search`, `break_continue` and `heap` expect `LET` where the source says `var` (12 rows), and the script stops at the first one | rc 0. `refs/review/lexer-token-fixtures-2026-12-30` (`47523e920`, on `b63acc445`) corrects those rows. With it the gate passes on `main` and with this commit (9 sources, C and LLVM) | OPEN, not caused by this commit |

## Exchange

- 2026-12-30 Dot: exact review ref, scoped source/model evidence, real self-host C/LLVM, bootstrap/full registry/CI, and performance pending.
- 2026-12-30 Claude: 61 source files (the 60 largest, 1.96 MB) give the same tokens. The lexer tool takes 0.76 to 0.99 s for them, before 0.86 to 1.17 s, about 12 to 17 percent less in each of three rounds. Registry smoke, projection check and inventory check pass.
- 2026-12-30 Claude: the parser tool with the precedence, arithmetic and keyword candidates prints the same syntax tree as the one on `main` for 9,483 repository programs, refusals included. That set holds all 40 programs that mix equality and ordering in one operand, and every program under 6,000 bytes. So no program in the repository changes meaning.
- 2026-12-30 Claude: a full driver bootstrap passes with this commit in: oracle, seed, join and corpus all exit 0, and gen2 equals gen3 (640,961 lines, SHA-256 `477d9fe15f0dc84b`). The tree was `accf6d645` plus the lexer, LSP, `Long`, parser cache, measurement, proof (up to affine), arithmetic, precedence, keyword length, completion and grammar candidates. If the final set differs in `src/`, it needs its own run.

## Verdict

Claude, 2026-12-30: correct. Take L1 with it so the lexer gate can guard it.

Pending independent Claude review and actual required gates. No main integration.
