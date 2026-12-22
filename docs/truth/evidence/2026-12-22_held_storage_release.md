# Releases withdrawn while another place holds the storage · 2026-12-22 KST

The general C and LLVM routes freed storage that another place still named.
The programs are ordinary: a record built from a local Array or String and
then given to an `own` formal, pushed into an Array the caller sees, stored
in an `inout` record, wrapped in a returned Option, or assigned to a local
declared outside the loop. ASan reports a double free or a use after free
on both targets. Drivers of 2026-12-10 and 2026-12-12 do the same. Tree:
WSL `/root/d26`, `1057e8640` on `70db392a2`.
[Directive](../../agent_work_directives/held_storage_release_2026-12-22.md)

## Cause

The owned-local lifetime marks the one local that a hand-over or an
unproved use names. What that local was built from kept its own scope-exit
release. A growth had the same gap: a record a callee handed back and that
then grew left its first name with the old backing, which was freed again.

## Change

- `owned_storage_holder_owner.pgy` (new) records which places keep a
  value's storage: locals, formals, the return, and anywhere outside the
  routine.
- `owned_storage_growth_owner.pgy` (new) finds the names an Array growth
  leaves with the old backing, through callees that grow an `inout` formal
  or return the formal they grew.
- `owned_held_release_owner.pgy` (new) withdraws a release when the storage
  left through another place, outlives the loop pass that made it, or is
  stale. A record whose recipe would end such storage is withheld with it.
- `direct_mir_array_storage_read_proof_owner.pgy` (new) holds the read-only
  proof of formals, moved out of the preservation owner. It also proves an
  `own` formal its callee only reads. Only the holder graph uses that
  answer: such a call takes nothing from the caller.
- A String read into an interpolation is a copy, so it no longer counts as
  a loan that leaves the statement.
- The lifetime computes its marks, recipes and refusals as before and
  applies the withdrawal last. No refusal was added or removed.

## Cost

Withdrawn storage is not released. Each program that used to free twice now
leaks that storage once per call. Of the scratch programs that ran without
an error before, five now leak: a record forwarded and wrapped in an Option
that is only measured, an `own` formal whose member goes into a new record
or into an `inout` record, and two HashMap records given to an `own` formal
or wrapped. Handing the release to the new holder needs a recipe for a call
result whose use is unproved, which does not exist yet.

## Gates

- `direct_mir_held_storage_release_owner.sh` (new, in `ci-push-linux`):
  19 programs print native's output on general C and LLVM under ASan, four
  of them with leak detection. The `8d9ae4692` driver fails it with a
  double free.
- 308 scratch programs, each run on both targets under ASan and LSan with
  the `8d9ae4692` driver and with this one: 91 had a memory error and none
  has one now. The same 50 are refused.
- The 62 gates that run emitted programs under a sanitizer pass, with the leak totals of the ownership
  cleanup stress table unchanged on all four routes.

## Random programs

A scratch generator writes one function of 4 to 8 random statements over
Arrays, Strings, a record of both, a record of that record and an Array of
records, with calls that forward, relabel, extend, consume, grow and store
them. Native output is the oracle; the general C runs under ASan.

| Seed | Programs | Printed native's output | Refused | Memory error |
|---|---:|---:|---:|---:|
| 1, `8d9ae4692` driver | 120 | 101 | 12 | 7 |
| 1, this change | 120 | 108 | 12 | 0 |
| 2, 3, this change | 1,600 | 1,436 | 161 | 3 |

The three are not releases. Each pushes a record into an `inout` Array or
wraps an `inout` record in a local one, then grows the record: the first
name reads the backing the growth moved. The `8d9ae4692` driver and the
`628217db1` one of 2026-12-21 fail the same three. The native compiler copies the
record at the hand-over; the MIR from the self-host producer has no copy
there. No program printed other output than native.

## Still open

Two older defects remain. The `8d9ae4692` driver fails the same programs.

A routine that takes a record as an `own` formal and returns it gives its
caller a result whose Strings the caller frees. When the argument was built
with a String literal, that is a `free` of static storage and the program
crashes, on C and LLVM. Four scratch programs show it: the caller keeps the
result in a local, returns it, returns it through a local, or passes it to
the routine a second time. Two neighbours that grow the record before they
return it freed the backing twice before and leak 16 bytes now.

An Array read after another name grew it is a use after free. Seven scratch
programs push, store or wrap a record and then grow it through the first
name, or the other way round. The three random programs above are of this
kind. The next slice refuses such a read until the producer adds the copy.

## Fixed DRV-2

14 GiB address-space limit, 1,800 s per process, one run each, C and LLVM
side by side, nothing else running.

| Driver | Target | Wall time | User time | Peak RSS (KiB) | Outcome |
|---|---|---:|---:|---:|---|
| `11dbe1c2` (`1057e8640`) | C | 1:55.34 | 109.56 | 4,174,332 | Owned-local lifetime, cell Clone loan |
| `11dbe1c2` (`1057e8640`) | LLVM | 1:54.84 | 109.18 | 4,174,768 | Owned-local lifetime, cell Clone loan |

The input stops at the refusal it stopped at
[before](2026-12-22_readiness28_storage_sharing.md#fixed-drv-2). Time is 2 to 3%
lower than in that run and memory is the same.

## Integration

Battery on `1057e8640`, the CI shards side by side, each in its own tree. This
machine has no Rocq (`PGY_ALLOW_MISSING_COQ=1`) and no OpenSSL headers.

- Passed: codegen bootstrap gen2 == gen3 (134,272 lines), driver bootstrap
  gen2 == gen3 (248,915 lines), domain runtime zone sync, the preparation
  contract, the bootstrap policy corpus, the seed step targets, the core
  shard (118 steps), the self-host shard (16), the gates shard (54, with
  the new gate), the Platform driver shard on C and LLVM, and ten
  ownership, runtime and scalar gates run next to them. No step needed a
  second run.
- Platform `ci-linux` passed 98 of 99 steps. The other one compiles
  `slot_security.c`, which needs the OpenSSL headers.
- Sweep of 2,746 programs against the `70db392a2` rows: C 2,033
  native-admitted, 1,551 equal, 3 wrong, 93 refused on both; LLVM 1,298
  equal, 354 refused on both. No program changed.
- An earlier battery failed two steps on the first version of this change.
  Two new owners did not compile with the native compiler: one dropped an
  Array it had also cloned from, one kept a String borrowed from a record's
  Array across a call that grows that Array. The change was amended and the
  whole battery run again.
