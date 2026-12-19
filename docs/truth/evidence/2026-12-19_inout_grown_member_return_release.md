# 2026-12-19: release of a record whose String Arrays an inout callee grew

Base: `199a433cd`. Session tree `/root/sess-recleak` (Ubuntu-C-WSL),
native `bin/pgy` `60ba450499b5af28`, base self-host driver
`/root/sweep/driver_g4` `d20d79aefe513247`, fixed test-profile driver
`8043a5f649466a18` built from this change.

## Defect

Direct MIR route (`--emit-mir-json-verified`, then
`--mir-json-backend=c|llvm`), under LSan:

```
struct Names { let valid: Bool; let items: Array<String>; let notes: Array<String>; }
func Seed() -> Names { let items: Array<String> = []; let notes: Array<String> = []; return Names(true, items, notes); }
func AddName(inout items: Array<String>, inout notes: Array<String>, at: Int) -> Void {
    ArrayPushOwnedString(items, Concat("item", ToString(at)));
    ArrayPush(notes, "note");
}
func Finish(set: Names) -> Names {
    var items: Array<String> = set.items;
    var notes: Array<String> = set.notes;
    AddName(items, notes, 9);
    return Names(set.valid, items, notes);
}
func Main() -> Void {
    let seed: Names = Seed();
    let done: Names = Finish(seed);
    Log(ArrayLength(done.items));
}
```

The base driver prints `1` and leaks 75 bytes in 4 allocations on C and on
LLVM: both Array buffers and both owned Strings.

## Cause

`Finish` returns a rebuild of its formal: each String Array is moved out of
`set`, grown and put back at the same member. The result-parameter alias
(`DirectMirOwnedResultParameterOrdinals`) recognised that shape only when the
routine itself attached a copy to the moved backing (`BackingOwnedCopy`
effect). Here the growth happens in `AddName`, so `Finish` got no alias.
Without it `seed` stays blocked as an argument and `done` gets no release
recipe, and nothing reports the missing release.

A shallow release of `done` would not be enough either. `Seed` proves both
Arrays empty, but after `AddName` the `items` Array holds an owned String and
`notes` a copied one (the 2026-12-08 rule copies a String that crosses into
inout `Array<String>` formal storage).

## Change

- New owner `owned_returned_member_growth_owner.pgy` lists the returned
  member growths of each routine: the attached-copy rows as before, plus each
  direct call that passes a returned, member-moved local to a value-result
  `Array<String>` formal. The callee growth is proved only when every
  mutation of that formal is a push the sealed receipts mark as copying
  (effect 1) or an `ArrayPushOwnedString`, and the formal is used nowhere
  else. An unproved growth keeps the routine out of result aliasing.
- `DirectMirOwnedResultParameterOrdinals` checks every growth, not only
  attached copies, against the rebuilt-formal rule. For a callee growth it
  also needs every call of the routine to bind its result and to pass a
  value local at the alias ordinal. Discarded empty exits are recorded only
  for an admitted alias.
- `DirectMirOwnedStorageRecipe` passes the alias argument's recipe through
  `DirectMirOwnedGrownResultRecipe`: each grown member path becomes a deep
  `Array<String>` release. A proved-empty shallow leaf or a deep leaf is
  accepted; any other leaf gives no recipe.
- `DirectMirOwnedAttachedResultRetirementReady` keeps its rule that the
  caller must release the result. For a routine registered only through a
  callee growth it now refuses only when the caller's argument still has a
  recipe of its own (its descriptor is stale after the call). Without one,
  neither side is released, which is the base behaviour.

No backend emitter changed. The release comes from the existing record and
`Array<String>` recipes.

## Results

| Program | Base driver | Fixed driver |
|---|---|---|
| task program | `1`, leak 75 B / 4 | `1`, no leak (C, LLVM) |
| task program + `Log(done.notes[0])` (gate) | `1 note`, leak 75 B / 4 | `1 note`, no leak |
| gate program with `Seed`'s `items` row forged to `borrowed-literal` / `borrowed-elements` | admitted | refused: no complete return retirement proof |
| `Finish(s)` with `s` a formal of `Outer` | leak 75 B / 4 | same |
| `Seed` pushes an owned String first | `2 note`, leak 81 B / 5 | same |
| `Count(["c","d"])` | `2`, leak 32 B / 1 | same |
| `direct_mir_string_array_wrapped_result_returns` | leak 256 B / 21 | same |
| `direct_mir_mixed_array_string_return`, `direct_mir_string_array_return_or_retire` | no leak | no leak |

