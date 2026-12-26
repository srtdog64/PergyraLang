# How the compiler records a copied element · 2026-12-26 KST

The compiler can insert a `Clone` or the author can write one. The
[inferred](../../../tests/cases/inout_formal_element_store/constructor_argument_then_set_copied_valid.pgy)
and [written](../../../tests/self_hosted/parity/fixture/formal_element_copy_stage1/explicit.pgy)
examples both read `first` after `ArraySet` replaces element zero.
Both print `first` and `77` on separate lines and exit 0. Only the written
copy through default C leaks memory.

## Where the routes diverge

The capture instruction is identical, down to expression digest
`1232960581`. The [MIR call handoff](../../../src/self_hosted/mir/call_handoff_row_owner.pgy)
for routine 4 records one compiler copy at site 4, argument 0 of `Row`,
in the inferred case. The written copy has a complete ledger with zero
compiler copies. Both read formal 6 and replace index 0 on the same formal.

| Emitted artifact | Inferred copy | Written copy |
|---|---|---|
| Verified MIR to C | 8,697 bytes, clean | Identical, clean |
| Source C and default C | Same as verified MIR | 32,222 bytes, 71 bytes in five allocations |
| Source and verified MIR to LLVM | 13,116 bytes, clean | Identical, clean |

The [source scope](../../../src/self_hosted/compiler/driver/driver_source_formal_element_copy_scope_owner.pgy)
returns outside when the compiler made no copy. The [source C projection](../../../src/self_hosted/compiler/driver/driver_source_c_projection_owner.pgy)
uses the dedicated direct claim only for the inferred case. The written
case reaches [declaration handling](../../../src/self_hosted/compiler/driver/driver_rung2_scalar_c_substitution_owner.pgy)
and the [MIR to AST path](../../../src/self_hosted/compiler/driver/driver_rung2_owner.pgy).
The default output uses plain `pgy_as_set`. Neither `Hold` nor `main`
releases the values. The direct output uses an owned replacement and
releases the field, temporary text and caller storage. Clang LSan attributed
32 bytes to array storage, 24 to `ToString`, 6 each to the two copies of
`first` and 3 to the replacement. We compared the explicit source C, default driver and default CLI
outputs byte for byte. The stress gate ran the common artifact once per
sanitizer mode.

## What the old checks missed

- The old [Stage 1 check](../../../tests/backend/formal_element_copy_stage1_contract.py)
  accepted the written copy as inferred. It also accepted a missing clone
  row, a negative graph root, the wrong receiver and a different replacement
  index. The new check ties the pinned source and handoff to the captured
  formal, direct constructor, `Clone`, index and adjacent owned `ArraySet`
  including its replacement expression. The original, renamed and index-1
  cases each rejected eleven independent edits to copies of their real MIR.
  Those 33 controls exercise the Python judge. The driver sees only the
  unmodified artifacts.
- A log containing the code from one diagnostic and the boundary from
  another earned a borrow refusal. The [diagnostic matcher](../../../tests/backend/semantic_borrow_diagnostic.py)
  checks a single ordered record, source basename, positive location and
  exact fact list. The Robin Hood case includes the binding `keys`.
- A previous `REFUSED_OK` could become `ADMITTED_CLEAN` and overwrite the
  baseline. Both comparison and rewrite now reject this loss. Reverting
  each of 35 improvements, losing any of 16 refusals or increasing the
  leak on any of the four written-copy routes failed in both modes.
  All 110 checks preserved the baseline bytes.

## Stress measurements

