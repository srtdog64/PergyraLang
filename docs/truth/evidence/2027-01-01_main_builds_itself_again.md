# `main` compiles itself again · 2027-01-01 KST

`3f742bbf2` published 89 local commits of parser, diagnostic and proof work.
Its [CI run](https://github.com/srtdog64/PergyraLang/actions/runs/52970446954)
failed in `backend-compare-toolchain-linux`, and everything Linux depends on
that job, so two aggregate jobs failed and nine were skipped.

| What failed | Cause | Fix |
|---|---|---|
| The installed driver refused the compiler's own source | The parser returned the text of an expression child in one branch and a new text in the other, so the result had no single owner. | `51ebabfa1` returns an owned text from every spelling. |
| `parser_surface_coverage` | A lambda or a tuple value was refused as a broken parser artifact, with no position. | `f78b23a63` names the form and its line (`expression_native_pipeline_only`). |
| `semantic_owner_probe` build | The probe builds a struct by hand that gained a field in `f78b23a63`. | `65100c191` |
| JSON receipt registry | Two programs with a tuple value used to be refused for another reason. | `9a5a1f9d3` expects the new code and adds a program that keeps the arity receipt covered. |
| Generic bound gate | A bound was compared by its spelling. | `104d6d78f` compares canonical type names. |
| Direct signature contract | It still expected calls to match by the end of a name. | `858cf1837` |
| The compile memory gate (800 MiB) | The MIR document was held twice while it was admitted. | `181766b62` keeps one copy: 778,308 KiB of 819,200. |
| Two ownership gates | Their programs hold a lambda, which is now refused by name. | `ce069d293` |

The same push carries the fixes found while reviewing those commits:

- `9780b3c0a` an action named `Read` is no longer mistaken for an event use;
- `d989683ff` floating arrays run on the general C route again;
- `4801353b5` native LLVM orders Bool values as native C does;
- `d428aeb6b` a parameter hides a module function of the same name;
- `38ff69328` default C keeps the width of a Float;
- `847f0526c` a call is no longer resolved by the end of a name;
- `ba41d4cf8` native C binds any number of ordered call arguments;
- `5e6ae36ca` the general MIR emitter calls `extern "C"` functions, except
  with `inout` parameters.

The other commits are fixtures and gates for logic, comparison and arithmetic
precedence, the integer boundary, LSP completion and the parser tool cache.

## Runs on the candidate

The bootstrap and the battery ran on `5e6ae36ca`. The four later commits
change one gate's expectation, one registry row, one test probe and one test
list; the steps they concern ran again on `bbeaa5828`, and the comparison job
on `82c96e5e2`.

| Check | Result |
|---|---|
| Full driver bootstrap | `gen2 == gen3`; the driver C and the codegen C have the same hashes in both generations |
| `ci-push-linux`, gates shard | all 70 steps passed |
| `ci-push-linux`, core, self-host and preparation shards | all but four steps passed. Three failed because of this push: a missing registry row (`a3239c43c`), a probe without the new field (`bbeaa5828`) and the lambda gates (`ce069d293`). One ran out of time beside another job. All four passed when run again. |
| Sanitizer jobs | leak, copy, bare, inout and ASan groups passed |
| Backend comparison | 1,091 of 1,091 cases. One new case was missing from the list (`82c96e5e2`). |
| Sweep of 2,742 programs against `8c8ee26f4` | default C: 4 changed, all of them `ref` extern parameters that native refuses too. Default LLVM: 44 changed; 41 are no longer refused by our compiler and 3 of them now run. |
| Toolchain install in a fresh clone | passed on `9a5a1f9d3` |

The first two bootstraps ended without a result at 04:10. A census run beside
them started eight self-host drivers, WSL ran out of memory and restarted.

## Found and left open

- Native accepts a read of another enum variant's payload when nothing proves
  the variant. C reads the union, LLVM a stale value, and a String payload
  crashes. The default routes refuse these programs.
- Native C and LLVM refresh a zone's view at different moments when a zone
  method calls its subject.
- On default LLVM a loop variable that has the name of a field gives a wrong
  value.
