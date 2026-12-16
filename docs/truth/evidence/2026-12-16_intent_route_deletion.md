# Intent program routes deleted · 2026-12-16 KST

Work list item G14, the Intent family. Three per-shape routes compiled
Intent programs from MIR: the legacy single-Intent program, the composite
example and the nested two-Intent priority program. Each had its own plan,
graph facts and C or LLVM emitter. The general MIR emitter now lowers these
programs, and the routes are gone.

## What landed

`1044616f7`, general Intent lowering (17 files, +724 / -234):

- one clause translator for success, priority, expect and post clauses;
- enter passes the concurrent flag and the priority (truncated to i32 where
  the LLVM Int is i64);
- a post check after each placed step;
- a failed check records the failed phase, runs the compensations of the
  completed steps last first, and leaves;
- a nested child Intent step calls the child with its written arguments;
- three operations (57 to 59) for the failure, the compensation and the
  child step, checked with the other Intent operation shapes.

Two general C faults showed on these programs and are fixed in the same
commit. An Intent program includes `pgy_runtime.h`, so the artifact
defined `pgy_bool_to_string` twice. And `Log` of a String printed a line
break after text that already ended with one, where native and the LLVM
emitter do not.

`99296fd03`, deletion (42 files, +552 / -6,889):

- the 20 route owners, 5,771 lines, and the multi-routine dispatch to them;
- the nested default-C substitution and the completion fact probe;
- the four route gates and the probe gate, replaced by two gates (below).

Both commits together: 59 files, +1,276 / -7,123. In `src`, +720 / -6,085.
27 files were deleted, 6,728 lines.

The fixed DRV-2 replay on `99296fd03` found that the new step admission
took only one of the two ways to write a child intent step. Written
`intent: Child(...)`, the child's verdict is the step's. Written `on:
Child(...)` with `where`, `using` and `who`, it is a placed step: the child
runs with the subject in its zone slot, its false result is the step's
value, and the parent goes on. The compiler's own `FrontendPipeline`
(routine 8891) uses the `on:` form, so both targets refused it at
`stage=intent_step` instead of reaching readiness 26 as the base does. The
follow-up commit admits the `on:` form as a placed step, as the base did,
and adds `intent_child_step_forms.pgy` to the execution gate. That program
runs both forms with a failing child: on native, `placed.ok=true` and
`verdict.ok=false`. The `99296fd03` driver refuses it. That follow-up is
`0a15fa0c8`.

The integration run on `0a15fa0c8` (below) found that the native compiler
refuses the Intent routine owner itself when it compiles the driver: four
errors, "'calls' shares its storage with the copy made on line 203" and
three like it for `checks.graph`. The owner copied a graph number out of
one Array into another, then read both. `fa3954500` builds the routine's
graph array once, in the order the blocks use it, and keeps each check's
place in that array instead of a copy of its graph. The Platform driver
shard and the argument source probe compile the driver with the native
compiler, and both failed on `0a15fa0c8` for this reason.

## Gates

| Gate | What it checks | Result on `99296fd03` |
|---|---|---|
| `intent/intent_program_execution_owner.sh` | Ten Intent programs: the legacy program and its binding and completion controls, the nested priority program, the composite example and its compensated failure and false completion. Native C and LLVM, public self-host C and LLVM, and direct MIR to C (`-Wall -Wextra -Werror`) all equal native LLVM, and native equals an independent expected output | 40 legs passed |
| `intent/intent_program_mir_refusal_owner.sh` | The three unmutated baselines are admitted on C and LLVM; 39 malformed MIR inputs are refused on both (exit 1, a `CODEGEN` or `MIR-LOWER` diagnostic, no artifact); the native binder probe refuses its 17 mutations | 95 checks passed |

Five old negatives were not carried over. Under graph authority each is a
coherent program, not malformed MIR: two edit a text mirror without its
graph, and three remove a compensation, a priority or an invalidation
detach, leaving a program without that carrier.

