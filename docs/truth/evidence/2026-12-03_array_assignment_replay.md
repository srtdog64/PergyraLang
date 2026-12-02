# Published Array assignment replay and generated inventory

Observed 2026-12-03 KST on compiler revision
`9d52ba73f9b92b00359b0b88693d1a94c4c5eb4f`. The
[installed-driver receipt](2026-12-03_indexed_array_assignment.md) identifies
the executable and the focused Array gates.

## Executed boundaries

The full fixed MIR replay used the same 363,248,436-byte input and
the existing 14 GiB address-space and 1,800 s time limits.

| Target | Wall seconds | Peak RSS (KiB) | Exit |
|---|---:|---:|---:|
| C | 806.74 | 5,214,452 | 1 |
| LLVM | 808.42 | 5,214,708 | 1 |

Both process groups drained without publishing an artifact. Both stopped at
`clone-site-type` in row 42671, routine ordinal 2303. This is the same
HashMap Clone site the prior driver reached.

The local seed side of the integrated bootstrap passed on the published
compiler sources. `gen2 == gen3` at 224,695 lines with SHA-256
`a4caa5f2ace8c8c8df2a7416e377f278206f0c7da91cee486d659e6d2bbb01b3`.
The [native oracle job](https://github.com/srtdog64/PergyraLang/actions/runs/46933148268)
also passed on revision `9d52ba73f`.

The [Linux push job](https://github.com/srtdog64/PergyraLang/actions/runs/46933148268/job/143654030735)
reported one failure in 81 steps. The language-word implementation
inventory was stale after the compiler and fixture changes. The checked-in
generator refreshed the inventory. The full language-keyword registry
smoke, including the native probe, and documentation quality gate passed
locally with the regenerated file.

## Replace-at-store control for the open field-ownership contract

The forwarding control returns `false` on both a preserve and a publish
path. Both generated-C prototypes retire the prior backing after the new
value is evaluated and immediately before the store. With owned old
Strings, the prototype retires the elements and backing. With literal old
Strings in an allocated array, it retires the backing alone. In both
prototypes the caller finally retires the published owned field. Both
printed `false, kept, false, new` and passed ASan and LSan.

The prototypes are scratch edits to the emitted control. The current
[callee contract](../decisions/2026-11-29_stores_into_handed_storage_are_copied.md)
keeps the original release authority with its owner. An implementation
would need the exact caller-owned field, live generation, compatible
release recipe, and the copy-out edge. Direct use of one caller release
recipe after either exit requires a common recipe for the preserved and
published fields.
