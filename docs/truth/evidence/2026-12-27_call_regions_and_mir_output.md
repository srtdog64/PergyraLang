# Call-duration storage and MIR output · 2026-12-27 KST

Local experiment on `b0282a5ff895f20bd041d788198b69adb12d00fb` with
the [189-path starting tree](2026-12-27_option_text_observers.md) and
the [storage plan](../../agent_work_directives/driver_ownership_closure_2026-12-26.md#call-duration-storage-and-the-mir-result-destination).
The WSL copy is under `/root/pgy-areas.0mGupnwg`. No installation or CI.
Source C, MIR input and the native pipeline have different owners.

## Lifetime checks

The native region evidence covers synchronous arguments. Native C and
LLVM reset that storage on entry to non-entry blocks. The source C loop
body resets its call storage at iteration entry. For direct MIR, the
placement owner requires an admitted site and a unique observer. It also
covers the Log root. The local lifetime fact records both region classes
per routine. Other sites, synthetic field copies, tagged copies and cell
snapshots retain their longer lifetimes. This is not a new language rule
for growing arrays, generic return slots or user-defined calls.

The first split missed local, kept-field and collection observers of a
region concat. With `"tag:" + held` the C replay on the intermediate
driver returned the right value but LSan reported two seven-byte leaks.
The final gate reads the retained local inside the loop, then logs it.
Both a zero-trip loop and an early break return through the cleanup.

## Wire and destination

The six memory projections are generated from the sequential file
writers. A builder receives the program, routine and block fields in
place. Nested row results distinguish an empty contribution from refusal.
Only the result-allocator branch of `pgy_text_builder_finish` transfers
its backing buffer. Child rows can still allocate strings. The two
destinations share the checked literal length and escape decision.

The standard output of `--emit-mir-json-verified` for
`src/self_hosted/compiler/runtime_call_abi_row_manifest.pgy` was
11,437,509 bytes including the terminal LF, SHA-256
`3414fa7ee0050109e5402fdbe4f2462fd92ff0829e14836550af7625bc1270d4`.
The old writer and the new one used the same source input. The old
driver peaked at 190,328 KiB and the final test build at 181,748 KiB.
The intermediate writer with separate routine and block results was
discarded after increasing peak memory. GNU time reports a single
process peak, not a statistical comparison or a full-program estimate.

For a file-size comparison only, Python 3.12 decoded that JSON document
and encoded the same keys and values with MessagePack 1.1.0
(`packb(..., use_bin_type=True)`). The binary was 9,234,291 bytes,
19.26% smaller than the 11,437,508-byte JSON. Decoding with
`raw=False` and serializing as compact UTF-8 JSON reproduced every byte
before the LF. This experiment added no dependency or production format.
It measures neither compiler peak memory nor decode speed. In particular
it leaves the cost of building and validating the facts unresolved.

The current protocol binds JSON bytes to machine admission,
returned-formal evidence and projection identity. In-process typed handoff would have
to preserve all three identities. Any binary wire proposal needs an
explicit version, verified offsets, row identities and bounds, plus
negative replay against both emitters before it could replace this wire.
There is no binary retry or second source of truth.

The whole-program size check used the 10,413 routines of the DRV-2
snapshot before the C guard and completion changes. The same
MessagePack map and array headers and ordered records were packed in
chunks to limit Python's memory use. The top-level map retained its
original key order. A streaming unpack and compact JSON reserialization
restored SHA-256
`2e579665c0c93492e08776a93ecb3345ce5f2911530cc4c9e0fe503d65206393`.
The JSON was 444,542,015 bytes, the MessagePack 359,749,100 bytes
(19.074% smaller). No timing comparison was made.

## Reproduction

The [build profiles](../../../tests/self_hosted/parity/emitted_c_runtime_header_owner.sh)
supply the file bound, wrap and alias flags. The local codegen seed
emitted the installed entrypoint with `--source`, then Clang built the
test executable. The final emitted C had SHA-256
`33ed66c08ca627aae2919692d3f9512e83639d50153f85105ec22a7a6958ba14`.
Machine manifest emission matched the rebuilt native driver.
The scratch binaries have these SHA-256 identities.

| Build | SHA-256 |
|---|---|
| Native `make -j10 compiler` | `49ef60a524967d87e843772aa164570dfc5138aac3f1f59d51f2bff22b3a9606` |
| Codegen seed | `d1faaae5d3b93d6e1de8ab8b387c404b2f4085702805ef37ad4eaee5c1fab635` |
| Old test driver | `44da81473772810ea09494ef3c6e7038c05198fc1ade763f36eaf98ef4a5cb41` |
| Final test driver | `79b9954524b7ad9360a533dfcc60e54815effafc5d7038063542478d85b7fe91` |
| Release seed before the C guard and completion changes | `8d2a8e730512da65a841812c7f5f5484c5757759c4bb3ee2e05d051324fa6ae6` |

Use the rebuilt native binary as `PGY_BIN` and the test driver as
`PGY_SELF_DRIVER_BIN`. Run from the project root in Linux.

```sh
for gate in region_arena region_backend_wiring region_call_temporary; do
    bash "tests/ownership/${gate}_smoke.sh" || exit 1
done
p=tests/self_hosted/parity
PGY_SELFHOST_CC=clang bash "$p/ownership/selfhost_region_allocation_owner.sh"
PGY_SELFHOST_CC=gcc bash "$p/mir/json_projection_output_lifetime.sh"
PGY_SELFHOST_CC=gcc bash "$p/mir/json_projection_join_contract.sh"
PGY_NATIVE_PIPELINE=1 bash "$p/codegen/runtime_call_abi_row_manifest_parity.sh"
bash tests/self_hosted/gates/self_hosted_component_contract_smoke.sh
```

The arena smoke test deliberately exercises its fatal allocation budget.
The test driver also rejected an unobserved bootstrap-root request and
created no file. The five region cases matched file output to stdout
including the expected terminal LF in the stdout framing. The component
gate ran 14 checks, six generated files and 2,728 size checks. Native
build warnings numbered 16. Clang reported 417 warnings on both the
old and final test drivers.
The intermediate C region selector added one missing-return warning.
Moving the invalid-kind guard ahead of both valid results removed it.

The 100,000-iteration loop took one wrapped malloc in native C/LLVM,
source C and direct C/LLVM. The two-operand case with a retained String,
continue and break took three in native and direct C/LLVM. The loop
checked independent results 0 and 1,099,967 and the retained text.
The direct C/LLVM leak checks included the early Option exit. Both
backends refused the three malformed site controls. The writer lifetime
gate observed the dropped-pool mutation under ASan and the independent
join gate still refused the two invalid ownership cases.

## Compiler-size boundaries

One process per request, 14 GiB address space and 1,800 seconds under
[the process owner](../../../tests/self_hosted/parity/mir/full_mir_phase_process_owner.py).
These local builds check separate stages. They are not the native oracle
comparison, release installation or required CI.

An intermediate test driver (`772ccb35…`) ran out of address space
allocating String data during direct C emission. After its panic the
WSL core dump was stopped and the receipt recorded exit 137. The LLVM
request refused a retired member at block 281. A full installed-root
MIR replay with `af784063…` reproduced that refusal. The member was
`types` in `DirectMirScalarProgramAppendExpression`. Wrapping its return
or adding arguments to the acceptance call lost the transfer evidence.
Classifying the borrowed operand columns before the original one-argument
handoff preserved the two Array<String> transfers. No admission rule
changed to accept the failure. A separate source C run with the older
general driver on intermediate sources reported
`single_owner_handle_owner_required` at TextBuilderFinish.

After the transfer fix, the [previous general build](2026-12-26_installed_driver_ownership.md#installed-driver-and-drv-2)
(`5be18e61…`) emitted the 444,542,015-byte source MIR used for the size
comparison. The intermediate release consumer `d4ca88f3…` emitted
36,702,827 bytes of C and 112,032,846 bytes of LLVM. GCC syntax checking
passed with four qualifier warnings and LLVM opt verified the IR.
The C guard and completion changes subsequently changed source locations.
Keep these results separate from the final direct source requests.

The [fixed DRV-2 input](../decisions/2026-12-17_fixed_drv2_input_owned_string_paths.md)
matched its full SHA-256 and 377,264,796-byte extent. The release seed
and the earlier acceptance-function build emitted identical C and LLVM.
The seed's C replay took 77.93 s at 5,319,480 KiB. LLVM took 87.63 s
at 7,098,628 KiB. GCC reported three qualifier warnings. LLVM
`opt -passes=verify -disable-output` succeeded.

| Fixed artifact | Bytes | SHA-256 |
|---|---:|---|
| C | 30,840,132 | `c6d7e638673493c9cfa8ebf87540e179b0b5fb7e1f44e4817272963a9aace639` |
| LLVM | 92,660,814 | `2cf42f5d8738bf2cbb39e573bbedb359f350bbf77e47db88a89995b2dc9592d2` |

The full installed-root snapshot before the C guard and completion changes
used the previous general producer with `--pressure-owned-full-fixpoint`.
Its MIR was 442,766,505 bytes, SHA-256
`67ca901f7592c92df804875e8d8845d9c92f45181ad0257d11e56818b86624fb`.
Both release seed builds (`ee23079c…` and `8d2a8e73…`) produced the
same 36,754,991-byte C file, SHA-256
`031f91fd2f222a89a14f46d05e2c35a1d4b6e56d8b059b3efd0182470a124684`.
Clang's release profile reported 36,316 warnings, mostly labels before
declarations. This local general driver has SHA-256
`13007997faedeefa9fd8753b6408c69f058273961c77bbf9c9d436746e1fdedb`.
It matched the native machine manifest and refused an unobserved bootstrap
root without creating the output.

Using this general driver as the consumer of the same installed-root
MIR regenerated the exact C bytes in 177.86 s at 3,053,872 KiB.
This checks a fixed MIR input. The official bootstrap comparison of
generations two and three is still open for the final tree.

## Final source and writer control flow

The C request on the complete DRV-2 source still refused
`TextBuilderFinish` after the transfer fix. Importing
`src/self_hosted/mir/program_json_memory_projection.pgy` in a tiny
program with a class and Main reproduced it. Reduced instruction,
local-reference, match-field and destructure-field writers each exposed
a nested refusal. The [generator](../../../scripts/render_mir_json_memory_projection.py)
now records completion only on a success edge. A nested refusal leaves
the enclosing loops. Both outcomes reach one Finish in the builder's
declaration scope. An incomplete result returns None without publishing
a prefix. There is no second attempt. The standalone C request then
emitted 12,780,841 bytes and passed GCC syntax checking with 289 warnings.

The general driver above predates the C guard and completion changes.
It consumed the final sources as input. Run each request under the
process owner above and validate each receipt independently. The wall
times and peak RSS below are GNU time measurements including the wrapper.

```sh
root=src/self_hosted/compiler/driver/driver_rung2_main.pgy
"$general" --emit-c-artifact-verified "$root" driver.c
"$general" --emit-source-llvm-ir-verified "$root" -o driver.ll
gcc -std=c11 -Isrc -Isrc/runtime -pthread -fsyntax-only driver.c
opt -passes=verify -disable-output driver.ll
```

| Output | Seconds | KiB | Bytes | SHA-256 |
|---|---:|---:|---:|---|
| C | 158.85 | 10,937,704 | 34,032,853 | `0d45568fc2fb1f4a0bff2970b4b72149cb2b69f446da2a794ae15850444f92b9` |
| LLVM | 202.20 | 10,013,404 | 112,195,485 | `a78608f1e2a54e7e2c438ffa26246e751e1737396e022e20a933cb83db9490a2` |

Both processes exited zero with their groups drained. Both artifact
checks passed. GCC emitted 334 discarded-qualifier warnings.
These checks do not establish compiled program runtime equality.

The native C build of the [instruction writer probe](../../../tests/self_hosted/parity/mir/mir_json_instruction_writer_byte_parity.sh)
timed out after 295 seconds. The nine fixtures were run separately.
Before the completion change, the previous producer emitted the probe's
verified MIR. The release seed emitted C and LLVM from that MIR.
Both executables passed file versus memory byte comparisons, pre-open
sentinel checks and the late nested refusal. After the change, the
codegen seed rebuilt the final probe as C. All nine passed again and
the bytes matched the earlier two backends. Clang reported 379 warnings.
The original native probe build remains unverified.

The [stress runner](../../../tests/self_hosted/parity/ownership/ownership_cleanup_stress_owner.sh)
used the final test driver with baseline writing off. The five judge
controls passed. Each of general C, general LLVM, default C and default
LLVM had 19 CLEAN and four REFUSED_OK rows. No refusal was a codegen
block. This is bounded evidence. The separate selected-binding cases
listed in the [lane state](../state/collection_field_cleanup.md) are
outside this corpus.
