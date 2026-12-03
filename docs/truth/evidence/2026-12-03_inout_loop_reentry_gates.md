# `inout` cleanup at a re-entered array definition

Verified on the patch based on `390a0ff3a0f342dc71db61d12b6d40f246f0b9c1`.
The Pergyra-built test driver SHA-256 was
`ab30968c1d234e4fd732f96e8aa97d3cd46b142388867eea654391bffc6148d5`.
Its generated C source SHA-256 was
`538a21ddd66441b6e1f4e3c2432885b5271efc230ca5894da84b684dacc751d1`.

The array definition and its typed CFG determine whether a new generation
can replace a previous one. Re-entered definitions require the writeback
proof before issuing the new cleanup. A single-birth definition continues
to use its existing lifetime proof. This keeps the [single-birth reader
case](2026-12-03_drv2_single_birth_readers.md) as a separate obligation.

The [replacement cleanup gate](../../../tests/self_hosted/parity/ownership/collection_replacement_cleanup_owner.py)
executes the loop body, conditional returns, a call in a return expression,
and a Void exit with recursive copy-out, set, pop and text copying. Both
installed targets freed all 59 allocations, 1,149 bytes, with leak detection
and zero live allocations at exit. Both native targets matched their output.
Absent append and pop receipts still fail closed on both targets. The
component and regenerated keyword inventory gates passed.
