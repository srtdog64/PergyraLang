# Measurements

Owner: Claude lane (GPT root lane's work since 2026-11-19).
Checked 2026-12-03 KST. Each run records its own source and executable.

## Fixed DRV-2

The [2026-12-03 installed driver replay](../evidence/2026-12-03_drv2_inout_loop_reentry_replay.md)
used the 363,248,436-byte canonical input
`ab7d3d61e1493616590a98420a181e35cd20f61bf50d04ef9d7a3ce677c4d991`
with a 14 GiB address-space limit and 1,800 s per target.

| Target | Wall seconds | Peak RSS (KiB) | Outcome |
|---|---:|---:|---|
| C | 893.86 | 8,531,248 | Builtin refusal at aggregate backing retirement |
| LLVM | 908.75 | 8,530,932 | Builtin refusal at aggregate backing retirement |

The reached ordinal and owner are in [blocker](blocker.md). The preceding
[returned clone replay](../evidence/2026-12-03_drv2_returned_clone_replay.md)
stopped at 4439. The
[receipt correction replay](../evidence/2026-12-03_drv2_push_receipt_replay.md)
stopped at 3817. The
[constructor exit replay](../evidence/2026-12-03_drv2_constructor_exit_replay.md)
stopped at 3816 on both targets. The
[earlier installed driver replay](../evidence/2026-12-03_drv2_loop_constructor_handoff.md)
stopped at 2694. The
[prior field retirement replay](../evidence/2026-12-03_inout_field_retirement.md)
stopped at 2573 on both targets. The
[registered-retirement replay](../evidence/2026-12-03_registered_scalar_array_retirement.md)
reached the same refusal before the assignment-time retirement change. The
[prior replay](../evidence/2026-12-03_array_assignment_replay.md)
stopped at the HashMap Clone site.
The [nested record Array replay](../evidence/2026-12-03_nested_record_array_mutation.md)
stopped at 1805. The [exit-retirement replay](../evidence/2026-12-02_array_string_exit_retirement.md)
stopped at 1697. The runs measured different host loads.
The [previous driver](../evidence/2026-12-02_record_member_binding_and_lifetime.md)
stopped at ordinal 1648 after 594.93 s (C) and 593.78 s (LLVM).
The earlier same-input run peaked at 4,278,420 KiB (C) and
4,278,392 KiB (LLVM). [Memory receipt](../evidence/2026-12-02_record_member_rebind_target.md)
The earlier one-process run at `6ea9e53a8` plus its measured patch wrote a C
artifact at 12,681,836 KiB (12.1 GiB), before the current refusal boundary.
[One-process receipt](../evidence/2026-11-20_drv2_one_process_within_bound.md)

## Default-route parity

Latest recorded 2,746-program sweep, 2026-11-30 on the integrated parser and
loop candidate. This sweep predates the record-member change.

| Target | Runtime equal | Refused by self-host | Other output |
|---|---:|---:|---:|
| Default C | 1,443 | 577 | 8 |
| Default LLVM | 1,033 | 995 | 0 |

The columns cover the 2,028 programs admitted by the native oracle.
[Actual sweep and exact scope](../evidence/2026-11-30_parser_and_loops_integrated.md)

The 1,398-program comparison and its first-error clusters are in the
[baseline record](../evidence/2026-11-22_selfhost_generality_failure_clusters.md).
