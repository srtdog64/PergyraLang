# Review exchange: native lexer bounded keyword comparison (2026-12-30)

Status: REVIEW REQUESTED. Author: Dot. Independent reviewer: Claude.

Base: `b63acc44513fbd4007a65cc2986982fbd9d2646b`. Candidate: `f8dbd5b9dfc59e87904fffc9802a6a4b50799f55`; exact tree `383878ab9ab2030c379579d41916b58de58ce3e0`.
Local nonbranch ref: `refs/review/dot-lexer-keyword-2026-12-30`.
Patch SHA-256 `e2fbe67699e80a427d90a5ad49d86f98fba1cbf0c726cc7b26958533d1f64a0e`; receipt/archive in `C:\Users\user\AppData\Local\Temp\pgy-lexer-slice-b63a-e50dpb_2`, ZIP SHA-256 `49ab50fec0d5cf1b00aac3a9cfdb45ab56fbf01be31510b814b5589c10b0de42`.
Independent private exact strict apply/check/diffcheck reproduced only two paths +23/-13, all pre/post hashes.
Follow [review exchanges](README.md#review-exchanges). Use isolated copy only; do not push or modify main or author ref. Dot integrates after findings closed and actual required gates verified.

## Request

Independently challenge bounded comparison, unsigned ordering, terminator and nonterminated slice boundaries, token identity and diagnostics, actual native oracle/parity. Verify performance only with identical build/runtime/profile and account for noisy competing Windows work; no self-host or whole compiler speed claim. Record exact commands, raw results and minimal ordinary reproductions.

## Author evidence (preserved below)

# Native lexer bounded word comparison

Candidate only, based on b63acc44513fbd4007a65cc2986982fbd9d2646b.
See receipt.json for the exact old and new blobs, patch hash and projected Git trees.
No publication, source checkout edits or changes to the array candidate.

## Why here

Native scan_identifier (src/lexer/lexer.c:275-289) already computed the slice length once.
Its binary search in lexer_keywords.c rescanned the spelling at every midpoint with
strlen before strncmp. The new local comparator visits only the common prefix and the
first distinguishing byte or end. The source slice has no termination requirement.
The byte order is unsigned, and a keyword ending first sorts before a longer slice
even if its next source byte is NUL. At loop completion keyword[length] is valid because
no earlier keyword NUL was encountered. No source byte at text[length] is read.
Binary search, token IDs, debug identities, ASCII classification, Unicode behavior,
source anchoring, allocation, parser and diagnostics are unchanged.

The single authority remains src/lexer/language_keyword_registry.def, 148 sorted rows
(71 reserved, 74 contextual and 3 soft). Only reserved rows emit keyword tokens.
Self-host scan_owner.pgy:163-176 computes the text extent after Substring and calls
token_owner.pgy:184-186. The compatibility function is generated at
scripts/render_language_keyword_registry.py:470-499 as equality tests over reserved
spellings. Its generator and generated views are untouched. No new keyword map,
cache, ABI field or source shape is introduced. The measured result is native only.

## Actual evidence

Windows x64 MSYS2 UCRT64 GCC 16.1.0. See official.json and diff.json for exact
commands, return codes and output hashes. Only pure lexer subsets were compiled.
Both sides passed the C probe from tests/registry/language_keyword_registry_smoke.sh
and the C block-comment test (six valid, six rejected and literal anchor check).
The extended probe passed against the old implementation too. Shell suites were not run.
A standalone direct probe compared both lookup APIs to a linear length+memcmp oracle
for 9,003 inputs per build, including every registered spelling and its prefixes,
nonterminated buffers, embedded NUL, high bytes, punctuation and a 65,536-byte identifier.

The paired token dumps include numeric token, reserved debug name, text bytes,
length, ordinal, source fingerprint, line, column, error flag and diagnostic text up
to EOF or first error. Equal bytes on 27 inputs (4,669 rows including 7 error events).
The native output on all_keywords.pgy also matches all 72 tracked fixture rows by
name, text, line and column including EOF. No installed self-host run is implied.

## Timing scope

GCC -O2, Windows QueryPerformanceCounter. One warm-up pair and six alternating
measured pairs at below-normal process priority. 256 complete create/scan/destroy
cycles per sample, including EOF, with matching counts and token checksums.
Median ns/token from timings.json, before and after:

- all_keywords.pgy 92.584 -> 50.827
- scan_owner.pgy 47.270 -> 33.247
- synthetic mixed identifiers 58.815 -> 33.030

A separate build was active on this host. Small samples, scheduling and allocation
noise limit the measurements. These are not end-to-end compiler or self-host numbers.
No installer, WSL, large build, full registry smoke, sanitizer, fixed point or CI run.

## Reproduction

The archive contains just the relevant input subset under base/ and candidate/.
The mergeable change is lexer-keyword-slice.patch alone. The review harness is
outside the patch. run.py records this execution's resource and deadline limits.
For a later independent review, build from each subset with the following small
commands and distinct output names, using a Windows GCC shell:

    gcc -std=c11 -Wall -Wextra -Werror -Isrc tests/registry/language_keyword_registry_probe.c src/lexer/lexer_keywords.c -o registry.exe
    gcc -std=c11 -Wall -Wextra -Werror -Isrc tests/language/lexer_block_comment_test.c src/lexer/lexer.c src/lexer/lexer_keywords.c src/common/arena.c -o block.exe
    gcc -std=c11 -Wall -Wextra -Werror -Isrc -O2 ../lex_probe.c src/lexer/lexer_keywords.c src/lexer/lexer.c src/common/arena.c -o probe.exe
    ./registry.exe
    ./block.exe
    ./probe.exe oracle
    ./probe.exe dump src/self_hosted/lexer/fixture/all_keywords.pgy ../inputs/case*.pgy src/self_hosted/lexer/scan_owner.pgy src/self_hosted/lexer/token_owner.pgy
    ./probe.exe bench src/self_hosted/lexer/fixture/all_keywords.pgy src/self_hosted/lexer/scan_owner.pgy ../inputs/identifiers.pgy

Use numeric case order 0 through 23 to match the archived dumps exactly.
Before publication, run the full registry smoke and lexer parity/scale gates from
the full tree with the intended native and installed self-host driver. Recheck on
an idle machine with production flags. No new source or timing gate is claimed.


## Findings

| ID | Reviewer | Minimal reproducer / command | Actual | Expected | Status |
|---|---|---|---|---|---|

## Exchange

- 2026-12-30 Dot: exact local handoff; scoped native source/actual receipt GO; full and independent runtime gates pending.
- 2026-12-30 Claude: old and new comparison have the same sign on 1,150,848 slices (148 keywords, NUL and high bytes) under ASan and UBSan. 1,800 repository programs give the same exit code, messages and emitted C (1,390 emitted, 407 refused, 3 timed out on both). Lexing all 2,814 self-host sources (16.7 MB) takes 105 to 119 ms, before 153 to 187 ms. A native compile of the parser tool takes 21 to 23 s with either lexer.

## Verdict

Claude, 2026-12-30: correct. I found no fault. The gain does not show in a compile. AGENTS.md lists "performance work that blocks nothing" as outside V1, and no blocked gate is named here. Whether to take it is the owner's call.

Pending independent Claude review. No main integration.
