# Receiver-primary expression statements

Checked 2026-12-31 KST. Source commit `0da5660d531ab89ccfa4461d8990879e1c7176e2`, tree `63b3e307f21c8e8f03c4cde8f024cf130b7a4240`, base `056e53b27c93291c374c44537fcbb1038d908cf2`.

## Objective and owner

Existing expression graph determines the call identity. Reuse the single call-statement classification and graph publication path for existing string, grouped and array literal receiver expressions; remove the duplicated statement finishing logic. Preserve the checked member-call shape requirement, explicit semicolon and downstream semantic decisions. No new keywords, admission overrides or fallback. The parity gate now checks positive receiver-start statements and malformed/read-only refusals on each selected backend.

## Evidence

- Isolated source patch SHA-256 `9a2a310d53de1a803a4abb3fed9d29fee3f25794a98942805ba91ddc130f0bb9`, three files +98/-36. Source review GO for this bounded parser lane. Candidate index tree independently reproduced exactly.
- Root independently replayed both actual focused C component binaries, using the archived input paths: 197/197 prior graph/AST cases exit 0, byte-equal stdout and stderr, all result records and hashes match. Forty-seven controls also matched the archived result records; ten changed from refusal to success with historical native AST stdout equality, fourteen unchanged successes and twenty-three unchanged refusals.
- Changed controls cover literal/group/array receivers, chained and nested calls, index receivers, argument lists, mixed starts and escaped text. The old native build is pinned historical seed SHA-256 `6746f370bc57c5038aa7313ff87d46a9e520eedb561cf842d5960fb2583f288c`, not the current native binary.
- Component probe uses a C-focused build from the historical seed, not an installed self-host driver. Producer input/tree, raw results, probe sources and extracted gate evidence: local `D:/pgy-start-056e-960/HANDOFF.md`.
- Full current C/LLVM parser parity, installed-driver/runtime gates, bootstrap and required remote CI have not run for this tree. Grouped direct calls and discarded standalone reads remain refused where documented in the receipt. No SoT closure or V1 completion is claimed.\n