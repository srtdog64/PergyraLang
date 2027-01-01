# 2027-01-01: programs that leak nothing are V1's first condition

Decided by: the user, on 2027-01-01 ("V1 조건에 누수 넣자", "누수가 1조건임").
It adds a condition to [V1 is two goals](2026-10-14_v1_scope.md) and comes
before the others.

## Rule

A program the compiler admits releases everything it allocates, with no manual
release in its source. Ownership automation is not done while this fails.

It holds on all four legs: native C, native LLVM, default C and default LLVM.
The user makes the game in Godot, ports it to Pergyra on native C, and then
tests it again with the self-hosted compiler. Native leaks are therefore fixed
before the leaks of the default legs.

## Why

Automatic cleanup is the reason the language tracks ownership. The conditions
in `AGENTS.md` counted refusals and admitted programs only, so work went to
admitting programs and placing copies, and releasing came later. The
[2026-12-29 decision](2026-12-29_v1_ir_authority_and_general_self_host_closure.md)
asked for zero leaks, but the requirement never reached those conditions and
no leak run over the corpus is recorded.

## How it is measured

The Claude lane chose these checks. The user may change them.

1. **At exit.** LeakSanitizer reports nothing for every program the native
   compiler admits and that returns from `Main`. A program that ends through
   `Exit(code)` is outside, because `Exit`
   [skips cleanup](2026-11-15_main_int_result_is_exit_status.md).
2. **While running.** A program that repeats a step ten times as often has the
   same peak memory when the data it keeps does not grow. A game loop may
   never return from `Main`, so the check at exit cannot see its growth.
3. **On new programs.** The fuzz generator counts a leak as a failure. The
   corpus alone hides everyday shapes.
4. **Together with safety.** Double frees and reads of freed storage stay at
   zero under AddressSanitizer. Refusing a program that ran before does not
   fix its leak.

The [first measurement](../evidence/2027-01-01_leak_baseline.md) is the
baseline.

## What already has a rule

A String from fixed text is copied when it moves into storage that is released
([Ownership Clean 5.4](../../semantics/27_ownership_clean.md#54-drop-and-copy-glue)).
The plan for native is
[here](../../agent_work_directives/native_value_release_plan_2027-01-01.md).
