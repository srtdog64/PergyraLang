# Installed driver and ownership handoff

The [collection lane status](../truth/state/collection_field_cleanup.md)
links the implementation, measured results and remaining work.
Keep Intent semantics, the native oracle and the frozen MIR independent.

## Objective and order

Preserve semantic identity first, then ownership evidence through its last
reader, removal of obsolete paths, negative tests and finally patch size.

1. Keep both direct DRV-2 source requests under 14 GiB. On `b018583e8`,
   the installed driver `f460d592…` retained the projection's owned fragments
   after joining them. A scratch trace counted 38,904,313 fragments for
   435,038,620 bytes. The second C analysis and LLVM emission each ran out
   of address space. The same CI run's general MIR driver `db1a39e5…`
   completed both. Use the existing seed bootstrap and checked gen2/gen3
   receipt to install that producer. Keep the seed private to bootstrap.
   The projection owns the fragment copies until join. Preserve backing,
   returned formal and boundary through admission and final publication.
   No hand drops, file retry, larger limit or unobserved bootstrap request.
   Check both artifacts, stale receipts, installed CLI and the fixed MIR.
2. Inventory default C admissions against the general MIR consumer before
   changing dispatch. Retain typed copy and cleanup facts from semantic
   admission through element replacement and owner exit. Require the
   inferred and written copies to agree with native output on five routes
   with zero leaks and no lost admissions. Never retry a refusal as AST.
3. Follow record element layout through independent cloning and retirement
   in s14. Follow the returned String facts through insertion, replacement
   and final cleanup in s18. Reject missing proof. Keep the borrow controls
   and all prior stress bounds.
4. Compare the same native-admitted corpus against both installed backends.
   Distinguish build refusals, run failures and output differences.

Use Linux shell, the repository bootstrap and receipt gates, GCC, LLVM,
the ownership and stress harnesses and isolated corpus runs. Budget 60 s
for static checks, 300 s for focused checks and 1,800 s per integration
shard. Integration requires the published compiler pair, bootstrap join
and installed-driver CI on one revision. A local pass covers only its input.

## Independent member after indexing

The holder of a mutable array read from an indexed record shares the
element's buffer. A later write through that holder changed the element
in the first implementation. At statement mutation selection, use the
typed definition and existing whole-copy predicate to land one compiler
copy before replay. Keep the record and holder independent through their
last reads. Use the same MIR copy and lifetime facts in both backends.
No new source annotation. A read-only projection costs no extra copy.
Drop this conservative copy when the existing owner proves the element
is consumed and no other reader or cleanup reaches its buffer.
Require native parity, a single inferred copy, the second field intact
and zero leaks on both projections. Check the original compiler input.

## Second output during a String return

The existing field_read_twice check also consumes the String retained
by the caller's inout Holder. A result recipe identifies an allocator
but cannot rule out that second output. Restrict borrowed-push recovery
to a sealed mixed result normalized on every edge with value parameters.
Leave other storage with the existing ownership policy. Run the field-path
checks and the two nested-copy controls alongside s18 on the installed pair.

## Keep indexed writes separate from growth

The full comparison on `446a019a0` found an extra admission on both
backends. The statement copy planner made the holder of an indexed
field fresh before checking a growth through a shallow outer copy.
Preserve the existing refusal when the indexed place cannot prove
exclusive growth. A whole copy for an element write must never serve
as that proof, including on a subsequent push. Check both orders at
the verified MIR boundary and rerun the native comparison.

Both the planner and the ordered scan report through the same refusal
owner. Read the target type from the admitted place and field path.
When no type is known, retain the receiver and boundary and omit the
type fact. A hard-coded String element misreports the Int case.

## Default C parity and local record arrays

On `2b4932f2a`, require successful execution and native stdout for both
C discrepancies first. Keep semantic identity, declared ownership,
removal of duplicate decisions and negative cases ahead of patch size.

1. Both inputs currently take the unclaimed source C route. Carry the
   indexed MIR declaration field (including its default) through canonical
   reconstruction, the semantic constructor and the qualified field row to
   C initialization. A supplied operand wins. An omitted unsupported default
   must fail at the constructor. Do not copy arbitrary expression text into
   generated C or reinterpret it as zero. Check a nonzero default, a supplied
   value, mixed fields and an invalid literal. Preserve the role slot.
2. The receiver already writes back. A zero-initialized String reaches
   Clone and then Concat. Match native StringConcat on both operands in the
   generated runtime. Keep allocation failures explicit. Exercise the
   recursive receiver and both argument orders without changing Intent.
   Both original inputs are build refusals on the baseline LLVM driver.
   Require parity on every successful leg and compare the whole corpus.
3. In s05 the empty local owns the outer buffer. Establish which inserted
   fields are independently owned, which readers only borrow and where
   replacement retires its old element. The graph lifetime plan must own
   that choice through both emitters. No type-only deep drop, new source
   annotations, hand drops or larger leak budget. Test a retained borrowed
   field, replacement and early exits. Require all four s05 runs to be
   leak-free, the stress refusals intact and the installed driver checked.

### Local record arrays

The reached lifetime plan has no recipe for the empty local in RunRound.
Both its indexed write and its value call prevent the general local proof.
Keep those guards. At the same lifetime boundary, prove one non-cyclic
empty definition, every direct constructor write, single-use independent
String and Int-array fields, and every loan before granting the existing
record-array recipe. Follow a value observer through the actual parameter,
iteration local and hoisted field walk. Reject forwarding, stores, other
readers and any later write reachable from a borrowed iteration, including
back edges. Keep the existing transfer and held-release vetoes. Both
emitters must use the final recipe for a checked replacement as well as
exit. Evaluate index and value once, in order. Check a mixed borrowed
insertion, an observer that returns storage, and a set without a walk.

