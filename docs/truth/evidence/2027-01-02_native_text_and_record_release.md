# Native releases texts and records value by value (2027-01-02)

Second landing of the
[native release plan](../../agent_work_directives/native_value_release_plan_2027-01-01.md),
after [number Arrays](2027-01-01_native_number_array_release.md). It serves
[V1's first condition](../decisions/2027-01-01_no_leaks_is_the_first_v1_condition.md)
on native C and LLVM. It also takes in two patches another worker made for the
owner's game.

## What changed

- The plan that released number Arrays now covers local texts, records, and
  values that no name takes, such as the text inside `Log("a" + name)`. One
  unknown statement no longer turns off the other releases of its function.
- A store releases what it replaces: a local, a field of a record, and a field
  of an `inout` record when every caller owns that place. The new value is made
  first, and it is copied when another holder still has it.
- A `for` variable and a `match` payload are values of their own
  ([decision](../decisions/2026-12-29_open_loop_variable_value_or_name.md)).
  A write to `rows[0].items[0]` no longer shows through the variable. The copy
  is made only where the program could see the difference.
- A function that changes an Array or record it was given took a copy first.
  It now changes the argument in place when no caller releases what it passes,
  and a result that only looks into such an argument is returned as it is. Both
  copies had no one to release them. In the compiler's own driver they took
  13.6 GB, more than the 14 GB limit of the bootstrap leaves.
- A call may take a copy of an argument because another argument of the same
  call changes its source. That copy now stays as long as the result leads into
  it. Before this rule one generated program read the copy after its release.
- A `defer` body reads its names where the body runs. The checker judged a
  borrowed text where the `defer` was written, so a later write could free it
  first. Such a read now takes a copy, or is refused when none can be made.
- A parameter that one branch assigns again may still be the caller's value on
  the other branch. A join of the two is never released.
- The plan is written beside the MIR blocks in its own table. A native MIR with
  releases in straight-line code is readable by the self-host driver again.
- From the first patch: the texts of `ReadFile` and `Join` are released. The
  patch kept a receipt beside each operand. The plan already had a place for
  such values, so only the two makers and the tests were taken.
- From the second patch: a zone or a vessel built inside another constructor
  tells the flow analysis which arguments it holds. Without that, the game
  stopped at 463 errors. The patch also gives a cast its type, reads the fields
  of `self` in a role from the subject, and names the record in a `Slice` on
  both backends.

## Measurements

The programs of the repository, compiled with the native compiler of
`98330e036` and with this one, and run under AddressSanitizer and
LeakSanitizer.

| Native | Programs | Refused by both | Same code | Changed | Leaking before | Leaking now |
|---|---|---|---|---|---|---|
| C | 7,012 | 1,563 | 3,554 | 1,870 | 1,584 | 662 |
| LLVM | 7,012 | 1,617 | 3,516 | 1,855 | 1,672 | 680 |

The last two columns count among the changed programs. 1,397 of them leave
fewer blocks on C, and 1,504 on LLVM.

No program has a new memory error. Twenty-five read freed storage with the old
compiler. Twelve of those now run clean and print what they should, and eleven
are refused because a deferred body reads a text that was freed before it
runs. The other two are under "Found and left open". The other programs that
print something else are the cases of the loop variable decision and two that
vary from run to run. No program that ran correctly is refused. Eleven run on
native for the first time, `examples/campaign_graph_fsm` among them.
Sixteen programs leave a few more blocks than before. Each now makes a copy
that the meaning asks for, and the holder of the copy has no release yet: an
enum payload, a map, a class field, or an Array of records.

The [sample of 400](2027-01-01_leak_baseline.md#at-exit-over-the-corpus), with
the same source on every side:

| Backend | Clean at the baseline | After number Arrays | Now |
|---|---|---|---|
| Native C | 205 | 240 | 289 |
| Native LLVM | 209 | 243 | 294 |

Peak memory of one step at 100,000 and 1,000,000 repetitions, C and LLVM alike:

| Step | Before | Now |
|---|---|---|
| An `Array<Int>` local beside a text | 5, 33 MB | 2, 2 MB |
| A write to a record field beside a text | 5, 33 MB | 2, 2 MB |
| A method call on a class value beside a text | 5, 33 MB | 2, 2 MB |
| A `defer` block beside a text | 5, 33 MB | 2, 2 MB |
| A text local assigned again | 5, 33 MB | 2, 2 MB |
| A text returned by a function | 5, 33 MB | 2, 2 MB |
| A String field of a record assigned again | 5, 33 MB | 2, 2 MB |
| An Array of records with a String | 13, 109 MB | 13, 109 MB |
| `xs[0] = text`, `xs[0] = Enemy(...)` | 5, 33 MB | 5, 33 MB |
| A method that replaces a field of a class or a subject | 5, 33 MB | 5, 33 MB |

All four cases of the game's `watch_array.pgy` stay flat, `packet` included.

The whole game, without the 129 manual `ArrayDrop` calls it carries, over ten
recorded days on C and LLVM: every save and every output matches. The longest
day, `clash`, leaves 22.8 MB in 65,769 blocks. 18.7 MB of that is one Array of
records in the path search. Arrays of records are the next landing.

## Checks

- The full driver bootstrap ends at `gen2 == gen3`, and so does the codegen
  bootstrap. Both ran at `e757dbaad`. At `34658ee60` the compiler still
  emitted the same C for the driver. The two commits after that change `match`
  guards and `defer` bodies, and the driver has neither.
- The four push shards of CI, 243 steps, run locally on the last commit. Three
  steps went over a time limit. One of them passes when it runs alone. The
  other two compile a large probe in 240 and 120 seconds, which this machine
  does not reach with the published compiler either. The last CI run finished
  the first of them in 162 seconds. This compiler takes 9 percent longer for it.
- The native unit suites and every native ownership gate, with the new gates
  `local_text_release_smoke.sh`, `local_record_release_smoke.sh` and
  `deferred_read_copy_smoke.sh`. The two release gates take each release out
  again and expect the leak report. `raw_view_memory_bridge_smoke.sh` needs
  Rocq, which is not installed here.
- `function_param_flow_summary_smoke.sh`, which no CI job runs.
- 2,742 programs through the installed driver on C and LLVM: no difference
  from the published driver. Nothing under `src/self_hosted` changed.
- 480 generated programs over arrays, records, texts, loops, methods and
  `inout` parameters, run under AddressSanitizer on both backends. Five of them
  use freed storage, and the same five do so with the published compiler. They
  are the methods under "Found and left open".

## Found and left open

- Arrays whose elements hold storage, Arrays of records, `Option`, `Result`
  and enum payloads, maps, classes and subjects keep the old plans.
- A method that returns a text or a record does not yet hand its ownership to
  the caller.
- `deferred_change/boxed_after_return.pgy` and `box_grown_after_return.pgy`
  still read freed storage on native, as they did before. The function returns
  `Box(rows, 2)`, and a `defer` body then grows `rows`, which shares its
  storage with the returned record. The default routes refuse both.
- The constructor of a subject, vessel, zone or world keeps the Array it was
  given without a copy, as before. When either side grows that Array later, the
  other reads freed storage. Generated programs with objects show it on both
  compilers. The next landings give every stored value storage of its own.
- A method that binds a field of `self` to a local and then grows the local
  changes storage the object still holds. Five generated programs with a class
  read freed storage that way. The next landing copies such a part.
- On Linux, C refuses the game's `extern "C" func llround(value: Double) ->
  Long`: the emitted prototype says `int64_t`, and the system header says
  `long long`. The measurement above removed that line.
- The default routes keep a part that a call returns from inside its argument
  without a copy. The fix refused three programs that run today, so it stays
  out until those pass.
- The published default C admits five programs named
  `array_result_nonown_default_*_invalid` that native refuses.
- `function_param_flow_summary_smoke.sh` in its two verification modes needs
  more than its 30 seconds for `expression_graph_parser_bridge_owner.pgy`. The
  published compiler does as well. No CI job runs that gate.
