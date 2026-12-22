# Access to storage another name has grown · 2026-12-23 KST

The fixed DRV-2 input reaches the end of the general C and LLVM routes. It
stopped in the owned-local lifetime, which asked for one exclusive owner
before a write to a record's member collection, and in 183 places no record
of the input has one. None of those writes reaches moved storage. The same
rules admitted programs that read freed storage. Tree: WSL `/root/d26`,
`cc53de587` on `2e5a40c4e`.
[Directive](../../agent_work_directives/stale_storage_access_2026-12-23.md)

## Change

- `owned_stale_storage_access_owner.pgy` follows which backing every name
  holds, in block order, with one summary per routine. Growing an Array or a
  map makes every other name of its backing stale. A read, a growth or a call
  that reaches the backing through a stale name is refused.
- A String a Slice reads and hands on without a copy is lent. No name of that
  Array may release an element in place afterwards.
- An exit that has no proof of one owner keeps the storage. It used to refuse
  the program.
- A MIR that lacks a fact is refused as before: an Array of Strings with no
  ownership row, a returned Array with no hand-off row, a rewritten hand-off.
- Deleted: the use walks of `owned_collection_field_lifetime_owner.pgy`, the
  HashMap lifetime owner and its C cleanup owner, the lent-release refusal of
  `owned_local_call_carriage_owner.pgy`, and two growth rules of the record
  sharing owner.

## Gate

`direct_mir_stale_storage_access_owner.sh` (new, in `ci-push-linux`) holds 57
programs. 41 run on general C and LLVM under ASan with the output native
gives, 16 of them without a leak and 25 with the leak listed. 16 are refused
on both targets with no artifact. Every admitted program is compiled again
under `--verify-reuse`, which replays the plan verification the compile
reuses, and gives the same artifact.

The `2e5a40c4e` driver admits 20 of the 57 on C. Twelve of those have a memory
error under ASan: ten read freed storage, and two crash when a caller
releases a static String that came back through an `own` record formal. This
change refuses nine of the twelve and runs `option_ref_loan_read`,
`own_carry_bound_return` and `own_carry_twice_return` with native's output.
Seven run the same, and the C of `cast_call_operand` did not compile.

## Refusals that became executed programs

Each row was pinned as a refusal. It now runs under ASan on C and LLVM with
native's output, and the gate keeps the refused neighbour in the last column.

| Gate | Program | Leak listed | Refused neighbour |
|---|---|---|---|
| `direct_mir_inout_formal_rebind_owner` | `shared_words` | not judged | `shared_grown`: one name grows, the other reads |
| `direct_mir_record_field_array_abi_owner` | `unproved-builder` | 2,528 B in 88 | `unproved-entry` |
| `direct_mir_scalar_collection_phi_value_owner` | `rebind_carried` | not judged | `rebind_without_cleanup`, `rebind_from_reader` |
| `direct_mir_subject_clone_owner` | `cell_clone_returned_option`, `cell_clone_lent_outcome` | 11 B in 1, 51 B in 13 | `unproved_record`, `unproved_element`, `unproved_capture` |
| `collection_field_cleanup_owner` | `discarded_owner` | 144 B in 4 | `discarded_owner_read`, `live_source` |
| `collection_ownership_semantic_owner` | HashMap alias | 208 B in 3 | `map_stored_then_put` of the new gate, which reads freed memory on `2e5a40c4e` |
| `collection_copy_landing_execution_owner` (LLVM) | four programs with no landed Clone | 70/5, 103/6, 68/4, 106/7 | index checks of the same gate |
| `direct_mir_array_string_cleanup_fact_owner` | `call_result`, `alias_read_after`, `alias_owned_element`, `record_then_return`, `record_twice` | not judged (heap checks) | the same call result without its row; `record_loop`, `constructor_loop` |
| `record_storage_sharing_guard_owner` | `array_push_loan_past_owner_landed_valid` | 68 B in 3 | `default_aggregate_move_branch_use_invalid` |
| `shared_storage_copy_landing_owner` (LLVM) | `formal_member_grown`, whose MIR copies the record argument | not judged (32 B in 1 on its own) | `array_member_store_grown` |
| `direct_mir_general_emitter_coverage_owner` | `map_member_write`, `map_alias_exit` | none, 208 B in 3 | `map_member_shared_growth`, `map_alias_growth_exit`: the caller reads the map again after the growth |
| `match_subject_family_owner` (LLVM) | `verdict-ok`, a by-value payload enum whose formal has no flow row | none | a call result without its row, in `direct_mir_array_string_cleanup_fact_owner` |
| `selfhost_compiler_clone_carriage_owner` | `inout_owned_param_input_return_moves_landed_valid` | 8 B in 1 | `local_copy_map_held_at_field_changed_landed_valid` |

## Two drivers over the sweep list

Every one of the 2,746 sweep programs went through the general C and LLVM
routes of `2e5a40c4e` and of this change. Where the emitted text differs, both
ran under ASan and LSan.

