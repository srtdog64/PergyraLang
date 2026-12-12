# MIR owned-value lifetime: S1/S2 execution boundary

Status: investigation and implementation plan; current results belong to
[blocker](../truth/state/blocker.md) and [gates](../truth/state/gates.md).
Base: `6ff288d70013898a21e867e663f97eaf07e642f8`. Integration: GPT root.
This continues the [memory plan](selfhost_compile_memory_plan_2026-11-17.md),
not another implementation track. One edit lane, no delegated edits.

### 2026-12-12 ownership handoff at the fixed MIR expression check

Base `a2253cd94c8aeb5814077eae71682b48ef77940b` plus the main chat's
Intent patch. The [ownership lane](../truth/lanes/collection_field_cleanup.md)
works from the same [fixed input](../truth/decisions/2026-12-12_fixed_drv2_intent_clause_mir.md).
Priority is exact storage identity, single release or transfer on each exit,
then shared backend behavior. The output is an implementation candidate.

1. Join every failing expression to its instruction and typed root. Cover
   local, value-result and by-value roots and nested fields. The graph
   already carries an exact member path for these statements. Use the
   expression and routine identity checks to reject an unnamed, foreign,
   readonly or mistyped destination. Never infer a write from a printed
   expression or grant ownership from a missing local receipt.
2. Check storage transfer against the owned-local lifetime and result plans.
   Preserve the containing record's release recipe through inout writeback.
   A copied String goes with its descriptor, including a mixed borrowed
   prefix. Reject an unproved return, live competing holder or missing
   cleanup. Keep MapSet keys alive through the runtime copy.
3. Consume the same decision at the C lvalue and LLVM address projections.
   Delete the direct-local-only rule for proved member writes. Never write
   a temporary copy of the member header. The final consumers are the
   record's exit cleanup, caller after transfer and backing payload drop.
4. Run the installed-driver positive and negative cases on both targets
   (growth, replacement, borrowed prefix, nested path, early exit, wrong
   root and alias), check native output and ASan/LSan, then replay the
   unchanged MIR under 14 GiB and 1,800 s per target. Preserve the existing
   component and ownership gates. Main owns the bootstrap and shared gate.
   A later refusal is a new measurement, never a zero-refusal result.

The same input then reached the owner-handle move coverage check (code 19).
Preserve the existing unique definition, eager argument, dominance and
all-exit checks. The successor walk for a consuming call must stop only
at a new independent birth, after checking every earlier use in the block.
Keep constructor capture and return transfers on their existing proof.
Both replacement and exit cleanup consume the sealed move fact. Reject
repeated consumption without a fresh birth, a read before the new birth,
or a path missing its transfer. Check both targets with a loop that
consumes on alternative arms, the stale-coverage test and the fixed replay.

For field writes, derive operand retirement from unique uses and the
existing owned result summary. The call result lives until the runtime
copies it. A borrowed argument or shared expression grants no release.
Check direct calls producing Strings and a borrowed prefix under leak
detection. A returned local record needs a complete, matching exit recipe
and an actual retiring caller before its storage can grow.

The complete move census has 30 affected locals in ten routines. After
the fresh-definition check, three still reach an unconsumed early return
in routine 1595. Require disjoint terminal paths and a proven element
class before scheduling local cleanup. A join with a consumed path,
an unclassified writer or an escaping loan must still refuse. Preserve
the check on constructor and return transfers. In the source producer
share the retirement visibility decision between ordered argument use
and storage admission. Opposite arms can consume once when the control
flow cannot repeat. Reject duplicate consumption and reads after the
join. Replay the sealed-flow mutations against the current plan schema.

The replay also exposed a diagnostic scanning earlier terminals by a
different exit rule. Keep the extension admission owner as the only
judge of divergence, unreachable arms and return types. Pass its failed
block and exhaustive-match verdict to the diagnostic. A preceding
non-returning call must not mask the actual bad return. Compare the
reported block with the owner on the unchanged input.

The six writers of the first split local preserve owned elements. Its
reader forwards a Slice to another reader. Follow only a single immediate
call operand through its typed Slice formal, checking confinement in the
same formal worklist and classifying indexed String loans there. A stored,
returned, duplicated or mutating view cannot justify cleanup. Exercise a
forwarded read, a retained element and a mixed live/consumed join.

An exit-specific state alone cannot authorize an owner call. Seal the
exact operation and element state at the CFG transfer. Keep constructor
capture distinct from owner calls in the same transition row. Check
routine, binding and operation against the move proof at coverage and
final plan admission. Require a single matching call before either
emitter can use a split exit. Reject missing, wrong and double handoffs
even after the enclosing digest is recomputed. Recheck the replacement
mode probe and the constructor, loan and exit controls on both targets.

The next full terminal census reaches six ordinary calls on a contained
subject. Preserve the ordered World and Zone field identities and the
subject receiver signature. The shared identity-cell call owner must
prove a synchronous read from typed argument and body graphs before
the caller and lifetime checks can accept this borrow. Allow scalar
field reads with existing String snapshots. Reject a store, compound
write, escaped receiver, second identity argument or wrong declaration.
Keep the existing Intent step as the only owner of mutable slot calls.
The last projections are the shared cell address and frame cleanup on C
and LLVM. Compare a read against native, require write and forwarding
refusals with unchanged output, check the existing Intent and identity
gates, then repeat the fixed replay. No new authority or synchronization
may be inferred from a type name, action name or path spelling.

The first successful contained read exposed an eight-byte Concat result
left after Log on both backends. Carry the existing all-exit fresh result
summary from the owned-local plan through C and LLVM log and discard.
Use it only for a String direct-call root. Keep a borrowed result live
for its caller. Test a forwarded allocation, returned field snapshot,
discard and a borrowed literal/parameter under the same leak controls.

The complete operation check now reaches the following groups.

- Fifty owned String arguments come from ToString or Concat. Admit only
  uniquely consumed results with the existing allocation proof. No
  release by the caller after transfer. Keep literal and shared inputs
  refused. Test a consuming callee and both projections under leak checks.
- Five reads and five inout calls need an already owned Int array or
  record parameter. Two ArraySet targets are fields of an owned record.
  Use the formal's typed frame slot, updating all LLVM reads, address
  projections and header writes. Preserve C's addressable parameter and
  the single current storage identity. Never grant read-only formals
  write access. Check owned reborrows, growth, indexed writes and return.
