# Returned view loans, vacant copies on the round trip and the envelope revert · 2026-12-17 KST

Lane: Claude. Commits on top of `f4ff972c8`:

| Commit | Change |
|---|---|
| `dc037900b` | Program readiness checks the storage release lifetime (28) before the HashMap and clone lifetime (27) that builds on it |
| `86ab4bfce` | The front end refuses a Slice view of a local returned through a lending call |
| `0a623641c` | Deleted the callable route envelope and the per-shape signature list. Reverted by `4060f50bf` |
| `130b4ad25` | Reads a copied vacant constructor input as a fresh empty value, which repairs the full driver bootstrap |
| `4060f50bf` | Restores the callable route envelope |

## Readiness order

`f4ff972c8` lands constructor input copies. A program that imports the AST
arena owner now carries those clones, and readiness 27 builds the owned
local lifetime, which dies with "direct MIR caller storage transfer is
unproved" when the storage release fact does not hold. `ci-push-linux`
step 136, `direct_mir_aggregate_storage_retirement_owner.sh`, therefore got
that death instead of `program_readiness=28` on `f4ff972c8`. With 28 checked
first the gate passes, and `collection_ownership_semantic_owner.sh` still
refuses its HashMap alias falsifier at 27.

## Returned view loans

Native refuses a routine that returns a Slice view a callee builds from a
`ref` formal when the argument is the routine's own local
(`OWNERSHIP_CONSUMER_HELPER_CALL`). The self-host front end admitted it, and
default C compiled and ran `slice_view_ref_return_invalid`, which reads
freed storage under ASan. The general route refused it only through the
route envelope's signature list.
`ast_returned_view_loan_verdict_owner.pgy` follows each value return of a
Slice-returning routine, through a direct call or a local whose initializer
or assignment is such a call. `borrow_boundary_class_owner.sh` refuses 11
programs on both default routes (9 before), including a new fixture whose
view is reassigned before it is returned. A direct `values.Slice` return,
by-value formals and views of the routine's own formals are not decided.

## Route envelope: deleted, then restored

Program route admission requires each callable's signature to pass the
route envelope and one predicate of a signature family. The family is a
list of exact parameter and result shapes, one policy file per shape.
`0a623641c` deleted the envelope, the family check, 39 functions and 9
policy files (1,372 lines removed, 63 added; `direct_mir_*` from 770 files
and 68,973 lines to 759 and 67,791). The sweep found two differences, the
returned view above and an empty C/LLVM type name for a record with an
`Option<Long>` field, which LLVM wrote as IR clang rejects.

The sweep only feeds MIR a producer wrote. The it6 battery fed forged MIR
and failed three steps on `130b4ad25`:

| Step | Failure |
|---|---|
| `ci-push-linux` step 5, `region_user_callee_installed_self_host_owner.sh` | C accepted MIR whose parameter was changed to an indirect pass |
| `ci-push-linux` step 111, `identity_cell_receiver_execution.py` | 16 of 208 checks: a zone formal changed to a direct pass, a value-result carriage or an owner resource was admitted by the semantic owner probe and by the public driver |
| Seed-step target `self-host-intent-program-mir-refusal-test-smoke` | The binder probe calls `DirectMirScalarProgramCallableSignatureSupported`, which the deletion removed |

