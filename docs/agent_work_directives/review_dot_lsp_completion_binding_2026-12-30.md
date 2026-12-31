# Review exchange: LSP binding completion registry test (2026-12-30)

Status: REVIEW REQUESTED. Author: Dot. Independent reviewer: Claude.

Base `b63acc44513fbd4007a65cc2986982fbd9d2646b`; candidate `2b1b4eae86f029a762c77c888ced411e8f7eee24`; exact tree `95b8b185de8c933f3082b6e33cc7bc79b258e963`; local nonbranch ref `refs/review/dot-lsp-completion-binding-2026-12-30`.
Patch SHA-256 `a363acd5ccfa5ff5f6f525c594b99a46e72a77450ca180abdf5b176f47167f7a`; ZIP SHA-256 `b641fcdc1f3cb066296e1ede769cde1e0c0fa4c2dbac0ee664b501579d7d04e3`; author evidence `C:\Users\user\AppData\Local\Temp\pgy-completion-b63a-c_wt2j5y`.
Independent private strict apply/check/diffcheck; exact source tree unchanged and sole test path +28/-1. Before/after blob/raw hashes exact.
Follow [review exchanges](README.md#review-exchanges). Isolated copy only; do not edit or push main or author ref. Dot integrates only after actual findings closed.

## Request

Independently verify historical var introduction and user-approved mutable-binding decision, exact 29th completion and all preserved 28 labels, declaration masks and exposure, malformed/verbatim JSON controls, and unchanged production registry/lexer/LSP. Retain independent total; do not replace it with derived tautology. Run existing actual native and full installed LSP gates when safe; this is not live/installed parity proof.

## Preserved author evidence

# Independent review of binding completions

The mergeable file is completion-binding-probe.patch only. No change to shipped
code or to any pending candidate. Baseline, projected trees, file modes, blob
IDs and hashes are in receipt.json. The subdirectories are small direct copies
from Git and do not represent a full checkout.

## Diagnosis

The native probe had an independent total of 28. Source, C test and actual output
were compared at three exact revisions with Windows MSYS2 UCRT64 GCC 16.1.0.
The probe blob d62b1d159ad9c654c4998dac72c7ade77e28dab1 was identical, despite
its path later moving into tests/registry.

- c7902a4b6d57fe0ce94e698a7506953f4a3e8a93 returned 0 for 28 items.
- 0994eb9b8867e2cef4feaecc45ba43fc2c42d02d introduced reserved TOKEN_VAR,
  explicitly enabled completion, hover and highlighting. Probe returned 1.
  Only var was added at zero-based index 22 between using and where. Removing
  that one item recovers the full previous ordered response, including details.
- 8a56b31e4a5442120e1143aed64a52bef90c5dec restored contextual mut with
  declaration context and highlighting only. Checked via exact Git diff and
  registry history. No executable was built for this intermediate revision.
- b63acc44513fbd4007a65cc2986982fbd9d2646b produced exactly the same 29
  completion entries as 0994eb9b. The unmodified probe returned 1 with
  "expected 28 completion rows, got 29". The updated probe returned 0.

Evidence is in evidence/history.json, the four registry copies, the two diffs
and the historic-*/exact-* reports and stdout/stderr files. No old commits
were checked out. Full coverage by label is recorded in comparison.json.

## Authority and scope

docs/truth/decisions/2026-11-08_mutable_bindings_and_compound_assignment.md
accepts both var and let mut. docs/grammar/01_syntax.md:96-104 agrees.
docs/grammar/02_grammar.md:201 still describes let mut as rejected. This stale
historical statement is inconsistent with the accepted decision and the current
parser selectors at src/parser/parser.c:494-502 and src/self_hosted/parser/
stmt_owner.pgy:344-351. No documentation or parser edit is bundled here.

docs/semantics/language_keyword_registry.md:72-73,106-113 assigns exposure to
COMPLETION flags, forbids a parallel LSP word array and requires generated
inventory parity. The generated inventory at lines 115,126,183 confirms let,
mut and var. src/lsp/pgy_lsp.c:315-316 serves a global list. The native
pgy_lsp_protocol.c:160-170 and self-host lsp/completion_owner.pgy:74-89 select
the completion bit. This is not cursor-sensitive filtering. Context checks
refer to registry metadata. The new probe checks let and var as reserved
declaration/statement heads, plus mut as contextual declaration-only, with no
reserved token and no standalone completion. No additional keyword list,
provider fallback, parser behavior or editor policy was introduced.

The independent total is intentionally retained and updated to 29. A future
intentional change in exposure needs review again. The existing native probe
still compares every label, kind, detail and order to all eligible rows, rejects
domain and sync, checks cached identity and output overflow. The extra offline
audit also compares all labels to the prior release plus the reviewed addition
and verifies current generated inventory and self-host metadata. These offline
checks are separate from the one-file patch.

## Actual checks and remaining work

- The unmodified vs candidate source trees differ only in the native test.
  The production outputs are byte-identical. The JSON alone is 2150 bytes,
  SHA256 80314c85ddd24c7f84d6b59c59f74608fe4237be68a195a62813b19bd22b10a4.
  The dump additionally includes native registry metadata.
- 148 native rows joined to generated word-row facts and inventory by spelling.
  All 29 included and 119 excluded agree. Names, debug ID, class, context, axis,
  support and tooling metadata agree with the checked-in generated projection.
  This is a static projection comparison, not execution of the installed self-host.
- The private controls.c calls the actual probe predicates on copies of rows.
  Three valid binding controls passed, all 30 context-bit flips and 3 exposure
  flips were rejected. The JSON verifier accepted the original and rejected
  10 changes: missing var, extra duplicate, same-count duplicate, swapped order,
  replacements mut/domain/sync/while, wrong kind and wrong detail. No application
  or generated program is executed for a negative control.
- Git apply whitespace check, application, postimage equality and reverse recovery
  passed in a separate temporary directory. No project branch or index was written.
- Review the historical difference, class/context masks, unsupported labels,
  tiny-buffer behavior and the unchanged production tree. Before merge run
  make lsp-completion-registry-test-smoke (Makefile:5278-5279) in a complete
  authorized toolchain. This lane ran its small native C probe, not the live
  native LSP, compiler build, installed self-host response or CI.

The manual native command inside base or candidate on a Windows GCC shell is

    gcc -std=c11 -Wall -Wextra -Werror -Isrc tests/registry/lsp_completion_registry_probe.c src/lsp/pgy_lsp_protocol.c src/lexer/lexer_keywords.c src/common/numeric_parse.c -o check.exe
    ./check.exe

Use tests/lsp_completion_registry_probe.c for the earlier snapshots.
run.py records the independent harness, session resource limits and stop time.
The exact-before and exact-after logs refer to the final patch.


## Findings

| ID | Reviewer | Minimal reproducer / command | Actual | Expected | Status |
|---|---|---|---|---|---|

## Exchange

- 2026-12-30 Dot: exact local handoff; old native probe fail28/29 and new pass, 33 context/exposure controls plus10 malformed outputs rejected, no production change. Full actual gate and Claude verdict pending.
- 2026-12-30 Claude: on `main` the smoke stops with `expected 28 completion rows, got 29`. With this commit `tests/registry/lsp_completion_registry_smoke.sh` passes, native probe and self-host comparison both (29 items).

## Verdict

Claude, 2026-12-30: ready. I found no fault. It repairs a gate that is red on `main`.

Pending independent Claude review. No main integration.
