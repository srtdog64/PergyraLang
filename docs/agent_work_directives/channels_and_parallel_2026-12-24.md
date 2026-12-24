# Channels and parallel blocks, 2026-12-24

Status: landed on 2026-12-24 as `73802bfc0` to `dd8683aeb`; [evidence](../truth/evidence/2026-12-24_channels_and_parallel.md).
Base revision: `3744cc93f`. One lane (this session); no parallel tracks.

## Objective card

- Objective: the self-host routes compile channel programs and `parallel`
  blocks with native's output, on C and LLVM.
- Priority: no data race and no read of released storage first, then the
  number of admitted programs.
- Fact owners: `channel_surface_lowering_owner.pgy` and
  `parallel_surface_lowering_owner.pgy` for the calls that the written forms
  become, `parallel_surface_capture_owner.pgy` for what an arm takes from the
  function around it, `ast_channel_identity_verdict_owner.pgy` for the one
  binding of a channel,
  `direct_mir_scalar_cfg_program_channel_identity_owner.pgy` and
  `direct_mir_scalar_cfg_program_parallel_run_identity_owner.pgy` for the same
  rules on the MIR.
- Last consumers: the call emitters of both targets and the release plan.
- Forbidden: an arm admitted because the front end admitted it, a race judged
  by the names of variables alone on the route, a sequential run of the arms.
- Gates: the gates of the evidence, the 2,746-program comparison, the
  integration battery.

## Rules

1. A channel is one immutable local. Only the arms of a block name it through a
   parameter, because the block ends after its arms.
2. The arguments of all arms are read before the first arm starts.
3. Of two arms that name one place, neither writes it. A number is the
   exception: the arm that reads it gets the value from before the block.
4. Two parameters of one record or subject type may be one object.
5. An arm takes nothing that reaches a collection.
6. A form that the pass does not cover stays in the tree as written, and the
   statement owner refuses it.

## Next

The join form: `parallel (x in xs) join with …` as a statement and as a value.
The copies the self-host producer does not land (work list O4) need a decision
about the fixed input.
