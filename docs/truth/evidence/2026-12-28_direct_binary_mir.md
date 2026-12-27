# Direct PGYM consumption · 2026-12-28 KST

The [plan](../../agent_work_directives/driver_ownership_closure_2026-12-26.md#binary-member-consumption-without-the-json-document)
started from local main 7bebd881f plus the 13 paths of the
[previous run](2026-12-28_indexed_mir_and_binary_transport.md).
The local integration base was d5edab576932daaaee8dedaaa98dc13a3fc0f3ff.
The WSL checkout and private executables were isolated from the installed pair.

## Boundary and limits

* The source action uses the existing verified routine and CFG columns with
  offsets captured by [the packed writer](../../../src/self_hosted/mir/program_packed_projection.pgy).
  Metadata and expression consumers read bounded packed members. This is
  still a projection in memory. The source C route no longer sends unclaimed
  inputs back through AST reconstruction. Map and formal-element checks
  continue to require their receipts.
* [PGYM v2](../../../src/self_hosted/mir/binary_wire_owner.pgy) carries
  a 15-byte header and typed members in the nonzero String ABI. It uses
  [field numbers](../../../scripts/mir_binary_fields.def), signed variable
  length integers, booleans, nulls and escaped string values. The reader
  validates frame, length, digest, shape and external MIR facts. It makes
  one payload slice. It does not rebuild a JSON document. The digest
  detects damage and provides no authentication.
* Regenerate all v1 files. The explicit JSON import, export, diagnostics
  and test oracle are separate. The common [cursor](../../../src/self_hosted/lib/mir_packed_cursor.pgy)
  shares token kinds with the schema readers. The follow-up removed
  number spelling from the routine and CFG keys, ABI layouts, loop,
  iteration, resource, parameter flow, local ownership, role and intent
  validation. External member presence and uniqueness are still checked.
  A packed value has to be a number before the integer reader admits it.
  The field identity table, domain topology and participant/assignment
  joins still use string identities through `JsonObjectFactNumberFieldOpt`.
  The DIR graph ID can exceed Int. It retains its opaque spelling. Local
  ref and intent carrier identities have their own textual contracts.
  This is not a fully typed handoff across every consumer.
* The ABI closure exposed a literal beginning with `<` reaching the
  container scanner. Literal validation now reads the actual characters.
  Capture boundaries read typed booleans. A narrow import also exposed
  a dependency on the full driver's `Die`. The cursor now returns `None`
  after finishing its builder on malformed escapes.

## Measurement

WSL Linux, self-host seed16, Clang C11 with `-fwrapv -fno-strict-aliasing`.
In `src/self_hosted/compiler/abi_layout_row_manifest.pgy` the source hash was
`66a6532c4d8376cd6a4d0921541ebf8f02d9c174a06b6a0b55de5b2cce196344`.
The private `-O0` executables were
`0854798431c01771798076fda44a17dbcfffcace17346686c11d1bcb61d2707a`
(v1) and `0e342b117bea0cd6fd06f31f3946624c3006b41316fabce03d1bd74663b3e986`
(v2). Each sample used a fresh process. The second of three rounds
reversed ordering. The host ran other builds. Treat elapsed times as
observations on a loaded system, not as stable speedup estimates.

| Source request | Median wall s | Median CPU s | Median max RSS KiB | Output B |
| --- | ---: | ---: | ---: | ---: |
| Previous C | 5.018 | 3.267 | 55944 | 122182 |
| Direct C | 2.921 | 2.211 | 50296 | 139013 |
| Previous LLVM | 7.445 | 5.144 | 56308 | 261670 |
| Direct LLVM | 3.668 | 2.538 | 53400 | 261670 |

Use `--emit-c-artifact-verified SOURCE OUT` and
`--emit-source-llvm-ir-verified SOURCE -o OUT`. The previous C default
took the other route. The previous *general* C emitter on the JSON file
matched the direct C output byte for byte. LLVM matched on every route.

| Format | Bytes | Write s | LLVM read s | Paired total s |
| --- | ---: | ---: | ---: | ---: |
| PGYM v1 | 570441 | 1.280 | 4.802 | 6.918 |
| Explicit JSON | 1305453 | 1.167 | 8.003 | 9.170 |
| PGYM v2 | 721369 | 1.397 | 3.003 | 4.369 |

Use `--emit-mir-binary-verified SOURCE -o FILE` followed by
`--mir-binary-backend=llvm FILE -o OUT` and repeat with `json`.
Each column is a median. The last column pairs processes within a
round before taking the median. Python `os.wait4` gave the same 32136 KiB
floor for all six small wire processes.

A separate GNU time run with the same bytes gave writer / reader peak RSS
of 31944 / 28820 KiB for v1, 25964 / 29744 for JSON, and 30420 / 29464
for v2. File size increased from v1. The peak for v2 here is slightly
higher than for JSON.

### Larger ABI closure

With Clang `-O1` and `runtime_call_abi_row_manifest.pgy`
(`0dfa396a017760cc35ff928b02d09d12adb9c19f7bf87bafbbfb68087b522fa9`),
compare `3b1143e5057f44e984915690ac077b2387653570c4a12ea4641c68cc333d6190`
and `0cf16f94ff457fd7833574a12b791268ef933b3a45ba75f3be9cb0147a7678fb`.
Same three-round design. The 1132419-byte C output matches the old
general C path. The old default emitted 940531 bytes. LLVM matched on
all routes, 2416868 bytes.

| Source request | Median wall s | Median CPU s | Median max RSS KiB |
| --- | ---: | ---: | ---: |
| Previous C | 5.943 | 5.324 | 369128 |
| Direct C | 4.913 | 4.383 | 307464 |
| Previous LLVM | 8.195 | 7.409 | 369476 |
| Direct LLVM | 6.197 | 4.946 | 336232 |

| Format | Bytes | Write s | LLVM read s | Paired total s | Write / read max RSS KiB, medians |
| --- | ---: | ---: | ---: | ---: | ---: |
| PGYM v1 | 4271984 | 2.808 | 6.461 | 8.182 | 183568 / 178076 |
| Explicit JSON | 11437598 | 3.326 | 4.847 | 7.312 | 128860 / 183556 |
| PGYM v2 | 6234085 | 1.925 | 3.277 | 5.202 | 167600 / 166588 |

Raw paired wall seconds were (10.062, 7.674, 8.182), (7.312, 6.868,
9.722), and (4.972, 5.202, 5.239) respectively. JSON has the smallest
writer RSS. The two processes are sequential. Do not add their peaks.

## Local gates

The component checker passed line caps and generator drift. Run
`tests/self_hosted/parity/mir/mir_binary_transport_owner.sh` with the private
driver for C and LLVM. Sixteen inputs produced identical source, explicit
JSON replay and PGYM replay output. The independent test decoded each member
against the diagnostic export. Cases include wide graph IDs, both intent
fixtures, escapes, the two container markers inside literals, generic and
destructured values. Bad version, invalid extent, truncation, surplus data,
digest mismatch, unknown selector, bad number, bad escape, container mismatch,
JSON payload in a recomputed frame and wrong schema preserved the sentinel.
The profile receipt smoke and private package and input failure checks passed.
The projection preflight compiled and ran both backends on the changed
probe using both intermediate and final private drivers.
Both outputs matched.

The earlier seed build and final unoptimized driver passed
`ownership_cleanup_stress_owner.sh`
(19 admitted per route, no leaks on general and default C and LLVM).
The tagged control passed both targets with 72 clean programs out of 103,
8 refusals and 554/554 forged rows rejected. The 31 nonzero fixture values
remain real leaks. No baseline changes. A returned result, a retained
Option and a moved record need distinct ownership evidence. They cannot
share a blanket payload release.

## Compiler-scale input

Replay the bootstrap source (`src/self_hosted/compiler/driver/driver_bootstrap_main.pgy`)
under `tests/self_hosted/parity/mir/full_mir_phase_process_owner.py` for
each stage with `--pressure-owned-full-fixpoint` before `-o` on the writer,
`--mir-binary-backend=c` and `--observe-mir-consumer-stages` on the reader.
Validate each receipt and compile the C with GCC C11
`-Werror=discarded-qualifiers -fsyntax-only -Isrc -Isrc/runtime -pthread`.
The limit stays at 14 GiB of address space and 1800 seconds per phase.

The matched input is the frozen source tree from the previous run.
These are separate, single observations, with v2 measured first.
The host had other compiler processes during both measurements. The
[previous run](2026-12-28_indexed_mir_and_binary_transport.md#measurements)
contains a JSON reference of 444153295 bytes.

| Format | Bytes | Write s / KiB | C replay s / KiB | Sum s | Larger peak GiB |
| --- | ---: | ---: | ---: | ---: | ---: |
| PGYM v1 | 166536799 | 135.64 / 8827076 | 207.41 / 6301492 | 343.05 | 8.42 |
| PGYM v2 | 244475020 | 184.26 / 8255044 | 181.45 / 6762152 | 365.71 | 7.87 |

Both C artifacts passed syntax and qualifier checks and matched the
prior 36898693 bytes, SHA-256
`4905a03e45f05f9d77437c44cf970d8740d2c9ad42c3d69e9843c2c1f527d80c`.
The matched v2 file was 46.8% larger and the wall total was 6.6% higher.
Read time fell 12.5%. Peak writer RSS fell 6.5%, reader RSS rose 7.3%.
The repeat used the earlier `-O1` pair, before the device follow-up.

## General driver and machine contacts

The transport snapshot before the subsequent device changes produced
247089218 PGYM bytes, SHA-256
`869fe010407a96492fac1a794cd260236882947786422ce127ec7bcad1928e8a`,
in 177.27 seconds at 8337720 KiB. Replay took 230.47 seconds at
6915316 KiB. The emitted 37300139 C bytes passed GCC syntax and
discarded-qualifier checks. Clang C11 `-O3 -fwrapv -fno-strict-aliasing`
with `-DPGY_RUNTIME_MAX_FILE_BYTES=2147483647u` built private driver
`13e04b2f0011d4fe276c68cec8d7fea6413c9d49b2af9afcc7f245cb27e398ff`
in 628.05 seconds at 781188 KiB with 37266 warnings including labels
before declarations. The intermediate seed build also had 87 warnings,
including non-void fallthrough. Neither build is warning-free.
Manifest replay and the transport gate passed on the general driver.
It replayed the same fixed file in 180.04 seconds at 2961772 KiB.
The two generations matched byte for byte, C SHA-256
`f2b60a3a2a9616fd981a93b2f1bbb7e0fe8cbac032266e0407ffdb7992cadecf`.
This checks one transported input. It does not certify the bootstrap
oracle, final source revision, installation or CI.

For `driver/installed_driver_source_scale.sh` the seed-built `-O1`
executable hit the address space limit on C (exit 134, 14099044 KiB
peak RSS). The private general driver was measured separately.

On that general driver, the source-scale gate verified C in 311.31 s
at 9098332 KiB and LLVM in 286.23 s at 10016524 KiB. Their SHA-256s were
`f97b04b69aa813aded761e91cb3d39e0c6aab301ee4d120fea3e00ae384a3bfe` and
`fd1f19aa8f6ed4593141524673b5142fc258feea45b93d1402b7448029bc711d`.
The two source requests overlapped the machine declaration edits.
This is a route check, not a matched-input comparison or a final installed run.

The private CLI uncovered machine contacts omitted by the general C
route. A device operation needs the declaration, binding, slot type and
runtime ABI row. C startup must establish its mapping. The final private CLI suite passed including public diagnostics,
pressure observation and transaction rejection. The same driver passed
the device manifest control with corrupt and missing evidence
refused, eight slot controls and three mutations. ASan ran 26 slot
programs on C and LLVM, 19 clean and 20 more programs refused. Seven
nonzero leak results remain. Do not add them to the tagged set without
deduplicating programs. No leak baseline was relaxed.

## Integer handoff and repeats

The revised [source index](../../../src/self_hosted/compiler/driver/driver_source_mir_index_owner.pgy)
carries the node ID column directly. Receiver capture checks and registers
each positive ID once. The routine, CFG and intent indices keep integers.
A first read-only Int map parameter triggered a discarded-qualifier
warning. Recording the admitted row in the same owner removed that warning.
The final private Clang `-O0` build
`2673d07899bee0e79c732be5da05c107d3bd074a14e4638c40b00652aa943bd1`
passed GCC's discarded-qualifier syntax check. Seed emission took
80.40 s / 6759372 KiB, linking 50.81 s / 801716 KiB. The 87 prior
warnings remain. The component check passed 2729 line-cap requests
and generator drift. The declaration and routine index files also
fit the 120 and 530 line caps of the focused probe at 119 and 423.

The final driver passed the 16-input binary gate with three additional
validly framed mutations. Each replaced a typed zero count with a string
in loop, resource or iteration facts. Both targets refused and kept the
sentinel. Loop flow matched native output on both targets with four
mutations refused. Profile receipt mutations, the C/LLVM preflight, the
19/19 stress and 554/554 tagged refusals passed again. The previous
integer build passed the intent gate (three baselines and 95 refusals).
The sealed read probe compared 8574 reads and 42 call lookups across
six programs with both producers. It tested 33 changed facts, 24 wrong
container closes and eight artifacts with verification on and off.

For the smaller ABI input the last driver produced byte-identical C and
LLVM to the earlier v2 run. The same v1 binary and three-round order gave

| Source | Wall s | CPU s | Peak RSS KiB |
| --- | ---: | ---: | ---: |
| v1 C | 2.828 | 2.808 | 55916 |
| Final C | 2.148 | 2.148 | 50020 |
| v1 LLVM | 3.166 | 3.124 | 56524 |
| Final LLVM | 2.490 | 2.487 | 53304 |

| Format | Write s | Read s | Paired medians s | Separate GNU time RSS KiB, write / read |
| --- | ---: | ---: | ---: | ---: |
| v1 | 0.865 | 4.321 | 5.191 | 31900 / 29392 |
| JSON | 0.758 | 4.834 | 5.397 | 26368 / 30616 |
| v2 | 0.754 | 3.841 | 4.595 | 30136 / 28440 |

The matched larger ABI input was repeated with two private `-O1` builds.
The first was after device startup, the second after integer migration and
before the receiver map change. Both used the previous v1 executable.
Wall seconds and peak KiB below are three-round medians. All measurements
used the same artifact equality checks. The spread precludes a reliable
general speed claim on this shared host.

| Repeat | C before → after | LLVM before → after | Paired v1 / JSON / v2 seconds |
| --- | --- | --- | --- |
| Device | 3.944 / 369288 → 3.895 / 307168 | 4.000 / 369944 → 3.308 / 335216 | 5.877 / 5.461 / 3.569 |
| Integer | 8.297 / 369384 → 3.162 / 306076 | 4.766 / 369920 → 8.282 / 333944 | 12.402 / 8.396 / 8.110 |

Device SHA-256 `81d8b1383014b20191b12cdca1075f455ea045477bd37afa77c2ca19d9c8b7ee`.
Integer SHA-256 `df2014c4f958b603b7e91899b48ec4a3d5db03d017e91123e657cbcd08ce2bfd`.
The integer build's LLVM samples ranged from 2.736 to 9.949 s.
Its wire writer / reader peak KiB medians were 183864 / 178004 for
v1, 129156 / 183680 for JSON, and 167840 / 165168 for v2.

### Last optimized repeat

The final private `-O1` driver was
`01cca316fdd0f8c56e87a8891540fc8813f85d566aeb921715a46be79a8d79d7`.
It used the final C translation and the earlier `-O1` baseline above,
with the same three rounds on the larger ABI input. V2 C matched v1
general C. LLVM matched across all paths. The old default C sizes differ
as noted above.

| Request | v1 wall s / peak KiB | Final wall s / peak KiB |
| --- | ---: | ---: |
| Source to C | 4.402 / 369220 | 3.488 / 306004 |
| Source to LLVM | 3.576 / 369988 | 3.471 / 334216 |

| Format | Write s / KiB | LLVM read s / KiB | Paired totals s | Median total s |
| --- | ---: | ---: | --- | ---: |
| PGYM v1 | 1.629 / 183884 | 2.542 / 178188 | 4.266, 3.777, 4.769 | 4.266 |
| JSON | 1.694 / 129068 | 3.798 / 184152 | 5.036, 5.846, 4.825 | 5.036 |
| PGYM v2 | 1.406 / 167620 | 1.928 / 164884 | 3.974, 2.932, 4.993 | 3.974 |

Paired totals were computed from the displayed millisecond-resolution
per-process times. The last v2 round was slower than both other formats.
The median v2 write/read total fell 6.8% from v1 and 21.1% from JSON.
The larger process peak fell 8.8% from v1. The JSON writer still used
less memory than the v2 writer.

### Routine-index probe

The fixture compared old numeric spellings, tried to change an immutable
field and shared moving name arrays. Scratch diagnostics on its 43961645
byte input found the three failing Bool calls in the same conditional.
The native build independently rejected the three unnamed reference
arguments. The fixture now supplies named values and a fresh array for
each consuming call. It records empty collection ownership rows
explicitly and tests that a missing required count is refused. A local
change to a projected array had left the inspected index unchanged.
The fixture now constructs the changed record with each altered column,
including branch kind, target range, projection span, expressions and
instruction count. No production guard was removed.

The last private optimized driver passed the routine-index smoke test
on C and LLVM, including the altered index and missing-count controls.
The C compilation emitted 10006 warnings and LLVM reported one target
triple override. The separate native dev C build reported 17 warnings
and ran with the same result. The native LLVM leg was interrupted before
an executable was available.

During the extra fixed-input repeat, concurrent builds exhausted the
shared 32 GiB WSL memory and 8 GiB swap. The kernel named the private
unoptimized v41 process as its OOM victim at emission. Other WSL jobs
also stopped around the same time. No complete receipt for that run
exists. A subsequent optimized process ended during graph planning,
also without a receipt. The optimized measurements in the tables above
were completed independently.

The completed final `-O1` repeat started with about 30 GiB available.
It read the same 244475020-byte file (SHA-256
`f12eddb5e7c2fc6070df54baac10fdcd4306a00e8fb74a076b3fa55fd90864ef`)
in 59.64 s at 6580236 KiB. The phase receipt passed and the result
matched all 36898693 C bytes with the SHA-256 given above.
This is a single reader observation under different system load.
A new write process and even a subsequent date command could not start
because WSL returned `Wsl/Service/E_UNEXPECTED`. Do not combine this
reader time with the earlier writer or compare it as a matched speedup.
The shared WSL service was not restarted.

## Checkout

The final local integration check was against
`d5edab576932daaaee8dedaaa98dc13a3fc0f3ff`. The guarded transfer
covered 156 paths before this record and the state refresh. Of the
397 changed or untracked compiler, script, test and build paths checked
relative to `b0282a5ff895f20bd041d788198b69adb12d00fb`, the only
difference was a concurrent `participant_owner_permutations.py` test
on main. That test was outside the isolated run. The checkout had 147
tracked edits and 21 untracked paths before these two documentation writes.

## Unresolved checks

The native and configured C legs of
`mir_json_instruction_writer_byte_parity.sh` timed out at 292 s during
probe preparation. The native trace reached parameter
backing analysis and selected-call formal lookup. The other leg used
the private v2 self-host driver. The last unoptimized driver also hit
292 s. I stopped a further optimized writer run at 98.40 s with 511 MiB
of available memory and 4332 MiB swap used across WSL. The
`collection_ownership_fact_carrier_owner.sh` gate reached the native
reader build and exceeded 292 s on both an intermediate and the final
unoptimized driver. These runs did not establish parity.
No admission, leak or timing threshold was changed.

The shared checkout had other concurrent work. The integration thread
was notified. These measurements were isolated local runs. There is
no shared installation, new commit, push, full bootstrap result or CI
receipt from this lane.
