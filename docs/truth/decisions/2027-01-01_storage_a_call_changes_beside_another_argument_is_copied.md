# 2027-01-01: storage a call changes beside another argument is copied

Decided by: the Claude lane, applying the value rule of
[27_ownership_clean.md](../../semantics/27_ownership_clean.md) section 2.1
(each argument of a call is an independent value). The user can overturn it.

## Rule

- Two arguments of one call may hold the same storage: `F(x, x)`,
  `F(Box(xs, 0), Box(xs, 1))`, `F(x, Same(x))`. When the callee grows or
  writes that storage through one of them, the other argument keeps the value
  it had. The compiler puts a `Clone` at the argument that changes. When that
  argument is an `inout` place, the `Clone` goes to the by-value argument
  beside it.
- Two arguments the callee returns in one value, `Pair(x, x)` or
  `return Mk(x, Box(x.m, 1))`, are two values as well. One of them takes the
  `Clone`, in a `return` as in a `let`.
- A map follows the Array rule: before `MapSet` or `MapRemove` changes a map
  another holder still reads, one holder takes the `Clone`.
- Where `Clone` has no whole copy of the value (a List, Set or Queue, or an
  Array of records on the self-hosted routes), the program is refused.
- Parts that never name the same storage are not copied.

## Why it holds

A call reads every argument before it runs, so a length, a map query, a scalar
element or a whole `Clone` read beside the value cannot see the change. The
callee's summary says which formals it grows, writes, keeps and returns; the
copy is selected from that summary and recorded in MIR. A value its call
neither returns nor keeps is gone when the statement ends, so later growth of
its source needs no copy.

## Why

Before this, `F(Box(xs, 0), Box(xs, 1))` let the callee's write through the
second argument show through the first on native C, native LLVM and the default
routes, and the caller could grow one half of a returned pair and free the
other half's buffer.

Replaces: nothing.