Thirteen other Intent and String gates outside push CI fail on this
driver. They fail with the same message on `d5ed9448f` with its own driver,
so this change did not cause them: `intent_callable_execution`,
`intent_callable_reachability`, `intent_execution_fact_contract`,
`intent_execution_plan_json_admission` (a 939-line corpus over its 900-line
budget), `intent_guard_post_compensation_execution` (its probe calls a
removed function), `intent_observability_installed_self_host`,
`intent_observability_mir_identity`, `intent_participant_readonly_query`
and five `one_mir_string_*` identity pins.

## Default C

A nested Intent program now reaches default C through the MIR to AST round
trip, like every other program with declarations. Under LSan:

| Program | Default C before | Default C after | General C after |
|---|---:|---:|---:|
| Nested priority fixture | 0 B | 112 B in 7 allocations | 0 B |
| Composite example | 208 B in 11 | 208 B in 11 | 0 B |
| Legacy fixture | 0 B | 0 B | 0 B |

The round trip does not free the `"..." + ToString(...)` temporaries
passed to `Log`. The output is unchanged. G13 removes the round trip.

Of the 73 programs in the 2,746-program list that declare an Intent, 13 run
on both default C and the general C route with the same output. 15 run on
default C only; the general route refuses them at the Intent step stage
(7), the identity cell declaration inventory (5) or the generic routine
inventory (3). The other 45 fail on both.

## Results

Battery on `415747ba2`, the head of the code pushed with this record (it
also carries the [lent result formals](2026-12-16_lent_string_result_formals.md)).
The base is `0a15fa0c8`.

| Check | Result |
|---|---|
| Codegen bootstrap | `gen2 == gen3`, 132,691 lines |
| Full driver bootstrap | `gen2 == gen3`, 241,124 lines (244,196 on `557061cb2`) |
| `make ci-push-linux` all | All 172 steps, in 4,992 s |
| Sanitizer jobs, seed-step targets, record field Array ABI | Passed |
| Native oracle emission | 855,242 lines of C, no error, 958 s |
| Platform driver shard | Passed in 2,715 s: 20 body and 285 MIR fixtures on both backends |
| Zone sync, preparation contract | Passed in 118 s and 293 s |
| 2,746-program sweep against `0a15fa0c8` | Default C 1,543 / 482 / 3 / 75 (base 1,541 / 484), default LLVM 1,286 / 742 / 0 / 45 (base 1,284 / 744), over the 2,028 natively admitted programs. Both moved programs are `415747ba2`'s: `inout_mixed_owned_string_result_valid` and `inout_string_chain_popped_by_recursive_parser_valid` went from refused to equal on both targets. No program moved the other way |

## DRV-2

Fixed input `3233381a…`, release drivers built from `d5ed9448f` (base) and
from `99296fd03` with the step admission fix (the code of `0a15fa0c8`).
Each run used the input path relative to the tree: given as an absolute path
outside the working directory, the path policy refuses it and both drivers
report it as empty or unreadable.

| Round | Target | Wall time | User time | Peak RSS (KiB) |
|---|---|---:|---:|---:|
| 1 | C | 73.67 s (base 71.75) | 70.75 s (base 69.66) | 3,468,904 (base 3,469,304) |
| 1 | LLVM | 71.18 s (base 69.70) | 68.32 s (base 67.69) | 3,469,004 (base 3,469,848) |
| 2 | C | 66.53 s (base 65.40) | 63.14 s (base 61.40) | 3,468,616 (base 3,468,840) |
| 2 | LLVM | 68.15 s (base 72.41) | 64.82 s (base 69.05) | 3,468,308 (base 3,468,384) |

Every run exits 1 at scalar CFG readiness 26 with the same stdout and
stderr as the base. Both targets run the same code up to that point; over
the four pairs the mean user time is 66.76 s against the base's 66.95 s,
and every candidate run peaks lower. On `99296fd03` without the fix both
targets stopped at `stage=intent_step` on routine 8891 in 21 to 32 s.