The envelope is also the only check that a parameter's pass shape,
carriage, resource, ABI requirement and layout agree with its type. The
type consumers read those fields without checking them. `4060f50bf`
restores the envelope (all of `0a623641c` except the option-int-field
gate's named C struct pattern). With its driver the three steps pass:
`region_user_callee` refuses the forged pass, the identity cell gate passes
208 of 208 and the binder probe compiles.

The list can go once one owner checks every parameter row against its
type; these three steps are its falsifiers. The `Option<Long>` record
return stays behind the envelope.

## Full driver bootstrap

The it5 battery on `f4ff972c8` failed at `gen2_emit`. The seed driver's
`--mir-json` round trip of the compiler's own MIR refused it with
`borrow_boundary_escape`, `aggregate_release_plan_unproved` and
`shared_demand_chain`, with no span. The source route accepted the same
source.

Instrumented test drivers named the pair. `DirectMirScalarProgramExpressionSetInvalid`
gives `strings` (`let strings: Array<String> = []`) to `node_types`
and `node_literals`, against a literal admission's own fields of the same
origin. The source reads both inputs as the named vacant capture
(producer 3), and the vacant alternative proves the pair. `f4ff972c8`
lands a copy at the second input, which the MIR writes as `Clone(strings)`.
The round trip then reads the first input as producer 1, because the
`Clone` sibling erased its vacancy evidence, and the copy as producer 0.
Neither field had the proof.

`130b4ad25` lets an exact `Clone(binding)` sibling join the vacant capture.
A new owner classifies that input as a fresh empty value (producer 2, as a
literal `[]` is), and the vacant alternative accepts producer 2. On test
drivers at `0a623641c` plus the change:

| Step | Result |
|---|---|
| Driver source to MIR | Passes in 119 s, 3,782,748 KiB |
| `--mir-json` round trip of that MIR | Passes in 242 s, 4,555,460 KiB, 241,050 lines of C; without the change the same round trip refuses |
| Call hand-off differential | Summary identical to the tip's |

Dropping the copy at vacant inputs instead also passes the round trip
(241,027 lines). It reopens six `CLONE_ARGUMENT` mismatches against native
in the differential (three `HAND_OFF` and three `MOVED` rows, such as
`copy_field_disjoint_sibling_positive`), so the copy stays. Two small
programs that give a vacant binding to two fields pass the round trip
with and without the change. No focused program reproduced the
compiler's demand chain, so the self-compile is this change's falsifier;
the it6 battery reached `gen2 == gen3` with it.

## Round-trip gap with the envelope deleted

A scratch driver at `0a623641c` that sends every default C program to the
general route turned 34 equal programs into refusals (35 with the
envelope, in the [earlier record](2026-12-17_general_route_stress_admission.md#sweep)).
By owner message:

- 4: `Array<String>` cleanup requires an admitted ownership row.
- 3: an owned local lent to a `ref` formal is released while an `inout`
  argument may hold its Strings.
- 2 each: an owned parameter replacement has no retirement proof;
  readiness 27; readiness 26; owner-parameter receipt; identity cell
  declaration inventory; `Array<String>` return hand-off has no exclusive
  exit recipe; `Array<String>` cleanup refuses storage another holder has.
- 1 each: the `Array<String>` ABI route; a value type plan; two owned-flow
  bindings; a record clone source; an empty Array literal type; an
  ambiguous return hand-off; a returned storage without hand-off; a
  replacement without an ownership row; a constructor input without
  hand-off; two payload-enum formals without a flow summary.

## Fixed DRV-2 with the envelope deleted

Release drivers in one session through `/root/heavy.sh`, four rounds each.
`ls1r` is `fe5fea21…` (`415747ba2`); `it6r` is `d002a9cb…` (`0a623641c`).
The means leave out the first LLVM round of each driver, which ran at load
5 and above.

| Driver | Target | Wall (mean) | User (mean) | Peak RSS (KiB) | Outcome |
|---|---|---:|---:|---:|---|
| `ls1r` | C / LLVM | 72.39 / 71.57 s | 70.44 / 69.56 s | 3,468,576 / 3,468,488 | `program_readiness=26` |
| `it6r` | C / LLVM | 73.20 / 72.76 s | 71.17 / 70.20 s | 3,397,028 / 3,396,824 | `program_readiness=26` |

Peak RSS was 71,548 KiB (2.1%) lower on C, and time was within the
session's spread. `4060f50bf` restores the envelope, so this does not
measure the tip.

## Stale gates outside push CI

- `inout_array_storage_mir_contract.sh`: its probe fixture reassigns a
  `let` binding, unchanged since `bf762c535`. The let/var decision refuses
  that.
- `expression_graph_identity_carriage_owner.sh`:
  `ast_expression_identity_fact_owner.pgy` is 214 lines against a cap of 125,
  the same on `origin/main`.

## Results

it6 battery on `130b4ad25` (test drivers, 8,090 s):

| Step | Result |
|---|---|
| Codegen bootstrap | `gen2 == gen3`, 133,106 lines |
| Full driver bootstrap | `gen2 == gen3`, 241,050 lines |
| `ci-push-linux` | 171 of 173 steps; steps 5 and 111 fail (above) |
| Seed-step targets | Fail at the intent MIR refusal binder probe (above) |
| Both sanitizer jobs, record field Array ABI | Pass |
| Native oracle emission | 855,238 lines, 0 errors |
| Platform driver shard | Pass, 285 MIR fixtures on both lanes |
| Sweep against `f4ff972c8` | C +1 equal (`option_payload_shared_carrier_valid`); LLVM +3 (also `results_lend_slice_view_valid`, `returned_view_retains_storage`); none back |

it7 battery on `4060f50bf` (test drivers, 7,640 s), then zone sync and
preparation contract on its tree:

| Step | Result |
|---|---|
| Codegen bootstrap | `gen2 == gen3`, 133,106 lines |
| Full driver bootstrap | `gen2 == gen3`, 241,724 lines |
| `ci-push-linux` | All 173 steps |
| Seed-step targets, both sanitizer jobs, record field Array ABI | Pass |
| Native oracle emission | 857,750 lines, 0 errors |
| Platform driver shard | Pass, 285 MIR fixtures on both lanes |
| Zone sync, preparation contract | Pass (134 s, 313 s) |
| Sweep against `f4ff972c8` | Only `slice_view_ref_return_invalid` moves, from admitted to refused on C: C 1,548 / 477 / 3 / 74, LLVM 1,295 / 733 / 0 / 45 |
| `direct_mir_*` sources | 770 files, 68,976 lines |
| Fixed DRV-2 | Release `c93164c5…` against `fe5fea21…` (`415747ba2`), two rounds each in one heavy slot. Both targets exit 1 at `program_readiness=26`, as the base does. Mean user time C 72.75 s (base 72.57), LLVM 69.89 s (base 70.74); peak RSS C 3,469,336 KiB (base 3,468,420), LLVM 3,469,360 (base 3,468,376). The 2.1% the deleted envelope saved is back |
