# Published loop writeback CI

GitHub Actions ran on `d15aad5e83b73421921ba22bfd6d8cc6896b19c7`
on 2026-12-03 KST. [CI 47106634786](https://github.com/srtdog64/PergyraLang/actions/runs/47106634786)
completed with 34 successful jobs.

The [bootstrap job](https://github.com/srtdog64/PergyraLang/actions/runs/47106634786/job/144267875370)
executed the installed-driver CLI, including MIR diagnostic, source-to-C,
source-to-MIR and MIR-to-C behavior. The
[integrated fixed-point job](https://github.com/srtdog64/PergyraLang/actions/runs/47106634786/job/144287771911)
reported `gen2 == gen3 (226594 lines)`.

The [separate fixed DRV-2 replay](2026-12-03_drv2_inout_loop_reentry_replay.md)
advanced C and LLVM to the private aggregate storage release at 4954.
