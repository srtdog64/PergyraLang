# Match case guards on the general MIR route · 2026-12-16 KST

Work list item G2 (match guard), slice 1. The self-host front end still
refuses `case PATTERN if COND:` with `statement_native_pipeline_only`, so
the five guarded programs stay refused on default C and default LLVM. This
slice concerns native MIR fed to the installed driver.

## What was wrong

Native MIR did not carry a match case's guard. The case branch row had the
subject graph only (`expr1_graph: null`), so every route that compiles MIR
ran the first arm whose pattern matched:

| Route | Program | Native | Before |
|---|---|---|---|
| `--mir-json-backend=c` and `=llvm` | `match_guard_enum_payload` | `circle 3`, `rect 4x5`, `wait`, `one or two above one`, `other` | `big circle 3`, `square 4`, `go`, `two strict`, `one or two above one` |
| `--mir-json` (default C, MIR to AST round trip) | `option_same_binding_guard` | `3`, `0`, `8` | `3`, `0`, `-4` |

No refusal was printed in either case.

## What landed

- Native MIR publishes the guard as lane 1 of the case branch: `expr1` is
  its text and `expr1_graph` its graph, with the same leaf identities as the
  arm body.
- The general route (`direct_mir_scalar_cfg_match_guard_condition_owner.pgy`)
  admits the guard graph as Bool and joins it to the pattern test as a
  short-circuit And. The pattern test binds the payloads first. The guard
  lane resolves the bindings of its own case in the case block; other reads
  of a binding still need the true arm to dominate them.
- A guarded case whose guard graph is absent, or whose guard is not Bool, is
  refused at `stage=match-guard`.
- The MIR to AST round trip has no rendering for a guard. It now refuses a
  guarded case (`match-case guard has no rendering on the MIR-to-AST
  route`) instead of dropping the guard.

Code and gate (`24b0ba751`): 10 files, +288 / -14 lines. Nothing was
deleted: the round trip got a refusal, and its deletion is G13.

## Gate

`tests/self_hosted/parity/direct_mir/direct_mir_match_guard_owner.sh`, in the
push CI step list:

- `match_guard_enum_payload` (payload enum, payload-free enum, Int with an
  or-pattern), `match_guard_or_pattern` and `option_same_binding_guard` run
  as native prints them on `--mir-json-backend=c` (ASan, UBSan) and `=llvm`;
- the default `--mir-json` C route refuses them, or runs them as native
  prints them;
- forged MIR with the guard graph of `case 2 if strict` removed, or replaced
  by the case's own Int subject, is refused at `stage=match-guard` on both
  backends and publishes nothing.

On the previous driver (`5c59cea50`) the gate fails:
`enum_payload: c output differs from native`.

Outside the gate, `tests/parser_surface/match_guard.pgy` and
`public_array_drop_ref_result_plain` also equal native on both backends.
`try_inferred_success_local` and `public_array_drop_inout_nested` hold a
guard but are refused for other reasons (a callable-route envelope
parameter type and `range_facts`).

## Results

The integration battery ran on the first candidate, whose code differs from
`24b0ba751` only in reading the case's source type a second time (see DRV-2):

| Check | Result |
|---|---|
| Codegen bootstrap | `gen2 == gen3`, 132,582 lines |
| Full driver bootstrap | `gen2 == gen3`, 243,662 lines |
| `make ci-push-linux` all | 167 steps passed, the new gate included |
| Sanitizer jobs, seed-step targets, record field Array ABI | Passed |
| Zone sync | Passed in 116 s |
| Preparation contract | Passed in 279 s; the Rocq model was declared skipped (no Rocq on this machine) |
| 2,746-program sweep | Default C 1,541 / 484 / 3 / 75, default LLVM 1,280 / 748 / 0 / 45: the same as `5c59cea50`. The five guarded programs are refused on the source route before and after |

The sweep reused the native oracle of the previous run. Its emission script
was missing, and this commit does not change native code generation.

On `24b0ba751` itself, the guard gate (and its failure on the `5c59cea50`
driver) and the seed codegen check passed again, and so did:

| Check | Result |
|---|---|
| Codegen bootstrap | `gen2 == gen3`, 132,582 lines |
| Full driver bootstrap | `gen2 == gen3`, 243,663 lines |
| Zone sync | Passed in 260 s |
| Preparation contract | Passed in 503 s, Rocq declared skipped |

## DRV-2

Release drivers, fixed input `3233381a…`, base `5c59cea50`, alternating
runs. Every run exits 1 at scalar CFG readiness 26 with the same stdout as
the base.

| Candidate | Target | Wall time | User time | Peak RSS (KiB) |
|---|---|---:|---:|---:|
| First candidate | C | 66.74 s (base 65.07) | | 3,477,276 (base 3,469,580) |
| First candidate | LLVM | 66.86 s (base 64.16) | | 3,477,720 (base 3,469,560) |
| `24b0ba751` | C | 64.18 s (base 64.00) | 61.06 s (base 60.91) | 3,469,268 (base 3,468,708) |
| `24b0ba751` | LLVM | 63.90 s (base 63.78) | 61.02 s (base 60.77) | 3,469,980 (base 3,468,888) |

The first candidate looked up `source_type` in the instruction JSON again
for every admitted expression. The lookup allocates its String, which the
driver does not free. `24b0ba751` reads it once in the core and hands the
result to the match condition and the guard. The remaining difference is
within the base's own spread between the two sessions (1.07 s and 872 KiB
on C).

## Remaining

Slice 2 admits guards from source: the parser attaches the guard as an
expression lane of the case, the semantic owner checks it as Bool with the
case bindings in scope, and the self-host MIR producer publishes the same
`expr1_graph`. Then the `match guard` entry leaves
`native_pipeline_only_statement_owner.pgy`.
