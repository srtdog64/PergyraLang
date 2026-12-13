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

## Slice 3: Set values

Measured on sweep `lst2`: the general LLVM route refuses 15 of the 16 Set
programs native admits. Eight stop at a `Set<Int>` local
(`value type plan rejected ... type=Set<Int>`), one at `SetRemove` on a
`Set<String>`; the rest stop on other shapes first. The general route
already emits `Set<String>` (`SetNew`, `SetAdd`, `SetHas`, `SetSize`), the
type the compiler program itself uses.

- One Set family, element-typed: the `Set<String>` kinds become `SetNew`,
  `SetAdd`, `SetHas`, `SetSize` (ids kept) and gain `SetRemove`; node
  readiness, signatures, C and LLVM emission, local storage, type
  spelling and the runtime header read the element from the Set runtime
  facts. A Set is `Set<Int>` or `Set<String>`; nothing else is admitted.
- Fact owners: `CollectionSetRuntimeFact` (C names, `PgySet_int` comes from
  `pgy_runtime.h`) and a new `CollectionSetLlvmFact` (raw exports: the
  copying `_string_` family for String, the generic `elem_size` family for
  an `i32` Int element). The four LLVM raw names move out of the C owner.
- Parameters and results join the collection-handle family, as List did
  in slice 2: a Set formal is `value`, `readonly-ref` or `value-result`
  (no `owner-handle`; Set storage has no release), a write through a
  formal needs `value-result`, and a Set result is admitted. The
  receiver is a routine local or a formal's copy-in slot. The four
  `Set<String>` value-result owners (policy, target, C and LLVM
  lifecycle) and the `Set<String>` builtin signature, readiness and
  emitters are deleted; `Set<String>` is one row of the family.
- Ownership: Set storage release is unchanged (none on either native
  backend). Every Set String operation copies or only reads its key, so a
  fresh String key of `SetAdd`, `SetHas` or `SetRemove` is retired after
  the call by the owned-temporary owner, as for `ListPush` and `MapSet`.
- Also: the record Clone admission marker (kind 170) was only rejected
  by the kind bound while the last kind was below it; the List kinds
  moved the bound past it, so the expression validator now rejects the
  marker by name.
- Refused by name: Set literals, `SetValues`, iteration over a Set, other
  element types.
- Gate: the List gate becomes the collection value gate and gains Set
  positives (`Set<Int>` with add, has, remove and size; a `Set<String>`
  with fresh keys and remove; a by-value `Set<Int>` and an `inout`
  `Set<String>` parameter; a `Set<Int>` result) and a `Set<Double>` local
  and `inout` parameter refused by name. The `Set<String>` value
  parameter gate keeps its producer receipts and mutation negatives; its
  by-value carriage mutation becomes `owner-handle`, since `readonly-ref`
  is now an admitted carriage.

## Slice 4: Queue values

Measured on the slice 3 driver: of the 27 Set and Queue programs, the
general LLVM route refuses all eight Queue programs at their `Queue<Int>`
or `Queue<String>` local. Default C admits seven of them.

- One Queue family beside List and Set in the element-collection owner:
  `QueueNew`, `QueuePush`, `QueuePop`, `QueueSize` and `QueueEmpty`, for
  `Queue<Int>` and `Queue<String>`. A type is admitted only when
  `CollectionQueueRuntimeFact` (C) and a new `CollectionQueueLlvmFact`
  (raw exports, `PgyQueueRaw` storage `{ ptr, i64, i64, i64, i64 }`, an
  `i32` Int element) agree on it.
- Ownership: `QueuePop` of a `Queue<String>` hands the caller the stored
  copy (`pgy_queue_pop_string` nulls the slot). `SignatureForCall`, which
  sees the receiver's element, gives that call its own kind,
  `QueuePopString`, and the one fresh-String classification
  (`DirectMirScalarProgramFreshStringExpressionKind`) names it, so every
  lifetime, transfer and retirement consumer treats a popped String like
  a `Concat` result. An Int pop stays a scalar. `QueuePush` copies a
  String value, so a fresh value is retired after the call. Queue storage
  is not released, as on both native backends.
- Writes through a formal: the identity readiness owner read its own list
  of List and Set writes; it now reads the semantic mutation policy
  (`SemanticCollectionMutatorName`), which already names `QueuePush` and
  `QueuePop`. A Queue formal is `value`, `readonly-ref` or `value-result`,
  as List and Set.
- Refused by name: Queue literals (slice 5), other element types.
- Gate: the collection value gate gains a `Queue<Int>` that grows past its
  first 16 slots after four pops, a `Queue<String>` whose pops are bound,
  logged, re-pushed and concatenated, a by-value `Queue<Int>` and an
  `inout` `Queue<String>` formal whose popped value is returned, a
  `Queue<Int>` result, and a `Queue<Double>` local and `inout` formal
  refused by name. With leak detection on, the general C of the String
  programs leaks only the queues' own slot arrays, as native does, and no
  popped String.

## Slice 5: collection literals

Measured on the slice 4 driver: the general LLVM route refuses the four
List, Set and Queue literal programs of the 75-program list. `[a, b]` with
a `List<Int>` site reached the Array literal path and failed on the type
(`admitted-type`), `[]` failed `empty-array-literal-type`, and `{a, b}` or
`{}` failed `expression-kind` at the Set seed.

- Native C and LLVM admit a populated literal only at a declaration (`let`
  or `var` with a collection type); an empty `[]` or `{}` also at a
  reassignment, a call argument and a return. The general route reads the
  same expected type the empty Array literal reads: a direct-call
  parameter first, then the instruction's own type at the root.
- One plan per expression graph marks each spine's seed and inner nodes as
  emitting nothing, and the outermost node of a spine whose site fixes an
  admitted List, Set or Queue becomes one n-ary node
  (`ElementCollectionLiteral`, operands the elements in source order, type
  the collection). Unlike the Array literal path, no prefix literal is
  appended for an inner node, so each element has one user.
- Empty `[]` with a List or Queue site and `{}` with a Set site become the
  family's constructor.
- Emitters: C builds the literal in one statement expression (constructor,
  then one push or add per element); LLVM allocates the family's storage,
  calls the raw constructor and one insert per element, then loads it.
  Declarations come from the family owners' text, added once beside theirs.
- Ownership: each insert copies a String element, so a fresh element (a
  String-producing node or an owned String call result) is freed after its
  insert. Element n takes retirement bit 2^n; a possibly fresh String
  element past the 60th is refused by name (`collection-literal-element`),
  while constants and locals there take no bit. The literal is a borrowing
  node for owned locals it reads.
- Refused by name: literals whose site fixes no admitted collection
  (builtin arguments, other element types), and an Array `[]` in a record
  constructor argument (`empty_literal_typed_site`), whose expected type
  the record field would have to give.
- Gate: the collection value gate gains a `List<Int>` and `List<String>`
  literal with fresh and local elements and a `[]` reassignment; a
  `Set<Int>` with a duplicate and a `Set<String>` with two equal fresh
  keys, `{}` reassigned; `Queue<Int>` and `Queue<String>` literals popped;
  List and Queue literals returned through a local; 63 String elements with
  a fresh first one; and a fresh 62nd element refused by name. With leak
  detection on, the general C of the String programs leaks only the
  collections' own storage and the copies inside it, as native does.
