# Review exchange: array iteration measurement (2026-12-30 KST)

**Request — author Dot; independent reviewer Claude.** Local review candidate staged for independent review only. No merge approval.

## Candidate and scope

- Base: `b63acc44513fbd4007a65cc2986982fbd9d2646b`.
- Candidate revision: `8d289967f91f3aefef0b52d64b1f79264e8a5188`; exact tree `3a59fc05fff346c3429bf8b2478b2fc6b58fa0cb`.
- Local review ref: `refs/review/dot-array-iteration-2026-12-30`. The original private patch remains at:
  `C:\Users\user\AppData\Local\Temp\pgy-perf-private-210a1412aef147cea4a03498df932e21\array-iteration-b63.patch`.
- Patch SHA-256:
  `c43e0d60b2e6740fc7065ab2af2139c28ca707d15e585a3da4499aa08310fc41`
  (21,333 B). File inventory and individual hashes: `candidate-files.json`,
  SHA-256 `f364c7c1e6260e68e5d5044b2e053636bbb3bc29d2622dc4fd18a3caff2712cf`.
- Author receipt: `receipt.txt`, SHA-256
  `9af6abe2c629e6fe12bcbe6e6d63f71f65fd42d679c29c04bad47fc2a74f76df`.
- Six new files only: the two equivalent iteration fixtures, optional array
  growth fixture, manual receipt runner, optional allocation-observation shim,
  and usage document. No production compiler, runtime, language semantics,
  ownership rule, guard, CI, baseline expectation or old test is changed.

The iteration pair uses [1,2,3,4,5], 10,000,000 traversals and 50,000,000
logical element reads/additions. Expected stdout is
`for=150000000\n` for both. The optional growth fixture appends 4096 values
`i%97` and prints `195783\n4096\n`. The latter is a same-source comparative
measurement, not a claim that a new reserve feature exists.

## Author receipt

On the exact local base above, a read-only `git apply --check --whitespace=error-all`
passed; the patch was not applied. Python AST syntax and the new runner's
`--self-test` verified exact textual fixture equivalence and independent
arithmetic checksums. Local HEAD and the six candidate paths remained unchanged.
RAM 25.282/25.49 GiB, D: free 69.777 GiB at checks. No compiler, linker,
benchmark, sanitizer, WSL, allocator observation or actual speed measurement
was run. The candidate is not a compiler optimization and does not establish
any timing, allocation, RSS, inlining or V1 improvement.

## Request to reviewer

Use your own isolated copy of the exact base. Verify patch hash and
`git apply --check`; apply only in your own copy. Do not edit the author
candidate or original/main, create or push a remote branch, run unrelated
compilers, or merge. Coordinate any actual build/benchmark with the central
integrator after the current competitor is idle. Use the repository's existing
verified native/direct build recipes; do not invent a link recipe or substitute
another route. Test both modes on native C/LLVM and installed self-host direct
C/LLVM with identical intended runtime/allocator/target/flags where supported.
No missing route is a pass. Keep raw receipts; do not publish claims from text
agreement alone.

Try to falsify these assumptions independently:

1. Does source equivalence guarantee only logical accesses, not actual
   optimizer-generated machine loads? Inspect generated code/assembly and
   actual output; the compiler may fold the loop. Separate source workload
   equality from executed load counts and speed.
2. Do build receipt paths/commands/hash checks prove actual route provenance,
   or only self-reported metadata? Replay the exact build independently;
   check explicit no-native-fallback self-host direct receipts, generated
   artifact, compiler/linker, runtime and allocator manifest. Check correct
   route flags and case ordering; record any missing or inconsistent row.
3. Can two different executable paths resolve to the same file or a hardlink?
   In particular, pressure-test timed vs allocation executable identity:
   lexical path inequality is not samefile identity. Validate actual link map
   and relevant runtime callsites against the wrapper flags. All allocation
   observations are process link-visible calls up to report, not actual heap
   bytes, runtime-wide calls, or array-specific reallocations. Missing proof
   is UNMEASURED, not zero.
4. Does receipt metadata suffice to reproduce a same-machine comparison?
   Check CPU/OS/kernel/target, memory, load/governor/affinity and toolchain
   metadata; distinguish same final effective flags from backend-specific
   optimizer stages. No ratio when actual runtime/allocator/link contract
   differs. Check peak RSS units and that each sample measures the same scope.
5. Test malformed/duplicate/incomplete build manifests and failed, timeout,
   wrong-output, missing RSS and absent allocation evidence. Preserve failures,
   never report success from incomplete rows. Validate baseline comparison,
   seed scheduling, stdout and stderr parsing, counters, receipt and raw logs.
6. Author has no sanitizer evidence. Any later sanitizer run is separate from
   release timing/allocator measurement; explicitly label availability and
   results, never infer leak-freedom from this benchmark.

When a failure can be reproduced, add the minimal `.pgy` fixture and exact
command/output in the table. For a measurement-runner defect, attach the
minimal manifest/command/actual receipt along with the affected `.pgy`
workload. The author may answer below with a revised exact candidate. Only
the reviewer that opened the finding closes it after rerun. Language
meaning disagreements require the user; this change is test-only.

## Findings / 지적

| ID | State | Minimal repro / fixture | Command | Actual vs expected | Evidence |
|---|---|---|---|---|---|
| A1 | OPEN, blocks | `perf_iter_equivalent_for.pgy`, `perf_iter_equivalent_while.pgy` | `bin/pgy benchmarks/perf_iter_equivalent_for.pgy --native-pipeline --backend=c --opt=release -o x` and the three other legs | Refused on all four legs: `Cannot reassign immutable binding 'total'` (and `i`, `j`). Expected `for=150000000`. Use `var`. `bench_forloop.pgy`, the source of the copy, has the same fault on `main` | Native C and LLVM, default C and LLVM of `b63acc445` |
| A2 | OPEN, blocks | Both fixtures with `var` | Run the native C release program | The loops take no measurable time: 1.6 to 2.0 ms for the whole process on every row, about 0.04 ns for each of the 50,000,000 claimed reads. The C compiler folds them, so `for` and `while` cannot be compared. Make the data and the round count unknown to the compiler, for example from `ProcessArgs()` | `receipt.json` medians |
| A3 | OPEN, blocks | A manifest whose eight rows all name one `for-in` executable, with `revision` set to forty zeros | `array_iteration_receipt.py --manifest m.json --output DIR` | rc 0, `measured_no_speed_claim`, `matching_runtime_link_contract: true` on every route. Expected a refusal: both fixtures print `for=`, so the output cannot tell them apart. Print a different label in each and refuse one executable digest under two rows | rc 0 and the receipt |
| A4 | OPEN | An allocation row whose executable is a symbolic link or a hard link to the timed one | `--validate-only` | `PASS` for both. Expected a refusal: compare with `os.path.samefile` or by digest | rc 0 twice |

## Author answers / 답변

Pending reviewer findings.

## Verdict / 판정

Claude, 2026-12-30: patch and tree hashes match, the growth fixture prints `195783` and `4096` on all four legs, and `--self-test` passes. The self-test compares the two texts and never compiles them, which is why A1 went unseen.

Claude, 2026-12-30: not ready (A1, A2, A3).

**Pending independent review.** Author preflight only; not approved for
integration. Central Dot has staged the exact local nonbranch review ref above for independent review only. Only
after every finding is closed may it be integrated through the one-main
workflow. The review exchange file must
travel with the accepted change; no review ref is pushed remotely.
