# Current value of a written formal, 2026-12-22

Status: landed on 2026-12-23 as `4ff49282f`; the run record is in
[the evidence](../truth/evidence/2026-12-22_written_formal_current_value.md). Base revision: `21e1ce4a3`. One lane (this session); no
parallel tracks.

## Objective card

- Objective: on the general C and LLVM routes every read of a by-value
  formal the routine writes gives the value last written.
- Priority: correct output, then memory safety, then the admitted set of
  main, then patch size.
- Fact owner: the scalar expression admission
  (`direct_mir_scalar_program_expression_admission_owner.pgy`), which gives
  each leaf its storage row.
- Last consumers: the C and LLVM expression emitters, and the storage owners
  that ask which formal a node names.
- Forbidden: copying the formal back after each write, naming both the
  formal and its local for one read, rules that depend on the reading
  position.
- Gates: `direct_mir_formal_current_value_owner.sh` (new, executed under
  ASan on both targets), the existing sanitizer gates, the 2,746-program
  sweep, the fixed DRV-2 replay, the integration battery.

## The defect

A by-value formal the routine writes has a second row: a local with the
formal's identity, set from the formal at entry and written by every
definition. Only an `inout` formal's leaf selected that local. A by-value
formal's leaf still selected the formal, so a read inside an expression gave
the caller's value:

```pergyra
func Shift(pair: Pair, by: Int) -> Pair {
    pair.left = pair.left + by;
    pair.right = pair.left;   // read the caller's `left`
    return pair;
}
```

A loop whose condition reads such a field never ended. The fixed DRV-2
program appends to its instruction rows this way, so the compiler it emits
produced invalid MIR.

## Chain

1. Expression admission: the leaf of any formal selects the formal's local
   when the routine has one.
2. `..._logical_record_assignment_readiness_owner.pgy`: the base of a field
   write is that local. The branch that accepted the formal is deleted.
3. `..._owned_collection_definition_owner.pgy` and
   `..._collection_ownership_member_restore_owner.pgy`: the local of a
   by-value formal is a legal member base like the one of an `inout` formal.
4. `direct_mir_array_storage_call_preservation_owner.pgy`: a formal the
   routine binds again is no read-only formal. Its reads now name the local,
   so the proof would otherwise miss what the routine does with it.
5. `owned_record_storage_sharing_owner.pgy`: the formal a member path names
   is found by the local's identity.
