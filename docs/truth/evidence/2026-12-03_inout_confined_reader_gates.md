# Confined readers before an owned `inout` append

Verified on the patch based on `1634ebdbd06f2e99e85717f83fcf1af827532987`.
The Pergyra-built test driver SHA-256 was
`73a40767d1b06b0e6b7d84fd923f9b320da6b142d9b28ff7d30b70b4c1ce89ee`.
Its generated C source SHA-256 was
`86d12fe87d5f86450ccba2c187eec8c1b682df4e60f1185fe9a31c9f9c8d39f2`.

The [replacement cleanup gate](../../../tests/self_hosted/parity/ownership/collection_replacement_cleanup_owner.py)
now includes a direct call to a reader before each append. The reader checks
the length and compares an element. The previous candidate refused the
updated fixture on C and LLVM. The current installed driver ran both
targets under ASan/UBSan with leak detection. Each freed all 55 allocations
(1,096 bytes) and produced the same six values.
The native C and LLVM executables also produced those six values.

Descriptor uses check the callee's typed operations. An earlier read-only or
by-value reader must itself leave the descriptor and any element loans
confined. The work list visits each reached reader formal once per proof.
The same element-loan rule used for replacement retirement checks reads in
these bodies. The negative control with an absent owned push receipt remains
refused on C and LLVM. A source control whose reader returns an element was
also refused by semantic admission (`unproved_formal_element_use_entry`).

The component, replacement cleanup and regenerated keyword inventory
gates passed. This receipt covers the focused behavior.
