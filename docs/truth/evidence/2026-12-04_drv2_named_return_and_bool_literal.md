# Fixed DRV-2 named returns and typed Bool operands

Observed on 2026-12-04 KST. The local implementation was
`ec79208ba1d63a46ef50f0dfdb9a56bfc6a6ee5c`. The installed release driver
SHA-256 was `6aa4a4e087b7a2eedd82293b115632d501f6dba50628dd90d203c22dfcbd8cb4`.
The generated C SHA-256 was
`28a4d1712789011624e596f0b3bf7eef9471165afa50fc546985f667afc7c9ae`, and its
source-graph manifest SHA-256 was
`e9b329f865b0cdb3061b77a7dd4dfe36b26600ef0095fa535a7c7abc45976097`.

## Focused gates

- The record-field gate passed with address and leak checks on both backends.
  Two String array backings travel through a named record, a read-only call,
  and a builder to their matching result fields. The loop retains the recipe
  through a successful assignment, an empty result, and a new populated
  result. The source rejected a retained alias before publishing MIR, and the
  backends refused an unproved builder and an unproved entry owner.
- The populated Bool and Int array gates passed on C and LLVM. The Bool
  fixture covers `[receiver.abi_required]` and observes each element
  expression once in source order. Invalid operand, use and ABI cases fail
  closed.
- The owner caps and the generated vocabulary inventory passed. The
  installed driver CLI gate also passed on the earlier focused binary
  `619ef75ef2087f8c86f0223b7e6942dcb16fa842777e1324a46213c3374886fb`.

## Unchanged fixed input

The observed C and LLVM routes used the same 363,248,436-byte file,
SHA-256 `ab7d3d61e1493616590a98420a181e35cd20f61bf50d04ef9d7a3ce677c4d991`.
Each kept the 1,800-second deadline and the 14 GiB address-space cap.
The WSL receipt directory is `.tmp/fixed-drv2-6150-6617.RzIksR`.

| Target | Wall time | Peak RSS (KiB) | Last observed result |
|---|---:|---:|---|
| C | 22:45.75 | 10,210,260 | Exit 1 at collection ownership transition 7377 |
| LLVM | 22:47.13 | 10,210,292 | Exit 1 at collection ownership transition 7377 |

Both passed routine admission at 6150 and 6617. The graph-plan refusal
preceded final lifetime verification and backend emission. Neither route
published an artifact. Route preparation took 407 s on C and 406 s on LLVM.
The graph-plan stage ran for 947 s and 949 s respectively before refusal.
The timeout-based optimization condition did not occur.

## Remaining evidence

Ordinal 7377 maps to `DirectMirScalarProgramIndexedAssignmentFactSetFromOwners`
at source row 7376. A small loop that initializes, reads, and writes a
borrowed String array reproduces the transition refusal. The diagnostic build
reported that a PhiValue for the same local was counted as a second storage
definition. A store after the loop, with the same array birth and indexed
write, passed both backends.

The next focused build used the admitted phi's same-local identity to keep
the original birth. Its driver SHA-256 was
`49bb5d4637885849a6649dcaa2aca7607827174671b08107361141810917ab4e`.
The small loop printed `kept` twice on each target and passed address and
leak checks. The collection phi gate passed its runtime and refusal cases.
The named return and Bool gates also passed on this build.

Combining the indexed loop with two arrays handed to a successful result
still leaks 64 bytes in two allocations on the early failure exit, on both
targets. An early-return control without the indexed loop reported the
same leak with the release driver used for the fixed run. That exit needs
to retire both local arrays when the result does not take them.

A separate small control with both a retained String array and a fresh empty
sibling field still failed the final return-retirement proof. The focused
named-return check covered a separate all-fields-returned case. The full
fixed-input replay has not reached that final verifier or been repeated
with the phi repair.

Published `main` remained at `e90390dbe3bf87b1ee38bcbdba1ebdb218d7e15e`.
Its [CI run](https://github.com/srtdog64/PergyraLang/actions/runs/47179763450)
passed 34 jobs, including the codegen and self-host bootstrap jobs.