| | C | LLVM |
|---|---:|---:|
| Same text | 1,283 | 1,341 |
| Refused by both | 479 | 429 |
| Newly admitted, no leak | 12 | 12 |
| Newly admitted, leak | 47 | 47 |
| Newly admitted, endless recursion (native refuses it) | 1 | 1 |
| Same program, larger leak | 3 | 3 |
| Fails to compile as C on both | 4 | 0 |

No program has a use after free or a double free. The newly admitted ones
native also admits print what native prints. The first run of this comparison
found four that read a freed String through a Slice text, which is why that
rule exists.

The three larger leaks are `by_value_lend_then_owner_cloned_valid` (36 to
68 B), `ref_string_through_inout_reader_shallow_store_landed_valid` (77 to
109 B) and `option_none_ref_loan_returned_landed_valid` (0 to 8 B). The last
one is the price of a real defect: the older route released that storage
although a neighbour's result still names it.

## Random programs

A generator of programs that rebind, share and grow Arrays, maps and records
made 700 programs from two seeds. Native's output is the expected one, and
the general C programs ran under ASan.

| Seed (programs) | Driver | Ran as native | Memory errors |
|---|---|---:|---:|
| 5 (400) | `2e5a40c4e` | 366 | 1, use after free |
| 5 (400) | this change | 376 | 0 |
| 4 (300) | `2e5a40c4e` | 270 | 1, use after free |
| 4 (300) | this change | 283 | 0 |

No admitted program printed other output. The rest are refused.

## Fixed DRV-2

14 GiB address-space limit, 1,800 s per process, one run each, C and LLVM
side by side, nothing else running.

| Driver | Target | Wall time | User time | Peak RSS (KiB) | Outcome |
|---|---|---:|---:|---:|---|
| `65785414…` (`cc53de587`) | C | 4:03.37 | 225.46 | 6,040,940 | Emits the program |
| `65785414…` (`cc53de587`) | LLVM | 4:10.08 | 228.55 | 8,084,028 | Emits the program |

The emitted C and LLVM programs were built and compared with the default
build of the same source. They wrote the same tokens, AST, DIR, MIR, C and
capability manifest over 557 programs (C, 7 modes) and 186 programs (LLVM).
An ASan build of the emitted C compiled 140 programs with no memory error.
Compiling its own source gave the same MIR.

The emitted compiler leaks. Built with clang `-O0` and run on the 2,265-byte
`map_clone_deep`, it leaves:

| Mode | Bytes | Allocations |
|---|---:|---:|
| `--tokens` | 172,703 | 6,070 |
| `--ast` | 637,815 | 16,680 |
| `--emit-mir-json-verified` | 1,536,410 | 47,449 |
| `--emit-c-verified` | 470,152 | 62,294 |

The largest causes are records passed by value, an `Array<String>` a call
returned with no release recipe, and fresh Strings given to a call without a
name.

## Still open

- Storage kept without a release. The removal condition is a proof of the
  owner at that exit.
- The self-host front end writes no copy for seven shapes that store a record
  and then grow its member, nor for a String read through a Slice. These
  programs are refused here. Native copies the first seven. It reads freed
  text for `Pick(view)` or `Wrap(names[0])` followed by an `ArraySet`.
- The compiler source at `cc53de587` is refused by its own general C route. Its
  MIR takes 36.17 s. The C route stops after 16.03 s at a copying push into an
  Array that was moved out of an `inout` member and is stored back. The push
  is new since `a1608bfb3`, so the fixed input does not have it.
- `default_aggregate_move_cloned_growth_landed_valid` is still refused at
  `record-clone-source`.

## Integration

- Passed: codegen bootstrap gen2 == gen3 (134,280 lines), driver bootstrap
  gen2 == gen3 (251,286 lines), domain runtime zone sync, the preparation
  contract, the bootstrap policy corpus, the seed step targets, the
  self-host shard (16 steps), 119 of the 120 core steps, 52 of the 54 gates
  steps, the Platform driver shard on C and LLVM, and eleven ownership,
  runtime and scalar gates run next to them.
- The coverage gate and `match_subject_family_owner` failed. They still
  refused `map_member_write`, `map_alias_exit` and `verdict-ok`, which this
  change admits. `276824d72` runs the three under ASan, keeps refused neighbours,
  and changes tests only. Both gates pass with it.
- `effect_builtin_normalized_owner` stopped at its own 240 s limit while
  other parts ran. It passed alone in 148 s.
- Platform `ci-linux` passed 98 of 99 steps. The other one compiles
  `slot_security.c`, which needs the OpenSSL headers.
- Sweep of 2,746 programs against the `2e5a40c4e` rows, default routes: C 1,551
  to 1,557 equal, 3 wrong on both, 93 to 87 refused; LLVM 1,298 to 1,352
  equal, 354 to 299 refused. No program got worse. One LLVM row prints a
  directory listing, which differs from the older native table; native prints
  the same in this tree.
