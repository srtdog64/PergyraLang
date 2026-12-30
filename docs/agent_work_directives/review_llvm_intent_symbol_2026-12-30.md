# Review: LLVM source intent and runtime callable identity (2026-12-30)

Status: scoped implementation and review complete; local integration only.
Base: `9d544090348d63fd5b38c1bdbe33e460edd47492` (tree `c498204f62ded2003f7f29782df8706882d71cb4`).
Tested candidate tree: `6f0efb5dbc77359b617c61ecb9b3bffe04b686fd` (nine paths, +105/-15); this review document is added after testing.

## Request and boundary

Emit and resolve selected source intent symbols separately from the existing runtime function registry, using the same symbol identity at declaration, call, and definition. Preserve normal runtime symbols and the existing type and argument-count checks. No RIR/AIR or ownership-rule change.

## Review findings

Independent source review confirmed the selected callable identity, seven relevant LLVM emit/lookup sites, and the argument-count and type guards. The reviewer proposed one ordinary intent collision program and two invalid call variants. The earlier mixed-tree review closed this narrow scope based on its actual run evidence, not the full candidate. At the user's direction the integration owner reran and reviewed each program on the separately isolated current local main.

| Finding / falsifier | Base | Exact candidate | Verdict |
|---|---|---|---|
| `intent_runtime_name_collision/main.pgy` | Native C ok=true, meter=8; LLVM compilation fails | Native C and LLVM ok=true, meter=8, empty runtime stderr | Fixed; registered |
| Wrong argument type | Not measured here | Both C and LLVM reject with type-mismatch diagnostic, no artifact | PASS |
| Wrong argument count | Not measured here | Both C and LLVM reject with declared signature diagnostic, no artifact | PASS |

Native LLVM output declares the runtime float Sin, and both calls and defines the distinct source intent symbol. This is evidence for the selected source intent route, not a claim about arbitrary aliases or future namespace generality.

## Exact local evidence

Ubuntu-C-WSL; `make -j2 CC=gcc LLVM_ENABLED=1 pgy` passed. Baseline binary SHA-256 `41453c9333183ded63d476afca76f77299de7f840c66387207923d9d50dc9a6d`; candidate `31de902394d1b43a469126b9736dcd9521c1aeb982aab8be036a2ebccdf7701e`. Official registered positive 1/1, selected intent family 17/17 (includes new fixture), independent positive 2/2 and invalid calls 4/4. Raw receipts under `.tmp/dot-pure-forward-1930/receipts-intent/`.

Re-run the registered positive with `PGY_BACKEND_COMPARE_CASES=intent_runtime_name_collision bash tests/backend/compare_backends.sh`.

## Verdict

Scoped source review and executable gates pass. Local integration may retain the fix. Published main still has separate CI failures and independent open findings. No hosted CI, full self-host bootstrap, V1 or SoT closure, and no remote publication is claimed. Do not push known-red work.