- One owner-handle map argument reaches a nonterminal definition. Identify
  the last use, callee disposition and all release paths before changing
  the terminal rule. A missing disposition must refuse.
- Two Intent operations pass a projection-only Zone. Consult the main
  lane's placement and layout contract. Neither absent cells nor an
  unverified participant may be treated as empty storage. Retain the
  fixed replay and use its unchanged graph across both backends.

The operation replay exposed a second argument in the same expression
at 19288. An owned map also needs the existing parameter slot across
inout calls. Read its updated descriptor in the returned record. For
the other map at 28664, only the routine's fresh MapNew local can keep
its physical exit cleanup across a logical move into a synchronous
observer. Require a unique non-repeating birth, a unique operand in
the definition, no competing holder or later use on any successor,
and only scalar map reads of the formal. The C and LLVM local slots
start empty and both runtime drops accept that state on earlier exits.
Keep terminal transfer distinct. Reject forwarding, mutation, repeated
birth, or a read after the move. Check early exits before and after
birth and the consuming path under leak detection.

The owned-record rebind control returned the right values but lost the
release of a grown Int array. Reuse the exact returned formal and the
existing seed and full recipe checks for the same local. A different
target or an unclassified result must not receive that retirement.

The fixed operation scan next reached two Intent calls. Main owns those
participants. Independently replay the remaining ownership predicates on
the same input in a process that cannot emit. Keep diagnostic observations
separate from admission. The cell loan closure marks unrelated payloads
in routines that also borrow a String. Share the exact variant and local
range from expression identity admission with the loan propagation owner.
Propagate through the matched operand only, including all non-plain fields
and loop joins. Keep a foreign binding, a captured loan and a borrowed
outcome returned from the frame refused. Run independent and borrowed
payload controls, subject Clone and record return retirement on C and
LLVM. Keep the existing return-retirement diagnostic on the shared guard.
Unproved String results, explicit array releases and Intent publication
remain independent prerequisites for a successful production replay.

The release census reaches typed array joins after indexed updates.
Preserve one storage identity first, then the single birth, release and
use checks, then patch size. The existing phi admission owner proves the
same local and type on every incoming edge. Plan storage carries no
expression for this join and both backends read the same slot. Align
the array release definition count with owned local lifetime. Never
infer a new lifetime from a join or reset the after-drop traversal there.
Only an admitted value phi is exempt from the birth count. A second real
definition, wrong local, missing predecessor or later use must refuse.
Exercise a loop-carried array through release on C and LLVM, mutated
collection phis and the fixed replay. Keep disjoint returned fields
under the existing escape guard until their exit ownership is proved.

The current ownership implementation introduces a record member whose
name also occurs as an iteration variable. Full driver source admission
and both general consumers must preserve the same identifier role.
Prioritize exact local identity, then a single selector test, then the
existing C and LLVM projections. Share the HIR topology check for the
right leaf of a member access between MIR use production, wire scope
admission and the record marker. A selector contributes no SSA use and
must carry no LocalRef. Keep uses on both expression lanes and all
domination checks for value leaves. Never rename a source field to avoid
the collision or discard a missing reference. Check the colliding
program, a forged selector reference and an unbound iteration use,
the iteration gate, both source roots and both general routes.

The in-scope collision also reaches the registered LocalRef producer
`SelfMirInstructionLocalRefRowsAttachLane`. Use that same HIR rule before
binding a zero-version name on either lane. Check an iteration operand
and a same-spelled member in one expression. Reject a forged reference
on that member even when it points to the live iteration. Keep the old
fixed MIR byte for byte as the comparison input. Independently compare
the candidate producer's output, attributing any removed rows to their
member selectors. Only a later decision can replace the fixed input.

At published `d21aa036d`, a scratch [fixed-input census](../audits/selfhost_full_mir_independent_refusal_census_2026-11-18.md)
reached all 9,623 route instances and found 109 distinct first refusals,
including 35 collection-transition failures. It did not emit a program or
expose later failures masked by an earlier refusal. The next diagnostic
isolates the 28 owned-flow failures before choosing a production change.
Seven representative guard-5 cases independently fail the same owned-flow
terminal check: a row marked `retired` is still live at an exit. For the
reached value-result parameter field-carrier path, the MIR member-rebind owner
is the fact owner and `DirectMirOwnedCollectionBlockOutput` is the last
consumer. The current restore query resolves a record source only as a local
declaration; the source row in `SemanticAstCollectionExclusiveAddDep` is the
`inout into` parameter. Reuse the already typed value-result parameter
identity query, require exactly one declaration/parameter match, and retain
the exact field and value-local checks. Do not accept by source spelling or
by the row's `retired` label alone. A positive restored inout field and a
forged source/field negative on C and LLVM are the focused falsifiers. The
existing nested-return gate also reaches a local that is explicitly deep
dropped and then restored as an empty descriptor. The full fixed MIR reaches
a release function that drops three fields before restoring any. In the same
block, the last use or definition of that local before the restore must be a
verified deep drop; any intervening local use or definition blocks this case.
A generic already-retired exception could restore storage that a callee now
owns. Rerun both focused paths, the fixed MIR and published CI. This repair
does not by itself establish all 28 guard-5 cases or S1/S2.
## Active return and call transfer (2026-11-28)

Base `e6097ba08096d3ab1f38ea499b373c9149b8fde2`. The fixed MIR has 42
`call-result` rows. The two with `retired` element class each join one call
definition and one bare `Array<String>` return in
`SemanticAstSignatureTypeTextShape`. The v11 first refusal was ordinal 1438.
The small branch return fixture reproduces the transition refusal on the
later installed driver on C and LLVM. Slot work is deferred by the user.
See the [return transfer run](../truth/evidence/2026-11-28_direct_mir_owned_result_return.md)
for installed-driver results and the newly reached callable boundary.

- The semantic result plan already mints a `call-result` origin and callee
  syntax ID in the collection row. `SelfMirCollectionOwnershipFactRows`
  publishes it. The common reader validates each claimed callee through
  `MirCollectionOwnedResultSourceReady`, including its grounded returns.
  A routine that only forwards call results omitted declaration LocalRefs.
  The reader cannot join its returned SSA use to the proof row, and the
  caller's routine index fails. Use the existing shared wire-requirement
  policy for retired call results so both the writer and reader preserve
  the identity. The two retired call results in the fixed MIR already
  have these refs. A class or return type alone grants no ownership.
