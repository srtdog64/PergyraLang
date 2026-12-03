# Owned String elements across `inout` copy-out

Verified on the patch based on `5e3567fecfa7117f2e6c8bc1f2b7eadfa84acc16`.
The installed Pergyra-built test driver SHA-256 was
`ecc44816042d04351709535dc445976b4282a08c4e2250c59d615e66300b2369`.
Its generated C source SHA-256 was
`bc897915cd578626b6198e711b219dc32409f77b41469011de665448a3de50c7`.

The [replacement cleanup gate](../../../tests/self_hosted/parity/ownership/collection_replacement_cleanup_owner.py)
ran the [writeback fixture](../../../tests/self_hosted/parity/fixture/inout_owned_string_writeback.pgy)
with the installed MIR-to-C and MIR-to-LLVM routes. It reached two loop
generations with live elements, short-circuit exits after the first and
second append, a return-expression call and a Void routine.

| Backend | Output | Allocations | Frees | Live at exit | Bytes freed | Peak live allocations |
| --- | --- | ---: | ---: | ---: | ---: | ---: |
| C | `1, 4, -1, -1, false, 1` | 55 | 55 | 0 | 1,096 | 7 |
| LLVM | `1, 4, -1, -1, false, 1` | 55 | 55 | 0 | 1,096 | 7 |

The previous release driver refused this same fixture MIR at ordinal 2 on
both targets. The new driver admits that loop and retires both arrays.
Both executions passed ASan/UBSan with leak detection. Removing the exact
callee append receipt produced a collection-transition refusal at routine
ordinal 1 on both targets and neither published an artifact. The prior
constructor, returned clone and borrowed input checks in the same gate
passed. The component and installed-driver CLI gates also passed.

The proof uses admitted body operations for the exact callee formal. It
requires compatible effects on the local's call sites before assigning deep
cleanup. Descriptor-changing or escaping uses outside that proof and calls
to bodies outside the admitted prefix remain open to further analysis.

The optional Array String layout-closure gate still refuses its owned-return
control at routine 0, local 0 with no admitted cleanup row. The previous
release driver refuses the same unchanged MIR on C and LLVM. That fixture
needs the returned carrier's ownership at the caller.
