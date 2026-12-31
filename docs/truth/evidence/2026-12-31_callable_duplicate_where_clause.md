# Repeated ordinary callable where clauses fail before replacing constraints

Checked December 31, 2026 KST. Source commit `9253c05cb33b6fe522cd1eeab3cb8504466649e1`, tree `dd6be7ec536f56d9f8fd8c2a3a4ffa7558f81339`, base `9e2aeccccec629a01cda1d947109f029e535da0b`. Patch SHA-256 `eb01e43c17e041bd47093995f76ceec7b0807f03b04630f6a7c66fa9e868a00b`. Independent source review GO and exact staged tree.

The existing callable declaration parser can read a complete where clause. A second where previously overwrote the first. It now refuses that duplicate at the existing declaration-clause diagnostic and leaves the existing one-clause comma and combined-bound grammar unchanged. Four production lines, two registry reject fixtures and the registration lines. No new AST kind, type semantics, runtime/ABI/ownership or fallback.

Root replayed all 22 direct and 21 registry fixtures on pinned native/original/candidate focused tools (129 runs); each status and raw stdout/stderr hash matches the archived comparison. Eight direct previously missed duplicate refusals and two new registry negatives corrected. Prior 198 fixture rows (197 unique) all original source and raw output hashes and stderr sizes match. Independent reviewer verified the source pins and cap 521/600, script 86. The patch is independent of the other, unmerged domain candidate. Local evidence `pgy-function-where-127-ewsv455j` receipt; historical native and C-focused source tools only.

No full matched current C/LLVM/installed driver, runtime, LSan, remote CI or registry SoT row closure claim.
