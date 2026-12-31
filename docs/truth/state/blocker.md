# Current blocker

Owner: Claude ([decision](../decisions/2027-01-01_claude_takes_the_remaining_work_back.md)).
Checked 2027-01-01 KST.
[Published jobs](main.md) · [Local measurements](measurements.md) ·
[V1 work list](../../agent_work_directives/v1_remaining_work_2026-12-05.md)

## Decided meanings that no leg has yet (first after `main` is green)

- A method changes a field only through `inout self`
  ([decision](../decisions/2026-12-29_open_class_method_changes_a_field.md)).
  Today `self.hp = self.hp - 1` is accepted on all four legs and the caller
  sees nothing. `inout self` loses the write on native C, crashes the native
  LLVM build, and is refused by self-host.
- A plain `for` variable and a `match` payload are independent values
  ([decision](../decisions/2026-12-29_open_loop_variable_value_or_name.md)).
  On native a write to `rows[0].items[0]` still shows through the loop
  variable.
- Native must refuse an enum payload read whose variant is unproven, as the
  default routes do ([found](../evidence/2027-01-01_main_builds_itself_again.md#found-and-left-open)).

## Values that nobody releases

In the [random programs](../../audits/random_program_weak_points_2026-12-28.md)
92 to 96% of the runs that ended normally left memory behind. Memory is judged
alone: zero leaks and zero double frees, whatever native does.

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

- The AST round trip of default C still serves 1,334 of the 1,838 programs
  it admits. The general MIR emitter accepts 1,177 of them and refuses 157.
  Calls of `extern "C"` functions (62) are admitted now, except `inout`
  parameters; the other 95 refusals have about 25 causes. When none is
  left, the round trip is deleted.
- Do not add `direct_mir` routes for single program shapes. Delete each one
  when the general emitter covers its programs.

## Source requests

The installed driver compiles the whole driver from source within 14 GiB
([figures](measurements.md#whole-driver-from-source)). The margin on LLVM is
small. Largest live values at its peak: the source facts kept beside the
admitted program, and texts inside `Option` results of the MIR writer.

Both [V1 goals](../decisions/2026-11-22_v1_stays_two_goals.md) require one
published revision with all required jobs actually executed. The SoT registry
still owns fact status.
