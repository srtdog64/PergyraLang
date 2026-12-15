# Main CI repair and the String result release proof

Observed on 2026-12-15 KST in WSL `Ubuntu-C-WSL` (16 CPUs) and on GitHub
Actions. Nine commits on top of `6d8c281d2`:

| Commit | Change |
|---|---|
| `26ad82ce1` | Rocq proof of who releases a String result pushed into an owning Array, its audit, the refusal explanation extraction and its OCaml driver ([directive](../../agent_work_directives/drv2_string_result_ownership_2026-12-13.md), [receipts](2026-12-13_string_push_receipts.md), [proof run](2026-12-14_string_return_rocq.md)) |
| `0eb6641ca` | `DirectMirOwnedExpressionLeftEdgeRetires` and `RightEdgeRetires` name the retirement bits the C and LLVM HashMap, List, Set and Queue owners and the LLVM expression owner test |
| `b53a1df42` | LLVM nominal registration order moved out of `llvm_register.c` into `llvm_register_nominal_order.c` |
| `5b72a634b` | `ast_text_inventory_owner.pgy` back within its line limit |
| `8ba378993` | The List shadow gate expects the general route's refusal of a List local without its ABI type |
| `226db0006` | The route refusal receipt gate takes its three examples from owners that still refuse |
| `5480fb1ba` | The DRV-2 driver gate checks the general route's List and Set emission |
| `ae409e6d3` | The machine layer probe reads each call's root from its graph instead of a second copy of the root list |
| `35e84b4e1` | The M:N executor gate reads all of `nm`'s output |

`26ad82ce1` and `0eb6641ca` are the user's work, copied unchanged from
the `D:` checkout except that `owned_expression_temporary_owner.pgy` was
compressed to its cap of 61 counted lines. The SHA-256 of each `.v` file
equals the value in the proof run record.

## Why main was red

Push CI on `6d8c281d2`
([49389520131](https://github.com/srtdog64/PergyraLang/actions/runs/49389520131))
failed in `self-host-bootstrap-linux`, in the step that runs the seed-side
gates. `self-host-installed-driver-cli-mode-test-smoke` reported
`float-arith text leg was not refused`: the receipt gate used three Float
programs as examples of a route refusal, and the Float landing made the
general route compile them. `226db0006` replaces them with a builtin call
(`Clamp`), a String popped from an owning Array and a class receiver passed
by value. The installed driver refuses each with exit 1, no `.ll`, empty
stderr and the typed receipt; native compiles and runs all three (10, 0, 4).

`build-macos-c-only` was cancelled because no hosted macOS runner was
acquired. `self-host-fixed-point-join-linux` was skipped behind the red job.

## Why Platform full was red

`Platform full` on `23ac5bfa9`
([49218719404](https://github.com/srtdog64/PergyraLang/actions/runs/49218719404))
predates the floating and release landing.

1. `test-inc-size` on all three platforms: `llvm_register.c` had 746 lines
   and `ast_text_inventory_owner.pgy` 702 against the general limit of 699.
   Fixed by `b53a1df42` (616 and 139 lines) and `5b72a634b` (698).
2. The Linux and Windows driver shards and macOS
   `self-host-preparation-platform-test-smoke`: the List shadow gate expected
   the old route's missing-type message. The general route owns List locals
   and refuses the inner local by name at local projection. Fixed by
   `8ba378993`, which accepts only the new message.

## Gaps in local validation

`make ci-push-linux` does not run the seed step of `self-host-bootstrap-linux`
(five make targets and the record field Array ABI gate) or any Platform full
shard. The receipt gate and the List shadow gate failed only there. The
integration script now runs the five targets with `make -k`, the record
field gate and the Platform driver shard.

The driver shard stops at its first failure. Each of the eleven List, Set
and Queue fixtures was then run on its own
(`PGY_SELFHOST_DRIVER_MIR_FIXTURE_FILTER`, both backends). Nine passed. Two
checked emitted C text that the landing had changed:

- `list_shadow_scope_metadata`: the general route names the two bindings
  `pgy_local_0` (`PgyList_String`) and `pgy_local_1` (`PgyList_Int`), not
  `items`.
- `loop_collect_distinct_set`: a Set definition now builds the new value in
  `pgy_owned_next_1`, releases the old one and stores the new one, and call
  arguments carry casts.

`5480fb1ba` checks those shapes, including both drops. The C the driver
emits for a fixture is the same on the `c` and `llvm` lanes.

## Integration on `226db0006`

| Check | Result |
|---|---|
| Codegen bootstrap | `gen2 == gen3`, 132,582 lines, 1,053 s |
| `make ci-push-linux` all | 163 steps passed, 4,386 s |
| Sanitizer jobs, runtime `Now`, scalar widening | passed |
| Full driver bootstrap | `gen2 == gen3`, 243,057 lines, 1,794 s |
| CI seed-step targets (`make -k`, five targets) | passed, 648 s |
| Record field Array ABI gate | passed |
| Native oracle emission | 861,331 lines, 984 s |
| Bootstrap policy corpus (the join job's gate) | 3 of 3 in subset |
| Sweep, 2,028 natively admitted programs | C equal 1,541, LLVM equal 1,278, the same as `b1be49bae` |
| Platform driver shard | failed on the List shadow emitted C, fixed by `5480fb1ba` |

## Platform full on Linux, run locally

On `5480fb1ba` the Platform driver shard passed: 20 body fixtures and 285
MIR fixtures on the `c` and `llvm` lanes, 2,839 s. `make ci-linux` ran with
the Platform job's settings (`PGY_CI_SELF_HOST_MODE=prebuilt`,
`PGY_CI_PLATFORM_PARITY_MODE=contract-only`) and a driver and LSP built from
the codegen seed as the toolchain job builds them. Five of 99 steps failed.

| Step | Cause | Outcome |
|---|---|---|
| `test-sandbox-gates` | No OpenSSL headers on the local machine | Local only; the step passed on `23ac5bfa9` in CI |
| `self-host-replacement-frontier-installed-test-smoke`, `self-host-preparation-contract-test-smoke` | `make` on WSL left `bin/pgy.exe` beside `bin/pgy`; the installed-driver gates chose it and then required `pgy-self-driver.exe` | Local only; both passed with `bin/pgy.exe` removed |
| `formal-semantics-test-smoke` | The installed driver could not compile the machine layer probe | Fixed by `ae409e6d3`; the step passed |
| `parallel-production-contract-test-smoke` | `nm \| grep -q` under `pipefail`: grep exits at the first match and `nm` dies of SIGPIPE. One run in eight failed locally | Fixed by `35e84b4e1`; the M:N executor gate passed |

The probe kept its root list inside its expression graph and again beside
it, so one value named the same storage twice. Drivers from earlier
integrations bound the change: main's `4717da2c0` and the Float operator
slice compile the probe; `2067dc402`, after the copy landing (`8cf70d196`),
does not. The probe's MIR from the newer driver has five more `Clone`
expressions than the older one's, all on `MachineProbeProgramGraph(Clone(graph), root_ids)`.
The copy is right. The installed driver's default C route, the AST round
trip, cannot emit a `Clone` of a value that holds an Array of records and
stops with `CODEGEN ERROR: array kind code requires ...`. The probe no
longer shares the storage. The round trip was not widened: it is the route
to delete, and a program with that shape stays refused on it.
