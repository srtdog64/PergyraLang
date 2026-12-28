# In-process MIR and binary artifact replay · 2026-12-27 to 2026-12-28 KST

At `b0282a5ff895f20bd041d788198b69adb12d00fb` on local main, the
[previous run](2026-12-27_call_regions_and_mir_output.md) left 226 dirty
paths. This run used an isolated Linux copy with those changes. The
[plan](../../agent_work_directives/driver_ownership_closure_2026-12-26.md#direct-mir-and-cross-process-storage)
identifies the projection and cleanup boundaries. No publication, shared
installation, CI run or fixed-point certification.

## What crosses each boundary

- Source C and LLVM receive one admitted view. Routine and CFG columns
  come from the verified program. The generated sink records member
  offsets in that generation for readers of the header, expressions,
  declarations and remaining text fields. This removes the re-indexing
  of a complete document. It still writes textual member storage and
  performs bounded reads. The older C reconstruction route still exists.
- Package verification and bootstrap intermediates select PGYM version 1.
  `--emit-mir-binary-verified source.pgy -o output.pgym` and
  `--mir-binary-backend=llvm output.pgym -o output.ll` (or `=c`)
  are explicit driver commands. A bootstrap producer also requires
  `--pressure-owned-full-fixpoint` before `-o`. Keep the launcher,
  driver, seed, oracle and checkpoint scripts at the same revision.
- The [wire owner](../../../src/self_hosted/mir/binary_wire_owner.pgy)
  substitutes byte tokens for common canonical sequences and checks
  version, decoded extent and MIR digest. The digest detects changes
  and does not authenticate a producer. The reader reconstructs the
  canonical bytes before normal external admission. The writer still
  materializes them. These are costs of the current transport.
  Explicit JSON interchange, diagnostics and fixed comparison inputs
  remain available. String file reads reject embedded NUL in both runtime
  implementations and the self-host C shim to avoid accepting a prefix.

## Measurements

Linux, single requests with `os.wait4`, elapsed monotonic seconds and
maximum resident KiB of each child. The first pair ran old then new and
JSON then binary. The second pair reversed both orders. The host also ran
other builds. A third pass repeated the first order after the character repair.
The direction of elapsed changes varied under concurrent load.
Each driver used Clang `-O0 -fwrapv -fno-strict-aliasing`. The initial
pair of test builds differ in the read-only MapKeys bridge. The last
build includes the character result changes below. Each transport
comparison uses the same new executable for JSON and binary. The old
driver predates the cleanup and receiver changes too.

| Driver | SHA-256 |
|---|---|
| Before | `79b9954524b7ad9360a533dfcc60e54815effafc5d7038063542478d85b7fe91` |
| First | `bc293144b7231faaea5f9da1a5bf208c72ff80b30adf4c422338b9dcc549a314` |
| Bridge | `396291ffb8654fdcd2b5725382d9e55af1eac3c03a26e434befac12a505563c1` |
| Character result | `0854798431c01771798076fda44a17dbcfffcace17346686c11d1bcb61d2707a` |

Fixed input `src/self_hosted/compiler/runtime_call_abi_row_manifest.pgy`
and all its imports. Each pass held source fixed between the two drivers.
The final pass reproduced all four artifact hashes. Run the requests below
from the repository root. Use separate output paths for each run and
compare C with C, LLVM with LLVM, and each transport with itself.

```bash
src=src/self_hosted/compiler/runtime_call_abi_row_manifest.pgy
"$driver" --emit-c-artifact-verified "$src" "$out.c"
"$driver" --emit-source-llvm-ir-verified "$src" -o "$out.ll"
"$driver" --emit-mir-json-verified "$src" -o "$out.json"
"$driver" --mir-json-backend=llvm "$out.json" -o "$out.json.ll"
"$driver" --emit-mir-binary-verified "$src" -o "$out.pgym"
"$driver" --mir-binary-backend=llvm "$out.pgym" -o "$out.pgym.ll"
```

| Request | First s | First KiB | Second s | Second KiB |
|---|---:|---:|---:|---:|
| Before source C | 31.407 | 339600 | 31.580 | 339836 |
| Current source C | 34.701 | 374312 | 28.516 | 374416 |
| Before source LLVM | 40.572 | 341224 | 35.911 | 341344 |
| Current source LLVM | 35.377 | 376668 | 48.511 | 376440 |
| JSON write | 5.905 | 133276 | 12.166 | 133100 |
| Binary write | 9.640 | 188396 | 8.017 | 188400 |
| JSON to LLVM | 38.161 | 188956 | 43.042 | 188568 |
| Binary to LLVM | 31.838 | 182824 | 33.393 | 181852 |

The two-process wall sums were 44.066 to 41.478 seconds and 55.208 to
41.410 seconds. Take the maximum, not the sum, for consecutive process
peaks. Binary writing used about 41% more peak RSS. The higher of the
two peaks was almost unchanged. Source-only RSS increased by about 10%
and the elapsed deltas changed sign. No overall speed claim follows.

| Artifact | Bytes | SHA-256 |
|---|---:|---|
| C | 940531 | `3fd93d01a33b6dbfd9f0e9a1f2f05297f8337c8b9df7174c19258e282beefc19` |
| LLVM | 2416868 | `1c2b5b8ee8dc3d73da8990fb8e087f71ccf9136ef7a76337d5d236f10ffb4c60` |
| JSON | 11437598 | `d8ac91a72f82b655d9ee9fa11483c7a2cfb3d83c53f9026d83db83957c64d270` |
| PGYM | 4271984 | `6902f3e8e39f6bf1f3c823f4adcdb5a765a41a9d599960c516f5aa4caf5147fb` |

On the third pass C changed from 23.020 s / 339784 KiB to 19.800 s /
374392 KiB and LLVM from 28.282 s / 341232 KiB to 26.493 s / 376520 KiB.
JSON write and read took 3.431 and 24.960 seconds at 133380 and 189072
KiB. Binary took 5.801 and 24.369 seconds at 187804 and 182340 KiB.
Here the two-process total increased from 28.391 to 30.170 seconds.

The layout-only manifest `src/self_hosted/compiler/abi_layout_row_manifest.pgy`
also gave identical output on three alternating passes with the first
driver pair. Median source time was 3.683 to 4.898 seconds for C and
4.352 to 4.495 seconds for LLVM. Peak medians were 51936 to 56256 KiB
and 52336 to 56752 KiB. Wire size fell from 1305453 to 570441 bytes.

## Local gates

The [binary gate](../../../tests/self_hosted/parity/mir/mir_binary_transport_owner.sh)
passed seven verified inputs on both targets, the reuse replay, both
wrong-format directions, truncated and modified frames, appended NUL
and data, out-of-range extent, wrong schema with a matching digest and
missing full-driver pressure observation. It uses a pre-existing output
sentinel on each refusal. Both profile smoke modes rejected a changed
binary artifact and broken process receipts where required.

The self-host codegen seed `df4477e66b25b7ca4f49a5bbe4398294ae1adbb21871e6676a0641b898360737`
generated the bootstrap seed C from `driver_bootstrap_main.pgy`. GCC
`-std=c11 -Isrc -Isrc/runtime -pthread -Werror=discarded-qualifiers -fsyntax-only`
passed. The first build still had six MapKeys diagnostics. The ABI bridge
now takes a read-only receiver like the runtime key snapshot. Clang
still reported 65 missing-return and 22 unused-expression warnings.
The test pair used native launcher
`29d6845a25e527e769b4c3689f410658a0e1229340a02d6c9f9858f2f3651f16`
and the bridge driver above in a private sibling directory. The package,
driver input read failure and installed CLI mode suites passed there.
The first CLI test on the intermediate pair stopped under a 245 s
local cap. The private installed suite ran as an integration shard.

```bash
p=tests/self_hosted/parity
bash "$p/mir/mir_binary_transport_owner.sh"
bash "$p/driver/self_host_fixed_point_profile_receipt_smoke.sh"
PGY_SELFHOST_FULL_MIR_BULKHEAD=1 bash "$p/driver/self_host_fixed_point_profile_receipt_smoke.sh"
bash "$p/frontend/package_commands_installed_self_host_owner.sh"
bash "$p/driver/driver_input_read_failure_owner.sh"
bash "$p/driver/installed_driver_cli_mode_owner.sh"
bash "$p/direct_mir/direct_mir_tagged_value_owner.sh"
bash "$p/ownership/ownership_cleanup_stress_owner.sh"
```

Set `PGY_BIN` and `PGY_SELF_DRIVER_BIN` to the private pair. No
stress baseline was rewritten. The final sanitizer run was clean on
19/19 admitted programs for each of general C, general LLVM, default C
and default LLVM. The earlier 292 s limited rehearsal on the intermediate
driver ended after 75 rows. In the distinct tagged-value corpus, both
`fallback_let_then_*` inputs passed the leak check and the two source
outputs matched their direct MIR counterparts. There were 101 runs,
70 clean, 8 refusals and 554/554 rejected forged rows. The other 31
runs are outside the leak-free set. The later character controls increased
these counts to 103 runs and 72 clean, with all eight refusals and
554 mutations preserved.

## Native limits

The projection probe now imports source admission without the backend
assembly. The measured source closure fell from 1967 to 845 files.
`PGY_MIR_JSON_WRITER_NATIVE_PIPELINE=1 PGY_MIR_JSON_WRITER_BACKENDS=c`
on `mir/mir_json_instruction_writer_byte_parity.sh` still hit the 292 s
cutoff, including after the ref-only negative guard. No native pass is
claimed. The separate self-host codegen seed rebuilt the writer probe.
Its nine C runs matched stored reference bytes and file output, including
the invalid pre-open sentinel and nested refusal.

The native flow memo, worklist, copy graph, readonly-map, ownership
landing and module snapshot units passed. Six local/ref carrier and
field positives reached MIR under both verification flags. The two
invalid field/array clone controls reported `PGY_SEM_BORROW_ESCAPE`.
The ordinary flow smoke suite did not finish within the initial 292 s
run. With both verification flags the 30 s parser bridge check timed out
on `src/self_hosted/mir_lower/expression_graph_parser_bridge_owner.pgy`.
The same bridge reached MIR twice outside the verification mode at
15.07 and 7.43 seconds, producing identical bytes. The previous native
build timed out in the matched 30 s trial. Repeated verification still
timed out. A separate ordinary flow run also exceeded 292 s.
The component contract passed the generated projection and size checks
after the profile fixture shared its validation arguments.

## Compiler-scale replay

The preliminary complete source C control used `13007997faed…` on an
earlier intermediate source snapshot. It passed GCC syntax with 334
discarded-qualifier warnings. That binary predates this change.

The bootstrap-generated seed and a driver compiled from the general
emitter have different cleanup. Keep the two measurements separate.
The optimized bootstrap seed `d22e31914d7993f910eaaa40a6ab90c4e71bb69174591732adbbbaf6c8ecb946`
hit the 14 GiB address-space limit during its complete source C request.
The allocation site was the generated `pgy_str_alloc`. The WSL core
capture was stopped after the panic, so the process receipt records
137 and a drained group. GNU time peak was 13987972 KiB. The script
stopped before LLVM. The limit was unchanged.

The unoptimized bridge seed produced a 166521915-byte PGYM file from
`src/self_hosted/compiler/driver/driver_bootstrap_main.pgy`. Its decoded
length field was 444107601 bytes. The frame SHA-256 was
`5a1900342df801f739471c77d418f47a78641b2e446ff07f60005feabb2ef3bc`.
The pressure trace reached `binary-write:done`. The producer receipt
passed, with 639.06 seconds inside the process boundary and 665.39 seconds
including the wrapper at 8833028 KiB. Per-process wall time and RSS use
GNU time below. Each full request was bounded by
[the process owner](../../../tests/self_hosted/parity/mir/full_mir_phase_process_owner.py)
with 14 GiB address space and 1800 seconds.

The first consumer admitted the frame and rejected the program at
`program_readiness=26` after 924.52 seconds. This was a genuine ownership
failure. A reduced encoder reproduced it when a function returned the
payload of CharFromCode and an array retained the result. The temporary
local alternative leaked 84 bytes across 42 allocations. Repairing only
the MIR leaf eliminated the header leaks but still leaked 62 bytes in
31 symbols. The semantic owner was issuing a shallow-mutation receipt.

The final semantic domain proof requires the two builtins to be nested
directly with their actual identities and one argument each. The MIR
return-leaf owner checks the typed library node, ABI identity and
immediate option payload before granting ownership. The existing array
push and release owners then consume the owned result receipt. A retained
Option, a user function or an arbitrary payload projection cannot supply
this proof. No explicit clone, manual drop or unchecked acceptance was
added. The reduced encoder, the new character array and the borrowed
Option control passed C and LLVM ASan/LSan with zero leaks. An unrelated
unsupported wrapper remained refused. The returned-character fixture
was refused by the original build with the same readiness code.

## Matched full transport after the character repair

The repaired bootstrap seed, Clang `-O1`, had SHA-256
`3b1143e5057f44e984915690ac077b2387653570c4a12ea4641c68cc333d6190`.
One binary pair ran first and one JSON pair followed it. The producer
input and consumer mode were fixed. Use a separate process boundary
receipt per command, validate it with `--validate-receipt`, and time each
invocation of the process owner with GNU time `-f '%e sec %M KiB'`.
The file extension below selects a path only. The driver requires the
explicit mode.

```bash
src=src/self_hosted/compiler/driver/driver_bootstrap_main.pgy
boundary=tests/self_hosted/parity/mir/full_mir_phase_process_owner.py
for format in binary json
do
    ext=pgym
    if [ "$format" = json ]; then ext=json; fi
    python3 "$boundary" --receipt "$out/$format.writer.json" -- "$driver" \
        "--emit-mir-$format-verified" "$src" --pressure-owned-full-fixpoint -o "$out/driver.$ext"
    python3 "$boundary" --receipt "$out/$format.reader.json" -- "$driver" \
        "--mir-$format-backend=c" "$out/driver.$ext" --observe-mir-consumer-stages -o "$out/$format.c"
done
cmp "$out/binary.c" "$out/json.c"
```

| Format | Bytes | Write s | Write KiB | Read to C s | Read to C KiB | Sum s | Higher peak GiB |
|---|---:|---:|---:|---:|---:|---:|---:|
| JSON | 444153295 | 103.28 | 6726912 | 132.16 | 7295704 | 235.44 | 6.96 |
| PGYM | 166536799 | 98.89 | 8827300 | 166.38 | 7024468 | 265.27 | 8.42 |

The file shrank by 62.50%. The observed pair took 12.67% longer
and its largest RSS grew 20.99%. Reader peak fell 3.72%, writer peak
rose 31.22%. This is one run on a shared host. No speedup is established.
A separate compiled program imported the wire owner and compared
`SelfMirBinaryDecode(ReadFile(binaryPath))` with `ReadFile(jsonPath)`
in full. They matched across 444153295 bytes. The two C outputs were
identical and GCC accepted the 36898693-byte file.

| Input or output | SHA-256 |
|---|---|
| PGYM | `20a2da2d2aa401c454c680fd866d6cb327db2927a6652d50b30d2f4ecbf585e9` |
| JSON | `ad1a535af1396761cebc5e9c78dac7dc6d6759bb6c3e6c31cf7f7089cf701454` |
| C | `4905a03e45f05f9d77437c44cf970d8740d2c9ad42c3d69e9843c2c1f527d80c` |

The four process receipts validated. GCC accepted the transported C with
`-Werror=discarded-qualifiers` and no diagnostics. A private pair with the
same native launcher and repaired `-O1` seed passed the package, input
failure and installed CLI suites again.

## General driver replay

Clang `-std=c11 -O3 -fwrapv -fno-strict-aliasing` with the repository's
full file bound linked that C in 357.78 seconds at 769100 KiB. The build
reported 33012 C23 label extensions, 3408 parentheses warnings on equality
and one unused expression. The resulting private driver had SHA-256
`9b4b36d674b4a8c8eaa72cf7d4ccaca53e0027ed2fae16bfaf1f26f5a9bcb873`.
The machine manifest reproduced the reference bytes. The binary parity
and refusal gate passed on this executable too.

With this driver as the next consumer of the exact PGYM above,
`--mir-binary-backend=c` with `--observe-mir-consumer-stages`
regenerated all 36898693 C bytes in 248.14 seconds at 3090540 KiB.
The receipt validated, the SHA-256 values agreed and `cmp` passed.
This establishes gen2 C == gen3 C for one fixed transported input.
The full bootstrap requires the independent oracle and seed run,
bounded program controls and joined receipts on the integrated revision.

The [source-scale gate](../../../tests/self_hosted/parity/driver/installed_driver_source_scale.sh)
used this private general driver with the full `driver_rung2_main.pgy`
source, without a MIR file. The bootstrap root without pressure
observation was refused first. GCC C11 syntax and another run with
`-Werror=discarded-qualifiers` were silent. This completes the check
that previously reported 334 diagnostics on the earlier input.
`opt -passes=verify -disable-output` accepted the LLVM artifact.
Both process receipts validated and both process groups drained.

| Target | Seconds | Peak KiB | Bytes | SHA-256 |
|---|---:|---:|---:|---|
| C | 279.31 | 12249952 | 34114639 | `8c95e52e671f1bf0fc7584471d4d8d1d50f171152fa9acadf2cec000216f4a53` |
| LLVM | 400.37 | 10973308 | 112525131 | `daf83ea7bbe548584648ab1eed5b24f447bbbba8a163fe598cc23cc4ee5e8356` |

This source snapshot differs from the one in the previous record.
Use the matched comparison below to compare the source routes.

The stress and tagged sets are separate. Each of the 31 tagged
cases still carrying a nonzero `leaves` expectation matched its stated
bytes and allocation count under the existing test. Those leaks remain.

### Matched release comparison

The two general drivers from the Clang release profile are the
[previous general build](2026-12-27_call_regions_and_mir_output.md#final-source-and-writer-control-flow)
`13007997faedeefa9fd8753b6408c69f058273961c77bbf9c9d436746e1fdedb`
and the new build above. Both consumed the same runtime ABI manifest and
import closure as the earlier unoptimized comparison. Each ran three
times, reversing the order for pass two. On each pass both transports
used the new driver. The hashes of C, LLVM, JSON and PGYM matched the
four values under [measurements](#measurements) throughout.

| Request | Pass 1 s | Pass 2 s | Pass 3 s | Median s | Median peak KiB |
|---|---:|---:|---:|---:|---:|
| Earlier source C | 4.576 | 9.350 | 12.366 | 9.350 | 252580 |
| Current source C | 9.262 | 13.760 | 10.105 | 10.105 | 275572 |
| Earlier source LLVM | 9.536 | 12.728 | 7.767 | 9.536 | 231716 |
| Current source LLVM | 9.982 | 11.765 | 8.248 | 9.982 | 255668 |
| JSON write | 5.659 | 1.540 | 3.187 | 3.187 | 110096 |
| PGYM write | 17.622 | 3.271 | 1.655 | 3.271 | 155696 |
| JSON to LLVM | 19.633 | 5.119 | 5.711 | 5.711 | 99368 |
| PGYM to LLVM | 10.633 | 9.466 | 5.950 | 9.466 | 99504 |
| JSON pair | 25.292 | 6.659 | 8.898 | 8.898 | 110096 |
| PGYM pair | 28.255 | 12.737 | 7.605 | 12.737 | 155696 |

Each pair sums the two wall times and takes the larger RSS before
computing medians. The full source and fixed MIR jobs overlapped parts
of this sample. Median source time grew 8.1% on C and 4.7% on LLVM.
Individual comparisons changed sign, so these numbers do not isolate a
speed change due to indexing. RSS rose more consistently, by 9.1% and
10.3% respectively. The internal view still carries textual members
alongside the producer rows. The wire path has both canonical and encoded
buffers live during encoding. Removing either expense requires moving
those remaining readers or writers and proving identical results.

## Integration boundary

The isolated source and test tree was compared byte for byte with the
260 changed or new paths under src, tests, scripts, Makefile and .github
relative to `b0282a5ff` on local main at
`7bebd881fd5fab06309e5f3f34149fe68f63f94c`. There were no differences.
The integration thread already checkpointed the first transport and
ownership changes. Keep the character return proof, its borrowed control,
the wire encoder and the updated tests together. The launcher, binary
producer and consumer must agree on the transport version. A local
private driver run leaves the shared installation and remote CI untested.
