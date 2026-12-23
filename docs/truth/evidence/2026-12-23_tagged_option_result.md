# Option and Result as tagged values · 2026-12-23 KST

The general routes store a wrapper the way they store a declared enum.
Tree: WSL `/root/d26`, `ec92c7421`, `50e11c54c`, `87b9d67b1` on `b45c96e65`.
[Directive](../../agent_work_directives/tagged_option_result_2026-12-23.md)

## What changed

The six modules of the enum-error `Result` are deleted. `Option<Double>`,
`Option<Color>`, `Result<Int, String>`, `Result<Rows, Fault>` and nested
wrappers use the constructor, match and record rules of a declared enum.

Three defects on `main` showed up on the way:

- **An `Err` arm of `Result<String>`** was refused by the self-host front end
  and by the MIR producer, because the type names no error. Both take String
  from one rule now, as native does.
- **A failed unwrap on general C** called `abort`. What the program had
  printed was lost and no reason was given. LLVM already reported through the
  runtime panic contract, and C does so now.
- **`ToString(rate ?? 1.5)` on native C** converted the value to an int: 1 for
  1.5, 705032704 for 5000000000. Native LLVM printed the right text.

## Gates

`direct_mir_tagged_value_owner.sh` runs 55 programs on general C and LLVM
under ASan and LSan, 35 of them without a leak, and checks eight refusals. It
then changes the payload type, the order of the payloads, the variant name and
the binding of each wrapper in the MIR: 273 such MIRs are refused on both
targets.

It replaces `direct_mir_general_route_enum_result_owner.sh`. That gate checked
that `Result<Int, String>` is refused. The program runs now, prints what native
prints and releases its error text. The gate's other programs are among the
55.

Every MIR the forged-row scripts of the direct MIR gates write, 603 in all,
was also given to the published driver and to this one. None that the old one
refused is admitted, and none that it admitted is refused.

`default_llvm_unwrap_panic_owner.sh` runs eight failed unwraps on default LLVM
and on general C, and checks that a program without an unwrap still compiles
without the runtime headers.

`float_option` in `direct_mir_general_route_floating_value_owner.sh` was kept
as a refusal of `Option<Float>`. It prints 1.500000 on five routes now.

`coalesce_float_to_string` prints six `??` results through native C and LLVM.

`result_record_array_grown` takes the record out of a `Result` twice and grows
the Array of the first copy. Native frees the storage and then reads it: both
native targets stop with a segmentation fault. The general routes copy the
record and print the second one.

## What still leaks

A text or an Array inside a wrapper is not released: 20 of the 55 programs
lose 3 to 428 bytes, the same as a payload enum that owns one.

## Two drivers over the sweep list

2,746 programs on C and LLVM, against the previous slice: 28 programs that
were refused run on each target now, 22 of them without a leak. No program
changed its output, none gave a memory error, and none that ran is refused.

A driver compiled from its own source by general C matches the regular build
on 2,109 programs in nine modes.

## Integration

- One battery ran on `87b9d67b1`. Passed: codegen bootstrap gen2 == gen3
  (134,436 lines), driver bootstrap gen2 == gen3 (491,219 lines), domain
  runtime zone sync, the preparation contract, the bootstrap policy corpus, all
  125 core steps, 16 self-host steps and 63 gates steps, the seed-step targets
  with the fixed-point driver, the Platform driver shard on C and LLVM, and 25
  ownership, runtime and scalar gates run next to them, 18 of those with gcc's
  C23 default.
- Platform `ci-linux` passed 97 of 99 steps. One compiles `slot_security.c`,
  which needs the OpenSSL headers. The other, the parameter-flow summary,
  passed 30 s on one native compile while a sweep ran beside it. Run again
  alone it passes, and that compile takes 3.8 s.
- Sweep of 2,746 programs on the default routes against the 2026-12-05
  native rows: equal on C 1,562 before and 1,568 now, on LLVM 1,399 and
  1,441. Every changed row went from refused to equal, six on C and 42 on
  LLVM.
- Lowest free memory during the battery: 13.8 GB of 31 GB.

## Fixed DRV-2

14 GiB address-space limit, 1,800 s per process, one run each, C and LLVM
side by side, nothing else running. Both drivers ran in one session, the new
one first. The machine was slower than on the day's earlier run, where
`47a5bbb3…` took 119.60 s and 119.26 s.

| Driver | Target | Wall time | User time | Peak RSS (KiB) | Outcome |
|---|---|---:|---:|---:|---|
| `5bd9df12…` (`87b9d67b1`) | C | 2:26.77 | 131.88 s | 5,543,000 | Emits the program |
| `5bd9df12…` (`87b9d67b1`) | LLVM | 2:37.06 | 132.72 s | 7,655,268 | Emits the program |
| `47a5bbb3…` (`00375f52d`) | C | 2:37.63 | 142.50 s | 6,171,776 | Emits the program |
| `47a5bbb3…` (`00375f52d`) | LLVM | 2:44.99 | 141.63 s | 8,288,564 | Emits the program |

The LLVM text is the same as before (90,482,607 bytes, sha
`46b966f063776d2b`). The C grew by 76,019 bytes to 28,239,392 (sha
`08fb2bb902c8481d`), the panic report of each unwrap.
