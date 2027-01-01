# Returned Arrays, stored values and declaration order on native · 2027-01-01 KST

Native refused or miscompiled everyday programs that the
[random programs](../../audits/random_program_weak_points_2026-12-28.md) and
the game work write. Four changes, all in the native compiler, close them on C
and on LLVM.

| Program | Before | Commit |
|---|---|---|
| A function returns `state.rows` from a parameter it does not own | Refused. Now a value of its own ([decision](../decisions/2027-01-01_array_a_parameter_holds_is_copied_when_returned.md)) | `60d621983` |
| `Clone` of an Array of records, enums or `Option` | Copied the elements by value, so their Arrays stayed shared | `60d621983` |
| `ArrayPush(rows, None)`, `MapSet(m, k, [])`, `Ok([])`, enum payloads and nested literals of them | Refused, or compiled for a type called `Unknown` | `1bf352732` |
| `ArrayReverse` of an Array of records on LLVM | Refused | `1bf352732` |
| An enum payload that holds an Array of a struct declared later | C did not compile it, LLVM did not know the type | `daee7ac61` |
| A type named `Floor`, `Round`, `Exp`, `Log2` or `FILE` | The emitted C did not compile | `daee7ac61` |
| `rows[F()].items[G()] = H()` | LLVM ran `G`, `H`, `F` | `c4424e68b` |
| `MapSet(rows[i].m, k, Grow(rows))` | C refused it, LLVM wrote through the element's old address | `c4424e68b` |

The cases are `returned_array_is_a_value`, `record_array_copy`,
`stored_value_takes_place_type`, `types_declared_in_any_order` and
`container_in_array_element` under `tests/cases/backend_compare/`. The
fixtures that native refused for a returned Array now run, and each has a twin
that holds a Set and is still refused.

## Runs on the candidate

The driver and every step ran on `55a8096a1` unless a row names another
commit.

| Check | Result |
|---|---|
| `ci-push-linux`, all four shards | On `c4424e68b`: 243 steps, 6 failed. Two expected the old refusals and pass since `55a8096a1`. Four ran out of time beside the other shards and pass alone within their limits. |
| Sanitizer jobs | leak, copy, bare, inout, emitted C and ASan groups passed |
| Backend comparison | 1,107 of 1,107 cases |
| Native unit suites | semantic 3,439, transpile 1,039, ABI 83, HIR 58 and MIR checks passed |
| Every program of the repository, native C and LLVM against `f60de4477` | 6,994 programs. 100 that native refused or could not compile now run, and none that ran is refused. 21 print something else: 17 read freed or unset storage on both compilers, three print the time, a random measurement or the order of parallel workers, and `nested_place/order_of_indexes.pgy` now evaluates in order on LLVM. |
| Programs native admits since this change | 98, and none is refused that ran before. 93 of the 94 that start run clean under ASan. |
| The self-host driver compiled by the new native compiler | Emitted and compiled in 21 minutes: 1,079,102 lines of C. On three algorithm programs the driver it makes emits the same MIR as the seed-built one, and it refuses three programs the seed-built one refuses. |

The driver does not change: its sources are those of `f60de4477`.

## Found and left open

- Native reads freed text in the four `slice_text_*` programs of
  `tests/self_hosted/parity/fixture/stale_storage_access/` that change the
  Array afterwards, and in twelve programs of `deferred_change/` and
  `deferred_read/` beside them. The default routes refuse or copy.
- Native refuses an Array literal it returns when an element is a parameter or
  holds a part of one, `return [p, p];` among them, and a routine with a
  `defer` that later calls a generic function.
- A type named `Random` is refused, and a field or variable named `EOF`,
  `NULL` or `errno` does not compile on native C.
- The default routes still refuse the types named `Floor`, `Round`, `Exp` and
  `Log2`, and the returned Array of records.
