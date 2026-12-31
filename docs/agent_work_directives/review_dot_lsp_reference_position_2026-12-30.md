# Review exchange: native LSP reference position (2026-12-30)

Status: REVIEW REQUESTED. Author: Dot. Independent reviewer: Claude.

Base `b63acc44513fbd4007a65cc2986982fbd9d2646b`; exact candidate `cb1aabf3686a8d624ef894f66fc480c04f055646`; tree `d5274ceeb3ef084d7dc9a918c95a03eff1f8b783`; local nonbranch ref `refs/review/dot-lsp-reference-position-2026-12-30`.
Patch SHA-256 `1d29a23eb338c1f79e93b94fb0ca18b58926d2cd796d0717862887eb34823fd2`; ZIP SHA-256 `597b6fbed236a2963df6eae9aa5d33e60e4fcf9faa5c97f92f98382152c59560`; author evidence `C:\Users\user\AppData\Local\Temp\pgy-ref-position-b63a-3gw1d666`. Exact one-source-file patch +7/-1; independent strict apply/check/diffcheck, before and after blob/raw hashes, exact source/test tree.
Follow [review exchanges](README.md#review-exchanges). Isolated copy only; do not edit or push main or author ref. Review actual semantics, measurement limits and regression tests. No installed/live/full diagnostics pass yet. Keep baseline completion mismatch 28/29 visible; unrelated to this file, do not rewrite expectation.

## Preserved author evidence and request

# Review: native LSP read-only source positions

Candidate for independent Claude review only, not published.
Base b63acc44513fbd4007a65cc2986982fbd9d2646b. The patch changes only
src/lsp/pgy_lsp_features.c in respond_references. See receipt.json for the
projected Git trees, old/new blobs and hash. The source folders are partial
copies for testing. Standalone test files are outside the merge patch.

## Evidence and invariants

src/lsp/pgy_lsp.c:224-241 dispatches textDocument/references to the native handler.
pgy_lsp_protocol.c:376-429 extracts a nonempty ASCII word (letters, digits and
underscore), at most 127 bytes in this caller. Both extraction and the boundary
predicate currently use that set. This is a textual query, including matches in
comments and strings. There is no claim of semantic symbol binding or UTF-16 conversion.
The existing diagnostics path in pgy_lsp_diagnostics.c:145-161 and 179-211 already
receives the line from the parser or semantic diagnostic. It was left unchanged.

The reference scanner compared all bytes at a word boundary and then visited the
same word byte by byte to advance its location. Only after a successful, whole-word
match AND successful JSON append, reuse its existing exclusive end column. No
interior byte can be a new start, delimiter or LF. Resume at the first following
byte. A terminating LF, CR, tab, UTF-8 byte or NUL is consumed exactly as before.
A full output buffer still breaks on the old path. For every successful match of
length n, the outer loop now skips n-1 iterations. It still inspects bytes inside
strncmp and it still locates the requested word first. No whole-document index,
new position unit, stateful cache, cross-request reuse or changed refusal.
No changes to the keyword registry, lexer, hover, edits/rename, parser or compiler.

## Checks actually run

Windows MSYS2 UCRT64 GCC 16.1.0. Only narrow C programs, below normal priority.
Initial standalone link with section garbage collection failed on unused AST/parser
methods (build-base-initial.json). Using -flto=1 on the small subset removed those
unreachable methods. No parser stubs. The base smoke executable predates the final
probe.c and is not used in differential evidence. build-{base,candidate}-ref.json
record the real builds of the original and patched translation units.

probe.c invokes respond_references, including original lookup, escaping, formatting,
lsp_respond and lsp_send. Both raw Windows text-mode stdout streams match exactly.
The oracle explicitly accounts for the observed CR CR LF framing on this host.
This comparison preserves that behavior and is not a claim of standard framing.
The independent Python byte-regex oracle checks request IDs, URI, range order,
byte columns and both buffer cutoff cases. Inputs include UTF-8, CRLF, tabs, blank
lines, end-of-input, a final line without LF, one-byte and 127/128-byte names,
large lines, comments, strings, neighboring word boundaries and seeded variations.
Cursor positions exercise defined inputs. No new behavior for arbitrary invalid
cursor positions is asserted.

- 248 responses (102534 bytes), 527 ranges, 108 empty results, 2 truncations.
- 248 companion lexer records (24519 bytes) at first error or EOF, including
  196 errors with identical diagnostic message, position, code, reason and fix.
  These are controls on the same source inputs. The reference handler itself
  emits no compiler diagnostics. No parser/semantic/publishDiagnostics execution.
- Separate instrumentation adds one loop counter, with identical source wire
  and diagnostic outputs. 9748 -> 8770 total visits. The n-1 formula matches
  every response and all four benchmark documents. Instrumentation is not timed.
- Windows JSON escape probe passes on both sides. The separate completion probe
  returns 1 on both sides with "expected 28 completion rows, got 29". The pinned
  language registry has 29 completion flags. This probe does not link the modified
  file. See controls.json (candidate) and base-controls.json. No expectation changed.
- git apply whitespace check, isolated apply, byte checks and reverse recovery
  passed. No original worktree, ref, CI or other candidate changes.

## Narrow measurements

Windows QueryPerformanceCounter, one warm-up pair and eight alternating measured
pairs, 120 calls per observation. Wall microseconds per request, including original
JSON formatting, flush to the Windows null device and length accumulation.
No full server dispatch, client latency or compiler speed claim.

Input                                  visits before/after     median us before/after
160 one-byte occurrences                       400 / 400          98.079 / 100.507
160 fifteen-byte occurrences                  2640 / 400         106.329 / 100.936
160 120-byte occurrences                     19440 / 400         118.230 / 105.070
one target followed by mostly misses          9507 / 9502         10.362 / 10.499

Low-priority timings on a shared machine are noisy. The first and last controls
were slightly slower. Recheck on an idle host before drawing timing conclusions.

## Independent review and reproduction

Confirm the nonempty single-line ASCII word invariant, both boundaries, unchanged
column arithmetic, EOF and delimiters, restoration on JSON overflow and no overlap
with other candidates. Keep the independent completion failure visible. Recheck
live LSP request dispatch and full diagnostics using the intended installation
before publication. This is a single source-position lookup change.

run.py records the delegated time/resource guards and builds. For later authorized
manual reproduction from the unpacked folder, from each base or candidate directory:

    gcc -std=c11 -O2 -Wall -Wextra -Werror -Isrc -flto=1 ../probe.c src/lsp/pgy_lsp_features.c src/lsp/pgy_lsp_protocol.c src/common/numeric_parse.c src/lexer/lexer_keywords.c src/lexer/lexer.c src/common/arena.c -o ref.exe
    ./ref.exe wire ../source.bin review.diag >review.wire
    ./ref.exe bench ../bench.bin review.time

Use binary-preserving stdout capture on Windows. Compare outputs to the archived
base.wire and base.diag using hashes in base-oracle.json. Count builds are separate.
The merge candidate is lsp-reference-position.patch only.


## Findings

| ID | Reviewer | Minimal reproducer / command | Actual | Expected | Status |
|---|---|---|---|---|---|

## Exchange

- 2026-12-30 Dot: exact review ref prepared; native scoped evidence verified, full runtime/live LSP pending.
- 2026-12-30 Claude: 64 live sessions with 747 reference requests return the same 7,256 ranges (`pgy-lsp --native-pipeline`). A request takes 145 to 146 us, before 145 to 180 us, which is within noise. The default server answers through the self-host session and does not reach `respond_references`.

## Verdict

Claude, 2026-12-30: correct. I found no fault. No measured gain, and the default server does not use this code. AGENTS.md lists "performance work that blocks nothing" as outside V1, and no blocked gate is named here. Whether to take it is the owner's call.

Pending Claude independent review and actual required gates. No main integration.