- An owned String push into a live call result was missing its receipt.
  Issue it at the existing semantic call-completion transition and project
  it onto that instruction even when a later return retires the binding.
  The transition consumer still requires the receipt on the exact receiver.
- At the typed definition, `DirectMirOwnedCollectionDefinitionReady` still
  joins the exact local and direct-call instance to that callee. For a
  retired call-result claiming a bare return, reuse the existing return
  transfer proof to recover the exact consuming block. Require the allocation
  live at that exit and apply the transfer in the CFG flow before checking
  terminal states. No birth, an earlier move/drop or an uncovered exit fails.
  The checked transition reaches both Array cleanup emitters. The callee
  releases nothing at that exit and the caller can retire its own result.
- Falsifiers: extend the installed-driver bare-return gate to a call result
  grown and returned from one branch and a separate return from the other.
  Compare C/LLVM output under ASan/LSan and refuse missing or inconsistent
  result evidence, a wrong callable identity or a missing push receipt
  without producing an artifact. Preserve the existing empty-literal, record
  transfer, hand-off and member cleanup gates. Retry the fixed semantic input
  and the full bootstrap on the candidate.

## Returned String array storage (fixed input 6150)

- **Objective.** Preserve one owner for the descriptor and its copied
  payloads through a member move, append, and return. Keep inherited
  element ownership unchanged. Prioritize the verified move, exact payload
  retirement, and C/LLVM parity in that order.
- **Owner and consumers.** The typed collection transition joins the live
  moved member to the intrinsic that copies its String operand. The copy
  belongs to the current backing and must travel with its descriptor. At
  the last cleanup, the existing storage or deep recipe still governs
  inherited elements. C and LLVM use the same runtime payload retirement.
- **Return boundary.** Resolve each returned storage field through typed
  member selections, local definitions and the actual callee's return.
  Match a helper's formal to the admitted call argument before handing
  off the field. An exit returning empty storage instead needs the
  caller's exclusive entry recipe and a CFG witness that this exit has
  neither moved nor replaced that entry generation. Retire it on that
  exit after evaluating the return. Reject a missing origin or recipe
  before either artifact emitter runs.
- **Forbidden fallback.** An unclassified field grants no right to free
  inherited strings. Appending a copy cannot promote the whole field to
  owned. A raw ownership flag or an unproved receiver grants no append.
- **Gates.** Exercise both the early return and the rebuilt result with
  borrowed and copied strings, growth, and exactly one eventual release.
  Require C/LLVM execution and sanitizer checks, plus refusal of an
  unproved member or a second release. Then replay the unchanged fixed
  artifact on both targets under the existing limits.

See the [executed return controls and fixed-input replay](../truth/evidence/2026-12-04_drv2_mixed_string_return.md).
The [builder and empty-exit controls](../truth/evidence/2026-12-04_string_array_field_return_and_empty_exit.md)
record the scoped result, named-holder refusal and current fixed-input replay.

### Focused verification before the next replay

- For 6150, retain the exact source binding and field through a named
  constructor result, a returned field and the caller's rebind. Test a
  replaced or retained holder as a falsifier before granting retirement.
  A repeated `value = Update(value)` keeps the entry recipe only when one
  initial definition and every later assignment preserve that recipe. The
  emitters skip the previous-value release only at those proved assignments.
- For 6617, admit the member expression through the existing typed array
  literal spine and MIR use owner. Both emitters consume the ordered Bool
  operands under the registered Bool array ABI. Preserve refusal of an
  invalid element, spine, use or ABI row.
- Run the unchanged full input when both focused boundaries pass. If a
  backend passes 6617 and reaches the existing deadline, measure phase
  timings and repair only the one or two repeated operations that block it.

The [focused checks and fixed-input replay](../truth/evidence/2026-12-04_drv2_named_return_and_bool_literal.md)
record both admission results and the next ownership refusal.

### Exit retirement through the installed MIR route

- **Objective and order.** One local generation has one release or transfer
  on each exit. Preserve binding and block identity, then establish C and
  LLVM parity and the existing refusal boundaries.
- **Owner and last consumers.** Derive terminal release rows from the typed
  GraphPlan and its collection facts when `DirectMirOwnedLocalLifetimeFromPlan`
  issues lifetime evidence. `DirectMirOwnedLocalExitCleanup` renders the
  selected block's recipes for C and LLVM. A constructor in one return must
  consume only the generation on that edge. Early exits retain the recipe
  for any unreturned local, and a replaced formal field needs its own
  admitted input origin and release recipe.
- **Migration.** Replace the C and LLVM Array<String> cleanup traversal with
  the shared exit schedule. For plain scalar arrays, reuse the unique empty
  birth that survives admitted phis and require an exclusive constructor
  transfer. Keep assignment-time replacement under its existing owner.
  Preserve the record's element recipe at a transfer.
- **Forbidden fallback.** A routine-wide hand-off claim does not suppress
  cleanup on other exits. An unproved alias, missing exit state, or unknown
  source field grants no release. Backend selection cannot reconstruct the
  transfer from the spelling or the return type.
- **Falsifiers.** Run String, Int and Bool arrays through a populated return
  and an earlier exit after growth. A returned operand with its handoff
  withheld must stop C and LLVM emission. Run a returned aggregate that
  retains one field and replaces a sibling with empty storage. Require
  identical output and sanitizer results on C and LLVM. Then replay the
  unchanged DRV-2 input once.

The [installed exit retirement receipt](../truth/evidence/2026-12-04_drv2_local_array_exit_retirement.md)
records the scoped closure and the remaining returned-formal proof control.

## Next DRV-2 dependency: borrowed record arrays

The callable-envelope diagnostic visited all 8,528 instances in the freshly
produced full MIR. Its only refusal is the readonly record-array formal in
the return transfer run. The diagnostic stops before graph admission.
The [readonly-carriage run](../truth/evidence/2026-11-28_record_array_readonly_carriage.md)
records the focused execution results and the remaining lifetime boundary.

