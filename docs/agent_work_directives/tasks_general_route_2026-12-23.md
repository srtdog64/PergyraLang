# Tasks on the general routes, 2026-12-23

Status: landed on 2026-12-23 as `fb86241cb`;
the run record is in [the evidence](../truth/evidence/2026-12-23_tasks_general_route.md).
Base revision: `1df7b6274`. One lane (this session); no
parallel tracks.

## Objective card

- Objective: the general C and LLVM routes run a program that starts a
  routine with `spawn`, awaits it, or cancels it.
- Priority: no storage shared between a task and its starter without a proof,
  then the output native prints, then admission.
- Fact owners: `task_call_runtime_owner.pgy` for the runtime's symbols and
  shapes; `direct_mir_scalar_program_task_handle_owner.pgy` for the types a
  task may take and give back;
  `direct_mir_scalar_cfg_program_task_spawn_identity_owner.pgy` for the
  routine a spawn starts.
- Last consumer: `direct_mir_scalar_cfg_program_task_block_owner.pgy`, which
  writes the start and run function of each spawned routine.
- Forbidden: a pointer into the starter's storage in a task's block, a route
  per program shape, a symbol spelled in an emitter.
- Gate: `direct_mir_task_call_owner.sh`, the 2,746-program comparison, the
  integration battery.

## Rules

1. A spawn is a direct call of one routine of the program under its own
   expression kind. Its arguments run in the starter, from left to right.
2. The task's block holds a copy of each String argument. The task frees the
   copies after the routine returns, so the starter's releases need no change.
3. A String result is copied by the task unless every return of the routine
   gives fresh storage. The awaiting routine owns what `await` returns.
4. A formal of the routine must be a number, a Bool or a String passed by
   value; the result must be one of these. Everything else is refused.
5. The worker pool starts with the entry routine and stops when it returns.

## Not in this slice

An `extern` routine as a task; Array, record, `Option` and `Result` arguments
and results; `RemoteFuture`. The MIR does not carry the lane of
`spawn blocking`, so such a task runs on the worker pool.