The [stress runner](../../../tests/self_hosted/parity/ownership/ownership_cleanup_stress_owner.sh)
measured 18 looping inputs, the written-copy control and four native
negatives. All 88 pre-existing cells agreed with the Linux push table
[on PR #13's merge](https://github.com/srtdog64/PergyraLang/actions/runs/51847398914/job/160301506932).
Of 17 newly admitted cells relative to the committed baseline, seven were
clean and ten leaked. Another 18 leaked fewer bytes. The runner generated
the new [baseline](../../../tests/cases/ownership_cleanup_stress/baseline.tsv)
and the PR #14 tree reproduced all 92 results without rewrite mode.

| Route | Admitted positives | Clean | Leaked bytes | Allocations leaked | Borrow refusals |
|---|---:|---:|---:|---:|---:|
| Verified MIR to C | 18/19 | 6 | 397,497 | 20,635 | 4/4 |
| Verified MIR to LLVM | 18/19 | 6 | 397,497 | 20,635 | 4/4 |
| Default C | 18/19 | 1 | 938,236 | 47,650 | 4/4 |
| Default LLVM | 18/19 | 6 | 397,497 | 20,635 | 4/4 |

All 72 admitted attempts matched native C stdout and exit status. There
were no reported ASan or UBSan errors. LSan reported leaks in 53 of them.
Default and general C differed in 13 of the 18 admitted programs. In those
13, default C leaked more bytes. The other five matched byte for byte.
All 18 LLVM pairs matched byte for byte.

- [s14](../../../tests/cases/ownership_cleanup_stress/programs/s14_shared_parts_clone.pgy)
  was the only positive refused on all four routes. Default C rejected
  `Array<Item>`. The others reported `builtin-call`, node 5, row 10,
  `AST_LET_DECL`. None produced a runnable target.
- [s18](../../../tests/cases/ownership_cleanup_stress/programs/s18_mixed_result_copies.pgy)
  printed `2125` on each route. The [earlier breakdown](2026-12-16_ownership_stress_judge.md#where-the-1574-bytes-in-s18-went)
  included 450 bytes of intermediate values and 24 for printing. Those
  stacks are gone. The four stored results still account for 1,100 bytes
  in 200 allocations. Binding 32 has unknown element ownership. Instructions
  8–11 carry shallow mutations and source binding 0. Generated C pushes
  each pointer and drops the array storage at exit.

## Reproduction

The checked code is `fe1169f827f682b44bd18049ee0869c2bdc880c5` on
`9b3375d6a61bccca706ffa909e59eb0bf8788386`. All ten changed test inputs
matched the isolated Linux tree byte for byte. No production compiler
source changed in the review. The driver came from
[PR #14](https://github.com/srtdog64/PergyraLang/actions/runs/51858961031)
whose head and merge share tree `2f635ea923e4e491fa9b7c9503ac2e9a5499db34`.
The [merge push](https://github.com/srtdog64/PergyraLang/actions/runs/51866616316/job/160359745442)
published the same driver and manifest byte for byte. The hosted native
compiler needs glibc 2.43 and LLVM 21.1. We built native locally with GCC 13.3 and LLVM 18.1.3 in Ubuntu 24.04 under WSL.
The native build emitted 16 warnings. The shared probe build reported 82
unreachable statements per probe backend and 20 per identity backend.

Run in an isolated Linux checkout with the matching driver and machine
manifest in `bin/`. Use fresh work directories for the Python gates.

```bash
set -eu
make -j8 compiler
make self-host-formal-element-copy-stage1-test-smoke self-host-dir-intent-source-receipt-test-smoke
for scope in formal-element-copy-stage1 inout-literal-copy map-payload-copy algorithms
do
    python3 -B tests/backend/algorithm_ownership_lsan_gate.py --root "$PWD" \
        --scope "$scope" --work ".tmp/review-$scope"
done
python3 -B tests/backend/memory_algorithm_negative_gate.py --root "$PWD" --work .tmp/review-negative
bash tests/self_hosted/parity/ownership/ownership_cleanup_stress_owner.sh
```

| Local gate | Inputs | Recorded command results | Exact self-host executions under LSan |
|---|---:|---:|---:|
| Registered algorithms | 57 | 1,425 | 285 |
| Inout literal | 1 | 25 | 5 |
| Map payload | 2 | 50 | 10 |
| Formal element Stage 1 | 8 | 125 | 15 |
| Memory algorithm negatives | 3 | 21 | 0 |

All five receipts reported success and no failures. The four runtime gates
verified LSan calibration. Each admitted positive ran on source C, default
C, source LLVM and both raw MIR targets. The strict gate instruments the
LLVM runtime at link time. The stress runner separately instruments the
generated LLVM functions. Stage 1 also checks two outside cases, three
native refusals and the written control's MIR. The three memory algorithm
negatives were compile-only. The shared C and LLVM probes passed all 34
formal cases and six DIR source receipt cases.

| Artifact | SHA-256 |
|---|---|
| Local native | `e72ee6aafc9a0936c3eb73c8e9f39cec72f7430527f8337405090e3ddd87d382` |
| Self-host driver | `3afb6e74733ea83778db31997c7c225795b24a922866af0763288fb53bb5d884` |
| Machine manifest | `44872a80153f54b29a207a5b96abd746ef289b0ebbfdc4220bdfd28c8789b4f2` |
| Stress verdict | `df40bf21b0b3cec6515cf664b6a60abb23d8dbcd9a1de08c92f6b929fc5f5b35` |
| Generated baseline | `46c7581fb433bc40839728eb692998e3d0dd24500191002b5d59eaf06fdd08ac` |

The earlier driver from [the PR #13 push](https://github.com/srtdog64/PergyraLang/actions/runs/51847398914)
was `2f6283c44bd05d34cc5219e5ae38b1bbca61d718a523b36b236c75012486dda4`.
These measurements cover the named inputs. Full compiler-source LLVM,
the frozen DRV-2 replay and the full native corpus were outside this run.
