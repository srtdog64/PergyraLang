# Kept record locals at readiness 26 · 2026-12-22 KST

The fixed DRV-2 input (`9d809a10…`) stopped at readiness 26 on both
general targets. The last refused push came from routine 984,
`SemanticHashMapCallSignatureFrom`: its String result is read in place
from the local record `shape`, which the routine also passes to
`SemanticHashMapTypeError`. The member had no proved origin, so the result
stayed unproved and its push into an owning Array was refused. This change
lets such a record local be kept. Tree: WSL `/root/d26`, `dccc2b0a4` on
`628217db1`; release drivers built from it and from `628217db1`.

## Change

- `direct_mir_scalar_program_kept_record_local_owner.pgy` (new) decides
  whether a plain record local is kept. Each use must be a member read or
  one argument of a user routine whose formal has the record's type and is
  carried by value or as a readonly ref. A String formal always qualifies;
  a record or Array formal must be in the preservation owner's map. A
  String or `Array<String>` read out of the local may be observed, copied,
  returned, bound to a local under the same rule, or pushed by a copying
  push (effect 1) or a shallow one (effect 2, whose Array owns none of its
  elements). `direct_mir_scalar_program_kept_record_array_element_owner.pgy`
  covers element reads of an Array field.
- The field path, return leaf, leaf kind and derivation owners resolve a
  member of a kept local to the record its definitions produced, with the
  lent bit set, so the caller copies the result. A static selection still
  takes precedence. The walk step moves to
  `direct_mir_scalar_program_string_result_field_step_owner.pgy` (new),
  which keeps the field path owner inside its line cap.
- The kept marks and the preserving formals travel as one scope through
  the walk. The scope runs the preservation proof only when the plan has a
  plain record local. It is not retired: like the preserving maps of the
  other owners, it lives until the driver exits.
- `direct_mir_array_storage_call_preservation_owner.pgy` and
  `direct_mir_record_formal_loan_owner.pgy` take a `text_loans` flag. The
  kept rule asks without text loans: a callee may lend the text on, since
  a kept record is never released and no holder of a loan frees it. The
  release lifetime, sharing and owned local lifetime owners pass `true`
  and keep their answers.
- `owned_kept_record_storage_owner.pgy` (new): the projection dies if the
  owned local lifetime would release a kept local (a mode, a recipe or an
  Array exit binding).

## Cost

A kept record is never released. In every positive below LSan reports its
storage once per call. HEAD already leaves such a record unreleased when
the field it returns is not pushed: a routine that returns
`shape.canonical` or `shape.names[0]` to a print or a comparison leaks the
record on both general targets of `628217db1`, because the owned local
lifetime does not release a record whose storage the result reads. The
kept rule extends that to pushes, which HEAD refuses. On the fixed input
76 record locals in 51 routines are kept; the results of those routines
are 18 unproved, 15 lent and 18 mixed. The leak goes when the return moves
the field out of the record and the record releases the rest. A lent or
mixed result also needs the producer's Clone (work list O4). A static
selection that proves the record takes precedence.

## Set aside

A greatest fixpoint that proves String formals loan-free (the callee
neither stores nor returns the text) cleared the census rows of
`SemanticError3` and its fact helpers, but not `SemanticCanonicalTypeName`,
which may return its argument into `SemanticConstructedTypeNameFactFrom`.
The rule above admits routine 984 without it, so it is not in this change.

## Fixed DRV-2

One idle session after the second battery, 14 GiB address-space limit,
1,800 s per process, one run each, the HEAD driver first.

| Driver | Target | Wall time | User time | Peak RSS (KiB) | Outcome |
|---|---|---:|---:|---:|---|
| `25863748…` (`628217db1`) | C | 1:06.72 | 63.89 s | 4,065,440 | Readiness 26 |
| `25863748…` (`628217db1`) | LLVM | 1:06.96 | 64.10 s | 4,065,024 | Readiness 26 |
| `164205a0…` (`dccc2b0a4`) | C | 1:37.81 | 94.47 s | 4,128,156 | Readiness 28 |
| `164205a0…` (`dccc2b0a4`) | LLVM | 1:37.53 | 94.49 s | 4,127,952 | Readiness 28 |

