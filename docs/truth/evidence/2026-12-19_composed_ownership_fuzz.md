# Composed ownership fuzz cases · 2026-12-19 KST

The backend parity fuzz on top of `fea781872`. Before this change the
generator rendered one of nine fixed templates, so a larger count or a new
seed mostly repeated them ([four-leg record](2026-12-19_four_leg_backend_fuzz.md)).

## Change

- Half the cases are now composed (variant 9). `composed_program_owner.pgy`
  and `composed_statement_owner.pgy` draw 6 to 14 statements in Main and
  up to two helpers over the variables in scope: `Array<Int>`, `String`,
  `Array<String>`, a record `Bag { n; xs: Array<Int>; name: String }` and
  `Int`. The statements are copies, Clones, records that take a local,
  calls that rebind their own argument, inout calls, field writes, nested
  `if` and `while` (depth 2), `for` with `break`, `continue` and a guarded
  early `return`, and a read of every variable at the end.
- A route may refuse a case. The gate counts a refusal: the compiler's own
  exit 1 from the native front end, the native LLVM code generator, or the
  self-host driver on C or LLVM. C or LLVM the toolchain rejects, a failed
  link or verification, any other exit code, a compile over 180 s
  (`PGY_FUZZ_COMPILE_TIMEOUT_SECONDS`), a run that does not exit 0 and
  output that differs from the oracle all fail.
- The oracle is native C, or the first admitted leg when native C refuses.
  ASan and UBSan run on native C and default C when those legs admit the
  case. The PASS line reports refusals per leg and the cases no leg admits,
  then a histogram of first diagnostics.
- The three push-CI seeds compare their refusals with
  `tests/self_hosted/parity/frontend/fuzz_backend_parity_refusals.tsv`
  (25 rows). A refusal not listed fails; a listed case every leg now admits
  is reported, and `PGY_FUZZ_WRITE_REFUSAL_BASELINE=1` rewrites that seed's
  rows. The daily rotation and the campaign target have no baseline.
- When the default LLVM build of the generator fails, the gate now fails.
  It used to print SKIP and exit 0; `PGY_FUZZ_ALLOW_MISSING_LLVM=1` is the
  explicit opt-out.

## Shape weights

Probes on all four legs set two weights. Native refuses any later use of a
caller's Array after a helper rebinds the inout parameter it was passed to
(`xs = [7]`, `xs = Clone(ys)` or `xs = Grown(ys, 3)` in the callee), and a
call whose result rebinds its own Array argument (`a = Grown(a, 5)`). Push,
set and `AddInto` on the inout parameter pass on all four legs. A helper
rebinds its inout parameter in 1 of 12 Array changes, and Main draws
`a = Grown(a, n)` in 1 of 12.

## Runs

gcc 13.3.0 in WSL Ubuntu 24.04, native `pgy` at `08797a87c` (no native
source changed up to `fea781872`) and the self-host driver
`/root/sweep/driver_g4` (the `aad91369c` compiler code).

| Seeds | Cases | Composed | Refused: native C / native LLVM / default C / default LLVM | No leg admits | Result |
|---|---:|---:|---|---:|---|
| 1, 42, 1001 | 12 each | 16 | 6 / 6 / 4 / 9 | 1 | pass, baseline matches |
| 7 to 12 | 240 | 119 | 29 / 29 / 42 / 82 | 11 | pass |
| 13, 14, 15, 18, 20 | 300 | 154 | 52 / 52 / 59 / 107 | 20 | pass |
| 16, 17, 19 | 60 each | | | | fail: native MIR validation, below |

No run had a wrong output, a sanitizer report or a crash. A fixed seed takes
29 to 34 s (21 to 23 s with templates only).

The gate fails where it should:

| Fault | Result |
|---|---|
| A refusal row removed from the baseline | `refusals not in …: 1 2 default-c`, exit 1 |
| An extra baseline row for a case all legs admit | pass, `1 baseline refusals now admitted` |
| The generator does not compile on default LLVM | `LLVM generator compile failed`, exit 1 |
| Native C admits a case and its MIR validation then fails | `failed native-c compile rc=1 (not a refusal)`, exit 1 |

## Findings

1. **Native MIR validation fails on a valid program** (seeds 16, 17, 19).
   `var names: Array<String> = []`, an `ArrayPush` inside an `if`, then
   `names = ["q"]`: the front end reports no error and the validator stops
   with `stage=invalid-empty-birth` on native C and native LLVM. Both
   default routes refuse it (`receipt identity did not attach exactly
   once`). The daily rotation draws this shape and fails until it is fixed.
2. **Default LLVM refuses a scalar field write** that the other three legs
   run: `let a: Int = s.n; ArrayPush(s.xs, a); s.k = a;` stops with
   `member path mutation changes storage another holder still names`.
   `DirectMirOwnedHeldStorageWalk` walks the member store `s.k = a` and
   reports the Int local `a` as a holder of `s`'s storage. The generator
   first hit it in its own source.
3. **Default C emits invalid C** for two `for x in` loops over Arrays with
   the same loop name in one scope: `pgy_ai _pgyc_x` is declared twice in
   one C block (`stmt_emit.pgy`). The generator's final reads hit it; they
   now use one loop name per kind.
4. **Native LLVM** refuses `ArraySet` on an inout Array parameter
   (`requires registered Array<T> local`) where native C compiles it.
5. In the 300-case run, a default route refused 110 times where native C
   admitted the case (V1 generality): default LLVM 71, default C 39. The
   largest groups: `direct MIR Array<String> cleanup requires an admitted
   ownership row` (27, LLVM; for example an `Array<String>` born from `[]`
   and rebound to a call result), `borrow_boundary_escape` from the
   self-host semantic pass (22 on each route), and `MIR collection
   ownership rows are missing or inconsistent` (13 on each route). The
   nine templates give none.

## What it does not cover

The LLVM legs run without a sanitizer. Composed cases have no HashMap,
List, Option, String slicing or nested records. A failing case is not
minimized by the gate; the work directory keeps it.
