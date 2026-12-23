# Deletion of the compiler's manual releases, 2026-12-23

Status: landed on 2026-12-23 as `8d6fa9788`, `aab64af70` and `ef68964f6`;
the run record is in [the evidence](../truth/evidence/2026-12-23_compiler_without_manual_releases.md).
Base revision: `1df7b6274`. One lane (this session); no
parallel tracks.

## Objective card

- Objective: the compiler source frees nothing by hand. The general route
  releases what a routine owns, and the driver that CI installs is built on
  that route.
- Priority: memory safety, then the same output as before, then the size of
  the source.
- Fact owners: `owned_local_lifetime_owner.pgy` and the owners it reads for
  every release. The compiler source owns none.
- Last consumer: `tests/self_hosted/parity/driver/driver_bootstrap.sh`, which
  builds the second and third generation with `--mir-json-backend=c`.
- Forbidden: a changed compiler source that only avoids a refused shape, an
  exemption by routine or module, a larger memory or time limit.
- Gates: both bootstraps, the comparison of the two drivers over the program
  list, `direct_mir_compiler_source_shape_owner.sh`, the ownership gates that
  used a deleted release routine, the integration battery.

## Reproduction

The source released arrays, records and texts at 466 places. Some of them sat
in routines whose only work was to free one struct field by field.

## Rules

1. A release statement goes, and so does a routine, a parameter or an import
   that only served one.
2. A test that read a release routine from the compiler reads a copy under
   `tests/`. A test of a deleted routine goes with it.
3. The fixed DRV-2 input still calls `CompilerRetireArrayStorage`. The
   builtin and the seven rows of its caller registry stay until that input is
   replaced.
4. An Array a record constructor took belongs to the record from there on.
   Its release frees the Array where one owner is proved. Elsewhere nothing
   frees it, which is a leak and no refusal.

## Order

1. Rule 4 first: without the manual releases the compiler source has that
   shape, and the general route refused it.
2. The fixed-point job moves its generations to the general C route.
3. The manual releases go.

## Not in this slice

The first driver of a checkout still comes from the codegen seed and the
default C route. The default route goes once the general route compiles every
program native admits.