An intermediate version that refused every callee-grown call without a
result recipe turned the owned-`Seed` program from a leak into a
`CODEGEN ERROR`; the last rule above restores the base behaviour there.

## Gates

`direct_mir_record_field_array_abi_owner.sh` gets the case
`direct_mir_inout_grown_member_return`: the gate program on C and LLVM with
leak detection on, and the forged borrowed-leaf MIR refused on both. With the
base driver the gate fails at that case (`c run failed`, 75 bytes / 4
allocations); with the fixed driver it passes. The wrapped-result fixture
keeps leak detection off, see Remaining.

With the fixed driver (`PGY_SELF_DRIVER_BIN`, `PGY_BIN=bin/pgy`), all pass:

| Gate | Time |
|---|---|
| `direct_mir/direct_mir_record_field_array_abi_owner.sh` | 16 s |
| `direct_mir/default_route_native_runtime_parity_owner.sh` | 22 s |
| `direct_mir/direct_mir_array_named_value_boundary_owner.sh` | 3 s |
| `direct_mir/direct_mir_general_route_collection_value_owner.sh` | 70 s |
| `direct_mir/direct_mir_general_route_moved_record_formal_release_owner.sh` | 19 s |
| `direct_mir/direct_mir_general_route_observed_record_release_owner.sh` | 41 s |
| `direct_mir/direct_mir_general_route_readonly_string_result_owner.sh` | 7 s |
| `direct_mir/direct_mir_owned_array_string_terminal_flow_owner.sh` | 17 s |
| `direct_mir/direct_mir_scalar_array_int_value_result_indexed_assignment_owner.sh` | 2 s |
| `direct_mir/direct_mir_scalar_array_string_dynamic_indexed_assignment_owner.sh` | 2 s |
| `direct_mir/direct_mir_scalar_collection_phi_value_owner.sh` | 3 s |
| `direct_mir/direct_mir_string_result_field_path_owner.sh` | 4 s |
| `direct_mir/direct_mir_aggregate_storage_retirement_owner.sh` | 33 s |
| `public_route/public_array_drop.sh` (stage all) | 24 s |
| `gates/self_hosted_component_contract_smoke.sh` (line caps) | 9 s |

Paths are under `tests/self_hosted/parity/` except the last, which is under
`tests/self_hosted/`. The new owner file has a cap row (270; 264 lines now);
`owned_storage_result_recipe_owner.pgy` is at 261 of 264.

Codegen bootstrap (`codegen_bootstrap.sh`, `PGY_BIN=bin/pgy`) through
`/root/heavy.sh`: slot taken at 22:41:21, finished at 23:02:11 (about
21 minutes). It reports `fixpoint ok: gen2 == gen3 (133696 lines)` and the
tool, `mir_lower` and sample comparisons match. It then exits 1 at the fuzz
generator breadth step: gen2 refuses `backend_parity_generator/main.pgy`
with `for-each collection type fact is outside the bounded graph subset`.
That step does not depend on this change. `gen2.c` holds none of the changed
owners (they are not in `src/self_hosted/codegen/main.pgy`'s program), and
the generator source is as in `199a433cd`, which added
`for array_id in scope.arrays` and four more loops over record fields in
`composed_program_owner.pgy`. Not re-run on a base tree.

## Remaining

- The codegen bootstrap stops at the fuzz generator step above. Its inputs
  are unchanged from `199a433cd`, so main should fail the same way until the
  generator's for-each loops over record fields, or the codegen subset,
  change.
- A formal handed on as the argument (`Outer(s)` above) keeps the old
  leak: the alias needs a value local at every call.
- `Seed`'s owned-pushed local gives `seed` no recipe, so that program leaks
  as before.
- Array literal arguments (`Count(["c","d"])`) are never released. The
  wrapped-result fixture has this leak, a member-read argument
  (`Finish(first.names, ...)`) and more, so its leak detection stays off.
- The proof that a callee only adds owned elements to an inout formal is
  derived in this plan owner from the sealed receipts. It belongs in the
  collection ownership transition fact, whose owner files are at their caps
  (fact 188/189, admission 484/485 lines).
