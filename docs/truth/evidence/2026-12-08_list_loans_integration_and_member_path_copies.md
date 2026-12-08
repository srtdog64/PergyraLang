# List loans integration and member-path permutation copies

Observed on 2026-12-08 KST in Ubuntu-C-WSL, on branch `sa-list-loans`.
int20 ran on `631356e19` (the List loan and argument typing commits over
`54788850c`). The branch was then rebased onto `626b0a451` without
conflicts; commits below are named by their rebased hashes. int21 ran on
`f88f8ba41`, the rebased head. The
[List loan run](2026-12-08_selfhost_list_string_loans.md) records the rules
this integration carries.

## int20

| Check | Result |
|---|---|
| Codegen bootstrap | `gen2 == gen3`, 129,095 lines, 1,413 s |
| Installed driver build | rc 0, 259 s |
| Component contract, keyword registry, SoT adequacy, gate reachability | rc 0 |
| SoT edge and registry gate | rc 1: `ast_collection_list_element_release_fact_owner.pgy` had no authority or derived classification |
| Make targets and gate scripts | 22 targets and 44 gate scripts rc 0, among them `element_release_loan_refusal_owner.sh` and the four List rung2 owners |
| Function parameter flow, example contract, LLVM DnD, statement type and place contracts | rc 0 (321 s, 35 s, 6 s, 811 s) |
| Zone sync | rc 0, 309 s |
| Preparation contract | rc 2 at the same SoT edge step, 411 s |
| Full driver bootstrap | `gen2 == gen3`, 231,188 lines, 3,094 s |
| Native oracle emission | 817,633 lines, 1,043 s |
| Driver rung2 C and LLVM | 285 MIR and 20 body fixtures each, rc 0 |

`59b032f88` registers the new fact owner as a `local_view` of
`semantic.hashmap_collection_ownership`, as its neighbours in
`ast_collection/` are. With that row the SoT edge gate passed (80
authorities, 146 derived fact carriers) and the preparation contract
passed on the same tree in 273 s.

### Sweep against int19

| Sweep | Target | Equal | Refused | Other output | Admitted though native refuses |
|---|---|---:|---:|---:|---:|
| int19 | Default C | 1,484 | 541 | 3 | 73 |
| int20 | Default C | 1,501 | 524 | 3 | 74 |
| int19 | Default LLVM | 1,071 | 957 | 0 | 42 |
| int20 | Default LLVM | 1,071 | 957 | 0 | 42 |

No program int19 ran equal stopped being equal. The three other outputs
are the int19 programs with the same output hashes. The new row in the last
column is `function_param_flow_summary/loan_owner_permuted_in_place_invalid`.

## Member-path permutation

int19 refused that fixture as `ast_artifact_invalid` (`expression_graph_type`
on `ArrayReverse(base.arena.rows)`): it could not type the call. `0bc751cd1`
types every builtin whose return follows its arguments through the
expression type owner, so the call was typed and the program compiled. On
default C it printed `6`: `missing` shares `base.arena.rows`, which the
reversal permuted. Native refuses it (`'base' was moved into 'FactsFrom'`).

Probe programs over `Array<Int>`, where native admits and lands a copy,
showed the cause. With the int20 driver a statement-form `ArraySet` or an
indexed assignment of `base.rows` printed native's value, and
`ArrayReverse` or `ArraySort` of a local receiver did too. `ArrayReverse` or
`ArraySort` of `base.rows` with a copy of it read afterwards printed the
permuted value (`22` where native prints `12`, `111` where it prints
`211`), as did a copy side that permutes its own member path. The copy
selection for a call-form in-place write took only a local receiver and
left a member path to the formal summary, which covers formals only.

`f88f8ba41` gives a member path of a local the statement-form rule. With the
`sa9` driver (int20 tree plus that change) 25 of the 27 `Array<Int>` probes
print native's value; an inout argument that is a member path is refused by
both front ends, and a push of a member path under a copy is refused by
the self-host as on int19. The `Array<Cell>` probes that native refuses, the
invalid fixture among them, stop in C codegen at the `Array<Cell>` Clone,
as the statement-form `ArraySet` probes already did. The compiler's own
sources permute only local receivers.

`selfhost_compiler_clone_carriage_owner.sh` now builds four such programs:
each MIR must carry a compiler Clone and default C must print native's
value under ASan. Both direct legs refuse them (the general emitter has no
row for a permutation statement of a member path or for an `ArraySort`
result of one); the gate fails when a leg admits one, so that it runs in
the direct loop. The gate passes with `sa9` and fails with the int20
driver (`MIR carries no compiler Clone call`).

## int21

On `f88f8ba41`, with the language-word inventory regenerated (no change).
Every step returned 0.

| Check | Result |
|---|---|
| Codegen bootstrap | `gen2 == gen3`, 129,224 lines, 1,180 s |
| Installed driver build | rc 0, 152 s |
| Component contract, keyword registry, SoT adequacy, gate reachability | rc 0 |
| SoT edge and registry gate | rc 0: 80 authorities, 146 derived fact carriers; 67 CLOSED, 11 BRIDGE, 2 ACTIVE |
| Make targets and gate scripts | 30 targets and 47 gate scripts rc 0, among them `self-host-semantic-query-reuse-test-smoke` and `selfhost_compiler_clone_carriage_owner.sh` |
| Function parameter flow, example contract, LLVM DnD, statement type and place contracts | rc 0 (267 s, 30 s, 4 s, 494 s) |
| Zone sync | rc 0, 309 s |
| Preparation contract | rc 0, 504 s |
| Full driver bootstrap | `gen2 == gen3`, 231,323 lines, 3,241 s |
| Native oracle emission | 818,129 lines, 1,419 s |
| Driver rung2 C and LLVM | 285 MIR and 20 body fixtures each, rc 0 |

### Sweep against int20

| Sweep | Target | Equal | Refused | Other output | Admitted though native refuses |
|---|---|---:|---:|---:|---:|
| int20 | Default C | 1,501 | 524 | 3 | 74 |
| int21 | Default C | 1,501 | 524 | 3 | 73 |
| int20 | Default LLVM | 1,071 | 957 | 0 | 42 |
| int21 | Default LLVM | 1,071 | 957 | 0 | 42 |

No program int20 ran equal stopped being equal, and none was gained. The
three other outputs are the same programs as on int19. The row that left
the last column is `function_param_flow_summary/loan_owner_permuted_in_place_invalid`,
which `f88f8ba41` refuses as native does. `direct_mir_*` sources: 734 files,
67,704 lines.