## Follow-up on 365f8de75

Keep the two backends on the same admitted facts. In order, preserve value
identity and live loans, use the existing fact producer, remove alternate
reads, check counterexamples, then minimize the change. Work in the
self-host compiler. Leave the native string-return changes in the main
checkout alone.

- Follow source declarations through MIR verification and the declaration
  index to both reconstruction and general emission. One literal admission
  rule must own the normalized default. Missing metadata, malformed negative
  literals and wrong types must not become zero or executable text. Preserve
  explicit values. Follow the party and receiver through definition and
  graph binding, field and role metadata, identity storage and call ABI.
  Require the original programs to build and match native output on both
  routes. Keep unsupported or incomplete bindings refused.
- Follow each remaining stress allocation through the operation graph,
  result recipe, local lifetime and final C and LLVM stores and releases.
  Check copied String operands (s03/06/15), collection and aggregate loans
  (s04/07/17), nested storage and replacement (s01/02/10/12), then the
  borrowed and returned record fields. Both emitters must consume the same
  final disposition. A borrowed value must survive every use, a move has
  one destination, and replacement evaluates its operands once before
  retiring the displaced storage. Check escapes, mixed return paths, joins,
  loops and early returns. Do not broaden ownership by type alone, insert
  hand drops, change the inputs or relax any leak or refusal check.
- Run focused parity, mutation and sanitizer tests first, then all stress
  routes, bootstrap and the installed comparison on the same fixed input.
  Keep gaps in the lane state until a real run resolves them.

### Loans at calls and returns

- The receiver returns a record projected from a cell's tagged snapshot.
  Treat the projected value as borrowed until the routine returns. For a
  record of plain fields and text, require a copyable source on every exit
  and publish the same record recipe to callers. Use the existing return
  copy boundary, before deferred cleanup. Retain the refusal for an unproved
  binding, a captured loan and a record with unsupported storage.
- Follow short-lived record-array loans through the exact operation and
  slot. A known overwrite ends a loan without releasing the borrowed fields.
  A different slot, an unknown index, a path around the write or a surviving
  loan prevents this proof. Release owned slots at replacement and exit.
  Only mark the caller's parameters preserved if all their uses stay local.
- A read-only iteration can return a borrowed text field. Prove every exit
  and the actual binding before normalizing the result at the existing
  return boundary. Require an independent caller result after the array
  retires. Check native output and instrumented C and LLVM for both controls.

### Installed source replay

The source request for driver_rung2_main.pgy reaches a second collection
check on the C path. The first follow-up build accepts the source as MIR
and the general emitter accepts that file, but the single-process request
refuses the types array. Locate the actual call in that second check.
Keep type identity, argument order and the checked expression graph as
the priority. The cell operand owner has to validate the complete default
tree before appending it. Only the expression set writer should grow
the String columns. Keep recursive work local, preserve operand spans and
the depth bound, and reject an incomplete tree without publishing it.
Do not skip the check, deepen copies of the program or retry from a file.
Repeat the direct source scale gate, verify both artifacts and rerun
bootstrap, default parity, malformed declaration and cleanup checks.

<!-- Transport-only handoff notes from the local snapshot. Scoped prior evidence and requested verification; not a current integrated result. Char and device/contact work are deferred separately. -->

### Binary member consumption without the JSON document

Start from 7bebd881f with the 13 local paths in the collection lane
state. The user requested removal of the intermediate text on source
routes, direct PGYM reads, the remaining failures and another comparison.
The v1 baseline is the [transport replay](../truth/evidence/2026-12-28_indexed_mir_and_binary_transport.md).
Semantic identity and refusal precede storage size, RSS and elapsed time.

* Source entrypoints keep the verified program and its routine/CFG
  columns. Generate binary member writes from the sequential schema
  owners. The source view and file writer share these writes. Carry the
  ledger to projection, rather than storing a rendered call object.
* Consume fields by bounded record, field id, scalar type and range.
  The member cursor is shared with the external admission checks. Keep
  spelling values, layout identities, graph digests, machine declarations
  and returned-formal, backing and projection receipts through the last
  C/LLVM consumer. No JSON rebuild, format retry or v1 acceptance.
  The explicit JSON command stays available as an independent oracle.
* Require binary framing, extent, digest, structural and semantic checks
  before publication. Exercise malformed typed fields with a valid frame,
  old version, mixed formats, sentinel preservation, verified reuse and
  output parity on both targets. Recheck the code generator and corpus,
  then the complete requests under the existing process boundary.
* Keep native flow timeouts and historical tagged-value leak contracts
  separate from transport parity. A corrected lifetime requires proof on
  both branches and an executable LSan control. Compare the same ABI
  closure and the full installed-root requests with the previous build.

The direct reader still formatted scalar integers for several count,
location and mask consumers. Keep member extent and unique occurrence
as the admission owners, then carry Option<Int> from the common integer
reader through loop, resource, parameter flow, cleanup and declaration
validation to the routine index and code emitters. Reject a malformed
or missing required integer before unwrapping it. Preserve explicit
zero and the distinction between absent and empty flow summaries.
Keys and opaque identities with a spelling contract cannot be narrowed
to an Int. Recheck forged fields, transport replay, ownership and CLI.

The last routine key was still rendered by the source index. Use the
original node column, require a positive Int at external admission and
preserve uniqueness through receiver, intent, CFG, local ownership and
projection consumers. Keep diagnostic formatting at the diagnostic
sink. The shared flow and routine identity probes must reject forged,
missing and duplicate values on the same driver.
