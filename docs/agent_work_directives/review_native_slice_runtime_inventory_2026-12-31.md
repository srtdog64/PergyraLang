# Review: shared native runtime Array/Slice inventory (2026-12-31)

Base main `d2bb07803ffc2707dbaddedfac8baee2b51f12a6`, code tree
`0fb19cf66c240f1d3a3a6042ad66ebf5093bf96b`.
Candidate code tree `22d36eb2c9a07e308e943125c323e61537dfee7c`.
Direct root author/review as requested, not an independent review.

The runtime instantiated six built-in Array/Slice element suffixes in
`pgy_runtime_builtin_storage_inline.h`. Native C early forward-declaration
policy separately spelled the same six names. A new macro inventory in
`pgy_runtime_builtin_array_types.h` owns the existing six rows, consumed by
both runtime instantiation and C forward admission. No new type, ABI layout,
ownership rule or runtime operation is introduced. The order of runtime
instantiation is unchanged. Unknown, nested and nominal-shadow cases keep
their existing admission checks. This removes one duplicated inventory, not
the full ABI-layout SoT bridge.

## Verification

- Compiler preprocessing expands the same six C type pairs: Int/int32_t,
  Long/int64_t, Float/float, Double/double, Bool/bool and String/char*.
- Strict C syntax-only check passes; native C/LLVM incremental build passes.
- An ordinary class forwarding all six Slice types to later functions
  compiles and runs through both native C and LLVM: six lines of `3` in each,
  empty stderr. Explicit Double-typed scalar elements are used; an
  Array<Float> literal is still correctly refused for Array<Double>.
- Official existing class/slice regression family: 8/8.
- Language keyword registry: pass.
- Exact diff check passes. Candidate native SHA-256:
  `22e554eae7315998dc9255b842b2211e2b366a91d8eb00918f9f8eaecd659f31`.

Raw receipts and the scratch six-type matrix are preserved under
`.tmp/dot-pure-forward-1930/receipts-slice-inventory-dec31-2/`.

Scoped GO for local integration. The full 1,083 native comparison receipts
belong to the prior code tree, not this candidate. Installed self-host,
strict LSan, full remote CI, and full ABI-layout SoT closure remain unverified.
No known-red publication.
