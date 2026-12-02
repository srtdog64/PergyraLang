# One typed target for a record member rebind

Observed 2026-12-02 KST in Ubuntu-C-WSL at `12d02e100` with the member-rebind
changes. The production Pergyra codegen seed built and installed driver
`7e9f4a5381cc24cbed8957e3434bcd210b333bd0cdfa6024fe0a040bd58a61a8`.
The source-graph key was
`df917dfba8faa3a6aa5a0956c4e2efd8acb72c04b9058f070e8ffe5cbab840f2`.

The typed target-expression row carries the record root and ordered field
path. Both emitters project that row through the rebind owner. Readiness,
member restoration, and growth checks consume the same target. The separate
field ordinal in `right_locals` and its operand-shape exception are gone.
That ordinal used to mark an unrelated local as retained in the lifetime
pass when its number happened to match the local row.

- `direct_mir_scalar_logical_record_branch_member_rebind_owner.sh` verifies a
  nested rebind with unequal field ordinals, a by-value copy and both inout
  branch exits. C and LLVM produce the expected result. Both refuse the
  nested input with its target graph removed, along with the existing
  wrong-type, wrong-root, and missing-local-ref cases.
- A nonempty Array<Int> in the record exposes the false retention. The old
  installed driver `02f5cba05ed9d988cb41c8f6d23bd7f733983762d99405d4da6ed2784616c41e`
  leaks 4 bytes in one allocation on each backend. The candidate passes
  ASan and LSan on both, including a control that reads the original array
  and the record's field before exit. The branch gate keeps the nonempty
  case and runs leak checking on Linux.
- The inout restoration, record-array replacement, Array<String> cleanup,
  and installed CLI gates pass. Component caps, keyword generation, and
  the SoT registry gate pass. The older record-value-result fixture stops
  at `immutable_field_write` on both drivers before codegen.

## Fixed complete DRV-2

Both backends consumed the same 363,248,436-byte input as the
[generation replay run](2026-11-30_array_string_generation_replay.md), SHA-256
`ab7d3d61e1493616590a98420a181e35cd20f61bf50d04ef9d7a3ce677c4d991`.
The runs shared the host and retained the 14 GiB and 1,800 s process bounds.

| Target | First refusal | Wall seconds | Peak RSS (KiB) |
| --- | --- | ---: | ---: |
| C | 1648, collection ownership transition | 657.62 | 4,278,420 |
| LLVM | 1648, collection ownership transition | 659.77 | 4,278,392 |

Neither run published an artifact. The next obligation at
`SemanticAstAnalysisResolveCallReturnTypes` is the transfer of the new array
through the exact field and the caller's retirement of the old backing on
the exits that publish it. The collection authority is ACTIVE. The checked
registry census is 65 CLOSED, 12 BRIDGE and 2 ACTIVE.

Raw receipts are under
`/root/dv/.tmp/ownership-sot-close.HBNQCq/rebind-path-20261202/`.
