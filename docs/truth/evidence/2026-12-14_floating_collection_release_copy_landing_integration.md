# Floating values, collection release, copy landing and defer on the general MIR route

Observed on 2026-12-14 and 2026-12-15 KST in WSL `Ubuntu-C-WSL` (16 CPUs).
Twenty code commits and one directive commit on top of `23ac5bfa9`:

| Commit | Change |
|---|---|
| `2fdbac3ab`, `b9cae6325` | Float and Double values, floating casts, math builtins and record fields ([directive](../../agent_work_directives/floating_general_emitter_2026-12-14.md)) |
| `628d521b3`, `2e08baa7b` | List, Set and Queue release, and the release right across a rebind from a fresh call result ([slice 7](../../agent_work_directives/list_general_emitter_2026-12-13.md#slice-7-releasing-list-set-and-queue-values)) |
| `8cf70d196` | A copy where two parts of one value name the same storage; member path mutation refused while another holder names the storage |
| `3f0ef2791` | Effectful C call arguments and operands evaluated in source order |
| `f79c62e8b` | A value assigned to a native LLVM local widened by its sign |
| `7c61cb57f` | A stored String element copied before the store decides what the collection owns |
| `a5de0fc12` | A readonly ref String formal whose result is an Option of a plain value |
| `2067dc402` | Directive notes for the slices above |
| `d74b8f8b0`, `429c1f043` | DRV-2 time fixes found by the integration ([below](#drv-2)) |
| `44943049b` | A returned readonly ref String formal copied on the general route |
| `9ac23ce30` | A part of a value whose type holds no buffer shares no storage with another part ([below](#drv-2)) |
| `b3b7161ee` | A Result with an enum error passed and matched, and Option<Int> formals and match arms, on the general route ([directive](../../agent_work_directives/enum_result_general_emitter_2026-12-14.md)) |
| `0eca10b33` | Each part's storage origins walked once per value ([below](#compiling-the-compiler-source)) |
| `4491214e9`, `92d67e62f` | Fixes found by the integration on `0eca10b33` ([below](#fixes-found-on-0eca10b33-and-f52eee802)) |
| `f52eee802` | A defer body run at its routine's one exit, after the return value, last registered first; gate `direct_mir_general_route_defer_owner.sh` ([below](#defer)) |
| `dfa6418a9` | The region callee gate kept under its line cap ([below](#fixes-found-on-0eca10b33-and-f52eee802)) |
| `b1be49bae` | A wide record's part origins kept within the walk's rows ([below](#compiling-the-compiler-source)) |

The DRV-2 base is main's driver `375695df…` (`4717da2c0`). The final
integration on `b1be49bae` is [below](#final-integration).

## Fixes found by the first integration

The first integration ran on `175d58068`. Everything else passed; three
things failed.

1. Component contract (`self-host-preparation-contract-test-smoke`) and
   `one_mir_string_case_math_projection.sh`: `owned_record_member_growth_owner.pgy`
   had 158 counted lines against its cap of 121. Its held-storage walk moved
   unchanged into `owned_record_held_storage_owner.pgy` (73 lines). The
   member growth owner is 87 lines and its cap row is now 87.
2. Native oracle emission and the full driver bootstrap: native copy
   landing wrapped the two String operands that the C argument-order owner
   took `inout` in `Clone(...)`, then refused them under its own rule that an
   inout argument must be a variable. A small program reproduces it; the
   self-host compiles it and prints the right output. The operands now go
   by value and come back in a record.
3. Behind that error, native MIR validation refused the routine at
   `invalid-empty-birth`: a loop-local `Array<String>` passed `inout` to a
   callee that writes it with `ArraySet`. The loop cleanup needs the
   callee's summary to show the Array returned intact, which such a callee
   does not give; a small program fails the same way. The caller now binds
   each argument itself, and the callee only decides and names the
   temporary. The argument-order owner is 103 lines; its cap row went from
   106 to 103.

The second integration ran on `2067dc402`: `make ci-push-linux` all (160
steps, 4,239 s), both bootstraps at gen2 == gen3, native oracle emission
(621 s) and the sweep passed. Its DRV-2 pair did not.

## Fixes found on 0eca10b33 and f52eee802

On `0eca10b33`, codegen bootstrap (132,582 lines) and full driver
bootstrap (242,746 lines) reached gen2 == gen3 and native oracle
emission passed. Two things failed.

1. `make ci-push-linux` failed 1 of 162 steps:
   `region_user_callee_installed_self_host_owner.sh`. Its expectations
   predated `44943049b`, which admits a String result beside a readonly
   ref String formal and returns a copy of the formal. The `return-string`
   MIR mutation is still refused, now at routine admission
   (`stage=return_abi`). `region_user_callee_bad` passes a concatenation
   temporary to such a formal: both LLVM routes now admit it and it runs
   as native under ASan with leak detection, while both C routes still
   refuse it. `92d67e62f` makes the gate check exactly that.
2. The sweep moved `series_snap_chain` from equal to refused on both legs:
   the driver panicked out of bounds. `0eca10b33` read a part's local row
   before checking that the part was placed and not a temporary. A
   temporary's key is 0, and the program has no local binding.
   `4491214e9` reads the row only for a placed part; the clone carriage
   gate gains such a program.
3. On `f52eee802`, the component contract
   (`self-host-preparation-contract-test-smoke`) refused the region gate:
   `92d67e62f` had grown it to 224 counted lines against its cap of 220.
   `dfa6418a9` folds the same checks into 220 lines.

## Defer

`f52eee802` emits a defer body at the routine's one exit. On `0eca10b33`
general LLVM refused 23 programs at `AST_DEFER_STMT`; 10 now run equal.
Of the other 13, 10 refuse at `stage=leaf-operand` because the body reads
a local and the MIR defer row carries no `uses`, 2 at `stage=statement`,
and 1 (`loop_defer_continue_current`) at the defer exit.

Two of the 10, `readfile_result_defer_valid.pgy` and
`readfile_result_multipart_defer_valid.pgy`, also leak under LSan. Native
and both self-host targets leak the same bytes: 10 in 1 allocation and 11 in
2. The body passes a `ReadFile` result to `Consume(text: String)`, which
only reads it, and nothing frees that String. Outside a defer,
`Log(Consume(Concat("ab", ToString(7))))` leaks the same way: 12 bytes in
4 allocations on native, 8 in 2 on general LLVM. Work list O5 now lists
this.

## DRV-2

All pairs run the fixed input on general LLVM, base and candidate side by
side, test-profile drivers. Every run exits 1 at scalar CFG readiness 26.

| Candidate | Base wall / RSS (KiB) | Candidate wall / RSS (KiB) |
|---|---|---|
| `2067dc402` | 10:00 / 3,454,520 | 17:35 / 4,743,960 |
| `429c1f043`, pair 1 | 12:45.95 / 3,454,340 | 12:50.42 / 4,203,436 |
| `429c1f043`, pair 2 | 12:27.33 / 3,454,444 | 12:29.94 / 4,203,992 |
| `b3b7161ee` source (`ef6ad439b`) | 11:57.03 / 3,453,528 | 12:06.46 / 3,472,184 |
| `f52eee802`, pair 1 | 9:46.66 / 3,455,128 | 9:46.49 / 3,472,624 |
| `f52eee802`, pair 2 (candidate first) | 9:45.93 / 3,454,028 | 9:47.93 / 3,473,368 |
| `b1be49bae`, pair 1 | 9:53.53 / 3,454,208 | 9:50.85 / 3,472,248 |
| `b1be49bae`, pair 2 (candidate first) | 9:49.44 / 3,454,796 | 9:46.49 / 3,471,896 |

From `b3b7161ee` on, each candidate runs as fast as the base and peaks
about 18 MB (0.5%) higher. Its refusal message adds
`failed=program-extension` at the same readiness.

`d74b8f8b0` and `429c1f043` removed the time; their messages give the
causes. The memory was copy landing. `BuildMirDocumentFactIndex` sets the
`declarations` and `routines` fields of its result from one loop-local
table in exclusive branches. The part walk of `8cf70d196` does not track
order, so it read the two fields as one storage and landed a deep `Clone`
of `JsonArrayObjectFactTable` for each. That table's `json` field is the
whole 376.6 MB MIR text. `9ac23ce30` treats a part whose type is a scalar,
a String, or a struct of only such fields as holding no buffer, as the
[2026-10-23 decision](../decisions/2026-10-23_one_storage_in_two_parts_of_a_value_is_copied.md)
already says. The driver C of `ef6ad439b` lands 16 compiler `Clone`s,
none of that table.

A driver must be built with a freshly bootstrapped codegen seed to count
here. Two earlier pairs used drivers built in a tree whose seed was older;
those drivers landed 10 compiler `Clone`s instead of 20 for the same
source graph, so they are left out.

## Compiling the compiler source

Drivers compiled the compiler source of `ef6ad439b` with
`--emit-mir-json-verified`, one at a time in a quiet session. RSS does not
depend on load; the wall times of two rows ran beside other jobs and are
left out.

Test-profile drivers built in a tree whose codegen seed predates the
series. They carry the series' analysis but not the copies it lands in
the compiler's own code:

| Driver | Wall | Peak RSS (KiB) | MIR |
|---|---:|---:|---|
| `23ac5bfa9` (main) | 2:19.74 | 3,774,240 | `21f819df…` |
| `8cf70d196` | | 8,345,560 | `fa929489…` |
| `b3b7161ee` (pairwise walk) | | 9,196,416 | `fbd504fc…` |
| `0eca10b33` | 2:21.34 | 3,812,432 | `fbd504fc…` |

The pairwise walk kept the origin rows of every pair; the driver frees no
local Arrays or Strings. `0eca10b33` gives byte-equal MIR. The remaining
38 MB are the origin rows of one walk per part.

The drivers each integration builds use a freshly bootstrapped seed, so
their own code carries the copies. Two runs per driver:

| Driver | Wall | Peak RSS (KiB) | MIR |
|---|---:|---:|---|
| main (`4717da2c0`) | 2:21.19, 2:19.81 | 3,774,076, 3,774,524 | `21f819df…` |
| `0eca10b33` | 2:22.84, 2:21.35 | 4,049,376, 4,049,292 | `fbd504fc…` |
| `f52eee802` | 2:21.00, 2:20.95 | 4,049,568, 4,048,924 | `fbd504fc…` |

The 275 MB were three copies of the AST arena. The part walk reads a walk
that outgrows its 32 rows as sharing, and it keeps a row for each local
path on the way. `AstTreeArtifactBindDestructurePayloads` and
`AstTreeArtifactBindExpressionOwnerKinds` rebuild an 18-field `AstArena`
from a local's fields and return it beside other fields of the same
artifact: 42 rows. Each walk overflowed, and the compiler landed a `Clone`
of the whole arena. `DirectMirRoutineInstanceGraphInput` rebuilds a
`MirRoutineFactIndex` of about 55 fields the same way and still overflowed
at 128 rows. With 256 rows the compiler source carries 666 compiler `Clone`
calls against main's 664; both remaining ones copy values whose parts name
one local. `b1be49bae` makes the bound 256 and adds
`unshared_wide_record_parts` to the clone carriage gate: the `f52eee802`
driver lands a `Clone` there and `b1be49bae` none.

A later quiet session ran every driver about 25 s slower, so it is read
only within itself. The drivers alternated:

| Driver | Wall | User (s) | Peak RSS (KiB) | MIR |
|---|---:|---:|---:|---|
| main (`4717da2c0`) | 2:45.83, 2:46.07 | 133.92, 134.21 | 3,774,172, 3,774,284 | `21f819df…` |
| `f52eee802` | 2:47.95, 2:47.26 | 135.15, 134.75 | 4,049,600, 4,049,412 | `fbd504fc…` |
| `b1be49bae` | 2:48.11, 2:46.74 | 134.77, 134.87 | 3,811,868, 3,811,796 | `f8e1cd3d…` |

Against main, `b1be49bae` peaks 38 MB (1.0%) higher, the same 38 MB as the
quick drivers, and takes about 1.5 s (0.9%) more wall time and 0.8 s
(0.6%) more user time. The collection ownership stage accounts for it:
66.5 and 67.0 s against 64.5 and 64.9 s. Its MIR is the one the 256-row
trial driver emitted, with the 666 `Clone` calls counted above.

## Final integration

On `f52eee802`, codegen bootstrap (132,582 lines) and full driver
bootstrap (243,045 lines) reached gen2 == gen3, and native oracle emission
(861,307 lines of C) and the sweep passed. `make ci-push-linux` failed 1
of 163 steps ([fix 3](#fixes-found-on-0eca10b33-and-f52eee802)). On
`dfa6418a9`, `make self-host-preparation-contract-test-smoke` and
`make self-host-replacement-frontier-installed-test-smoke` passed.
Measuring the `f52eee802` driver found the 275 MB
[above](#compiling-the-compiler-source).

On `b1be49bae`, with driver `fc80c583…`, everything passed:
`make ci-push-linux` all 163 steps (3,664 s), both sanitizer jobs, the
runtime-now and scalar widening gates, codegen bootstrap (132,582 lines,
744 s) and full driver bootstrap (243,045 lines, 1,340 s) at
gen2 == gen3, native oracle emission (861,307 lines, 735 s), the sweep and
both DRV-2 pairs.

## 2,746-program sweep

Columns cover the 2,028 programs the 2026-11-24 native rows admit.

| Target | Equal | Refused | Other output | Admitted though native refuses |
|---|---:|---:|---:|---:|
| Default C, main (`4717da2c0`) | 1,538 | 487 | 3 | 74 |
| Default C, `f52eee802` and `b1be49bae` | 1,541 | 484 | 3 | 75 |
| Default LLVM, main (`4717da2c0`) | 1,147 | 881 | 0 | 42 |
| Default LLVM, `f52eee802` and `b1be49bae` | 1,278 | 750 | 0 | 45 |

The two candidates give the same status and output hash for every program.
Against main, 3 programs became equal on default C and 131 on default
LLVM, and none stopped being equal on either target. Against the
`0eca10b33` sweep, `series_snap_chain` is equal again on both targets, the
two `readfile_result_*defer*` programs became equal on both, and 8 more
defer programs on LLVM.

In the last column, `string_utils.pgy` (both targets) and
`array_destructure.pgy` (LLVM, already on main) are stale native rows.
Native admits `string_utils.pgy` today and the output is equal. Most of the rest are `_invalid` programs
whose move or loan refusal the self-host front end lacks (work list O7).
LLVM added two of them from `2067dc402` on:
`default_aggregate_move_nested_field_store_invalid.pgy` and
`default_aggregate_move_array_element_alias_store_invalid.pgy`. Main's
default C already admitted both. Main's LLVM refused both at
`stage=record-clone-source`. The front end copies the `Block` where native
refuses the move, and the series now emits that record copy. Both run
without a memory error and leak 140 bytes in 3 allocations.
