# List parameters and results on the general MIR route

Observed on 2026-12-13 and 2026-12-14 KST in WSL `Ubuntu-C-WSL` (16 CPUs).
Candidate `b2c3c860c` on base `556873461`, one commit, plan in the
[work directive](../../agent_work_directives/list_general_emitter_2026-12-13.md#slice-2-list-parameters-and-results).
It lands as `e35dd77da`, the same commit rebased onto `0b296a16c`; only
`docs/truth/state/main.md` differs between the two trees. The base driver
is `16d40f2b269efffb…`, built from `556873461`'s sources; the candidate
driver is `945ff2cba4efaeff…`. The native compiler `1be5d81a4a7adbd4…` is
the same on both sides.

## Change

List parameters and results join HashMap in one collection-handle family:
one policy owner decides each handle's carriages, and the HashMap
value-result target and copy-in/copy-out lifecycle become
collection-handle owners that spell each row's own handle type. A List
formal is `value`, `readonly-ref` or `value-result`; it has no
`owner-handle` carriage, since nothing releases List storage. A List write
through a formal needs `value-result`. A List result is admitted. The
receiver of a List call may be a formal: its copy-in slot. The LLVM
direct-call argument for a `readonly-ref` handle moved too; it was HashMap
only and passed a pointer where the callee took the List by value.

## Integration run

| Check | Result |
|---|---|
| `make ci-push-linux` all, prebuilt | 158 steps passed, 3,560 s |
| Codegen bootstrap | gen2 == gen3, 132,013 lines |
| `self-host-driver-bootstrap-full-test-smoke` | gen2 == gen3, 239,505 lines |
| Zone sync and preparation contract smokes | Passed |
| Sanitizer jobs (returned-cleanup lifetime, inout member restore) | Passed |
| Gate `direct_mir_general_route_list_value_owner.sh` | Five List programs equal on their legs and under ASan; a `List<Double>` local and an `inout` `List<Double>` parameter refused by name. It fails on the base driver at `list_param` |

## 2,746-program sweep

Native oracle 848,139 lines. Columns cover the 2,028 programs the
2026-11-24 native rows admit. No program left the equal column.

| Target | Equal | Refused | Other output | Admitted though native refuses |
|---|---:|---:|---:|---:|
| Default C, base → candidate | 1,536 → 1,536 | 489 → 489 | 3 → 3 | 74 → 74 |
| Default LLVM, base → candidate | 1,122 → 1,127 | 906 → 901 | 0 → 0 | 42 → 42 |

LLVM moved five `inout_call_string_loan` programs from refused to equal:
`list_forwarded_set_copied_valid`, `list_loop_read_before_call_copied_valid`,
`list_reader_valid`, `list_remove_in_callee_copied_valid` and
`list_set_in_callee_copied_valid`.

## DRV-2

On the active fixed input (`3233381a…`, 376,606,076 bytes), quiet and
alternating, 14 GiB address-space limit, 1,800 s deadline. Both drivers
are test-profile builds:

| Driver | Target | Wall time | User time | Peak RSS (KiB) |
|---|---|---:|---:|---:|
| Base `16d40f2b…` | C | 9:25.77 | 563.22 s | 3,452,796 |
| Candidate `945ff2cb…` | C | 9:23.65 | 560.84 s | 3,453,640 |
| Base `16d40f2b…` | LLVM | 9:21.04 | 558.32 s | 3,452,972 |
| Candidate `945ff2cb…` | LLVM | 9:20.97 | 558.16 s | 3,454,360 |
| Candidate `945ff2cb…`, run first | LLVM | 9:20.58 | 555.85 s | 3,452,856 |
| Base `16d40f2b…`, run second | LLVM | 9:14.79 | 551.18 s | 3,452,832 |

All six exit 1 with `program_readiness=26`, the refusal recorded for this
input before the change. The first LLVM pair put the candidate 1,388 KiB
higher, so a second pair ran the candidate first: 24 KiB. The base driver
alone peaked at 3,453,560 KiB on LLVM in the
[slice 1 pair](2026-12-13_list_general_emitter.md#peak-memory-on-drv-2) and at
3,452,972 and 3,452,832 KiB here, so gaps of this size are run-to-run
spread. The candidate builds no fact for a type name without `<` and
`List`, and the DRV-2 MIR has no List value.
