# Current blocker

Owner: Claude lane (GPT root lane's work since 2026-11-19).
Checked 2026-12-26 KST; [published revision and CI](main.md),
[verified combination and open measurements](../evidence/2026-12-25_verified_combination.md).
[Remaining work list](../../agent_work_directives/v1_remaining_work_2026-12-05.md).

## One commit / compiler-scale execution

- PR #10 on the exact tree of `cce152559` passed all 35 PR jobs, including
  codegen and installed-driver fixed-point checks, native oracle, compare
  shards and strict LSan 28 algorithm + 1 contract. External `e25cd555`
  passed 35/35 and strict LSan 34 + 1; current `39c81a47` (40 + 1) is pending. V1/global leak freedom remain open.
- Compiler-source-scale LLVM: two PR #8 attempts were killed (137,
  maximum observed HWM 8,270,776 KiB), without an emitted artifact. The
  cause is unconfirmed. PR #9/10 establish no compiler-scale LLVM pass.
  This is separate from the historical fixed DRV-2 replay, which succeeded
  in both targets at `dd8683aeb` ([run](../evidence/2026-12-24_channels_and_parallel.md#fixed-drv-2)).
  Repeat the full source-scale C/LLVM pair and frozen replay on one current
  exact revision, with exit/status, artifact bytes, time and memory.
- Raw case `tests/cases/raw_view_ownership/node_projection_probe.pgy` (2373)
  exceeded the 30 s bound; 120 s retries reached native-equivalent -6
  status, not a wrong-output result. Keep the ordinary time-budget HOLD.

## Ownership and SoT

- Historical 12/24–earlier ownership risks to revalidate: proofless storage,
  borrowed-only own enum/record release, owned Option return publication,
  kept ref map/Array growth, return provenance and String copies. The
  [active plan](../../agent_work_directives/selfhost_owned_value_lifetime_execution_2026-11-18.md)
  and [O4 directive](../../agent_work_directives/drv2_string_result_ownership_2026-12-13.md)
  own these boundaries; narrow 12/25 fixes are not a global closure.
- Preserve the existing [O5 leak inventory](../evidence/2026-12-06_record_sharing_guard_and_review_repairs.md)
  and [O3/native-refused controls](../evidence/2026-12-24_static_text_and_loans.md#defects-open-in-this-change)
  until fresh exact receipts supersede them. The 12/24 count of 16 default
  LLVM false admissions is historical, not a new census.
- `CompilerRetireArrayStorage`, its caller registry and old `?` operation
  stay until the fixed input is replaced; it still uses them.
- Fresh private memory regression found native refuses the persistent arena's
  explicit `ArrayDropOwnedStrings` after recursive owned-set forwarding,
  while self-host emits it. Owned-element preservation is unproved; never
  execute that native-refused program. Preserve the compile-only negative,
  independently verify the automatic-retirement positive, and close the
  source receipt gap.
- The registry owns fact status; the two historical ACTIVE rows and eleven
  BRIDGE rows in [gates](gates.md) are not closed by scalar/Map private probes.

## Generality

- [Measurements](measurements.md) separates historical 2,746-program sweep
  at `dd8683aeb` from PR8/9's differently sized positive/negative censuses.
  Do not reuse older counts as exact current main coverage.
- Default C round trips remain for unclaimed cases. The [stress admission
  record](../evidence/2026-12-17_general_route_stress_admission.md#sweep)
  describes earlier missing facts; fresh generality and seven non-push gates
  still require revalidation.
- V1 requires both [published goals](../decisions/2026-11-22_v1_stays_two_goals.md)
  on one revision, with actual non-skipped bootstrap and installed-driver CI.
