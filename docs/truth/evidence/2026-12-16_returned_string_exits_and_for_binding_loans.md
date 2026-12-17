# Returned String exits and `for` binding loans · 2026-12-16 KST

Two items of the 12-16 priority list: the automatic release of array
elements and intermediate Strings (item 2, from the `s18` leak split by
allocation site) and the loan check inside loops (item 3, `r04`).

## Item 2: returned String locals and Print text

The commit releases a String local that a routine returns at some exits
at its other exits, and the fresh String that Print writes. On `s18` the
general route's leak goes from 1,574 B in 251 allocations to 1,100 B in
200, on C and LLVM, with the same output.

The rest of `s18` is the elements its mixed results leave in arrays. A
function that returns its String formal at one exit and fresh text at
another is not in the fresh String result plan, so its result is pushed
shallow. A held patch copies such a formal where it is returned and makes
those pushes owned; `s18` then runs with no leak. It also turns
`ref_string_through_inout_reader_shallow_store_landed_valid.pgy` from
equal to refused on both default routes: the array its now-owned results
fill reaches `Rebind`, which keeps the elements of its by-value formal,
and the self-host refuses an owned array there
(`unproved_formal_element_use_entry`). Native admits it and leaks. Closing
that needs the self-host's call hand-off divergences
`SELF_UNPROVED_REFUSED_AT_ENTRY` and `SELF_UNPROVED_EFFECT_NOT_MOVING`
(`src/semantic/call_handoff_rule.def`) removed, so the patch is not landed.

A first version also counted Print as a borrow of a String local. That
released a record local lent to a `ref` formal beside an inout argument,
which the direct MIR guard refuses, and three programs went from equal to
refused on default LLVM. That line is not in the commit.

## Item 3: `for` binding read after its element is released

The self-host front end now refuses `r04` before codegen, as native does
(`indexed_string_use_after_element_release`), and a read in a loop nested
in the walk (`indexed_string_loop_use_after_element_release`). A release
whose block leaves the walk reaches only that block's reads.

## Gates

| Gate | Result |
|---|---|
| `direct_mir_owned_string_return_exit_owner.sh` (new, in push CI) | Passes; the driver before item 2 leaks 740 B in 136 allocations on the released program |
| `element_release_loan_refusal_owner.sh` | 25 refused, 10 neighbours, 3 admitted `for` neighbours; fails on the driver before item 3 |
| Ownership set: stress (committed and the collection lane's judge), composition, readonly result, lending, collection ownership, Clone carriage, shared storage copy, collection iteration and programs, bare retired return, inout member restore, handed storage, replacement cleanup, copy report, terminal flow | All pass |
| 2,746-program sweep against `415747ba2` | Default C 1,543 / 482 / 3 / 75 and LLVM 1,286 / 742 / 0 / 45: no program moved |

## Results

Battery on `1dc3dd79e` (both items), test-profile driver:

- Codegen bootstrap at `gen2 == gen3` (132,832 lines) and full driver
  bootstrap at `gen2 == gen3` (241,438 lines).
- `ci-push-linux` all: 172 of 173 steps passed. Step 135,
  `record_storage_sharing_guard_owner.sh`, failed because two admitted
  neighbours now leak less than the gate lists: 160 to 136 bytes (the text
  Print writes) and 24 to 0. `65bb2a4e2` lowers both listed leaks; the gate
  passes with them on `1dc3dd79e` and on `d646852be`.
- Both sanitizer jobs, runtime now, scalar widening, the seed-step targets,
  the record field Array ABI gate, native oracle emission (856,560 lines,
  0 errors) and the Platform driver shard (20 body and 285 MIR fixtures on
  both backends) passed.
- Fixed DRV-2, release drivers for `1dc3dd79e` and `415747ba2`, four rounds
  under the battery's load: the same output and refusal on C and LLVM, peak
  RSS 3,469,000 against 3,468,400 KiB (+0.02%). Load 2 to 8 left the wall
  time unjudged.

Zone sync and the preparation contract ran on the landing head; see the
[next record](2026-12-17_general_route_stress_admission.md#results).
