# Release of storage that crosses an own or inout formal · 2026-12-23 KST

A caller freed storage its callee had left in an `inout` place without owning
it: a string literal, another owner's text, or an Array two places held. That
memory error is in the published general C and LLVM routes. The caller now
leaves that member out of its release. Two leaks beside it are closed: an
`own` argument the callee only reads, and texts a callee pushes into an
`inout Array<String>`. Tree: WSL `/root/d26`, `d89e7b79c` on `1df7b6274`.
[Directive](../../agent_work_directives/inout_and_own_storage_release_2026-12-23.md)

## Change

- `owned_formal_store_owner.pgy` answers per storage leaf what each store
  into an `inout` formal leaves there. `owned_inout_argument_owner.pgy`
  spreads the answer to every place handed to that formal.
- `owned_withheld_release_owner.pgy` builds a release without the withheld
  members. `owned_withheld_element_owner.pgy` refuses an owned set, pop or
  drop that would reach one.
- An `own` argument whose callee only reads it counts as a read. The
  caller's exit release applies.
- `direct_mir_scalar_program_array_string_call_fill_owner.pgy`: a local
  `Array<String>` its callees fill owns those texts.
- `ArrayPushOwnedString` counts as a read of its text: it stores a copy.

## Gates

| Gate | Programs | Without a leak | Refused | On the previous driver |
|---|---:|---:|---:|---|
| `direct_mir_own_formal_release_owner.sh` | 20 | 14 | 2 | 11 leak |
| `direct_mir_inout_store_release_owner.sh` | 84 | 17 | 9 | 42 end in a memory error |
| `direct_mir_inout_call_fill_owner.sh` | 29 | 24 | 1 | 22 leak more, 1 frees twice |

All three are new and in `ci-push-linux`. They run general C and LLVM under
ASan with native's output.

Three older expectations moved with it. `kept_in_holder` leaks 24 bytes where
it leaked 16: its record now has two holders and neither frees it, which was a
double free in the neighbouring shape. `record_string_name_pushed` leaks 57
where it leaked 60, and two programs of the left-text gate no longer leak
their 14 bytes.

Five drivers were built with one rule broken each. Every one fails the gate
that owns the rule.

| Broken rule | What the gate then sees |
|---|---|
| Every `own` formal counts as read only | A program that must leak 73 bytes is clean |
| Withheld members do not spread to callers | Two memory errors in forwarded places |
| An Array of Strings another place owns counts as owned | One memory error |
| Set, pop and drop of a withheld String are admitted | Two memory errors, one program admitted that must be refused |
| A filled Array lends its elements and still owns them | Two programs that must leak 6 bytes are clean |

## Two drivers over the sweep list

Every one of the 2,746 sweep programs went through both general routes of
`4be9fb6f0` and of this change.

| | C | LLVM |
|---|---:|---:|
| Same text | 1,342 | 1,392 |
| Refused by both | 479 | 429 |
| No leak any more | 6 | 6 |
| Leak the same or smaller | 5 | 5 |
| New leak | 1 | 1 |

The new leak is 32 bytes in
`array_descriptor_uncopyable_kept_then_read_invalid`: an Array taken by value
and put into an `inout` record has two holders, so neither frees it. No
program prints other output or has a memory error.

## Compiler without its manual releases

The compiler source with 464 of its 466 manual releases deleted, emitted as
general C by this driver, runs inside the 14 GiB limit and writes the same
MIR and the same default C as the source that keeps them.

| Mode | User time | Peak |
|---|---:|---:|
| Source to MIR | 29.15 s | 6,884,448 KiB |
| Source to default C | 65.22 s | 12,081,980 KiB |

The peak did not move with this change (6,906,212 KiB before). It falls while
the MIR text is joined, when 1.2 GB of its 4.26 GiB are the fragments being
joined. The rest of the difference to the source with manual releases
(5,283,072 KiB) was leaked by the stages before it.

## Still open

- An `own` formal the callee grows or partly moves into its result.
- The old value at a store into an `inout` member. `swap_fields` and a store
  on one path leave it unreleased.
- A brace-built record hands its fields over without a receipt
  (`SELF_STRUCT_LITERAL_INPUT_UNSEEN`), so its texts leak or it is refused.

## Integration

One battery ran on the last commit of this landing. Its record and the fixed
DRV-2 replay are in [the release deletion run](2026-12-23_compiler_without_manual_releases.md#integration).
