# Optimize the fixed DRV-2 run alongside V1

Status: ACCEPTED on 2026-12-08.

The user decided to remove repeated work from the installed self-host
driver's run on the fixed DRV-2 input now, in parallel with the V1
correctness work, rather than after V1.

Reason: wall time grows as the DRV-2 refusal stop moves forward. It was
894 s at the 4954 stop, 1,366 s at 7377 and 1,480 s at 7564. A run that
reaches the 1,800 s limit before the last routine cannot show the V1
ownership goal's zero refusals on that input.

The work follows the closure-blocking optimization policy in `AGENTS.md`:

- Change only the measured repeated operation, behind its existing owner.
- Keep the 1,800 s and 14 GiB limits, the input, the safety rules, and
  every positive and negative gate unchanged.
- Reuse a replayed fact only within its sealed generation. A verification
  mode must replay every reuse, and a gate must run in that mode.
- Keep the refusal stop and its diagnostic the same unless a correctness
  change moves them.
