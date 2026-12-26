<p align="center">
  <img src="assets/branding/PergyraLangLogo_256.png" alt="Gyri - Pergyra Mascot" width="180" />
  <br/>
  <sub>Meet <strong>Gyri</strong>, the Nautilus.</sub>
</p>

<h1 align="center">Pergyra</h1>

<p align="center">
  <em>An intent-first systems language with C and LLVM backends.</em>
</p>

<p align="center">
  <a href="docs/README_ko.md">한국어</a> ·
  <a href="#quick-start">Quick start</a> ·
  <a href="docs/language/01_intent_first_design.md">Intent-first design</a> ·
  <a href="docs/grammar/01_syntax.md">Syntax</a> ·
  <a href="docs/Main.md">Guides</a> ·
  <a href="docs/INDEX.md">Documentation index</a>
</p>

> 개발자가 즐거워야 유저도 즐겁다.

Small programs can start with a function and a few values. When a task
spans several parts of a system, an `intent` ties the steps, permissions
and outcome to one purpose.

Take [a cargo delivery](examples/logistics_intent_probe/intents/logistics_intents.pgy).
The loading zone records what was staged. The delivery zone records what
arrived. In `RouteCargo`, delivery succeeds only when the destination
has received cargo. The same declaration names the actions that can undo
each step.

**Pergyra is in experimental alpha.** Check the [beta subset](docs/release/107_beta_stable_subset.md)
before relying on a feature. For work in progress, see the
[current blocker](docs/truth/state/blocker.md) and [test results](docs/truth/state/gates.md).

## Quick start

> **The self-hosted compiler is still under development.** `pgy` uses it by
> default. The cargo delivery example and the examples with `parallel` or
> `pin` currently run only with the native compiler. Use `--native-pipeline`
> for those examples.

On Linux, install Bash, GNU Make, GCC (C11), Clang, the LLVM development
libraries and OpenMP. The [Linux CI workflow](.github/workflows/ci.yml)
lists the packages. From the root of the repository, run

```bash
make all
./bin/pgy examples/hello.pgy --run -v
```

Look for `Hello, Pergyra!` between the build messages. The `-v` flag shows
the compiler commands. Here is the code in [hello.pgy](examples/hello.pgy).

```pergyra
func Main() -> Void {
    Log("Hello, Pergyra!");
}
```

Next, run `./bin/pgy examples/basic.pgy --run`. In [basic.pgy](examples/basic.pgy),
the loop computes the tenth Fibonacci number. The second line reads `fib(10)=55`.

<details>
<summary>Build options, including Windows and WSL</summary>

`make all` builds the native compiler, the compiler written in Pergyra
and their language servers. The launcher calls the self-hosted driver by
default. The separate `make all-with-tests` target builds the native
compiler, its language server and the test binaries.

- The [Makefile](Makefile) enables LLVM by default. For a C-only build,
  use `make LLVM_ENABLED=0 all`. To select C for one run, add `--backend=c`.
