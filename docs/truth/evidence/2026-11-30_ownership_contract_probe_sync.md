# Ownership contract probe synchronization

Observed in Ubuntu-C-WSL with the compiler sources from `26a3bc3bd`.
The [published run](https://github.com/srtdog64/PergyraLang/actions/runs/46415728366)
passed 33 of 34 jobs, including the installed compiler pair and the
[224,554-line driver fixed point and policy corpus](https://github.com/srtdog64/PergyraLang/actions/runs/46415728366/job/141872666885).
The [contract shard](https://github.com/srtdog64/PergyraLang/actions/runs/46415728366/job/141854015413)
failed on an old probe argument list and an earlier member-copy refusal.

The formal-key probe starts with the empty copy overlay used by the
production first analysis. The member-copy probe checks the exact Clone
at the initializer root in verified MIR. The default C artifact prints
`8` under ASan and UBSan. The LLVM route still refuses the unsupported
record initializer before publishing an artifact.

Of 646 inputs in the inout-effect admission probe, 15 former refusals
are now admitted by both C- and LLVM-built probes. Fourteen have compiler
Clone sites in verified MIR. The remaining program explicitly clones
its MapGet result. Native and default C agreed on the observed results
under ASan and UBSan with leak checks disabled for this copy comparison.
Two nested array inputs initially trapped on index one of the one-element
original in both runs. The corrected index-zero fixtures both print
`5` under instrumentation. The focus probe passes 22 execution cases
and 11 analysis refusals and rejects the mutated receipts. Its copy-view
mutation empties a currently issued nonempty map and keeps the row shape
valid. The diagnostics for three still-refused cases now identify
the unproved caller release source or the first invalid ref binding.
The installed collection gate issues a Clone at the extracted array field
and both MIR consumers print `original` like native. The move-back and
borrowed-array source controls still refuse before artifact publication.

The local identity, shared-copy and collection contract checks passed.
Identity ran 208 checks. Each inout-effect probe checked 652 source
admissions and its diagnostic and receipt cases. The last installed
collection test consumed the exact issued MIR on both backends.

The independent member-copy fixture still has a separate 48-byte leak
across two buffers in default C. LeakSanitizer confirmed the
[32-byte general MIR regression](2026-11-30_record_array_replacement_cleanup.md)
is fixed on C and LLVM. The
[full DRV-2 field transfer](2026-11-30_array_string_generation_replay.md)
still requires the caller's old-field retirement and the move to its
verified copy-out. The collection authority remains ACTIVE.
