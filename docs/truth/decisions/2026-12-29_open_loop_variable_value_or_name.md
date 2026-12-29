# 2026-12-29 (OPEN): is a loop variable or `match` payload a value or a name?

Raised by: the Claude lane. Needs the user's decision.

## Question

In `for b in rows { … }` and `case Some(b): …`, is `b` its own value, or a
name for the element it was taken from? Today it is a mix:

| Statement | Today on native |
|---|---|
| read `b.hp` after `rows[0].hp = 9` | the old value |
| `b.items[0] = 9` | also changes `rows[0].items[0]` |
| read `b.items[0]` after `rows[0].items[0] = 9` | 9 |
| `ArrayPush(b.items, 9)` | `rows` does not see it and may read freed memory |

`let b = rows[0]` is a value: a write on one side does not reach the other. The self-host refuses every
in-place change through the name.

Commit `db90bcee5` (2026-11-10) lets a write through the name reach the owner
when the owner may be changed. The candidate `refs/handoff/shared-part` keeps
every result of an in-place write, and copies or refuses only where storage
moves.

## Options

1. A value, like `let`. The last three rows change, and programs that change
   their rows through the loop variable have to write `rows[i]` instead.
2. A name for the element. `b.hp = 9` then has to reach `rows` too, and a push
   through `b` has to write the grown Array back.
3. Keep the mix, with storage moves copied or refused as in the candidate.

## A smaller question beside it

A loop over a plain name reads the length again on each pass, so an element
pushed in the body is visited. A loop over a field takes the length once.
On the plain name all four routes agree.
