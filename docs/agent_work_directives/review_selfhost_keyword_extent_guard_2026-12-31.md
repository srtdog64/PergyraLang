# Generated reserved-keyword extent guard (2026-12-31)

Base `0fde24682e130345ee2e11e88213f62d213f5a96`, tree
`10889d0315259b580ae9ecbdcd66c97b7b16657b`.

## Change and ownership

The reserved compatibility lookup compared every identifier against 71
reserved spellings. The registry generator now emits an extent predicate
before each exact spelling comparison, ordered by length. Every spelling
and debug identity still originates in the single existing registry. The
reserved spellings are ASCII; an exact spelling match therefore cannot
be excluded by the length predicate. No independent keyword list, new
semantic authority, admission change, or backend-specific policy.
An earlier nested grouping exceeded the existing 250-line projection cap
and was discarded. This projection counts 230 lines; no cap was raised.

## Exact candidate evidence

Code tree `b0d27aabfc9c13233a5cb559195ba41feafdfd42`.
Native binary SHA-256
`dfae2c079df094642b6baf9dd656f514f1868034f494515210e5f7ff8036b1f0`.
Fresh parser C/LLVM source seeds: 198/198 manifest rows (197 unique)
each match native and the previous seeds, zero losses. Fresh lexer C/LLVM
source seeds: 18/18 comparisons, all nine registered inputs including
all reserved keywords, match both native output and committed expectations.
Official keyword registry smoke and preparation size gate pass.

Five alternating matched pairs, same native compiler, same inputs,
83 strings (71 registered reserved and 12 controls), 50,000 loops:

| Component | C old / new | LLVM old / new |
|---|---|---|
| Keyword lookup median wall | 0.57 / 0.10 s | 0.57 / 0.10 s |
| Keyword lookup median CPU | 0.58 / 0.10 s | 0.57 / 0.10 s |
| Keyword lookup median RSS KiB | 1992 / 2008 | 2112 / 2112 |
| Parser root median wall | 0.20 / 0.19 s | 0.19 / 0.18 s |
| Parser root median CPU | 0.16 / 0.15 s | 0.14 / 0.13 s |
| Parser root median RSS KiB | 93036 / 93092 | 93760 / 93848 |

All keyword checksum outputs and parser root AST hashes matched. The
5.7x component result is not a claim of 5.7x compiler speedup. The
short full parser-root benchmark is noisy; no whole-compiler claim.
Raw logs: `.tmp/dot-pure-forward-1930/receipts-keyword-length-dec31-0255`
and `receipts-keyword-lexer-dec31-0257` in the same directory.
Direct maintainer review: GO for this generated projection only.
No installed-driver, full bootstrap, remote CI, or additional SoT row
closure claimed.
