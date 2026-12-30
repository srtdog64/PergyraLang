# Exact decimal Float AST projection (2026-12-31)

Base `bb00b4b57f312b624ea5b8e22321ba4de403fd7c`,
tree `7e9af0871307d58db5ee6a4c1611b8eadbc75c68`.

Native compact AST used scientific notation when its number
formatter preferred it; the source parser emitted decimal input
spelling. The remaining accepted ordinary fixture AST difference was
Simplex (1e-06 vs 0.000001, 1e+09 vs 1000000000.0).
The common native AST Float printer now shifts the existing decimal
digits, without rounding or changing the checked number, when the
expanded decimal fits the caller's fixed buffer. Otherwise it retains
the compact spelling. No changes to parsing, type/semantic authority,
Float runtime value, backend emission, or unsupported source surfaces.

Exact code/test tree `3025257e3f73205705bc5c307d0ca875955213b1`.
Native SHA `c9c57f8fceff46abef11765a3c5cf44f3b7ba346430531f3362285f7c4bc5e5a`.
Parser unit suite passes with the existing integral/exact Float test
extended for tiny and large decimal spellings. Independent parsed
double round-trip oracle: 124 inputs, including 16 small/large
capacity-edge cases; zero old and zero new bit mismatches, scientific
spellings 35->10 (out-of-buffer cases retained). The registered 198-row
parser manifest native AST remains unchanged.
Simplex actual native/C-seed/LLVM-seed AST matches, native C/LLVM
runtime before and after identical (10, 1). A separate ordinary
source AST sweep found 1083 fixture paths, 58 excluded by the same
ordinary-only filter, 1025 native-admitted. Old vs new native AST
oracle on unchanged C/LLVM parser source seeds: 1010->1011 exact
each, zero losses. The remaining 14 source refusals per backend
stay unresolved; this is source parsing only, not installed
compiler execution or a full backend parity measurement.
Raw receipts:
`.tmp/dot-pure-forward-1930/receipts-native-decimal-ast-dec31-0342`
and `receipts-ordinary-parser-decimal-dec31-0343`.
Direct maintainer review GO for this bounded numeric presentation
projection only. No full CI, installed self-host or SoT closure claim.
