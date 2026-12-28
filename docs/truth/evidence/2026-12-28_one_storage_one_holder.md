# One storage, one holder · 2026-12-28 KST

Two places that hold the same value no longer share its storage, in the
native compiler and in the self-host. A write through one place cannot show
through the other, and growing one cannot free what the other still reads.
Tree: WSL `/root/n1` and `/root/n2`, commits `a02b549c6` to `78e720de7` on
`f19f4637d`.

## The defect

By
[the rule that each read of a value is an independent value](../../semantics/27_ownership_clean.md)
this program prints 4 and 9. The native compiler and the default C route
printed 9 and 9:

```pergya
struct Box { n: Int; xs: Array<Int>; }

func Fill(inout box: Box, n: Int) -> Array<Int>
{
    let xs: Array<Int> = [n, 2];
    box.xs = xs;
    return xs;
}

func Main() -> Void
{
    var box: Box = Box(1, [0]);
    var xs: Array<Int> = [3];
    xs = Fill(box, 4);
    xs[0] = 9;
    Log(box.xs[0]);
    Log(xs[0]);
}
```

Of the 25 programs that the new gates run, the native compiler of `f19f4637d`
printed something else for 13, read freed memory in 4, and refused or did not
build 3. The default C route printed something else for 4, read freed memory
in 4 and refused 12.

A copy shares its storage until one side changes. Both checkers refused or
copied only when a later statement of the same routine used the other side.
They did not ask the question for two elements of one container, two parts of
one value, a value both stored and returned, two arguments of one call, or a
value read through `MapGet`, `??` or a call without a name.

## The rule

The place that would share takes a copy when it is made. Three cases take
none:

- The callee does not read the shared part through both arguments. The
  compiler's source passes its expression graph this way on each pass.
- An element is read, changed and stored back at its own place.
- The other holder is not used again and does not leave the routine.

In the self-host the copy is a `Clone` in the program that the analysis
rewrites, and the next pass proves it like one written by hand. An `own`
Array argument has to be a named binding, so the copy lands at the other
holder there.

The driver bootstrap compiles the compiler through MIR JSON. That route took
only named bindings as the source of a map `Clone` and as an `own` record
argument. `8f3471305` lets it take a value made for the call.

## What ran

Every expression form crossed with every kind of holder gives 812 programs,
406 that write and 406 that grow. A second set of 240 programs has three
names for one value. ASan judged each program, and each has one right output.

| Set and route | Before: memory error / wrong output | After |
|---|---|---|
| 812, default C | 36 / 4 | 0 / 0 |
| 812, default LLVM | 26 / 0 | 0 / 0 |
| 240, default C | 18 / 24 | 0 / 0 |
Native C after the change prints the right output for 611 of the 812 programs
and refuses 181. The other 20 do not build, because the C type
`PgyArray_Array_Int` is missing. All 240 programs of the second set are right.

Random programs under ASan: 200 small ones, 150 with many statements, 150 from
the weak point generator, and 63 that change an `inout` path. None printed a
wrong output or touched freed memory.

- [The native gate](../../../tests/ownership/container_shared_storage_smoke.sh)
  and [the default-route gate](../../../tests/self_hosted/parity/ownership/one_storage_one_holder_owner.sh)
  read one table of 25 programs with their outputs.
- [The record copy gate](../../../tests/self_hosted/parity/direct_mir/direct_mir_record_clone_source_owner.sh)
  has five programs with a value made for a call. The driver of `f19f4637d`
  fails on them.
- Verdicts on the 2,595 repository programs and 5,280 variants: the self-host newly admits
  8 and 23 on C, and 7 and 22 on LLVM. It newly refuses 4 on C and 2 on LLVM,
  and native refuses each of those too.
- The compiler compiled itself through both routes. The source route reached
  `gen2 == gen3`, and the second generation of the MIR JSON route wrote the
  same MIR (442,743,418 bytes).

The compiler's own MIR now has 1,127 `Clone` calls against 675 before. Native
writes about 5,500 copies for the same source.

## Refusals that became other refusals

Seven rows in the ownership gates name another boundary now, because the copy
lands first and the refusal comes from a later check. `field_ctor_local_push`
and `field_ctor_local_pop` stop at `ArrayPush` and `ArrayPop`: a push of a
literal into an `Array<String>` that holds literals is still refused.
`aggregate_owned_push_leaf_adapter_alias` stops at the release plan, which
does not know that its alias got a copy. Native admits those three programs.

## Still open

- Native `Clone` of an `Array` of records with Arrays copies the records by
  value. The inner Arrays stay shared.
- `Clone(F())` leaks its temporary on every route.
- `ArrayPush(rows[1].xs, 4)`, `MapSet(plan.rows, …)` on a record member and
  most `Option`, `Result`, `List` and `HashMap` forms that hold an Array are
  refused by the default routes. They are the larger part of the 624 and 657
  refusals above.

## Correction to the random survey

The generator behind
[the weak point audit](../../audits/random_program_weak_points_2026-12-28.md)
used `UnwrapOr` on an `Option`. That is a `Result` builtin, and the form for
an `Option` is `??`. Part of the late native failures in the audit came from
this mistake of the generator. Native accepted the operand and failed later;
`1a3365f82` makes the checker refuse it at the operand.

## Integration

These commits landed with the
[merge of the open lines](2026-12-28_one_main_from_four_lines.md#what-ran).