- Use the admitted nominal array declaration and signature carriage as the
  fact owners. The record array has a compiler-owned layout and no public
  physical layout ID. It satisfies the shared readonly array role beside the
  existing Int/Bool/String array roles. No role-method name exceptions.
- Carry the same admitted type through the call-carriage checker and the
  C and LLVM parameter projections. Borrow an addressable descriptor and
  read the already projected nominal layout. Reborrowing a readonly formal
  forwards its pointer. A by-value formal uses an entry-frame descriptor
  slot when forwarded by address. Writes and copy-out still require the
  existing mutable carriage. The last consumers are the routine signature,
  call argument and parameter load on both backends.
- Extend the record-array gate with executed local, forwarded and by-value
  descriptor borrows on C and LLVM. Refuse a bad layout or mutable use with
  no output. Keep existing scalar-array and by-value record-array gates.
  Retry the full input without using the MIR-to-AST route as a fallback.
- The [fixed-input refusal scan](../truth/evidence/2026-11-28_drv2_fixed_mir_refusal_scan.md)
  records the diagnostic candidates and the isolation limit. Verify the
  next reached owner with ordinary admission on the current publication.

## Array field copy selected by a later mutation

See the [installed-driver run](../truth/evidence/2026-11-28_collection_clone_definition_ownership.md).

At the next collection check, the semantic copy selector lands a Clone on
the initializer of `wrapper_target_names`. The ownership verdict still
publishes a `member-move` from the old field. The typed definition consumer
sees an array Clone and refuses the conflicting birth. A nested field copy
followed by `ArraySet` and a readonly observation of the original record
reproduces it. The native oracle prints `original` and then `changed`.

- Finish the structural copy selection before the value-definition and
  element-lifetime scan. Keep the existing copy-site and later-observation
  checks as the selector. The ordered mutation proof still reads its actual
  definition and call effects. Do not issue a second copy from the emitter.
- Activate the selected member initializer as fresh owned storage at its
  existing definition identity. A Clone reads its source field without
  retiring it. Its element ownership and source identity travel through the
  same ownership verdict as explicit Clone. Actual member moves retain their
  path and retirement checks. An earlier unresolved move still blocks a copy
  from that same field.
- Reuse the owned String store receipt on the copied receiver. Select a
  String copy for a borrowed store value at that exact expression. Read the
  existing element-loan facts before any replacement may free an old value.
  C and LLVM must consume the same checked operation and retire the copied
  storage through their normal cleanup path.
- The original and copy must diverge after a set on both targets. Remove
  the initializer Clone, change its receiver identity, or omit the owned-set
  receipt and require refusal without emission. Keep member restoration and
  element-loan checks. Re-run source admission, bootstrap, and the unchanged
  full-input bounds before advancing the rung.

## Current CFG and collection boundary (2026-11-30)

See the [fixed-input run](../truth/evidence/2026-11-30_general_mir_record_array_phi.md)
for the record-array phi consumers and the next collection ownership refusal.
The [replacement run](../truth/evidence/2026-11-30_record_array_replacement_cleanup.md)
and [generation replay run](../truth/evidence/2026-11-30_array_string_generation_replay.md)
record the subsequent validation and the field-publication boundary.

The record-array replacement and exit cleanup uses the existing owned-local
lifetime fact. A phi forwards the binding; every actual write must have a
typed fresh literal buffer with the same storage-only release recipe. Use
the admitted operation and local identities. Require non-retaining uses
across every reachable generation before issuing that recipe. The C and
LLVM assignment and exit consumers already evaluate the new value before
releasing the old descriptor and use the same recipe. Missing ownership
proof grants no release, including for parameters, borrowed assignments and
retaining carriers. The falsifiers are repeated allocating branches and
backedges, a borrowed incoming value, and a bad phi predecessor. Compare
native output and both instrumented backends before retrying the fixed MIR.

The first Array<String> refusal uses the receipt CFG for an empty local.
Join the exact local to its typed literal definition using the existing
definition query. The flow starts before that definition and applies the
empty state only at it. A return that never reaches the definition owes
no retirement. A join keeps the possibility of an uncreated binding, and
an operation or terminator that reads it requires a birth on every path.
Keep the strict join inside the routine. A missing birth, conflicting
receipt or drop after an earlier drop must refuse. For a fresh local with
no predecessor to retire, distinct exits can carry distinct states in the
existing transition fact. Both emitters use the reached exit to release only
its remaining storage. Keep the existing sharing guards. The focused gate
executes the same-result exits with leak checking and refuses an all-exit
retirement claim while one exit still owns storage. A missing drop receipt
or unproved field publication also refuses. A declaration on a backedge
records its actual incoming generation. A live predecessor requires the
matching replacement mode before the plan is published. The CFG replay
passes that predecessor to the replacement issuer with its terminal result.

The verified graph stays with the sealing owner through the digest and
partition negative checks. Check the alternate digest at the same
identity boundary used by readiness. The partition check borrows the
original rows and supplies its own changed range. Retain the wrong-digest
and wrong-partition refusals without a plan copy or a transferred binding.
The digest verifier borrows the plan. Three existing parameters switch
to `ref` for the negative checks, including the partition's former
`own` parameter.
The sealing owner returns the still-live graph. Revisit the modes when
inferred read-only calls preserve that graph through the native oracle
and installed driver. The oracle must emit the whole driver before the
fixed-point join.

The next field publication crosses an existing `inout` boundary. The
admitted member rebind owns the typed destination root and nested path.
The collection lifetime producer must join that path to the live source
generation and carry the outgoing field ownership through copy-out.
Under the [2026-11-29 rule](../truth/decisions/2026-11-29_stores_into_handed_storage_are_copied.md)
the incoming field is lent to the callee. Its prior retirement requires
the caller's release recipe and a proved replacement across the call.
The C and LLVM copy-out consumers must keep the caller's field on exits
that never published and consume the prior generation on replacement.
The callee retires an unpublished candidate and transfers a published
one. The ordinary result cannot identify the publication path: the
readiness check in `SemanticAstAnalysisResolveCallReturnTypes` can return
`false` after a store. The production call from
`SemanticAstBodyPostOwnershipPreVerdictFromFacts` reborrows the analysis
received by the type-bundle assembly. Follow those calls to the admitted
actual in DRV-2 and source-to-C. Retirement belongs at the first caller
with an owned release recipe for the displaced field.
The same-field restore proof applies when the
original storage returns to its field. Falsifiers include a wrong
destination, an escaping source loan, an exit before the store with the
same result as an exit after it, and old fields whose element ownership
differs between caller paths.

