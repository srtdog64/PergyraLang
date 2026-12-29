# Current blocker

Main integration owner is GPT ([decision](../decisions/2026-12-29_gpt_continues_the_remaining_work.md)).
Checked 2026-12-29 KST. Open candidates and their order:
[handoff](../../agent_work_directives/native_and_selfhost_handoff_claude_to_gpt_2026-12-29.md).
[Published jobs](main.md) · [Local measurements](measurements.md) ·
[V1 work list](../../agent_work_directives/v1_remaining_work_2026-12-05.md)

## Values that nobody releases

The user put leaks first after the merge. In the
[random programs](../../audits/random_program_weak_points_2026-12-28.md)
92 to 96% of the runs that ended normally left memory behind, and native
leaks as well. Memory is judged alone: zero leaks and zero double frees,
whatever native does.

Each holder now has [its own storage](../evidence/2026-12-28_one_storage_one_holder.md),
so a place can release by its type at exit unless it only borrows. The
[release plan](../../../src/self_hosted/compiler/owned_storage_release_plan_owner.pgy)
still leaves these out, largest first:

1. Arrays of records that hold a String or an Array.
2. The value inside an `Option`, `Result` or enum.
3. Fields of classes and subjects.
4. `Array<String>` locals bound again, and partial handovers to an `own` formal.
5. Natively: copies the checker lands in plain locals, and pushed literals.

The fuzz generator counts a leak as a failure once these are closed.

## Routes that must go

- The AST round trip of default C is back for 298 programs that the general
  MIR emitter refuses. Calls of `extern "C"` functions (62 programs) and
  `let x = extern()` (13) are the first group to admit. Delete the round trip
  when the last program is covered.
- Do not add `direct_mir` routes for single program shapes. Delete each one
  when the general emitter covers its programs.

## Source requests

The installed driver compiles the whole driver from source within 14 GiB
([figures](measurements.md#whole-driver-from-source)). The margin on LLVM is
small. Largest live values at its peak: the source facts kept beside the
admitted program, and texts inside `Option` results of the MIR writer. The
second group belongs to the release work above.

Both [V1 goals](../decisions/2026-11-22_v1_stays_two_goals.md) require one
published revision with all required jobs actually executed. The SoT registry
still owns fact status.
