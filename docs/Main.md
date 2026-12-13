# Pergyra documentation

**New to Pergyra?** [Run your first program](../README.md#quick-start)
or [start in Korean](README_ko.md#빠른-시작). Then try the
[cargo delivery example](../README.md#how-to-read-pergyra-examples) to
see how an intent ties actions in different zones to one outcome.

**Returning to compiler work?** Start with the [current handoff](current_work_handoff.md).
[Project status](truth/README.md) links to the revision and test results.
The [compiler registry](semantics/sot_owner_spine_registry.md) identifies
which part of the compiler makes each decision.

## Functional areas

| I want to… | Start here |
|---|---|
| Look up a declaration or check a type | [Syntax](grammar/01_syntax.md) · [Language design](language/Main.md) |
| Find a working example | [Examples by topic and test coverage](release/65_stable_example_surface_board.md) |
| Use a module | [Standard library](stdlib/Main.md) |
| Understand slots, lifetimes and runtime storage | [Runtime](runtime/Main.md) · [Automatic cleanup](compiler/207_compiler_owned_cleanup_algorithm.md) |
| Coordinate concurrent work | [Async and parallel execution](concurrency/Main.md) |
| Trace a program from source to C or LLVM | [Compiler and ABI](compiler/Main.md) · [Inspect the pipeline](compiler/20_compiler_pipeline_guide.md#6-자주-쓰는-로컬-워크플로) |
| Check what the compiler verifies and what the proofs assume | [Formal semantics](semantics/Main.md) · [AIR](compiler/104_air_compiler_architecture.md) |
| Understand access, unsafe code and sandbox limits | [Security](security/Main.md) |
| Build the compiler with Pergyra | [Self-hosting and bootstrap](self_hosted/Main.md) |
| Investigate a diagnostic, a build failure or performance | [Developer tools](tooling/Main.md) |
| Check the beta requirements | [Release guides](release/Main.md) · [Beta subset](release/107_beta_stable_subset.md) |
| Find an external review the project has checked | [Reviews](reviews/Main.md) |

## Index roles

Use the [full index](INDEX.md) to look up a document by name or number.
The `Main.md` pages suggest reading order. The linked design documents
define each contract, and the manifests and tests specify what runs.
Keep changing results in [project status](truth/README.md).

## Migration rule

Keep each design document in its subject directory. At the top of `docs/`,
keep only the indexes, this guide, the Korean README and the current handoff.
When moving a design document, keep its number and filename. Update incoming
links, scripts, tests and ownership registries in the same change. If they
cannot move together, link to the existing file from the relevant `Main.md`.
