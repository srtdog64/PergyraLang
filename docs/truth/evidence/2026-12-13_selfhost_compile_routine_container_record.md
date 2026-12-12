# Installed driver compiling the compiler: one container record per routine

Observed on 2026-12-13 KST in WSL `Ubuntu-C-WSL` (16 CPUs). This is round 12
of the self-host compile work. It was built and measured on the lanes' base,
`909a490d9`, and then rebased onto the integration branch. The lanes
integrated alongside it do not change the files this round touches.

| Driver | Tree | SHA-256 |
|---|---|---|
| Base | `909a490d9` | `9f07ce4d14b08626fd87c8659e9f0252a39bc7293c9a6f5c9251ffd9019c0dce` |
| Round 12 | `205edc63c` on `909a490d9` | `a956ebf8ab6fa27dabb4c047d7ebe301b3db12f8bf3bf9ea7a6252553ecc94a0` |

W1 and W2 are the same workloads as in the
[2026-12-12 record](2026-12-12_selfhost_compile_extents_map_value_arena_refs.md).
W1 compiles the driver source to MIR. W2 compiles MIR `fca13cfa…`
(373,884,940 bytes) to C. Both drivers wrote MIR `fca13cfa6e2335cf…` in W1
and C `e5dce2b0191c58aa…` in every W2 run. This base emits different C from
`acaeaf623`, whose output was `d9104689…`.

## The change

`BuildMirProgramRoutineIndexFromTable` scans each routine object once to find
where it ends. Later readers then found the end of every container inside the
routine with a fresh scan from its opening bracket:

- the block fact owner, for `"blocks"` and each block;
- the instruction expression index, for `"instructions"`, each instruction
  and each member value.

Each byte of a routine was therefore read once for every level that encloses
it.

The scan that finds the routine's end is now `JsonObjectEndRecording`. It
keeps the same string and escape state as `JsonObjectEndWithin` and counts
braces and brackets separately. While it scans, it records the matching close
of every container up to five levels inside the routine:

1. the routine;
2. `"blocks"`;
3. a block;
4. `"instructions"`;
5. an instruction;
6. a member value.

A later reader inside that routine asks the record instead of rescanning. The
readers are `JsonContainerMatchedValueEnd`,
`JsonContainerMatchedNextObjectBounds` and
`JsonContainerMatchedFieldValueBounds`, and each does a binary search over the
ascending opening positions. The record does not hold a container that:

- opens inside a string;
- is still open where the routine ends;
- is nested deeper than the recorded levels;
- lies outside the routine.

Such a container is scanned afresh, so every answer equals the fresh scan's.
Each routine's record replaces the previous one in the same storage. The
scan's stacks of open containers live in that storage too.

The record belongs to `src/self_hosted/lib/json_container_match.pgy` and
lives only for one routine's reads inside the index build. This follows the
2026-12-10 scoped-reuse decision:

- the index stays with its fact owner;
- there is a verification mode;
- there is no general cache.

With `--verify-reuse`, every recorded answer is scanned again, and a
difference stops the compile with
`JSON-CONTAINER-MATCH ERROR: recorded container end differs from the text`.

## Reads

A census build of each driver counted JSON character reads per call site in
W2:

| Site | Base | Round 12 |
|---|---:|---:|
| `JsonObjectEndWithin` <- `JsonArrayNextObjectBounds` | 1,108,448,986 | 27,644,263 |
| `JsonObjectEndWithin` <- `MirProgramInstructionExpressionCaptureWithin` | 262,386,896 | 0 |
| `JsonArrayEndWithin` <- `JsonValueEndWithin` | 2,400,429,675 | 1,316,046,316 |
| `JsonObjectEndRecording` (new) | 0 | 373,122,112 |
| All JSON character reads | 8,270,368,258 | 6,220,885,217 |

In total, round 12 reads 2,049,483,041 fewer characters (24.8%). Both census
runs wrote C `e5dce2b0…`.

## Memory and time

In the same census, round 12 has 81,968 more bytes live at exit. These are
in 6 blocks: the record's four arrays and two stacks, sized by the largest
routine. It makes 45 more allocations, adding 163,830 bytes.

For peak RSS, W2 ran four times in one heavy slot, alternating base and
round 12. Another lane's validation was loading the machine at the time, so
the times below are not this round's timing. The quiet-machine timing runs at
integration.

| Run | Base wall / user, s | Base peak RSS, KiB | Round 12 wall / user, s | Round 12 peak RSS, KiB |
|---|---:|---:|---:|---:|
| Pass 1 | 37.30 / 33.64 | 4,562,996 | 35.53 / 31.89 | 4,563,572 |
| Pass 2 | 35.76 / 32.67 | 4,563,156 | 35.84 / 32.35 | 4,563,180 |

Round 12's mean peak is 300 KiB (0.007%) above base. The base's own two
runs differ by 160 KiB. Runs of the same executable vary by about 0.1%
([decision](../decisions/2026-12-09_compile_time_and_memory_together.md)).

The first version of the change made a new record for each routine, and the
driver's C frees none of them. At exit there were 53,490 more live blocks
(+17.4 MB), and W2 peak RSS was about 18 MB higher. A second version reused
one record's storage, but the scan's two stacks were still allocated per
routine: 17,834 blocks and 0.5 MB at exit, and peak RSS 1.1 MB above base in
two alternated pairs. Both versions were replaced before this record.

## Verification mode on the whole input

`--mir-json-backend=c` on the W2 input builds the same routine index when it
admits its input. Round 12 ran it twice:

| Mode | Wall, s | Peak RSS, KiB |
|---|---:|---:|
| Plain | 19.60 | 2,636,956 |
| `--verify-reuse` | 826.50 | 2,814,680 |

The base driver's plain run took 21.49 s with a peak RSS of 2,636,464 KiB.
No recorded answer differed from the text. All three runs stopped at the same
line, because the general backend route does not yet admit the compiler:

```
CODEGEN ERROR: direct MIR scalar CFG program expression admission is invalid: stage=builtin-call node=3 row=143027 source=AST_LET_DECL
```

## Gates

These ran on the round-12 tree with its driver and native compiler.

- `sealed_member_read_verification_owner.sh`, which `make ci-push-linux`
  runs:
  - 33 fact seals;
  - 24 wrong container record closes, one for a `"blocks"` array and one for
    a block object per MIR. Each changes the answer when verification is off
    and stops the compile when it is on.
  - 5 C/LLVM artifacts are unchanged under `--verify-reuse`.
- `json_bounded_string_owner_smoke.sh`: C/LLVM parity. On four texts, one
  reused record answers as the fresh scans do, with verification off and on.
  The texts cover strings that hold brackets and escaped quotes, an array
  left open, containers deeper than the record and text after the object.
- `source_mir_reuse_verification_owner.sh`: passes.
- `direct_mir_legacy_intent_program_llvm_owner.sh`: passes. It compiles
  `intent_binding_identity_probe.pgy`, which round 12 changed.
- The component contract fails, but only on the 9 line caps that were already
  over on base `909a490d9`. No round-12 file is among them, and the
  integration branch has none over.

`mir_program_routine_index_owner_smoke.sh` is not in CI. It already fails on
main `a2a5165df`, on its line caps and on a `let` field write at line 100 of
its fixture. Round 12 changes only that fixture's call to the new signature.
