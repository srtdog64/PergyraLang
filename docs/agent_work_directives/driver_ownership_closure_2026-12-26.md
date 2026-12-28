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

## Cell storage and live aliases on bf74153a7

The fixed replay is the 21 cell fixtures with listed leaks and the four
[controls](../truth/evidence/2026-12-27_driver_ownership_and_declarations.md#limits).
Preserve source results and live aliases first. Require a single owner for
each backing, remove the unchecked overwrite, then test both backends.
The starting driver left 431 bytes in 63 allocations and another 488
in 16 per backend. Run stdout checks separately from leak exits.

- Follow verified MIR into GraphPlan. The identity cell layout selects
  snapshots for text and supported text records. Preserve the zone
  generation index, projection slots and the existing tagged layout.
  Evaluate a store once. Copy before retirement, release only proven
  fresh inputs, and use the frame for a read that outlives a store.
  Update formal retention, call preservation, holder links and return
  normalization together. Frame exit is the last cell consumer.
- For confined arrays, keep a borrowed payload with its caller. Prove
  every use, literal index and exit before selecting exact slot cleanup.
  Check the skipped and taken writes, a write to a different slot and
  interleaved writes. Never infer ownership from the element type alone.
- For local array assignment and field replacement, follow both names
  until their final uses. A displaced value still held by a read-only
  local needs one exit owner. A later read of the donor must not cause
  two releases. Reject unproved transfers, cycles and escaping readers.
- Keep existing positive, refusal and mutation behavior. Require strict
  sanitizer and output checks in the cell and record suites, the stress
  baseline, and focused call, clone and replacement regression checks.
  No per-program dispatch, manual source drops or new leak allowances.

### Affected consumers outside the fixed set

A read passed back through a String value-result formal must outlive
the callee's region. Use the same verified copy-out and exit owners.
Require one assignment from a snapshot, an exact receiving binding,
a single unambiguous call and no escaping use. The receiver releases
the independent copy after its final read. Never hand out a pointer to
the callee's region. Keep existing call and parallel admission checks.
Replay the field read after a joined call and the rejected forwarded
capture. Recheck the left-argument, text rebind, parallel and tagged
value suites against measured leaks on both targets.

### Source C handoff for admitted storage

The default C route still lost the cell plan after source admission.
Preserve semantic identity and the shared lifetime proof before route
coverage. Use the declaration index, normalized receiver and local type
facts in the existing storage-demand owner. Its last consumer is the
source C substitution decision. Hand admitted storage to the same
GraphPlan as MIR C and LLVM. A claim is terminal, including on missing
ownership proof. No new program route, AST recovery or emitted-C drops.
Replay the same 21 cell inputs and four loan controls, then compare all
cell admissions and refusals with the default driver. A retained alias
must not be released by a guessed last use. Check default parity and
ownership stress for downstream effects.

The first default C replay also claimed unrelated storage. On the
fixed 2,882 inputs four former successes then failed. Keep the
non-cell declaration and parameter boundary intact. Class values and
plain owned array parameters need their existing ABI owners when
present beside cells. Use the cell parameter owner's kind/carriage
rule before the handoff. An array field needs a different lifetime
contract from the in-place cell payload. Keep its existing route and
verify both the general refusal and native-equivalent default result.
Do not retry after a GraphPlan refusal.

The source replay must preserve the identity of a rejected shared
initializer. Carry the omitted shared field from the operand planner
through the existing expression failure to its diagnostic. Keep stage,
node and source coordinates. Check the invalid Count.current initializer
and the supplied-operand case. Do not recover the field from source text.

## Local main and origin/main on 2026-12-27

Objective. Retire the two independent subject buffers and both selected
String lifetimes. Preserve output and refusal semantics first, then prove
ownership on the typed graph, retire at the last reader and check both
projections. The joined input is b0282a5ff plus 1680b0b98 with this lane's
declaration and storage work. The native reference stays independent.

1. Use the cell field identity to admit only directly owned primitive
   buffers with a fresh single-use input. Check uses before emitting code.
   A clone takes a separate allocation. Mutation addresses the current
   descriptor through the verified ordinal. Release the displaced buffer
   at a new construction and the final one at each frame exit. No shared
   descriptor, escaping field, slot transfer or unchecked store gains a
   release. Keep the general plan as the last authority for both targets.
2. Use String formal retention and the unique argument edge to retire
   a fresh fallback after its observer returns. Carry the actual selection
   through the call without repeating either operand. A local Option
   constructor may receive the existing tagged exit recipe only for an
   independent payload with confined uses. Borrowed and returned payloads
   stay with their owners. No unconditional free of the chosen value.
3. Replay array_in_subject_clone and fallback_cell_none/some through MIR
   and default source C and LLVM. Require exact output, ASan and LSan with
   zero residual allocations. Include growth, repeated construction, a
   live Option after the call, an unselected effect and alias refusals.
   Recheck the cell, tagged, record-array and ownership stress controls,
   then the joined driver and registry. Do not introduce a source-shape
   dispatch or change the native oracle.

### Mixed record elements on the joined input

The write-side copy from f6bd3160f gives a record an independent array
beside a borrowed String. Five cases in the record-array gate no longer
fit either whole-element recipe. Preserve that copy and the caller loan.
The array loan owner checks each constructor edge. Keep one alternate
release recipe for the owned leaves of a borrowed slot, provided all
such writes agree. The proved slot at replacement and the current slot
bit at exit select that recipe in both projections. Withhold on ambiguous
writes. Recheck interleaved writes, either branch, a different slot and
the original whole-element control under the unchanged leak gate.

### Observing a selected String on local main

On b0282a5ff with the pending collection changes, preserve branch identity
and left-to-right effects first, then the single retirement right, then
backend parity. Both source routes reach the verified expression graph.
The call mask already follows a fresh fallback. The expression owner
must apply that same single-use proof to its nonretaining String observers.
Use the existing observer classification for the tagged local's loan too.
Do not grant this proof to a store, returned loan or unknown call.

Keep the final read in the ordinary observer. C must scope the conditional
release slot around operand evaluation and the read. LLVM must use the
actual branch condition after the join. Never release the selected payload
as a fresh temporary or evaluate either branch twice. Keep the existing
local exit recipe for an independently owned Some. Require both original
concat controls, effects on both edges, a borrowed String and a later
payload read to pass strict leak and output checks. Compare source and
verified MIR artifacts on both targets, then replay tagged, cell, operand
order, call retirement and ownership stress gates in a Linux snapshot.

The first replay exposed two more consumers. The local use walk must
keep a named fallback with its original binding when the same reader
borrows either side. The source C demand owner must request the general
lifetime plan for local Option<String> storage, subject to the existing
declaration, collection and parameter ABI checks. Share the payload
parameter check with callable admission before claiming storage.
Keep inout Option copy-out outside that claim. Compare default C against
the starting driver on the same corpus and check changed results against
native. No retry after a claim or separate source-level release rule.

### Call-duration storage and the MIR result destination

Implementation candidate on b0282a5ff895f20bd041d788198b69adb12d00fb,
including the 189 local paths described in the collection lane. One local
integration owner. Preserve semantic identity, ownership and diagnostic
evidence first, then reduce simultaneously live storage. The motivating
native Print loop held 98 blocks at 100,000 iterations. The older driver
trace recorded 38,904,313 fragments. Compare the unchanged source request
on the test build under the existing 14 GiB limit before assigning costs.

1. Native region receipts and the self-host semantic sites certify borrowed
   arguments. Reuse their space at the next block or loop iteration after
   synchronous readers. Keep escaping strings, synthetic record copies,
   tagged copies and cell snapshots out of that reset. Both emitters must
   use the same lifetime class and release every region at each exit.
2. The sequential MIR writer owns order and refusal. Generate its memory
   sink with one result builder and reusable staging across nested calls.
   The builder stays local. Its result allocation transfers at Finish.
   Keep every machine admission and returned-formal/backing check. Do not
   publish failed prefixes, retry via file, or change the external format.
3. Run region and generated projection drift checks, counted long-loop
   parity and retained-value controls, byte-compare file and memory MIR,
   then run both installed-source commands under their existing budget.
   A changed byte, stale loan, unbounded block count, partial publication or
   invalid CFG falsifies the change. Use the normal focused and integration
   limits. No install, push or changes to other lanes.

Derive the two lifetime flags once per routine from the admitted GraphPlan,
in the local lifetime fact bound to its digest. Check the row count with
the other lifetime tables. Feed initialization, block reset, ordinary
exit and both Option<Int> early returns from that same row. No scanning
at each exit. Keep the module declarations tied to the admitted program.
The projection shares the file writer’s literal bound. Exercise omitted,
empty and escaped rows, the pre-open refusal and a retained output after
both staging and allocator retirement. Treat binary encodings as isolated
wire-size experiments. No second admission path.

A retained local used as the input of an iteration concat exposed three
more readers. The local-call, kept-field and array replacement checks
must use the common nonretaining concat predicate for both region kinds.
Region-backed record copies and identity-cell snapshots must still use
only retained backing. Require the local in the long-loop test to survive
through Log and be retired on both exits under the leak checker.

The full source LLVM check exposed an extra transfer in AppendExpression.
Preserve the one handoff of the normalized set to the accepted admission.
Its success owner classifies the completed graph before publishing that
same set. Do not pass the set through a second forwarding call or weaken
the return transfer proof for the two moved Array<String> fields. Check
the original refusal, both full projection routes and the retained input.

The four-argument success owner still failed to forward the types array
in the whole program. Keep the original success constructor and its
one-argument forwarding contract intact. Classify the Int kind table
before handing off the two text arrays. Share operand and use-count
readers between completed expression sets and their borrowed columns.
The classification can change only the kind at an existing node.

The general driver reproduced a declaration-scope refusal at
TextBuilderFinish when the source C route rebuilt the control flow.
Four projected writers reproduced this with an inner refusal. Seal a
completed row only on an explicit success edge. Forward a refusal out
of its nested loops, finish the builder in its original lexical scope
and publish only a completed row. Test the same standalone import and
the full source C request, plus both wire sinks and the late refusal.
No relaxation of the single-owner handle check.

### Direct MIR and cross-process storage

Requested on local main b0282a5ff with 226 uncommitted paths, after the
[call region runs](../truth/evidence/2026-12-27_call_regions_and_mir_output.md).
Preserve semantic identity and diagnostics first, then remove repeated
document construction and measure the same requests. Coordinate with
main separately from the PR26 candidates. One isolated edit and test tree.

1. Close the two observed String binding leaks through the definition,
   expression-use and exit-recipe owners. A single local Option constructor
   can lend its payload through a selected binding or select a fresh fallback.
   Withhold the recipe on escape, mutation or re-entry. Test both branches
   under LSan, a retained loan and both exit routes. Preserve the runtime
   receiver's actual C qualifiers through argument ordering. Exercise both
   lookups and mutations and check generated C without warning suppression.
2. Source C and LLVM must consume one machine-admitted index directly from
   the verified projection. Keep producer identity, required backing, formal
   origin and boundary checks attached until their last projection. The
   routine and block columns come from SelfMirProgramFacts. The existing
   writer owns member representation for consumers that still take spans.
   Bind those windows to the same generation. A missing or mismatched span,
   graph, declaration, target or proof must refuse. Remove the LLVM String
   payload round trip and the C parse of the complete serialized document.
3. Use a versioned binary transport for persisted compiler intermediates.
   Keep explicit JSON diagnostic commands and the immutable DRV-2 oracle.
   The external reader must validate framing, bounds and contents before
   committing an artifact. Never sniff formats or retry the JSON reader.
   Keep transaction, pressure, machine and reuse checks. Compare bytes on
   both targets, test truncation, version, corruption and wrong format,
   and count elapsed time, RSS and file size separately for matched inputs.
4. Rerun the tagged, writer, stress and component gates before the two
   compiler-scale requests. Timeouts, bootstrap and release evidence remain
   separate. No staging, installation or CI dispatch in this lane.

Native writer build, same b0282a5ff working snapshot and bin/pgy
49ef60a52496. At the 292 s cutoff the projection-only tool was still
building. Three native stacks in the observation window showed repeated
backing-row validation from default move analysis. A fourth reached
pending relations. The probe imports the C and direct MIR backends via
the whole driver but consumes only source admission and projection.
Separate that production frontier and import it in the probe. Keep all
verification and nine inputs. Measure the actual imported closure and
rerun the same native build under the original bound.

The smaller projection closure (845 files instead of 1,967) alone still
exceeded 292 s. In the same native owner, reject a ref-only question
when the routine has no ref formal. Resolve the local projection binding
before demanding current backing rows. Keep full generation, ambiguity,
row and epoch checks before every positive answer. No new cache. Recheck
the native writer, borrowed carrier, duplicate and invalidation controls.

The first 166521915-byte bootstrap replay refused readiness 26 at the
collection transition. The reduced encoder and a direct octet push both
reproduce it. Binding the returned value to an intermediate local admits
the code but leaks the character storage. Preserve the refusal for
unproved values. Trace an immediate unwrap of the verified CharFromCode
ABI call as an owning return leaf. It has no intermediate binding that
can retain the payload. Keep borrowed Option reads and all other library
calls on their current path. The exit consumer and owned Array push
must both use the same result proof. Recheck the reduced encoder under
LSan, borrowed input, both targets and the complete bootstrap transfer.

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

The installed CLI reached a missing machine-resource consumer when
ordinary source C stopped reconstructing the AST. Keep the admitted
machine declaration, instruction ABI, type layout and resource lifetime
as the authorities. Resolve the four device contacts through the existing
slot family and machine contact table. Both emitters still require the
same runtime row and slot type. A plain operation on a device, a missing
contact or an absent manifest must not grant emission. Replay the
device manifest, plain slot, binary and CLI controls. Check the full
single-process request separately from split file replay.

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