## Objective card

### Nested Array mutation and inout field replacement

- **Discarded pop at 2573.** Admit the same length-only operation for
  `Array<Int>` and `Array<Bool>` through the typed mutation target owner.
  Preserve the operation's identity, the LocalRef and latest receiver
  use, and the formal's value-result ABI. C updates the target length.
  LLVM takes the target's concrete type from the existing type projection.
  Keep String retirement and record element admission on their existing
  contracts. Verify empty and populated arrays, same-type inout formals,
  missing or mismatched receiver evidence, and the unchanged C/LLVM
  DRV-2 input before resuming the whole-program retirement check.

- **Loop-local constructor handoff at 2694.** Join the admitted handoff
  to its exact constructor field and consume the current backing at that
  operation in the collection CFG. Carry the element recipe at transfer
  into the existing record lifetime owner. The record must settle those
  fields even when it also borrows input fields. A terminal handoff label
  alone confers no authority to overwrite a live backing. Check zero and
  repeated iterations, an exit that skips transfer, and an exact source
  that is still used after transfer. Use the same release proof for C and
  LLVM and require both to run under ASan and LSan before the fixed replay.
  The fixed-input inventory has four loop-local empty births taking this
  path, in routines 2694 and 2723. Match the semantic handoff to the typed
  constructor operand and carry the consuming operation and element state
  through the existing collection transition fact. Rebirth must see no
  remaining source generation. Both canonical routines can return before
  constructing the record when the local-binding range fails. That exit
  still owns the current source generation. The existing block-specific
  exit fact gives its cleanup recipe. The record recipe covers what the
  constructor took, and the backend must consume both facts.

- **Explicit owned String push at 3816.** The typed `ArrayPushOwnedString`
  statement already identifies its effect, and the owned collection CFG
  checks the receiver's current generation. Carry that decision through the
  existing instruction effect rows to both general emitters. Require the
  semantic receipt where an ordinary `ArrayPush` acquires an inferred owned
  effect. Check the own-String singleton, its explicit pushes, and deep drop
  in C and LLVM with the original fixed input and the replacement gate.

- **Returned clone storage.** The typed `Clone(Array<String>)` node owns an
  independent buffer and its copied elements. Join the fixed-input ledger's
  constructor field to its typed producer, then prove the capture is the
  source's last use and consumes a live generation on the CFG. The existing
  result recipe must carry that field's ownership through the record to the
  caller's C and LLVM release projections. A String field initialized with
  static text can borrow its array sibling while that recipe remains valid.
  A mismatching field, live source after capture or missing result recipe
  must refuse admission. Verify the good transfer with actual allocations
  and frees before replaying the fixed input.

- **Owned String writeback through `inout`.** The same CFG transition owner
  must preserve an empty state through a bounds-guarded set and carry the
  callee's proved owned append to the exact caller local. Operation, return
  and condition expression graphs carry the effect, including short-circuit
  calls and a normal return reporting failure. Join the typed formal identity
  to the admitted operation receipts. Both emitters must use the resulting
  element state for the existing replacement and exit release. The reduced
  loop checks repeated births and early exits with an allocation observer,
  and absent evidence must refuse deep retirement.
  Verify a callee's element effect from the admitted operations for its
  exact value-result formal and their existing receipts. Use the routine's
  typed graph interval to plan these call effects once per affected local
  before the fixed point. A body with another mutation or a descriptor use
  that can escape cannot provide the append proof. A local that adopts the
  proof cannot combine it with a call whose writeback is unproved. Keep
  calls to bodies outside the admitted prefix out of the proof. Keep the
  return and loop-reentry cleanup on the existing transition fact.
  The fixed parser input reads `inout` elements inside the append body and
  forwards the descriptor to an earlier observer. Permit those uses only
  when every resolved reader leaves the descriptor and its element loans
  confined. Reuse the replacement check's element-loan rule. An element
  returned by a reader falsifies the new proof even though the reader left
  the descriptor itself unchanged.
  A recursive copy-out call adds an obligation for its exact formal in the
  same admitted body set. Visit each required formal once and accept its
  effect only when every reached use preserves the element class. The
  caller's by-value readers must also confine its elements. For TextBuilder
  append, use the admitted runtime ABI that copies the String bytes. A
  recursive writer and a copied text read must execute in the same C/LLVM
  cleanup control.
  The import stack also sets or pops owned elements. These operations
  require the same homogeneous input class and preserve it. A set checks
  bounds and a pop on an empty descriptor leaves it alone. Carry a call's
  required input class to its CFG use even if the body adds no element.
  The active obligation is retirement when a loop re-enters the same
  declaration. Use the typed birth operation and its CFG cycle to select
  the new writeback proof. A single-birth array has no predecessor generation
  to retire. The fixed MIR does not carry a formal element-retention summary
  for the single-birth `resolved_leaf_types` readers at 2817; this slice
  leaves their existing admission and cleanup contract in place.

- **Objective.** Compile the fixed DRV-2 through the existing C and LLVM
  graph plan while preserving the owner of each backing. Integrate the
  two reached places on the same validation boundary. Preserve the raw
  admitted MIR input, the memory and time limits, and the public syntax.
- **Priority.** Binding identity and alias/lifetime safety, a single owned
  target decision, C and LLVM execution, then native oracle, bootstrap
  fixed point, installed driver and publishable CI.
- **Mutation at 1697.** The typed receiver graph and LocalRef already own
  the root and ordered field path. The existing array mutation plan carries
  that path. Resolve the Array of record element layout at the terminal
  member and pass the same destination plan through both emitters. The C
  lvalue and LLVM address must use the existing array-element operation and
  the same root storage used by the ordinary inout copy-out. Retire the
  root-only target of the record mutation renderer. At 1697 and 1704
  the fixed input pushes and discards records with scalar fields. Reuse
  the storage-free element proof so these member mutations need no
  element transfer or destruction. At 6014 the dominance query pushes a
  proof containing an `Array<Int>` field. That element also needs a
  transfer and a release recipe for its contents. Test growth, set and
  pop beside an independent array, with local and inout roots. A
  mismatched formal emits nothing. Both emitters must count nominal Array
  fields as uses of the existing typed layout alongside parameter, result,
  local and expression uses. In C, a descriptor can hold a pointer to
  the forward-declared element, so declare it before enclosing records
  and emit the operations after element definitions. Exercise index then
  value evaluation in a record ArraySet on both targets.
