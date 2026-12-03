# String array field returns and entry retirement

Verified on 2026-12-04 KST at local implementation `de5a744ddb9ca61587034b026f9ef2781182d668`.

The installed driver was built by the seed from the published CI run
47179763450. The seed SHA-256 was `9698e15ce40fa4367fbba76861647108199ad88074ee99960f7d0aefe1ab56ec`.
The driver SHA-256 was `760d601b428f1cfded1d8cab146a59c71dc89a9f69e67dc3e242e08862dd21ae`.
The generated driver C SHA-256 was `a54d37d2bd4f8b5218e7acf7045ebedabaed51bb71c213894e3e3f338938a08b`.
The source-graph manifest SHA-256 was `096433c97ecd34bcae136393fee34cc343fb65b5e1606527674db81808780ad7`.

## Scoped runtime proof

- The installed driver emitted C and LLVM for two borrowed-element String
  arrays grown with owned copies. The success return moves both backings
  through `Pack` and `Open` into the corresponding result fields.
- A second call abandons an already populated value. Its builder creates an
  empty result and writes the scalar status field. The callee evaluates the
  result, applies the caller's verified entry recipe once on the empty exit,
  and returns. Both exits use the same stored status value.
- Both targets printed `borrowed, copied, 9, 0, other, 0` on separate lines.
  Address and leak checks passed with empty stderr. The gate refused a helper
  without a storage-preserving body proof and a caller without a proved
  entry recipe. Neither refusal published an artifact.
- The existing record-field Array gate, String array cleanup, bare retired
  return, public ArrayDrop, installed driver CLI, owner caps and vocabulary
  projection all passed.

## Fixed artifact

Both targets used the unchanged 363,248,436-byte input, SHA-256
`ab7d3d61e1493616590a98420a181e35cd20f61bf50d04ef9d7a3ce677c4d991`. The limit stayed at 14 GiB of address space and 1,800 seconds
per target. The WSL receipt directory is `.tmp/fixed-drv2-dual.CQkwbl`.

| Target | Wall time | Peak RSS (KiB) | Result |
|---|---:|---:|---|
| C | 18:31.37 | 9,110,420 | Exit 1, `collection_ownership_transition` at 6150 |
| LLVM | 18:29.49 | 9,110,292 | Exit 1, `collection_ownership_transition` at 6150 |

Neither target emitted an artifact. The run kept the existing limits and
refused the same routine as the earlier builder-only control. Published
`main` remains at `e90390dbe3bf87b1ee38bcbdba1ebdb218d7e15e`, with
[34 successful CI jobs](https://github.com/srtdog64/PergyraLang/actions/runs/47179763450).
The implementation and replay evidence are local.

## Remaining compiler path

The named-holder control binds the built value and later returns it. Its
MIR producer refuses at `aggregate_release_incomplete`, with
`proof=carrier_restoration`. The compiler-scale routine also needs to connect
its named `extended` arena to the result field and carry the caller's entry
recipes through the loop that rebinds `sequence`. The scoped proof uses
matched result fields and one exclusive, single-use entry definition.
The fixed-input result governs closure of the active rung.