- On Windows, use a native MSYS2/MinGW toolchain. See [platform checks](#platform-checks).
- On WSL under `/mnt/`, the Makefile can place binaries under `TMPDIR`.
  To keep the paths above, use `make BUILD_DIR=build BIN_DIR=bin all` in
  a Linux-only checkout.

For stale build output, see [build troubleshooting](docs/tooling/91_build_troubleshooting.md).

</details>

## How to read Pergyra examples

The [logistics example](examples/logistics_intent_probe/) currently requires
the native compiler. The self-hosted parser stops at the comma in the
`requires` clause of the `stage` step. The program writes
`examples/logistics_intent_probe/results.txt`.

```bash
./bin/pgy examples/logistics_intent_probe/main.pgy --native-pipeline --run
```

Find `[Intent] RouteCargo ok=true` in the output. The trace records the
`stage` and `handoff` steps. To see why the delivery succeeded, start with
the condition in `RouteCargo` and follow the declarations it uses.

| Question | Where to look |
|---|---|
| When has the delivery succeeded? | [`RouteCargo`](examples/logistics_intent_probe/intents/logistics_intents.pgy) checks `delivery.received > 0`. Its `stage` and `handoff` steps each name a compensation action. |
| Which parts run together? | [`LogisticsWorld`](examples/logistics_intent_probe/world.pgy) activates the loading and delivery zones. Its `Route` function calls `RouteCargo`. |
| Where can the courier act? | [`LoadingZone`](examples/logistics_intent_probe/zones/loading.pgy) and [`DeliveryZone`](examples/logistics_intent_probe/zones/delivery.pgy) declare participants and their authority. |
| Who can undo a step? | The [`Courier` subject](examples/logistics_intent_probe/subjects/units.pgy) defines `RollbackPrepare` and `RollbackDelivery`. |

In [intent-first design](docs/language/01_intent_first_design.md), start
with the task and work out which declarations it needs. The compiler tracks
which facts belong to each `intent` declaration. A shared name or equal
return value alone cannot establish that two facts belong to the same
intent. Permission to act requires a separate check.

<details>
<summary>How that reading order relates to the compiler</summary>

```text
teaching / reading order: intent -> world -> zone -> subject
host / lowering order:    subject-core
```

At runtime the `subject` holds state and provides actions. The compiler
derives proof strategy, execution choices, materialization and ABI details
where possible. You can inspect those decisions in diagnostics and IR.
The [Intent audit](docs/audits/2026-09-05_intent_graph_semantic_audit.md)
distinguishes the checks that ran from the remaining work in the self-hosted compiler.

> **Intent는 ‘프로그래머의 의도’를 주석처럼 표현하는 것이 아니라, 여러 compiler fact가 동일한 목적에서 발생했다는 귀속 관계를 보존하는 정적 identity다.**

</details>

<a id="example-trust-levels"></a>

## Which example should I try?

Start with the [example guide](docs/release/65_stable_example_surface_board.md).
The [example tests](tests/repo/example_contract_smoke.sh) use the native
compiler. The default self-hosted driver can still reject a program these
tests cover. The commands below name the compiler path where it matters.

| To explore | Open |
|---|---|
| Values and control flow | [hello.pgy](examples/hello.pgy) and [basic.pgy](examples/basic.pgy) |
| Domain models | [Logistics](examples/logistics_intent_probe/), [order analytics](examples/order_analytics/), [battle](examples/battle_simulator/) and [biome simulation](examples/biome_simulator/) |
| Views and exports | [Subject, object and transfer object](examples/subject_object_tobject.pgy) |
| Resource lifetimes | [Slots](examples/slots_simple.pgy), [resource scheduling](examples/resource_scheduler_async_probe/) and [`own/ref` forwarding](examples/ownership_forwarding_probe/) |
| Explicit and inferred clauses | Compare the two forms of an [intent](examples/intent_contract_pair_minimal.pgy), [authority](examples/authority_contract_pair_minimal.pgy) or [transfer](examples/transfer_contract_pair_minimal.pgy). |

The slot example uses `parallel`, which currently requires the native compiler. Run
`./bin/pgy examples/slots_simple.pgy --native-pipeline --run`.
It prints `100` from the scoped slot and `30` after adding the values of
two slots written in parallel.

[wasm_hello](examples/wasm_hello/) uses `--emit-c` and an optional Emscripten
link to reach a WebGL host. The `pgy.render.webgl` module is post-beta work.
[party_system_demo.pgy](examples/party_system_demo.pgy) and
[world_roster_city.pgy](examples/world_roster_city.pgy) are design sketches.
Use the [syntax reference](docs/grammar/01_syntax.md) for supported forms.

## Basics

Save each snippet in its own file in the repository root. Run it with
`./bin/pgy filename.pgy --run`, replacing `filename.pgy` with the name of
your file. Some examples below specify a different command.

### Variables

`let` gives a value a fixed binding. Use `var` when the binding changes.
Here only `i` changes, so the loop prints the greeting twice.

```pergyra
func Main() -> Void {
    let name: String = "Pergyra";
    let count = 2;
    var i = 0;
    while i < count {
        Log("Hello, " + name + "!");
        i = i + 1;
    }
}
```

### Functions

`Add` returns an integer. `Main` passes it to `Log`, which prints `7`.

```pergyra
func Add(a: Int, b: Int) -> Int
{
    return a + b;
}

func Main() -> Void
{
    Log(Add(3, 4));
}
```

### Control flow

Try tracing [`Fibonacci`](examples/basic.pgy) with `n = 3`. The function
returns immediately for `n <= 1`. Otherwise each pass through the `while`
loop adds the previous two numbers. Starting from `0` and `1`, the next
two values are `1` and `2`.

<a id="slot-is-explicit-resource-boundary-not-hello-world"></a>

### When to use a slot

Ordinary values, arithmetic and logging need no slot. Use `Slot<T>` when
a resource has a lifetime you must manage. [DemoWith](examples/slots_simple.pgy)
uses `with` to release its slot at the end of the block. `DemoParallel` uses
`ClaimSlot`, `Write`, `Read` and `Release` to manage two slots explicitly.

`SecureSlot<T>` adds token checks. `DeviceSlot<T>` represents access to a
device resource. A pinned view gives code a particular access mode for
the duration of the pin. See [a complete write-view example](tests/cases/slot_contract/positive/secure_token_and_view/main.pgy).

The compiler checks which transitions are legal. At runtime a slot handle
checks its generation, token, release state and pin state. The
[slot audit](docs/runtime/118_slot_model_rigor_audit.md) explains the scope
of these checks.

## Declaration keywords

Start with `struct` and `enum` for data and `func` for behavior. In the
[language word tiers](docs/language/language_word_tiers.generated.md),
those are first-tier words. Use the other declarations when you need
to express who can act on state or how a value crosses a boundary.

| Keyword | Use it for | Example |
|---|---|---|
| `struct` | Plain data stored by value | A pair of coordinates |
| `class` | A value that can have methods | [`TimerSpec`](stdlib/timer.pgy) holds a timer's settings |
| `subject` | An actor with identity, state, actions and functions | [`Courier`](examples/logistics_intent_probe/subjects/units.pgy) prepares and delivers cargo |
| `vessel` | State managed inside a subject | [`CargoState`](examples/logistics_intent_probe/subjects/vessels.pgy) tracks claimed and delivered quantities |
| `object` | An internal view | [`CourierView`](examples/logistics_intent_probe/zones/surfaces.pgy) exposes the courier's progress |
| `tobject` | A snapshot to publish or transfer | [`DispatchPacket`](examples/logistics_intent_probe/zones/surfaces.pgy) carries the dispatcher's report |

A `subject` has identity and its methods receive a reference to `self`.
A `class` has value semantics. In [`DeliveryZone`](examples/logistics_intent_probe/zones/delivery.pgy),
compare `refresh courierView` with `publish dispatchPacket`. A world can
observe a refreshed view without publishing it.

## Domain modeling

Follow the cargo example from [`RouteCargo`](examples/logistics_intent_probe/intents/logistics_intents.pgy)
to the declarations that make its steps possible.

### Ability + role

[`Routable`](examples/logistics_intent_probe/subjects/abilities.pgy) declares
`RouteMark`. [`CourierRoute`](examples/logistics_intent_probe/subjects/roles.pgy)
implements that ability for `Courier`.

### Zone + subject action

[`LoadingZone`](examples/logistics_intent_probe/zones/loading.pgy) requires the
courier to have the `Routable` ability. The [courier](examples/logistics_intent_probe/subjects/units.pgy)
defines the actions that change its own state, including `Prepare` and `Deliver`.

### World

[`LogisticsWorld.Route`](examples/logistics_intent_probe/world.pgy) passes
both zones, the courier and the dispatcher to `RouteCargo`.

### Relation + effect

Compare [`RouteLink` and `CargoSeal`](examples/logistics_intent_probe/zones/layers.pgy).
A relation connects two endpoints, here a courier and a dispatcher.
An effect applies to a bearer, here the courier. The compiler checks the
zone's links against the declared endpoint types.

## Intent

In [`RouteCargo`](examples/logistics_intent_probe/intents/logistics_intents.pgy),
the `handoff` step calls `delivery.Receive(3)`. Look at the clauses around
that call. They specify when the step may start and what to do if it fails.

| Question | Clause |
|---|---|
| Who acts? Who approves the action? | `who` names the actor. `authorized by` names the approver. One participant may fill both roles. |
| Where does the action run? | `where` identifies the zone type and `using` selects the instance. |
| Which abilities must the actor have? | `requires` lists the requirements. |
| What happens on success or failure? | `on:` calls an action. `compensate:` names the action available for rollback. |
| Which conditions apply? | `pre`, `post`, `guard`, `invariant` and `expect` express checks around a step. |
| How are conflicts handled? | `exclusive` or `concurrent` sets the policy. `priority` sets scheduling priority. |

Compare [`PatrolVerbose` and `PatrolCompressed`](examples/intent_contract_pair_minimal.pgy).
Both call `hero.Guard()`. The second reuses the matching action contract.
Write clauses explicitly when the context is ambiguous or the boundary
needs to be visible. The example's `Main` prints its name. To see an intent
actually run, follow [`world.Route()`](examples/logistics_intent_probe/main.pgy)
and the calls to `IntentLastTrace()` and `IntentHistoryCount()`.

A step can also call another intent. In [the checkout example](examples/composite_intent_orchestration_compressed.pgy),
`ProcessOrder` calls `FulfillOrder` through `intent:`. The latter reserves
stock, charges the buyer and ships the parcel.

## Built-in collections

Both compilers support this example on C and LLVM. Save it as `collections.pgy`
and run `./bin/pgy collections.pgy --run`. It prints `42`, `10`,
`1` and `2` on separate lines. None of these collections needs an import.

```pergyra
func Main() -> Void {
    var table: HashMap<String, Int> = MapNew();
    MapSet(table, "key", 42);
    Log(MapGet(table, "key"));

    var items: List<Int> = ListNew();
    ListPush(items, 10);
    Log(ListGet(items, 0));

    var pending: Queue<Int> = QueueNew();
    QueuePush(pending, 1);
    Log(QueuePop(pending));

    let values: Array<Int> = [1, 2, 3];
    let view: Slice<Int> = values.Slice(0, 2);
    let owned: Array<Int> = SliceCopy(view);
    Log(ArrayLength(owned));
}
```

The last number is the length of the copy. `view` borrows the first two
elements of `values`. `SliceCopy(view)` creates an independent `Array<T>`.

For arrays, use `ArrayPush`, `ArrayPop` and `ArrayLength`. The
[collection example](examples/collections_closure_probe.pgy) also shows
`SetNew`, `SetAdd`, `SetHas` and `SetSize`. Use `SetRemove` to remove an item.

## Standard library (`use`)

Save this as `timer_demo.pgy`. On LLVM this example currently runs only
with the native compiler. Use `./bin/pgy timer_demo.pgy --native-pipeline --backend=llvm --run`.
On C you can use the self-hosted compiler with `./bin/pgy timer_demo.pgy --backend=c --run`.

The [timer module](stdlib/timer.pgy) adds a 250 ms delay to the start time
of 1,000 ms. At 1,100 ms the program
prints `150`, the number of milliseconds remaining.

```pergyra
use timer;

func Main() -> Void {
    let poll = TimerAfter("poll", 1000L, 250L);
    Log(TimerRemaining(poll, 1100L));
}
```

For a complete application using a timer, see the
[device adapter example](examples/iot_device_adapter_probe/main.pgy).
The [factory example](examples/fsm_factory/) shows how to model a state machine.

## Naming convention

| Target | Style | Example |
|--------|-------|---------|
| Keywords | lowercase | `let`, `func`, `subject` |
| Types / Built-in functions | PascalCase | `Player`, `ToString`, `MapSet` |
| Local variables | camelCase | `playerHp`, `eventCount` |
| Constants | UPPER_SNAKE | `MAX_HP`, `TILE_SIZE` |
| File names | snake_case | `battle_zone.pgy` |

See the [naming guide](docs/grammar/03_naming.md) for the full conventions.

<a id="what-is-pergyra"></a>

## What the compiler checks

### Ownership and resource lifetime

For ordinary values, the goal is **ownership-based automatic memory
management**. The compiler determines when to move a value, when a copy
must be independent and where to release storage after its last use.
This model uses no tracing garbage collector.

The [Rocq proof](docs/semantics/27_ownership_clean.md) covers admitted,
terminating programs in a core language. The compiler implements cleanup
on [specific paths](docs/semantics/ownership_lifecycle_implementation_boundaries.md).
See [what still blocks the full compiler program](docs/truth/state/blocker.md)
before assuming every string or collection follows that model.

### Device access

A `Region` establishes where an address lies. An operation also needs
permission, a live lease and the right access mode. Declaring an intent
cannot grant access. The `DeviceSlot<T>` implementation checks machine
facts and the declared host simulation window. Testing memory-mapped I/O on
physical hardware requires a separate check. The
[machine-layer contract](docs/semantics/proofs/MachineLayerCore.md)
explains the model and why `Grant` and `Region` are outside beta user syntax.

### Inspect the compiler

The installed compiler can show domain contracts (`DIR`) and the control
flow and cleanup the backends consume (`MIR`). An LLVM build can also
write LLVM IR to `hello.ll`.

```bash
./bin/pgy examples/hello.pgy --dir
./bin/pgy examples/hello.pgy --mir
./bin/pgy examples/hello.pgy --emit-llvm -o hello.ll
```

To inspect the native compiler's normalized program (`HIR`), resource and
authority rules (`RIR`), or verification evidence (`AIR`), select that
pipeline explicitly.

```bash
./bin/pgy examples/hello.pgy --native-pipeline --hir
./bin/pgy examples/hello.pgy --native-pipeline --rir
./bin/pgy examples/hello.pgy --native-pipeline --air
```

[AIR](docs/compiler/104_air_compiler_architecture.md) checks whether the
implementation matches the declared intent. The native compiler uses the
result to validate decisions such as what a parallel block can capture.
Both backends generate code from MIR and the verified plans. The
[pipeline guide](docs/compiler/20_compiler_pipeline_guide.md) shows where
each check runs.

### Check ownership cleanup

The collection-field ownership gate compiles each fixture through the general
MIR route to C and LLVM, runs it under AddressSanitizer,
UndefinedBehaviorSanitizer and LeakSanitizer, and compares its output. It also
checks that the fixtures the compiler must refuse are refused on both backends
without overwriting an earlier output. It needs `clang` and the self-hosted
driver `bin/pgy-self-driver` (`make self-host-compiler`).

```bash
bash tests/self_hosted/parity/ownership/collection_field_cleanup_owner.sh
```

To look at one program, emit its MIR and C with the driver, then compile and
run the C. `loop_view.pgy` prints `0`, `1`, `1`, `1`, `1` and `-1`.

```bash
mkdir -p .tmp
driver=./bin/pgy-self-driver
fixture=tests/self_hosted/parity/fixture/collection_field_cleanup/loop_view.pgy
$driver --emit-mir-json-verified "$fixture" -o .tmp/loop_view.mir.json
$driver --mir-json-backend=c .tmp/loop_view.mir.json -o .tmp/loop_view.c
clang -g -O0 -fwrapv -fno-strict-aliasing -fsanitize=address,undefined \
  -fno-omit-frame-pointer -Isrc -Isrc/runtime -pthread -x c .tmp/loop_view.c \
  -lm -o .tmp/loop_view
ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 UBSAN_OPTIONS=halt_on_error=1 \
  .tmp/loop_view
```

The ownership stress test covers 18 programs with loops and one
[explicit `Clone` example](tests/self_hosted/parity/fixture/formal_element_copy_stage1/explicit.pgy).
The loops combine nested records, collections, String copies, recursive
`inout` calls and `defer`. The test runs both C and LLVM through the default
driver and directly from verified MIR. For each program the driver accepts,
the test checks stdout and exit status against native C and runs the
sanitizers. Four more programs read a String after the Array has freed it.
All four routes must reject each of them with a borrow diagnostic.

The [baseline](tests/cases/ownership_cleanup_stress/baseline.tsv) records
which programs each route accepts and how many bytes it leaks. The test
fails on a memory access error, a different result, a lost admission or
refusal, or an increase in leaked bytes. Existing leaks can still pass.
See the [results by route](docs/truth/evidence/2026-12-26_ownership_review.md#stress-measurements).

```bash
bash tests/self_hosted/parity/ownership/ownership_cleanup_stress_owner.sh
```

<a id="surface-trust-policy"></a>

## What the beta covers

Use these labels when reading the [beta contract](docs/release/107_beta_stable_subset.md).
A parser accepting a construct is only the first check.

| Label | What you can rely on |
|---|---|
| `stable subset` | Syntax, semantics, runtime, C, LLVM, diagnostics, regression tests and documentation must agree for the listed cases. |
| `explicit reject` | The compiler must diagnose unsupported combinations, such as unsupported map keys. |
| `beta-out-of-scope` | A design or experiment carries no beta commitment. |

<details>
<summary>Which features are in scope?</summary>

The foundation covers primitives, `func`, `let`, control flow, basic callable
values, `Option`, `Result` and collections. The core design includes `intent`,
`world`, `zone`, `subject`, `relation`, `effect`, `projection`, `authority`,
`handoff`, visibility and exports. `intent` coordinates a task. `parallel`
expresses work that can run concurrently.

| Area | Covered cases | Outside the beta commitment |
|---|---|---|
| [Generics](docs/language/04_generic_design.md) | Exact types, ability bounds, multiple bounds and default type arguments on supported declarations, calls and module uses | Generalized higher-kinded types and Functor or `fmap` abstractions |
| `own/ref` | Anchored slot handles and the checks for provenance and escape on supported paths | Universal ownership rules. Unsupported combinations must fail explicitly. |
| Collections | `Array<T>`, local borrowed `Slice<T>` and `SliceCopy`, `List<T>`, `Set<T>`, `HashMap<String, T>`, `HashMap<Int, T>`, `HashMap<Long, T>` and `HashMap<Bool, T>` | Arbitrary key types |
| Runtime queries | `last / history / active / recent` | Richer timelines across instances and deeper provenance queries |

The [module taxonomy](docs/stdlib/99_language_module_taxonomy.md) distinguishes
`pgy.core`, `pgy.foundation` and `pgy.execution`. Fibers and coroutines handle
suspension and scheduling. Coverage for `spawn`, `async`, `await`, `select`,
`channel`, cancellation, class conveniences and functional combinators
depends on the [manifest](docs/stdlib/language_module_manifest.json) and
[test cases](docs/stdlib/language_module_cases.json). `QubitSlot`, `ClaimQubit`,
`Measure` and `Entangle` remain `v2 / experimental`.

The [readiness checklist](docs/release/100_beta_readiness_checklist.md)
covers control flow, dataflow, AIR, DAG metadata, runtime propagation, ABI
ownership and backend agreement. The [earlier report](docs/release/98_beta_closure_readiness_report.md)
is a historical snapshot. For public claims, check the [slot audit](docs/runtime/118_slot_model_rigor_audit.md),
[language comparisons](docs/language/119_pergyra_lineage_positioning.md)
and [capability audit](docs/release/120_vision_and_capability_audit.md).

</details>

### Failure behavior

Recoverable failures, including timeouts and remote failures, should be
visible as `Bool`, `Result<T>` or runtime state the caller can query.
An internal compiler or runtime fault should surface as an internal error
or panic.

The [panic contract](docs/runtime/105_runtime_panic_contract.md) covers
access through a released slot, an invalid token, ownership violations,
out-of-bounds array or slice access and broken runtime invariants such as
a null participant or null self. Calling `Unwrap(result)` on `Err` or
`UnwrapOption(option)` on `None` also stops execution.

## Project structure

| Directory | What to look for |
|---|---|
| [`src/lexer/`](src/lexer/) and [`src/parser/`](src/parser/) | Tokens and syntax trees |
| [`src/semantic/`](src/semantic/) | Type checking and slot analysis |
| [`src/compiler/`](src/compiler/) and [`src/pgy_driver.c`](src/pgy_driver.c) | The native compiler and command line |
| [`src/self_hosted/compiler/`](src/self_hosted/compiler/) | The compiler written in Pergyra |
| [`src/codegen/`](src/codegen/) and [`src/runtime/`](src/runtime/) | Backends and runtime library |
| [`examples/`](examples/) and [`docs/`](docs/Main.md) | Programs and guides |
| [`editors/`](editors/) and [`assets/branding/`](assets/branding/) | Editor extensions and Gyri artwork |

## Testing

Pick the check that covers your change. For instance, `make example-test-smoke`
runs the native example suite with C by default. To compare both backends
on the same examples, use an LLVM-enabled build and run

```bash
PGY_EXAMPLE_BACKENDS="c llvm" make example-test-smoke
```

For the latest recorded results, see [test results](docs/truth/state/gates.md)
and the [revision and CI status](docs/truth/state/main.md).

<details>
<summary>Build and regression targets</summary>

Choose individual commands from this list. `make rebuild` cleans the
build and binary directories before building again.

```bash
make all-with-tests            # Build compiler plus test binaries
make test-all                  # Run the frontend/runtime regression bundle
make test-semantic             # Semantic analysis
make test-transpile            # C backend
make llvm-test-backend-compare # C/LLVM parity
make rebuild                   # Clean + rebuild the default compiler/LSP binaries
```

For narrower tests, choose the matching target.

```bash
make test-transpile
make test-abi
make llvm-test-backend-compare
make example-test-smoke
make ir-pipeline-test-smoke
make fmt-test-smoke
make stdlib-test-smoke
make package-module-resolver-test-smoke
make unicode-policy-test-smoke
make observability-schema-test-smoke
make memory-concurrency-model-test-smoke
make tooling-conformance-test-smoke
make dogfood-webgl-test-smoke
```

</details>

### Platform checks

| Platform | How the repository checks it |
|---|---|
| Linux | `make ci-linux` runs C and LLVM regressions with a native Linux toolchain. |
| Windows | `make ci-windows` targets `windows-latest` with `msys2/setup-msys2` and native MinGW. It rejects plain Linux GCC. LLVM checks require a working `llvm-config --libs core`. A `C:/Program Files/LLVM/lib` directory alone is insufficient. |
| macOS | `make ci-macos` runs C preflight checks. LLVM parity remains outside the beta commitment. |

<details>
<summary>ABI regression cases and earlier test results</summary>

`make test-abi` checks propagation in several places. `make llvm-test-backend-compare`
also compares runtime results and zone lifecycle behavior.

| Behavior | ABI cases |
|---|---|
| World state and projections | `world_fixpoint_abi`, `projection_chain_abi`, `zone_frontier_abi`, `intent_authority_snapshot_abi` |
| Handoffs | `handoff_projection_frontier_abi`, `handoff_world_state_frontier_abi`, `handoff_layer_state_frontier_abi` |
| Embedded projections | `world_embedded_projection_abi`, `world_embedded_method_projection_abi`, `world_embedded_branch_projection_abi` |
| Embedded actions | `world_embedded_action_frontier_abi`, `world_embedded_action_pool_frontier_abi` |

The April 2026 README at `1ef381949` recorded
`test-semantic 2146 passed`, `test-transpile 670 passed`, `make test-abi`,
ABI pipeline integration (`196 passed`), `make test-all`, `make llvm-test-smoke`
and `make llvm-test-backend-compare` (`43/43` cases).

That work shared LLVM declaration and receiver lookup, reduced expected
test output on stderr and corrected MinGW diagnostic formatting. Bounded
updates to world state, zone lifecycles and projections removed declaration
order dependencies on the covered paths.

</details>

## Editor support

Open a `.pgy` file in VS Code with the [language extension](editors/vscode-pergyra/)
for highlighting (`source.pergyra`) and the [language server client](editors/vscode/)
for diagnostics. The [workspace settings](.vscode/) point to the local
compiler and language server. On Windows they select an MSYS2 UCRT64
terminal. Press F5 to run either extension in an Extension Host.

## GitHub language recognition

[`.gitattributes`](.gitattributes) declares `linguist-language=Pergyra`.
GitHub can apply that label once [Linguist](https://github.com/github-linguist/linguist)
recognizes the language. The [submission checklist](docs/tooling/96_linguist_submission.md)
covers samples, grammar extraction, colors and usage evidence.

## Documentation

- [Guides by task](docs/Main.md) · [Documentation index](docs/INDEX.md) · [한국어](docs/README_ko.md)
- [Syntax](docs/grammar/01_syntax.md) · [Grammar](docs/grammar/02_grammar.md) · [Naming](docs/grammar/03_naming.md)
- [Design vision](docs/language/00_vision.md) · [Language assessment](docs/release/18_language_status.md) · [Example guide](docs/release/65_stable_example_surface_board.md)
- [Shorter declarations](docs/language/61_surface_compression_examples.md) · [Authoring pain points](docs/language/58_keyword_authorship_pain_points.md) · [Proposed changes](docs/language/59_authoring_surface_compression_plan.md)

## License

BSD 3-Clause License. See [LICENSE](LICENSE).
