# Read-only verification of the sealed CFG graph

Observed 2026-12-02 KST on `bf3dece639a4fd8e73c1ce2f2aeb8be1bd22e5e2`
plus the graph-verification change.

The [published native oracle](https://github.com/srtdog64/PergyraLang/actions/runs/46890131234/job/143512091983)
refused the caller's return of `verified.routines` after the by-value
mutation guard. The guard passed the plan through a digest-only
reconstruction and supplied the routine partition to an owning parameter.
The sealing function still needed the plan after those checks.

Readiness and the wrong-digest check now call the same digest predicate
with a borrowed graph. The wrong-partition check borrows the original
table, copies only the altered block-start column, and still verifies
that a partition with a repaired digest is refused. The sealing function
returns its plan after these checks.

- **Native oracle:** The CI oracle step ran locally via
  `driver_bootstrap.sh` on Ubuntu-C-WSL. It reported zero semantic errors,
  emitted 793,763 lines of C and compiled the oracle executable.
  Executable SHA-256 is
  `06a5ad07ea6d65088ad27b2b440dad32b54beeb0a5b2f375349197fe2345f592`.
- **Installed driver:** Its Pergyra-built executable SHA-256 is
  `53ee32f388e4561626d153167544434c2beb70b6cd9b83ba91be03159a280395`
  and source-graph build-key input SHA-256 is
  `996fdf8bb8b1a5c47bc94c0fcb3733759c953347afbe86c1f15897994ee473d7`.
  The exit-retirement, member restoration, branch member rebind,
  Array<String> cleanup, and installed CLI gates passed on that pair.
- **Structure:** The component caps and generator drift gate passed.

The [fixed canonical admission](2026-12-02_array_string_exit_retirement.md)
was measured with the earlier exit-retirement driver. It reaches the
nested record array statement before graph verification runs.
