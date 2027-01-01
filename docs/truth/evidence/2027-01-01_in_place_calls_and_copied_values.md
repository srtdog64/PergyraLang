# 2027-01-01: in-place calls, copied values and written `ref`

Measured with the build of `98330e036` in WSL. The legs are native C, native
LLVM, default C and default LLVM. Only output, peak memory and the copy report
were read. AddressSanitizer and LeakSanitizer were not run.

## A call that should change a place

| Call | Result |
|---|---|
| `Heal(u[0])`, `Hit(u[0], u[1])`, `Hit(u[i], u[j])`, `Hit(t.lead, t.back)` with `inout` parameters | refused on all four legs |
| `u[0].Heal()`, `u[i].Heal()`, `t.lead.Heal()` with `inout self` | refused on all four legs |
| the values taken out into locals, `Hit(x, y)`, then put back | right on all four legs, four record copies for one call |
| `Array<Fighter>` of a `subject`, `Hit(u[0], u[1])` | `4 5` on native C, refused on the other three |
| `u[k].hp = u[k].hp + 1`, 2,000 times in an Array of 100,000 records | right on all four legs, no copy, about 3 MB |

## Inserted copies stay allocated

```
struct Box { items: Array<Int>; }
func Hit(a: Box, b: Box) -> Int { b.items[0] = 7; return a.items[0]; }
```

`b` holds 100,000 numbers and `Hit(b, b)` runs in a loop. The report shows one
copy.

| Leg | 200 calls | 2,000 calls |
|---|---:|---:|
| native C | 81 MB | 787 MB |
| native LLVM | 81 MB | 787 MB |
| default LLVM | 81 MB | 787 MB |
| default C | 2.5 MB | 2.5 MB |

Why default C stays flat was not looked into.

## Fifteen ownership shapes

Each program was written from a rule in the ownership specification of Blood,
the language of the OpenCode team. Blood itself was not run. All of them use:

```
struct G { name: Array<Int>; score: Int; }
struct Holder { seen: Array<Int>; }
func Advance(inout g: G) -> Void { g.score = g.score + 1; }
func Rename(inout g: G) -> Void { g.name[0] = 9; }
func Pick(a: Array<Int>, b: Array<Int>, first: Bool) -> Array<Int> { if first { return a; } return b; }
func KeepPlain(xs: Array<Int>) -> Holder { return Holder(xs); }
```

| Shape | Output | Copies reported |
|---|---|---:|
| a second name is read, then the Array grows | `1 3` | 0 |
| the Array grows, then the second name is read | `2 3` | 1 |
| a field's second name is read after the field changes | `1 9` | 1 |
| `Advance(g)` while a name for `g.name` is alive | `1 1` | 0 |
| `Rename(g)` while a name for `g.name` is alive | `1 9` | 1 |
| an element's second name is read after the element changes | `1 5` | 1 |
| `KeepPlain(g.name)`, then `g.name` changes | `1 8` | 1 |
| `KeepPlain(v[0].name)`, then both are read | `2 2` | 0 |
| `Pick(a, b, true)`, then `a` changes | `1 9` | 1 |
| `Holder(g.name)`, then `g.name` changes | `1 9` | 1 |
| read the first element, or add one and read it | `4 1` | 0 |
| `[a]` kept in an `Array<Array<Int>>`, then `a` changes | `1 9` on native, refused on default C and LLVM | 1 |
| a lambda that captures a local, called in place | `7` on native, refused on default C and LLVM | 0 |
| a local record's Array field is returned | `2` on default C and LLVM, refused on native | 0 |
| a lambda that captures a parameter is returned | refused on all four legs | 0 |

Where a row names no leg, all four printed that output.

## How often ownership words are written

Counted with regular expressions at `6547a9082`, comments removed. The counts
are approximate.

| | Parameters | No word | `ref` | `inout` | `own` |
|---|---:|---:|---:|---:|---:|
| `src/self_hosted` | 33,380 | 18,725 | 12,540 | 2,028 | 87 |
| `examples` | 766 | 752 | 8 | 3 | 3 |

`Slot` or `Rc` appears in 41 of 2,867 compiler files and in 25 of 268 example
files. One small program with two read-only record parameters printed the same
output and reported no copy on all four legs, with `ref` and without it. Why
the compiler's source writes `ref` so often was not looked into.
