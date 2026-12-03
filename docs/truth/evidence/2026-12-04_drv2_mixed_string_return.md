# Returned String array payloads and fixed DRV-2 replay

Observed on 2026-12-04 KST. The local compiler checkpoint is
`f8c90cb95dc971d534170d632bb13b6bf5965cd0`.

Both targets used the unchanged 363,248,436-byte fixed MIR, SHA-256
`ab7d3d61e1493616590a98420a181e35cd20f61bf50d04ef9d7a3ce677c4d991`.
Each retained the 14 GiB address-space limit and the 1,800 s deadline.

| Build | Driver SHA-256 | Replay evidence |
|---|---|---|
| Fixed-input candidate | `ab234146962e396fdacd4b7ce78141304dd0a940f3136ebc7aa11950708909b0` | `.tmp/fixed-drv2-dual.9c2YUF` |
| Checkpoint rebuild | `b1894ae3af4f1e46ac6a3b3cc32cc15a7d2710d5ae5a6a1dedd8f7ba4e1a5429` | Installed focused parity |
| Diagnostic build | `09c1f2f43c524a4fe2becb3d1a2ca8317c4a3a1602fcc32f8b3fd4fcd3c9bf63` | `.tmp/fixed-drv2-dual.oOdUdX` |

The candidate and checkpoint rebuild produced byte-identical driver C, SHA-256
`5f3d860cd29d49a94d7d9a6ce36b9339ba1fcf41b5d12355b8ac4928852bec47`.
Their compiler source graphs differ by one trailing blank line in the
Array<String> backing payload projection. The full replay used the
fixed-input candidate binary.

## Executed coverage

- The installed record-field gate ran the new mixed return case on C and LLVM
  under address and leak checking. It grows one array with a borrowed literal
  and eight independently copied strings. It carries that backing through a
  reconstruction and a subsequent immediate return. Both legs print the same
  four lines and release the result. The wrong field and missing caller
  retirement cases grant neither backend an artifact.
- The existing Array<String> cleanup, bare retired return, public ArrayDrop
  and installed-driver CLI gates passed. The checkpoint rebuild also passed
  the record-field gate. Component caps and the vocabulary projection passed.

## Fixed input

| Build | Target | Wall time | Peak RSS (KiB) | Result |
|---|---|---:|---:|---|
| Candidate | C | 22:50.28 | 9,109,644 | Exit 1 at collection_ownership_transition, ordinal 6150 |
| Candidate | LLVM | 22:46.87 | 9,110,100 | Exit 1 at collection_ownership_transition, ordinal 6150 |
| Diagnostic | C | 26:57.32 | 9,573,668 | Exit 1 at literal-uses, row 102295 |
| Diagnostic | LLVM | 26:53.40 | 9,573,988 | Exit 1 at literal-uses, row 102295 |

Neither candidate projection published an artifact. The diagnostic driver provisionally admitted member copies without a complete
return retirement proof. It produced no fixed-input artifact. The later
diagnostic concerns `[receiver.abi_required]` in routine 6617,
`DirectMirRoutineReceiverParameterSetFact`.

## Remaining transfer

The success path at 6150 hands off `call_return_type_names` through parameter
ordinal 4 of `SemanticExpressionGraphArenaFromTopologyWithIdentities` at call site
624738. The returned arena then becomes a field of the returned sequence. The
existing handoff action alone supplies no retirement recipe for that returned
field. The early exit calls `MirExpressionGraphSequenceError(sequence)`,
which builds a fresh empty sequence. Retirement of storage held by that exit
needs the incoming owner's exact field recipe. The direct reconstruction
proof and the existing caller recipe must be connected through both exit paths.

The scoped code checkpoint stays local. The published main remained
`e90390dbe3bf87b1ee38bcbdba1ebdb218d7e15e` with
[34 successful CI jobs](https://github.com/srtdog64/PergyraLang/actions/runs/47179763450).
