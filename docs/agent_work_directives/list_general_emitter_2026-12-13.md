# List values on the general MIR emitter (2026-12-13)

Status: ACTIVE. Base revision `483566a27`. One agent, branch `list-ge`.
Outputs are implementation candidates; the integration gate below decides.

## Objective card

- Objective: the general MIR emitter (scalar program route, C and LLVM)
  admits routine-local `List<E>` values and emits `ListNew`, `ListPush`,
  `ListGet`, `ListSet`, `ListRemove`, `ListSize` and `for x in list` with
  output equal to the native compiler.
- Measured start (sweep int3, 2,746 programs): 48 programs mention `List`,
  native admits 39. Default C: 27 equal, 12 refused. General LLVM: 0 equal,
  39 refused; 27 of them stop first at
  `value type plan rejected: stage=definition-projection type=List<...>`.
- Priority: semantic identity (the MIR ABI type and the semantic collection
  call protocol), one runtime ABI owner per backend, fail-closed refusal for
  every List shape this slice does not emit, behavioural negative gate,
  then patch size.
- Fact owners: MIR `abi-type` rows give the value type;
  `SemanticExpressionGraphCollectionCallProtocolFromName` gives the
  operation, its arity and argument roles; `CollectionListRuntimeFact`
  (C names) and a new `CollectionListLlvmFact` (raw exports) give the ABI.
- Last consumers: the scalar program C and LLVM expression emitters, the
  scalar-CFG local emitters and the collection range lowering.
- Forbidden: a per-program route, reading the AST, falling back to the
  round trip once the scalar C route claims a program, a second List type
  table beside the runtime ABI owners.

## Ownership contract (this slice)

- List storage is not released at scope end, as on both native backends
  (neither runtime has a List release export). The compiler program does
  not use List, so this is outside the V1 ownership goal. Open item:
  release at the last owner once a runtime export exists.
- String elements follow the runtime: `ListPush` and `ListSet` store a copy,
  `ListSet` and `ListRemove` free the old element, `ListGet` lends the
  stored element. A fresh String operand of `ListPush`/`ListSet` is retired
  after the call by the owned-temporary owner, as for `MapSet`.
- Compiler `Clone` sites in MIR copy a lent element; nothing else does.

## Change set

1. `codegen/runtime_abi/list_llvm_runtime_owner.pgy` (new): element storage
   and raw export names for List<Int|String>, the element types the C
   inline runtime also names.
2. Scalar program: List expression kinds 171-176, signature projection from
   the collection protocol, node readiness, C and LLVM emission, foreign
   declarations, String operand retirement.
3. Scalar CFG: value type family, local storage on both backends, collection
   range lowering to `ListSize`/`ListGet`.
4. Refused with a named reason: List parameters, results, record fields,
   `Clone`, list literals, other element types.

## Gates

- Mini-sweep: every program that mentions `List`, C and LLVM, against
  native output; no previously equal program may move.
- Negative: a List shape outside the slice is refused by name, not
  miscompiled.
- Integration: `make ci-push-linux` all, full driver bootstrap gen2==gen3,
  full sweep, W1/W2 hashes, before push.

## Slice 2: List parameters and results

Measured after slice 1 (sweep `lst2`): the general LLVM route refuses 20 of
the 39 List programs native admits; five stop at a `value-result` List
parameter, one at a `value` List parameter and one at a List result.
Probes on `0bb3d060e`: an `inout` List parameter and a List result are
admitted natively and refused by name on general LLVM.

- Fact owner: one new collection-handle parameter policy (HashMap or an
  admitted List). List admits `value`, `readonly-ref` and `value-result`,
  not `owner-handle`: nothing releases List storage, so no carriage moves
  it. A List write through a parameter needs `value-result`.
- Renamed with the widening, old names deleted: the HashMap value-result
  target and the HashMap parameter copy-in/copy-out lifecycle become
  collection-handle owners that spell each row's own C and LLVM type.
- Consumers moved to the family: callable parameter policy and role
  projection (the role count is renamed), return type policy and the
  composable signature, expression identity readiness (List writes),
  value-result carriage and union, LLVM value-result address and type,
  C and LLVM readonly-ref arguments, direct-call and owned-local call
  carriage, C program type. The LLVM readonly-ref argument was missed in
  the survey: still HashMap only, it passed a pointer where the callee took
  a List by value and printed garbage, which the `readonly-ref` probe
  caught.
- HashMap only, unchanged: release mode, lifetime, local move, owner-handle
  move and owned frame/direct parameter type policy.
- Emitters: List node readiness accepts a Parameter receiver; LLVM reads it
  through `%pgy.param.N.local`, C through `pgy_param_N`.
- Gate: the slice 1 parameter neighbour becomes a positive (`inout`
  `List<String>` with set and push, a List result); an `inout`
  `List<Double>` parameter stays refused by name on the general route.
