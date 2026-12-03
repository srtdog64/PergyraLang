# Fixed DRV-2 owned entry and enum-payload replay

Observed on 2026-12-04 KST. The installed driver was built from
`77d3382001b486b0498667d5b361472506e247d2` with the Pergyra codegen seed.
Its SHA-256 was
`1b02b7c3738aa6d5c11076c8bdadc4c621b9758c624e187b1a1c16a793650a86`.

The unchanged canonical MIR was 363,248,436 bytes, SHA-256
`ab7d3d61e1493616590a98420a181e35cd20f61bf50d04ef9d7a3ce677c4d991`.
Each projection had a 14 GiB address-space limit and 1,800 s wall budget.

| Projection | Wall seconds | Peak RSS (KiB) | Outcome |
|---|---:|---:|---|
| C | 1240.87 | 8,832,468 | Exit 1 at statement 6014 |
| LLVM | 1241.26 | 8,832,636 | Exit 1 at statement 6014 |

Both projections admitted the owned entry value at 4974 and the enum
payload at 5942. They refused before emission at block 9, instruction
row 92885, in `MirRoutineBlockDominatesInQuery`. That call appends a
record with an independently allocated Array in one of its fields.
The existing Array-of-record handler admitted the field path for
storage-free records. An owned element also needs a checked transfer
and a child release recipe at the final owning binding.

The focused installed-driver gates exercised the entry and backedge of the
owned phi, a nested enum payload constructor and match, and refusal of a
wrong formal or payload identity. The
[published CI run](https://github.com/srtdog64/PergyraLang/actions/runs/47158342703)
reported stale keyword-inventory fixture counts in its Linux push shard.
