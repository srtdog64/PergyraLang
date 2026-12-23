# Release of texts a call leaves behind · 2026-12-23 KST

The compiler that the general route emits from the fixed DRV-2 input leaked
1.5 MB while it wrote the MIR of a 2 KB program. A by-value String formal
blocked every release of the caller's local, and an `Array<String>` a call
returned had no release at all. Both now have one where a single owner is
proved, and that program leaks 33% less. Tree: WSL `/root/d26`, `f6244a805` on
`5a8b9c435`.
[Directive](../../agent_work_directives/left_text_release_2026-12-23.md)

## Change

- `owned_text_formal_retention_owner.pgy` answers for every by-value String
  formal whether the callee keeps its text, returns it, or leaves it with the
  caller. It walks back from every place that outlives a routine and from
  every returned value, over the whole program. A use it does not know keeps
  the text. In the fixed input 3,104 of 3,732 String formals are left.
- A left formal no longer blocks the release of the caller's local.
- `owned_call_operand_retirement_owner.pgy`: a fresh String given directly to
  a left formal is freed by the call site, after the call has its value.
- An `Array<String>` local that holds a call's result is released the way
  every return of the callee allows: the elements and the buffer, or the
  buffer. A mixed answer releases nothing.
- Nine runtime reads (`CharCode`, the substring comparisons, `ToInt`,
  `FileExists`, the artifact writer) count as reads of their operands. Their
  runtime bodies keep none of them.
- Deleted: the rule that skipped every `Array<String>` local of a `Void`
  routine.

## Gate

`direct_mir_left_text_release_owner.sh` (new, in `ci-push-linux`) runs 70
programs on general C and LLVM under ASan with native's output, 37 of them
without a leak and 33 with the leak listed. 32 programs keep or return the
text in different ways: a field, a map, a set, a list, a queue, an Array
element, a record, an enum payload, an alias, recursion. Freeing one of
those reads freed memory. The runner is shared with the stale-storage gate
as `direct_mir_ownership_cases.sh`.

Three broken versions of the rule were built to check the gate. It stops at
the first failing group, so the counts are lower bounds.

| Broken rule | Gate |
|---|---|
| A store through an `inout` formal keeps nothing | Fails: `keep_inout_text` reads freed memory |
| A returned text counts as left | Fails: four programs do, `return_coalesced` among them |
| Every fresh argument is freed | Fails: three programs do, `keep_formal_alias` among them |

## Two drivers over the sweep list

Every one of the 2,746 sweep programs went through the general C and LLVM
routes of `5a8b9c435` and of this change. Where the emitted text differs, both
ran under ASan and LSan.

| | C | LLVM |
|---|---:|---:|
| Same text | 1,314 | 1,364 |
| Refused by both | 479 | 429 |
| No leak any more | 21 | 21 |
| Smaller leak | 18 | 18 |
| Same result (a program that panics) | 1 | 1 |

No program prints other output, leaks more, or has a memory error. The
`stale_storage_access` fixture `call_result` no longer leaks, so its expected
leak is gone from that gate.

## Emitted compiler

The fixed input's C, built with clang `-O0` and run on `map_clone_deep`:

| Mode | `5a8b9c435` | This change |
|---|---:|---:|
| `--tokens` | 172,703 B in 6,070 | 164,809 B in 5,799 |
| `--ast` | 637,815 B in 16,680 | 412,471 B in 14,357 |
| `--emit-mir-json-verified` | 1,536,410 B in 47,449 | 1,033,136 B in 41,572 |
| `--emit-c-verified` | 470,152 B in 62,294 | 439,213 B in 57,883 |

Under ASan it wrote the MIR and the C of 1,113 programs. All of them match
the reference compiler, with no memory error.

## Fixed DRV-2

The replay ran once for this change and the two that land with it
([run](2026-12-23_compiler_source_general_route.md#fixed-drv-2)).

## Still open

What the emitted compiler still leaks while writing that MIR, by the reason
the holder has no release:

- Texts inside records passed by value or returned by the callee on some
  path. The parser's expression facts are the largest.
- Locals bound again to a fresh text, map lookup keys, `TextBuilder` results
  and fresh elements of an `Array<String>` literal.

A copy the producer writes at those hand-overs would give each text one
owner; the backends add none.

## Integration

One battery covered this change and the two that land with it
([run](2026-12-23_compiler_source_general_route.md#integration)).