The 30 s of extra user time is spent after readiness 26, which the HEAD
driver never passes. Stack samples of the earlier candidate driver
(`a51800ffe`) at 20 to 95 s: up to 60 s the input is read and the
readiness code runs; from 70 s on, every sample is in
`DirectMirArrayStorageReleaseLifetimeReady` (the preservation map, then
release requirement propagation), the readiness 28 check that now runs.
Earlier sessions under load ran the same kind of pair at 1:12 to 1:22
(HEAD) and 1:46 to 2:04 (`a51800ffe`), so compare rows of one session
only. The first refusal is readiness 28, Array storage release
([directive](../../agent_work_directives/drv2_array_storage_release_2026-12-19.md)).

## Gates

- New `tests/self_hosted/parity/direct_mir/direct_mir_string_result_kept_record_owner.sh`,
  in the push shard after the field path gate. Five kept results print
  their stdout on C and LLVM under ASan, with leak detection off. Four
  neighbours fall outside the rule and are refused at readiness 26: a
  callee grows the record's Array and returns it, the text is stored in
  another record, the record comes from a call that forwards a local
  record, and a callee replaces an element of an Array it shares with the
  record, which frees the text the result reads. The HEAD driver refuses
  the first positive at readiness 26.
- `direct_mir_string_result_field_path_owner.sh`: seven programs that the
  HEAD driver refuses now take the kept route. Each prints the same stdout
  on C and LLVM with no ASan error, so they run with leaks allowed:

  | Program | Stdout | A release of the record would |
  |---|---|---|
  | `mixed_record_forwarded_join` | `static,forwarded` | free the Concat field the caller reads |
  | `selected_static_with_owned_failure_missing_guard` | `static,discard b` | free the field the unguarded rejection returns |
  | `selected_static_with_owned_failure_mixed` (now also runs its dynamic exit) | `static,none,dynamic mixed` | free the dynamic field |
  | `selected_static_array_borrowed` | `static,none` | free a borrowed element |
  | `selected_static_array_shared_definition` | `static,none` | free storage both exits share |
  | `selected_static_unknown_context`, `selected_static_wrong_context` | `dynamic a,dynamic b` | free the dynamic field |

  The mixed join handed to a callee that returns the record
  (`mixed_record_handed_on`, new) stays refused at readiness 26. A handed
  record refuses whatever its fields hold: the guarded static selection
  with the same handoff is refused too.
- Passing on the candidate: `direct_mir_string_result_lending_owner.sh`,
  `direct_mir_general_route_readonly_string_result_owner.sh`,
  `direct_mir_general_route_moved_record_formal_release_owner.sh`,
  `direct_mir_owned_string_result_composition.sh`.
- Failing with the same message on the HEAD driver, in the tag or manual
  `self_host_parity.yml` only: `direct_mir_owned_string_call_result_owner.sh`
  (`Array<String> cleanup requires an admitted ownership row`) and
  `direct_mir_scalar_owned_string_parameter_owner.sh` (it expects
  `pgy_as_owned_single`, which `src` no longer emits).
  `direct_mir_owned_string_argument_source.sh` stops in the native front
  end (an `own` String formal given a field read) before any driver runs.

## Integration

- First battery, on `a51800ffe`: `make ci-push-linux` passed 181 of 183
  steps. `direct_mir_owned_string_reachable_proof.sh` panicked with an
  Array index out of bounds: its probe plan has no graph owner rows, and
  the derivation ran the preservation proof on it. The preparation
  contract stopped at four line caps (derivation 177 of 165, leaf kind
  101 of 100, field path 89 of 70, provenance fact 25 of 24).
  `dccc2b0a4` runs the proof only for a plan with a plain record local,
  drops the scope's retire call (the probe counts eleven), and moves the
  walk step and the scope setup out of the capped owners.
- Second battery, on `dccc2b0a4`, 7,320 s:
  - codegen bootstrap gen2 == gen3 (134,272 lines), driver bootstrap
    gen2 == gen3 (245,757 lines), domain runtime zone sync, preparation
    contract (Rocq absent, `PGY_ALLOW_MISSING_COQ=1`), the seed step
    targets, the record field Array ABI gate and the bootstrap policy
    corpus (3 sources in subset): passed;
  - `make ci-push-linux`: all 183 steps passed; the two sanitizer jobs,
    `runtime now`, scalar widening, and the kept record and field path
    gates under `-std=gnu2x` passed;
  - sweep of 2,746 programs against the `628217db1` driver: C 2,033
    native-admitted, 1,551 equal, 3 wrong, 93 refused on both drivers;
    LLVM 1,298 equal, 354 refused on both; no program changed;
  - Platform driver shard (C and LLVM) passed in 2,227 s; Platform
    `ci-linux` stopped only at `slot_security.o`, which needs OpenSSL
    headers this machine does not have.
