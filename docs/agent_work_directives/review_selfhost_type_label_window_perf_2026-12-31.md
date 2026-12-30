# Written generic argument label window copy (2026-12-31)

Base `67fc5316ffb4537f7b23a188c400b3577690daf0`,
tree `b3233bfa695994f89868176e236cc6d350a5e88c`.

The existing label projection copies the prefix before the first
generic opener. It previously allocated and concatenated each byte,
repeatedly measuring the string. Use the existing byte-oriented
StringIndexOf and SubstringWithLen operation to copy the same window
once. No new label semantics or ownership policy; the older callback
label discrepancy is intentionally unchanged.

Code tree `2f74b2e7a78e648e514455f1e5c652d60ab35bf7`.
Native SHA `2c072b9ac72d225795997ab344f5749f5964855b2eedb835a21e941ffe961d19`.
Fresh C/LLVM source seeds, all 396 registered manifest comparisons,
946/956 ordinary source sample before and after, no losses. Existing
type boundary controls 8/8, malformed14/14, empty hold2/2 and older
label discrepancy4/4 unchanged. Keyword and preparation size pass.

Five alternating matched pairs, same compiler flags and input.
Each synthetic declaration contains nested generic types and a 123-byte
type identifier. Both seeds retain exact native AST bytes on these
inputs.

| Workload | C old/new wall | LLVM old/new wall | C old/new RSS KiB | LLVM old/new RSS KiB |
|---|---:|---:|---:|---:|
| 250 declarations | 0.01 / <0.01 s | 0.01 / <0.01 s | 16608 / 7664 | 16472 / 7580 |
| 1000 declarations | 0.05 / 0.02 s | 0.05 / 0.02 s | 58348 / 22576 | 58200 / 22420 |
| Real parser root | 0.19 / 0.20 s | 0.17 / 0.17 s | 93636 / 93496 | 94236 / 94096 |

The 1000-declaration workload is 2.5x faster by short wall-clock
medians, with approximately 61% less peak RSS. The real parser root
has identical old/new AST hashes; an existing native-root AST
difference remains and is not fixed here. Root timing is effectively
unchanged; no whole-compiler speed or leak-free claim. Receipts include
the synthetic input files and full timings, not just summary values:
`.tmp/dot-pure-forward-1930/receipts-type-label-perf-dec31-0337`.
Direct maintainer review GO for this measured, equivalent copy
optimization. No installed self-host or SoT closure claim.
