# Review: native C early scalar and built-in Slice forward declarations (2026-12-30)

Status: scoped implementation and review complete; local integration only.
Published base: `b63acc44513fbd4007a65cc2986982fbd9d2646b` (tree `2af627da0e7f463270ab392d04335d2431d49a1a`).
Tested candidate source tree: `07e146295a964cf0ba44707f593089bc27c7d4cc` (four paths, +56/-5). This review document is added after the source tests.

## Request and boundary

A class method may call an ordinary function whose primitive or built-in Slice signature is declared later. Use the canonical primitive-to-C mapping and the runtime-declared built-in Slice rows in the shared forward policy. Keep user nominal enums ordered after their declarations; do not admit arbitrary generic types early. No ownership or self-host route changes.

## Independent review findings

The independent reviewer checked the primitive mapping, early declaration order, the six built-in Slice cases, and nominal shadow screening and proposed two additional programs: wide Long/Float Slice (4294967297, 2.250000), and a user Result enum (7). Scoped source and observed-runtime verdict was PASS on the previous mixed source tree; no broader publication verdict was given. At the user's direction, the integration owner reran these exact programs and reviewed the separate pure-base patch, without changing the reviewer's findings or treating other open reviews as closed.

| Finding / falsifier | Base | Exact candidate | Result |
|---|---|---|---|
| `class_forward_scalar_slice/main.pgy` | C exit 1: implicit AddLong/FirstInt and conflicting declarations; LLVM 7, 9 | Both 7, 9; stderr empty | Scoped fixed; regression registered |
| Independent wide-slice | Not measured here | C and LLVM 4294967297, 2.250000; C prototypes lines 33–35 before call lines 64/74 | PASS |
| Independent nominal-shadow | Not measured here | C and LLVM 7; Result typedef line 37 before Decide prototype 55 and call 64 | PASS |

## Exact local execution

Ubuntu-C-WSL, GCC and LLVM 18. Both baseline and candidate rebuilt from their exact archives with `make -j2 CC=gcc LLVM_ENABLED=1 pgy`. Baseline compiler SHA-256 `0e5d1c3fe4e0640311bcd809efe3bf4ca86323090dbbba7dbc60ad5ead795c49`; candidate `41453c9333183ded63d476afca76f77299de7f840c66387207923d9d50dc9a6d`. The baseline C failure is reproduced with the exact same fixture, while baseline LLVM already succeeds. Candidate official native backend comparison 1/1; class and Slice family selection 74/74 (including the registered new fixture); independent probes 4/4 runtime passes. All measured stdout matched expected and relevant stderr was empty on the candidate. No correctness claim outside this scope.

Raw receipts preserved under `.tmp/dot-pure-forward-1930/`. Re-run the registered case with `PGY_BACKEND_COMPARE_CASES=class_forward_scalar_slice bash tests/backend/compare_backends.sh`.

## Verdict

Scoped source review and exact-base executable gates pass. Local integration may retain the verified fix. Published main CI remains red at the earlier checkpoint, with independent open findings for separate work. No hosted CI success, full bootstrap, SoT closure, or remote publication is claimed by this document. Do not push known-red work.