- **Owned element append at 6014.** Follow the typed ArrayPush destination
  through the value-result call sites to one owner per actual. Prove the
  owning binding starts with an empty field, that the frame only reads or
  appends through the proved path, and that borrowed element reads stay
  within that frame. Consume the independent element backings at the
  append, after their last other use. The existing owned-local recipe table
  must carry the element recipe to the owner's exit cleanup on both targets.
  Keep replacement, pop, retained aliases and incomplete capture refused.
  Test repeated appends through a forwarding call, a cache hit that only
  reads, and attempted reuse of an element's source backing. Replay the
  unchanged fixed input before counting this statement as passed.
- **Field replacement at 1648.** Follow the single callee assignment and
  continuing return edges into the existing value-result copy-out, through
  each forwarding formal, to the exact actual with a release recipe. The
  incoming column initially carries literal empty values and resolved
  role-operator return types from the signature table. The published column
  carries independent Strings. The owning caller needs the recipe for the
  actual incoming backing without assuming one recipe for both states. The
  collection/lifetime plan must join the fresh source generation and target
  path and prove the caller's rights over the displaced generation.
  User direction on 2026-12-03 is to retire the displaced field at the store.
  Use the existing owned-lifetime analysis and typed member target. Join the
  exact materialized formal and ordered member path through every forwarding
  call to a distinct actual with an admitted release recipe. Prove that the
  candidate is independent and unused after transfer. The matching-recipe
  case is a control. At the fixed 1648 input, preserving and publishing exits
  leave different recipes. The [approved private inout state](../truth/decisions/2026-12-03_private_inout_field_retirement_state.md)
  carries the current recipe to the actual owner's cleanup. Unproved recipes
  and surviving aliases cannot confer release authority.
  A call can forward the exact receiver inside a larger expression when
  that receiver has one operand use and the call result cannot carry its
  storage. Verify the skipped, preserving and publishing paths through a
  short-circuit guard on both backends using the existing state argument.
  Emit the RHS first, retire the old field, then install the new descriptor
  and clear its moved local. The existing exit cleanup handles the paths
  before a store. Ordinary inout copy-out publishes the new field. Both
  emitters consume the same operation-indexed proof. Exercise two equal
  false results across a forwarding call, a repeated call, a mismatched or
  escaped actual, and a differing release recipe. Compare actual output and
  retirement under the installed C and LLVM targets.
  The [mixed-recipe run](../truth/evidence/2026-12-03_inout_field_retirement.md)
  records the installed backend coverage and its runtime check.
- **Next array release at 2450.** Carry the registered, exact compiler caller
  through typed call admission. An Array of plain scalar elements can use
  the existing backing-only operation and its storage lifetime verification.
  Module and routine names select the private binding but confer no ownership
  of its argument. Retain the verified use-after-retirement and caller
  requirements on C and LLVM. Audit the other registry rows and keep their
  distinct aggregate and String obligations explicit. Perform the same
  fixed-input replay after the intervening collection Clone consumers are
  connected. The [registered scalar release run](../truth/evidence/2026-12-03_registered_scalar_array_retirement.md)
  covers the owned Bool and Int leaves and records the next fixed-input refusal.
- **Aggregate backing retirement at 4954.** Follow the exact registered
  source caller and the owned formal through the typed initializer, ordered
  record field path and local binding to the storage release. The registry
  admits the private callable identity. The collection lifetime owner must
  also prove that the backing belongs to that field and can be consumed once.
  Use the existing typed member path and storage lifetime owners at those
  boundaries. The same chain covers the AST arena and body-type bundle.
  Primitive element arrays retire their backing. String element arrays also
  retire just the backing when their payloads remain with the later consumer.
  Verify caller actuals, uses of aliases and surviving return fields before
  enabling either emitter's existing storage release. The exact caller
  registry does not supply these facts. The fixed MIR has String member-move
  rows at these routines and lacks the equivalent plain-array rows and the
  caller-side aggregate handoff rows. Establish the missing evidence before
  admitting the storage operation. Preserve the public release path's current
  element and lifetime requirements. Test exact caller and path, surviving
  payloads, repeated retirement, wrong path and live alternate descriptor on
  C and LLVM. Recheck the fixed input when both emitters consume that proof.
- **Owned formal entry at 4974.** Keep the admitted routine parameter and its
  LocalRef as the identity of `build.0` while the phi selects between entry and
  a rebind. The fixed input has one such owner-handle phi. Admit its existing
  direct ABI in the local binding plan, then use the binding in value typing
  and local coverage. Delete the second name-to-parameter type lookup. Both
  emitters already initialize the admitted parameter local. Check compact and
  explicit LocalRefs, zero and repeated loop iterations, and a wrong parameter
  ordinal. The entry can also carry backing storage. A whole-local assignment
  needs both a preserving store and an exact return alias, or a lifetime plan
  that retires the displaced value and transfers the new one. Check the
  allocation in a replacement loop and the same buffer returned through a
  forwarding loop. Reject either when the required proof is absent. Use the
  existing backing and return provenance owners. Replay the full fixed input
  under the existing limits.
- **Enum payload record demand at 5942.** The admitted enum variant table owns
  payload type order. Seed the logical record projection from those types as
  well as explicit routine and instruction types. Both constructor admission
  and scoped match binding then reach the same declaration identity used by
  C and LLVM payload layout. Require direct nested construction and matching
  of an immutable payload with no independent record-typed local. Keep the
  existing wrong payload binding and field reference refusals.
- **Forbidden paths.** No root-only address for a member, fallback handler,
  output-Boolean inference, pointer-equality inference, new syntax, copying a
  descriptor to manufacture authority, or release by a borrower. Limit private
  retirement state to the proved field and its value-result call path.
