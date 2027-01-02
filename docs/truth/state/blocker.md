# Current blocker

Owner: Claude ([decision](../decisions/2027-01-01_claude_takes_the_remaining_work_back.md)).
Checked 2027-01-02 KST.
[Published jobs](main.md) · [Local measurements](measurements.md) ·
[V1 work list](../../agent_work_directives/v1_remaining_work_2026-12-05.md) ·
[Native release plan](../../agent_work_directives/native_value_release_plan_2027-01-01.md)

## Decided meanings that no leg has yet

- A `match` payload is an independent value
  ([decision](../decisions/2026-12-29_open_loop_variable_value_or_name.md)).
  Default LLVM still lends it. Native and `for` variables follow the decision.
- Native must refuse an enum payload read whose variant is unproven, and the
  reads of freed storage
  ([enum](../evidence/2027-01-01_main_builds_itself_again.md#found-and-left-open),
  [storage](../evidence/2027-01-01_receivers_and_shared_arguments.md#found-and-left-open)), as the default
  routes do.

## Values that nobody releases

This is [V1's first condition](../decisions/2027-01-01_no_leaks_is_the_first_v1_condition.md).
In a [sample of 400 programs](../evidence/2027-01-01_leak_baseline.md), 132 are
clean on all four legs and 207 on both default legs.

**Native comes first.** Numbers, texts, records, Arrays with what they hold,
object fields and tagged values are [released value by value](../evidence/2027-01-02_native_part_object_and_tag_release.md), and the owner's game leaves nothing. 633 of the 7,053 programs still leak on C. Maps and tuples are next, then lists, queues, sets and channels.

Each holder now has [its own storage](../evidence/2026-12-28_one_storage_one_holder.md),
so a place can release by its type at exit unless it only borrows. The default
legs' [release plan](../../../src/self_hosted/compiler/owned_storage_release_plan_owner.pgy)
still leaves these out, largest first:

1. Arrays of records whose String or Array field is read through an element.
2. The value inside an `Option`, `Result` or enum.
3. Fields of classes and subjects.
4. `Array<String>` locals bound again, and partial handovers to an `own` formal.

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
