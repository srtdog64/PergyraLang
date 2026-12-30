# Remove obsolete parser primitive classification (2026-12-31)

Base `ad429acdc89b055d2d264f7988194e32b777510e`, tree
`22169c60ca152ff46aa810c2c9d97641e634cd8a`.

The complete tracked-source search for `IsPrimitiveType` returned one
unexported declaration in `type_name_owner.pgy`, no callers. Its old
comment claimed that a hardcoded primitive list classified intent
parameters. The current parser emits neutral bindings; the existing
`intent_parameter_resolution_owner.pgy` classifies these from the composed
subject/zone declaration inventory. The unused classifier is removed, not
replaced by a second authority. No existing binding semantics change.

Candidate tree `95fb094c5fc4d8ac2cd53d4268f3b43a8365a182`: 20 source lines
removed. The exact new parser seeds C and LLVM build. C SHA-256
`8455a5eeeccad9106e73a5a34ea649081bda6b0359e55425a931ca792f55e814`;
LLVM `2b1a76784be4b70ab0d58bfa75d10de85d540d12a3905db3e74f576ab14ebfcf`
is byte-identical to the prior LLVM parser seed. The same 198 manifest
rows (197 unique) produce native-equal AST on both prior and both new
seeds, zero losses. The original logistics root remains byte-identical
to the native AST on both new seeds. Keyword registry gate passed.
Raw evidence: `.tmp/dot-pure-forward-1930/receipts-parser-dead-classifier-dec31-0225`.

Direct maintainer review: GO for this bounded removal only. No installed
driver, performance improvement, whole SoT row, or published CI claim.