- **Next admitted input gap after the member operations.** The fixed
  program contains eight indexed assignments to value-result
  `Array<Bool>` formals. The first is `blocked[row] = true` in
  `SemanticAstCollectionFormalEffectFacetsResolve`. The existing
  indexed-assignment fact owner recognizes formal Array<Int> and
  Array<String>. It needs the admitted Array<Bool> ABI at the same join,
  using the exact predecessor, index and value uses. The fixed input
  already presents phi values as predecessors. The preliminary
  scan of indexed writes cannot decide which predecessor reaches the
  operation. Build local identities and types first, then reuse the
  existing dominating-value proof for the target prefix. Binding syntax
  ID and the definition's LocalRef must select the same formal. Both
  emitters already have the checked Array<Bool> set. Reject a mismatched
  formal or a non-reaching predecessor, and confirm dynamic index
  writes survive the caller's copy-out.
- **Indexed assignment RHS use ownership.** The typed expression admission
  owns both the verified graph and the instruction use cursor. Pass the
  cursor returned by target-index admission directly to the RHS admission
  for local and formal targets. Delete the local-only RHS graph precheck.
  Its only consumer returned the same offset after decoding the RHS a
  second time. A missing RHS graph must still grant neither backend an
  artifact. Exercise a local indexed write with independent index and
  value operands beside the formal loop write.
- **Verification.** Run the fixed MIR producer/consumer controls and both
  emitted programs. Check the same-result and identity negatives before
  testing the entire unchanged DRV-2 on both targets. Then require actual
  native oracle, installed CLI, fixed-point equality and executed CI on the
  published commit. Record remaining obligations by owner and falsifier.

The destination of a logical-record member rebind now has one authority.
The admitted typed target expression owns the local or formal root and every
field ordinal. The rebind operation carries its expression row. Remove the
separate ordinal in `right_locals`, including its graph-shape exception.
Assignment readiness and the emitter target projection use the same binding
identity check. The projection publishes the exact local row with the field
ordinals and RHS row to both emitters. The restoration check follows both
paths to their bases. The source must end at the intended formal's ordinal,
and the destination must end at its materialized value-result local.
Missing target evidence and a different field or formal confer no restore
authority. The fixed-point inputs stay unchanged.

Lifetime analysis must keep the aggregate's definition when the admitted
rebind writes a storage-free scalar field. Its original recipe still owns
the backing of the other fields. A storage-bearing rebind still invalidates
that definition. The focused gate updates a scalar beside a nonempty array
and rejects a target borrowed from a different local of the same type.

The [installed-driver run](../truth/evidence/2026-12-02_record_member_rebind_target.md)
records C and LLVM nested rebinds, branch copy-out, restoration, the loss of
the false-retention leak, and path refusals. The old-field retirement and
transfer at routine 1648 remain the next obligation in the wider
collection-ownership chain.

- Objective: make ownership ends explicit in MIR and consumed by both
  general emitters, then compile the complete fixed DRV-2 in one process
  within the existing boundary. A smaller probe only falsifies a local claim.
- Priority: no premature/double free; stable value/storage identity; one
  owner; fail-closed checking; C/LLVM behavior; fixed point; measured bound.
- Fact owner: MIR value-lifetime plan, under the existing ownership family.
  `semantic.hashmap_collection_ownership` remains ACTIVE until the reached
  consumers, missing-fact behavior and forbidden paths are actually closed.
- Last consumers: C/LLVM value/edge emission and runtime retirement after the
  admitted last use; emitters may not invent provenance or a release right.
- Forbidden: runtime ownership flags, GC/RC, raw-address guesses, a larger
  budget, a reduced canonical input, new per-program-shape routes, source
  manual drops or a copy that bypasses an unproved ownership boundary.
- Shared integration gate: full codegen/driver fixed point, installed C/LLVM
  lifetime and forged-retire tests at `-O0`, full fixed memory inputs, then
  required executed CI on the same published source generation.

## Current reached chain and migration map

1. `semantic/ast_body_collection_ownership_stage_owner` owns source ownership
   verdicts and selected Clone overlays; `mir/artifact_lower_owner` attaches
   them to `SelfMirProgramFacts`. Builtin result origins derive from the
   existing `call_handoff_rule.def`, not a new emitter table.
2. `mir/collection_ownership_fact_owner`, `call_handoff_row_owner` and
   `collection_ownership_receipt_projection_owner` carry existing identity
   and transfer facts. Extend their value vocabulary without making handoff
   notes, expression text or source spelling an alternate authority.
3. `instruction_json_artifact_writer_owner` and its generated memory
   projection publish the facts. Common `mir_lower` readers validate identity
   before either target consumes them. No fact means unproved/no retirement;
   a supplied release with a missing or inconsistent premise is refused.
4. `DirectMirScalarCfgProgramGraphPlanAdmission` folds routine admission;
   `CollectionOwnershipTransitionAppendRoutine` currently joins receipts,
   locals, CFG effects and terminal states. Its whole reached failure set
   must be understood before replacing that contract, rather than adding
   another exception for the first rejected routine.
5. `owned_local_lifetime_owner`, `owned_storage_result_recipe_owner`,
   `owned_expression_temporary_owner` and `array_string_cleanup_policy_owner`
   still make legacy decisions. Move the reached decisions and consumers
   behind the MIR plan; remove their old verdicts/wrappers only with the new
   consumption and matching behavioral falsifiers. The String seed bridge
   does not establish this migration.

## Required order and unresolved questions

1. Repair the reached identity seam first: the collection binding join still
   selects a GraphPlan local by its source spelling. Its existing local-ref
   producer already distinguishes shadowed declarations; normalize the
   ownership-bearing no-wire case there too, then consume only declaration
   identity in the join. All binding-move, definition, block and member-restore
   callers share that owner. No name fallback or new owner is permitted.
   Preserve source-name agreement as a check, never the selection criterion.
   The normalizer's two internal `ref` array parameters borrow the admitted
   declaration inventory through this join; they add no user annotation or
   copy. Remove that explicit carriage only when readonly ABI inference can
   preserve the same inventory identity and lifetime.
