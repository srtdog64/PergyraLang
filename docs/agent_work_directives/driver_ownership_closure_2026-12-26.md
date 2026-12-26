# Installed driver and ownership handoff

Implementation candidate on `d39079577a5bab49d202a4f08996256e99d5d7e5`.
The collection lane integrates the requested installation, cleanup and
measurement changes in order. Leave Intent semantics, the native oracle,
the frozen MIR and other lanes' work alone. [Current evidence](../truth/state/collection_field_cleanup.md).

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
