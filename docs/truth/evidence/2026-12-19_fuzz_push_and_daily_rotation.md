# Generator fuzz on push and a daily seed · 2026-12-19 KST

Follows the [four-leg fuzz](2026-12-19_four_leg_backend_fuzz.md). Until
this change only the weekly `Platform full` ran the gate: three fixed seeds
of 12 and one seed of 12 taken from the run number.

## Change

- `scripts/ci_push_linux_steps.sh`: the `self-host-gates` shard of push CI
  runs `make fuzz-backend-parity-matrix-test-smoke`, the three fixed seeds
  (1, 42, 1001) of 12 cases on all four legs and the sanitized C legs.
  That shard took 12.8 of its 30 minutes in
  [run 50430996612](https://github.com/srtdog64/PergyraLang/actions/runs/50430996612).
  The seeds are fixed, so a push's result does not depend on which seed ran.
- `.github/workflows/fuzz_rotation.yml`: every day at 18:00 UTC, or on a
  manual dispatch with a seed, one Linux job builds the native compiler and
  the installed driver (`make self-host-compiler`) and runs the campaign
  target with 120 cases on the UTC date as the seed. A failure there is a
  defect already on the tested commit. The log prints the seed and count,
  and the preserved work directory is uploaded for 14 days.

## Runs

WSL Ubuntu 24.04, gcc 13.3.0, native `pgy` and the readiness-28 slice-1
test driver (the compiler code of `aad91369c`).

| Run | Result | Wall time |
|---|---|---:|
| `make fuzz-backend-parity-matrix-test-smoke` with the admitted prebuilt pair, as the push shard runs it | 3 seeds of 12 pass | 75 s |
| Seed 20261219, 120 cases, as the daily job runs it | pass | 184 s |

The daily workflow itself has not run yet. Its build step is the command
`ci-push-linux` uses when it builds the pair instead of admitting one.