2. Trace instruction/value identity through actual lowering, including a
   source instruction that produces zero or several operations. Retain exact
   operation-to-receipt alignment rather than reconstructing it by spelling.
   The existing return-transfer endpoint must compose through typed record
   fields too: semantic named-input reservation can consume an inner field's
   local responsibility, with the caller later retiring that field. Its MIR
   consumer currently proves only a direct field of the returned constructor.
   Keep the existing definition, unique-use, strict-evaluation and all-exit
   checks; replace that shallow path lookup with one typed constructor-DAG
   query in the same endpoint owner. Neither the semantic `retired` label nor
   a constructor occurrence alone grants a release. C/LLVM consume the same
   checked transition; no emitter exception or new owner is needed. The
   coverage input digest keeps its identity and moves to the existing coverage
   issuer; the final plan imports that issuer for the same replay. The typed
   query's two readonly parameters borrow admitted inventories for that query,
   rather than copying storage or adding user annotations. Falsifiers:
   nested field transfer followed by actual caller cleanup; duplicate field
   use, hidden call retention, wrong field type and an uncovered exit. This
   endpoint repair is a prerequisite, not migration of the legacy release
   policy or completion of S1/S2.
   The next reached prerequisite is the array-transform signature/ABI seam.
   The full fixed MIR has two builtin reverse calls, on local Array<Int> and
   Array<String>; the latter refuses. The existing runtime already exports
   typed String and Bool reversals. Keep expression identity 136, select its
   concrete ABI from the admitted argument type in the existing transform
   owner, and migrate signature, readiness, C helper emission, LLVM body and
   foreign-declaration consumers together. The ABI row owner issues one typed
   row input; no provisional Int ABI may stand in for an unknown argument.
   Preserve the existing proven-local receiver boundary and allocation/element
   ownership. Unknown types and forged ABI identities fail closed; no fresh
   allocation, Clone, new route or release authority follows from reversal.
   Move the manifest-only sample readiness check to its sole existing manifest
   consumer. The existing array-transform component owns its typed C/LLVM
   projections from explicit admitted facts; orchestration only consumes
   them. Keep caps and owner count unchanged. Acceptance: Int
   controls plus String/Bool even/odd/empty/single-element and owned-element
   cleanup on C/LLVM; forged identities refuse without artifacts; then retry
   the same full MIR and installed-driver/memory/CI chain.
   The executable family test also reaches the existing String storage-sharing
   consumer: a checked transform returns the same descriptor, not a new holder.
   Propagate that alias through the expression DAG at this existing consumer;
   its eventual binding, constructor, call or return still decides retention.
   A discarded/observed result does not retain it. Keep returns through this
   new alias conservatively shared until a return-transfer owner proves them,
   and keep the existing sharing guard, preservation proof and release rights.
   Falsifiers include retaining the transform result in another local, record,
   callee or return; the family is not a global readonly receiver exemption.
   The added internal `ref` parameters borrow the existing admitted ABI and
   expression inventories for this projection; they add no annotation or
   Clone to the canonical input. Replace that explicit carriage only when
   readonly ABI inference preserves the same inventory identity and lifetime.
   The existing owned-local lifetime owner recognizes a checked transform
   only as a nonretaining root observation when its result is discarded.
   It does not propagate an origin through a retaining constructor: that
   would grant cleanup before the existing recipe proves transfer. A binding,
   call or return remains conservatively blocked until that proof exists.
   The first full family heap probe found 28 bytes in five Int/Bool allocations, including the pre-existing
   Int alias control. Do not call that full probe leak-free or hide that
   control; check isolated new typed lifetimes as well as the unchanged
   conservative alias behavior. No release right follows from the transform
   alone; the original literal/recipe and actual retaining uses still decide.
   The next reached return-transfer edge is a bare `Array<String>` result
   after owned element pushes (`SemanticAstSignatureTypeTextChildren` on the
   fixed input). The semantic row marks its empty-literal binding retired,
   while the existing transfer checker proves only a returned record field.
   Extend that same checker to accept a direct local result under its exact
   definition, unique last use, eager evaluation and all-exit obligations;
   do not treat the `retired` label itself as release authority. The caller's
   returned carrier remains the last cleanup owner. A small source/MIR
   witness that pushes one owned String and returns its Array currently
   refuses before either backend emits; a duplicate return use, a hidden
   retaining call, a wrong return type or an uncovered exit must still refuse.
   This is one S1 prerequisite, not the full retired-claim migration.
   The first returned-array execution also exposed a separate S1 lifetime
   edge: `ArrayPushOwnedString` copies a fresh `Concat` result and leaves the
   source allocation behind (3 bytes under LSan on both backends). Extend the
   existing expression-edge retirement owner only for its uniquely consumed,
   fresh String right operand; C must evaluate it once before the copying
   push and free it after, while LLVM frees the same admitted value after its
   call. A literal or borrowed/local operand grants no free. Verify the
   returned array's element cleanup and the temporary separately, including
   a borrowed literal control and an omitted-retire mutation under -O0 LSan.
3. Fix owned-value identity, origin, recipe, disposition and end points in
   the MIR owner. Use existing SSA/local-ref and CFG facts. Include definition
   reset on loop backedges, aliases and mutually exclusive definitions.
   The expression admission currently resolves `operand.value_row` but
   persists only `node_local_rows`. Before SSA lifetime synthesis, preserve
   that admitted value identity; do not rediscover a version from a source
   name or assume a mutable local is one value. The falsifier is an old alias
   read after its source receives a new String definition.
4. Issue and check String lifetimes: a born owned value ends exactly once
   on every path; no use follows an end; borrowed/static/unproved values
   grant no retirement. Record the value, path and violated rule on failure.
5. Carry/check retire instructions and consume them on both C and LLVM;
   migrate existing String policies. Extend the same plan to array storage
   and elements in S2; do not repair a disposable parallel cleanup policy.
6. Before mixed-origin normalization or S5c, demonstrate executable Clone
   transport and independent copies. A separate ledger alone is insufficient
   ([bounded reconciliation](../audits/selfhost_clone_carrier_reconciliation_2026-11-18.md)).
7. Keep the backend sharing guard until `alias_read_after` moves or refuses
   before execution. Include borrowed descendants, hand-offs, redefinitions,
   early return and loop-born storage in the full integration boundary.

Read/source inspection and isolated diagnostic builds are allowed. Static
gates: 60 s; focused parity: 5 min; integration shard: 30 min. One heavy
memory measurement at a time; existing 14 GiB/1,800 s process bounds stay.
Scratch diagnostics never emit or execute a program whose admission they
weakened, never modify the shared native checker, and are not release proof.
