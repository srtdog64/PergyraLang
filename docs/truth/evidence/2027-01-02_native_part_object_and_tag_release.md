# Native releases Arrays with parts, objects and tagged values (2027-01-02)

Third landing of the
[native release plan](../../agent_work_directives/native_value_release_plan_2027-01-01.md),
after [texts and records](2027-01-02_native_text_and_record_release.md). It
serves [V1's first condition](../decisions/2027-01-01_no_leaks_is_the_first_v1_condition.md)
on native C and LLVM. It closes what the third to eighth hand-over patches from
the owner's game closed, by the plan instead of by their rules: the local
Arrays of records, the path search's visits, the texts inside them, copied
lists of texts, and the texts that functions and methods return. Their tests
came along, and so did the eighth patch's check of issued text releases.

## What changed

- An Array releases what its elements hold: texts, records, Arrays, `Option`,
  `Result`, enum payloads. `ArraySet`, `ArrayPop` and `xs[i] = ...` release the
  element they replace or take out.
- A `Slice` owns nothing. The Array it looks into waits for the last read
  through it, also when a record or an object keeps the `Slice`.
- `Option`, `Result` and enum values are copied with what they hold under their
  tag, on both backends, and released the same way.
- Methods follow the same plan as functions. A class value is a value. The
  fields of a subject, a vessel and a zone release what an assignment replaces,
  when every holder of that field is known. A zone or a world may name such a
  field without `self`.
- A loop variable or a `match` payload that its body changes is a copy of its
  own, and it is released at the end of the body.
- A parameter that the function assigns again, an `inout` value a function
  gives back, an `own` parameter, and the key Array of a map are followed.
- A record or an object built with its fields named owns what it was given, in
  any order of the names.
- A function takes a record or an Array over from its callers when it changes
  it, hands it on or returns it. A caller that uses the value for the last time
  gives it away, as a whole or by its fields, also by the name of a local that
  only looks into it. A caller that reads the value again passes a copy. A
  function that only reads, or that returns nothing but a view of what it got,
  still borrows.
- A `Clone` that the checker puts in, or the source asks for, is not made where
  the value it copies is used for the last time.

Without the last two rules the plan was right and too slow. A function that
adds one row to a large record and returns it copied the record on every call,
and the driver that native builds ran out of its 14 GiB on the compiler's own
source. The programs of the repository and the random programs did not show
this, because they are small.

## What native runs now and refused or got wrong before

- `h.Add(text)`, where the method pushes the text into an Array of its object.
  The check of the push did not accept an object as the receiver.
- `let all = h.Names()`, where the method returns an Array of texts that the
  object holds. The MIR recorded the maker of such a local for functions only.
- A method that binds an Array field of `self` to a local and grows the local,
  or returns a part of an argument it was given. The part is copied. Published
  native read freed storage in some of these programs.
- `a ?? b` where either side holds storage.
- `v = Err(...)`, `v = Ok(...)` and `v = None()` take the type of `v`.
- A variable assigned in one arm of an `if` beside an arm whose own `if` always
  returns. C refused the join. LLVM printed a value that no path had written.
- A `parallel` worker that makes a record or an Array and gives it no name, as
  in `a[i] = Size(Make(i))`. The second landing broke this on both backends: the
  value waited in a slot of the routine, which a worker cannot reach.

## Measurements

The programs of the repository, compiled with the native compiler of
`98330e036` and with this one, and run under AddressSanitizer and
LeakSanitizer.

| Native | Programs | Refused by both | Same code | Changed | Leaking before | Leaking now |
|---|---|---|---|---|---|---|
| C | 7,053 | 1,552 | 2,160 | 3,298 | 2,605 | 261 |
| LLVM | 7,053 | 1,605 | 2,131 | 3,273 | 2,739 | 264 |

The last two columns count among the changed programs. Over all programs 633
leak on C and 653 on LLVM. No program has a new memory error. Eleven programs
are refused that ran before, the same eleven as in the second landing. Eight
programs on C and eleven on LLVM leave up to three more blocks than before.
Each now makes a copy that the meaning asks for, in a place that no release
covers yet.

The [sample of 400](2027-01-01_leak_baseline.md#at-exit-over-the-corpus), with
the same source on every side:

| Backend | Clean at the baseline | After texts and records | Now |
|---|---|---|---|
| Native C | 205 | 289 | 348 |
| Native LLVM | 209 | 294 | 349 |

Twenty-seven programs that repeat one step keep their peak memory at 2 to 3 MB
for 100,000 and for 1,000,000 repetitions on both backends. Among them are the four
that still grew after the second landing: an Array of records with a text
(13 and 109 MB), `xs[0] = text`, `xs[0] = Enemy(...)`, and a method that
replaces a field of a class or a subject (5 and 33 MB).

The whole game, without the 129 manual `ArrayDrop` calls it carries, over ten
recorded days on C and LLVM: every save and every output matches, and no day
leaves a block. Its longest day left 22.8 MB in 65,769 blocks after the second
landing.

The compiler's own source through the driver, built from the C that each native
compiler emits. Both write the same MIR.

| Driver C from | Time | Peak memory |
|---|---|---|
| The second landing | 201.8 s | 10.96 GB |
| This one | 90.3 s | 4.70 GB |

## Checks

- The full driver bootstrap ends at `gen2 == gen3` (649,865 lines), and so does
  the codegen bootstrap. Both ran on an earlier head of this landing. Native
  emits the same C for the driver at the head before the `parallel` fix, and
  the driver's source holds no `parallel` block.
- The four push shards of CI, 243 steps, run locally at the head before the
  `parallel` fix. 242 pass. One compiles a large probe within 300 seconds and
  went over beside the other shards. It passes alone in 286 seconds. The last
  CI run finished the whole step in 212 seconds. This compiler takes about 15
  percent longer for the probe than the second landing.
- 2,742 programs through the installed driver on C and LLVM: no difference from
  the published driver. Nothing under `src/self_hosted` changed.
- The native unit suites and every shell gate under `tests/ownership/`. The new
  release gate runs 40 programs on both backends, takes the releases out again
  and expects the leak report. Two gates need Rocq or the CI environment, and
  `aggregate_storage_transfer_smoke.sh` is red on published `main` too. No CI
  job runs it.
- `function_param_flow_summary_smoke.sh`, which no CI job runs, and the 800 MiB
  memory gate of the self-host compiler.
- After the `parallel` fix: the 354 programs that mention `parallel` on C and
  LLVM, the gate of the join forms with a new program, the sample of 400, the
  unit suites, the release gates and the two gates above.
- About 1,500 generated programs over records, Arrays, texts, slices, methods,
  objects, zones and worlds, run under AddressSanitizer on both backends. The
  ones that leak are listed below by their cause.

## Found and left open

- What a `parallel` worker makes and gives no name is not released.
- Maps, lists, queues, sets and channels keep their own releases or have none.
  Most of the programs that still leak hold one of them.
- `let (a, b) = xs` and tuples release nothing. Taking an Array apart into more
  names than it has elements reads past its end. Both are in the next landing.
- A `shared` field of a zone or a world, a projection (`ToObject`, `bind`,
  `refresh`, `publish`), and a vessel field assigned from another vessel field
  are not followed, and the objects they touch keep what they replace.
- A text that an expression reads before a call in the same expression changes
  its holder keeps the holder from releasing the old value.
- `deferred_change/boxed_after_return.pgy` and `box_grown_after_return.pgy`
  still read freed storage on native, as they did before. The function returns
  `Box(rows, 2)`, and a `defer` body then grows `rows`.
- A record that a function returns with a text it was passed copies that text.
  A driver built from native C needs more than 110 s for
  `tests/cases/raw_view_ownership/node_projection_probe.pgy` because of it, and
  so does the second landing's. The driver that the self-host compiler builds
  needs 20 s.
- On LLVM `SetValues` of a set of texts hands out the texts of the set itself,
  and on C a `defer` body that reads a channel reads an empty copy of it. Both
  are older than this landing. They are fixed in the tree that follows lists,
  queues, sets and channels.
- Native C cannot emit a lambda inside a method, and it refuses a method named
  `Move`. Both are older than this landing.
- The fix for a part that a call returns from inside its argument on the
  default routes is still out. It refuses three programs that run today.
