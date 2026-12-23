# Tasks on the general routes · 2026-12-23 KST

Both general routes run `spawn`, `await` and `Cancel` for routines that take
and give back numbers, Bools and Strings. They refused every such program
before. Tree: WSL `/root/d26`, `fb86241cb` on `1df7b6274`.
[Directive](../../agent_work_directives/tasks_general_route_2026-12-23.md)

## What a task owns

The start function copies each String argument into the task's block, and the
run function frees the copies after the routine returned. The starter can
therefore release or rebind the text before the await
(`text_released_before_await`). A result that may name an argument is copied
before those frees (`mixed_result`, `text_parameter_result`).

## Gate

`direct_mir_task_call_owner.sh` runs 27 programs on general C and LLVM
under ASan and LSan, 27 of them without a leak, and refuses 11:
an Array, record or `ref` argument, an Array or `Option` result, a builtin as
a task, a handle kept in an Array, a record or a second binding, and a `Void`
result that is awaited as a statement.

Native refuses some of the admitted programs: a routine that returns its
String formal cannot be spawned there ("required return backing relation is
incomplete or stale"), and neither can two spawns in one expression. Their
expected output was checked by hand against the program text.

## Two drivers over the sweep list

On general C and on LLVM, 29 programs that were refused now print what native
prints, without a leak or a memory error, and one that is endless by design
is built. Nothing else changed. 58 emitted C programs ran under
ThreadSanitizer without a warning.

## Still open

- `extern` routines, aggregates and `RemoteFuture` as listed in the directive.
- The lane of `spawn blocking` is missing from the MIR expression graph.
- A program that ends in `Exit` while tasks run leaves their storage to the
  process exit.

## Integration

One battery ran on the last commit of this landing. Its record and the fixed
DRV-2 replay are in [the release deletion run](2026-12-23_compiler_without_manual_releases.md#integration).
