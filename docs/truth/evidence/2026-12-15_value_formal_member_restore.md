# Member restores into by-value formals and nested paths · 2026-12-15 KST

Work list item G13, slice 2. The [slice 1 census](2026-12-15_default_c_declaring_program_claim_census.md)
lists 41 programs the general emitter refuses among those default C keeps
on the round trip. Seven of them, and the stress program `s02_alias_web`,
stopped at routine admission `collection_ownership_transition` with no
recorded cause.

## What landed

- The collection ownership transition and the owned-collection flow record
  why they refuse. The routine admission refusal now ends with, for
  example, `source=owned-flow binding=11 retired-terminal block=0 state=2`
  or `source=tracked-receipt operation=26 expected=1 receipt=0`.
- A member-moved `Array<String>` local stored back into a by-value record
  formal retires the local, as it already did for an inout formal. The
  front end issues the member-move row with disposition `retired` only
  when the local returns to the place it came from, and a caller that
  reads its record again passes `Clone(record)`.
- The restore is matched against the local's definition: the record, and
  every member on the path, must be the ones the definition moved out of.
  This admits nested paths (`shelf.bag.names = names`). Before, one member
  was compared, by its field declaration only, and a formal at the root of
  the rebind was accepted without checking that it was the rebound record.

## Setup

- Tree `/root/ts4-pf2`, base `5be9eccae` plus slice 1.
- Drivers (test C profile, same seed): base `8b89c916…` (`5be9eccae`),
  candidate `ba9275a6…` (slice 1 plus this change). Slice 1 changed no
  class on either route, so the base rows stand for it.
- Sweeps: the 2,746-program list on default C and default LLVM, scored
  against the 2026-11-24 native rows.

## Results

| Route | Base | Candidate |
|---|---:|---:|
| default C (equal / refused / other / admitted though native refuses) | 1,541 / 484 / 3 / 75 | 1,541 / 484 / 3 / 75 |
| default LLVM | 1,278 / 750 / 0 / 45 | 1,280 / 748 / 0 / 45 |

The two LLVM programs that turn equal, both in
`tests/cases/function_param_flow_summary/`, on general C under ASan and
LSan against native C:

| Program | Native | General C |
|---|---|---|
| `member_carrier_selected_string_copy_preserves_elements_valid` | 54 B in 6 | 68 B in 4 |
| `nested_member_carrier_interleaved_value_copy_preserves_elements_valid` | 91 B in 8 | 105 B in 6 |

Same output, no memory error. Default C is unchanged: both programs have
declarations and stay on the round trip. Both are among the 41 programs of
the slice 1 census; 39 of those remain refused on default LLVM.

## Gates

- `direct_mir_inout_member_restore_owner.sh` gains a by-value case
  (`direct_mir_value_member_restore.pgy`): a single-member and a nested
  restore, and a caller that reads its record after the call. C and LLVM
  run under ASan (leak detection off, as for the inout case) and print the
  expected output. The base driver fails the
  gate with `c refused value_formal restoration`.
- The ownership stress gate passes against `baseline.tsv` (no change).
- A different field of the same formal (`bag.tags = names`) gets a landed
  `Clone(bag.names)` from the front end, origin `clone`; a different
  by-value formal is refused there with `borrow_boundary_escape`. Neither
  reaches the restore owner, so the gate has no source-level negative; the
  existing forged-row cases stay.

## Refusal lines

Two gates compare a transition refusal line exactly, and both expected an
empty `source=`:

- `self-host-public-llvm-ir-json-diagnostic` (seed step of the self-host
  bootstrap job) compiles a program that pops a String from an owning
  Array. Its line now ends with `source=receipt operation=1 expected=2
  receipt=0`, and the gate expects that line.
- `direct_mir_owned_collection_refusal_protocol.sh` names the reason for
  six forged MIR inputs, for example `owned-flow binding=22 live-terminal
  block=0 state=4` for the flipped final disposition. Its gate,
  `direct_mir_owned_collection_execution_owner.sh`, is run by no target or
  CI job and does not pass on the base either: its probe compile overruns
  the 120 s limit, the forgery without a drop receipt is admitted, and the
  prior-live forgery stops at `range_facts`. Those three are left to a
  separate change.

## Integration

On `7d2d5a3dd` (`/root/int_sq.sh`): native build, codegen bootstrap
gen2 == gen3, `make ci-push-linux` (166 steps), the full driver bootstrap
(gen2 == gen3, 243,549 lines), the record field ABI gate and both
sanitizer jobs passed, and the sweeps match the table above. The seed-step
targets failed on the public LLVM diagnostic line; with the line updated
(`a4be7b923`) they passed, as did
`make self-host-domain-runtime-zone-sync-test-smoke` and
`make self-host-preparation-contract-test-smoke`.

## DRV-2

The fixed input (`3233381a…`, 376,606,076 bytes) on release drivers built
with one codegen seed, base `94b57d06…` (`532064481`) and candidate
`b3472ddc…` (`a4be7b923`), one after the other on an otherwise idle
machine, under the 14 GiB address-space limit and the 1,800 s deadline:

| Target | Base wall / user / RSS (KiB) | Candidate wall / user / RSS (KiB) |
|---|---|---|
| General C | 1:03.11 / 59.28 s / 3,469,024 | 1:02.52 / 59.12 s / 3,468,856 |
| General LLVM | 1:02.37 / 58.69 s / 3,468,880 | 1:01.88 / 59.17 s / 3,468,628 |

All four exit 1 with the same line, `program_readiness=26
failed=program-extension`, and the two drivers print the same output.

## Remaining transition refusals

On default LLVM over the whole list, 8 programs stop at the transition:

| Reason | Programs | Missing |
|---|---:|---|
| `receipt … expected=2 receipt=0` | 3 | A shallow mutation of a tracked local with no receipt: `backend_compare/borrowed_string_pop` and two `array_result_owned_element_array_assign_*` programs. |
| `owner-parameter-receipt expected=1 receipt=1` | 2 | An `own String` formal pushed into an inout `Array<String>`. Accepting it as a copied source passes the transition, but the caller's landed `Clone` (MIR `call_handoff.clones`) has no consumer on the general route, so both programs stop at the call. The change was dropped. |
| `owned-flow … retired-terminal block=1 state=2` | 1 | `mir_speculation_facts`: no restore on the early `return`; native adds it in code generation. |
| `owned-flow … live-terminal block=0 state=4` | 1 | An owned-elements local (call result or `Clone`) moved into an `own Array<String>` formal: the row stays `live`, the flow sees the move. Empty-literal rows take the CFG path and pass. |
| `owned-flow … definition operation=3` | 1 | `no_texts = Clone(seed)` defines a reassigned local. |

The largest refusal clusters on default LLVM are elsewhere: the callable
route envelope's parameter types or carriage (62), direct-call expressions
(46) and return types (42).
