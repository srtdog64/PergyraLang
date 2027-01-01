# Agent Rules

This repository is in beta-closure mode. Prefer source-of-truth closure over
cosmetic reshuffling.

## V1 Scope

V1 is one condition and two goals, and nothing else. Work that serves none of
them is out of scope. The plan, the measurements and the current state are in
`docs/agent_work_directives/v1_scope_ownership_and_selfhost_generality_2026-10-14.md`.

- **No leaks, the first condition.** A program the compiler admits releases
  everything it allocates, with no manual release in its source, on native C,
  native LLVM, default C and default LLVM alike
  ([2027-01-01 decision](docs/truth/decisions/2027-01-01_no_leaks_is_the_first_v1_condition.md)).
  - LeakSanitizer reports nothing when `Main` returns.
  - Memory does not grow with the number of repetitions when the data the
    program keeps does not grow.
  - Double frees and reads of freed storage stay at zero at the same time.
    Refusing a program that ran before is not a fix for its leak.
- **Ownership automation.** Ownership-based automatic memory management
  compiles the canonical compiler program with no manual drops. It is done
  when the first condition and all of these hold:
  - zero ownership refusals on the fixed DRV-2 input;
  - the full canonical program is admitted, changed only by the explicit
    `Clone`s at real sharing sites that the
    [2026-10-25 decision](docs/truth/decisions/2026-10-25_real_sharing_site_may_take_explicit_clone.md)
    allows;
  - positive and negative gates are preserved.

  Weakening a safety rule to reach zero does not count.
- **Self-host generality.** The installed self-host driver compiles every
  program the native compiler admits, on C and LLVM, with runtime-equal
  output and no `CODEGEN ERROR` route refusals.
  - Each backend has one general MIR-consuming emitter, organised by MIR
    instruction kind, expression node kind and ABI layout row.
  - Do not add per-program-shape admission routes (`direct_mir_*`). Delete
    them as the general emitter covers their programs.
  - The MIR to AST text round trip goes the same way.
- **One commit.** The first condition and both goals hold on the same
  published commit:
  - the bootstrap builds and gen2 == gen3;
  - required CI is green, with the bootstrap and installed-driver jobs
    actually executed.
- **Not in V1:**
  - new language words;
  - ownership precision beyond the canonical program (later cases are found
    in use);
  - performance work that blocks nothing;
  - SoT rows neither goal passes through. Do not count closed SoT rows as
    progress;
  - the next milestone,
    [V1.5](docs/truth/decisions/2027-01-01_v1_5_follows_v1.md). None of its
    work starts before V1 holds.

## Resume Context

- Start a resumed session with `docs/current_work_handoff.md`, then verify its
  checkpoint with `git status`, the named owner document, and the named
  focused gate.
- Resume only from the handoff's top `Active self-host context` card. Everything
  below its historical archive boundary is evidence for lookup, not an active
  work queue. Do not revive an older checkpoint because it is longer or more
  detailed than the active card.
- External-project provenance, library-adoption research, architecture reviews,
  and performance proposals are inactive unless the active card names one as
  the exact blocker or the user explicitly reopens it. In particular, Insere
  and Zeno are bounded provenance, not compiler context owners.
- `docs/current_work_handoff.md` is a navigation snapshot, not semantic
  authority. The SoT registry, active rung owner, protocol/ABI registry, and
  executable gates remain authoritative when a handoff and the current tree
  disagree.
- After a material work session, refresh the files in `docs/truth/state/`
  that your lane owns: exact HEAD/dirty state, active executable rung, last
  green gate, next falsifying fixture and any blocker. Do not record an
  inferred continuation as completed work.
- `docs/current_work_handoff.md`'s top card is a facade. It links to
  `docs/truth/` and holds no facts of its own. The rules are in
  `docs/truth/README.md`:
  - one fact in one place;
  - `state/` is overwritten in place and kept at 60 lines or fewer per file;
  - a decision gets its own dated file under `decisions/`;
  - a run record goes under `evidence/` and is never edited;
  - each lane edits only the files it owns.

  Never append history to the facade or to a frozen document. A user
  decision that is still pending goes in `docs/truth/decisions/` as an
  OPEN file.

## Developer Experience Is A Core Invariant

- The language slogan is: `개발자가 즐거워야 유저도 즐겁다.`
- Preserve strong typing, evidence, ownership, and fail-closed behavior without
  exposing proof strategy, execution lane, materialization, layout, or backend
  mechanisms as routine user choices.
- Prefer one sound default. Add explicit syntax only for a real authority,
  interoperability, observable-cost, loss-tolerance, or ownership boundary.
- Derived choices must remain inspectable through diagnostics or IR facts.
  Convenience must not hide failure until runtime.
- Treat repeated Option/Result rituals, one-element out-parameter arrays,
  namespace prefixes, and string-concatenation pyramids as language DX debt,
  not as failures of user discipline.
- The selected direction is compiler-owned ownership cleanup, not tracing GC.
  Its adopted name is ownership-based automatic memory management
  (`소유권 기반 자동 메모리 관리`): GC-like authoring convenience from
  ownership evidence, not runtime reachability collection. Treat it as a core
  value-lifecycle mechanism. Compare GC safety and costs only under explicit
  models and premises; never turn a bounded proof into universal superiority.
  Do not make manual deep-drop, field carrier/restoration or additional own/ref
  annotations the default response to missing compiler inference. Preserve the
  actual safety boundary while fixing its fact producer and cleanup synthesis.
- A default-mode aggregate parameter (a struct, Array or other collection
  value) shares its storage with the caller. When the callee mutates that
  storage in place or returns it, the call moves the argument: the caller may
  pass a fresh value or reassign the binding from the result (`x = F(x)`),
  with no copy at a last use. When the caller uses the value again, the
  [2026-10-22 decision](docs/truth/decisions/2026-10-22_moved_argument_used_again_is_copied.md)
  permits a compiler-inserted `Clone` only when it copies the whole value
  independently; a shallow or unsupported copy stays refused. The compiler
  infers the move from the callee's summary, records any copy in MIR, and
  names the moving callee/parameter in a refusal. There is no new annotation.
  This supersedes the unconditional later-use refusal in the
  [original decision](docs/truth/decisions/2026-10-18_default_aggregate_move.md);
  copy admission alone is not evidence that the copy is automatically freed.
- Record any annotation/copy increase in the whole-chain plan with its real
  authority, transfer, interoperability or observable-cost reason, missing
  fact, last consumer and removal condition. Measure added/deleted ceremony
  with a fixed source/AST boundary; a global keyword count is not a verdict.

## Objective Function Before Structure

- Before a structural change, ownership repair, or SoT closure, state the
  objective, priority order, fact owner, last legitimate consumer, forbidden
  fallback, and verification gate.
- Do not treat a familiar compiler architecture as a neutral default. Import
  its invariant only after mapping that invariant to Pergyra ownership and
  evidence lifetime; otherwise it is a reference, not an implementation plan.
- If the prompt leaves priorities implicit, use this repository order:
  semantic identity and one SoT, owner-directed facts, fallback removal,
  behavioral negative gate, then patch size and conventional architecture.
- See `docs/tooling/131_ai_coding_atomic_units.md` section 3.1 for the objective-card
  template. An AI-probable next step is not proof of the right next step.
- When ownership moves as the compiler grows, follow
  `docs/compiler/180_compiler_logical_spine_handles_gates.md`: keep identity stable,
  migrate consumers, fail closed, delete the old owner, and add a behavioral
  negative gate for the old read path. Do not leave dual-read or `new ? old`
  compatibility authority.
- Top-level compiler fact families must be declared in
  `docs/semantics/sot_owner_spine_registry.md`. A registry row fixes owner
  identity; it may be marked `CLOSED` only after consumer migration, missing-
  fact failure, old-path deletion, and a negative gate all exist.

## Whole-Chain Overview Before Implementation

- Survey the whole affected system and its end-to-end ownership/dependency
  chain before changing code. Bound the survey by the invariant and active
  executable rung, not by the first failing diagnostic or currently touched
  file. This is not permission to refactor unrelated parts of the repository.
- Trace the production entrypoint, fact producer and authoritative owner,
  identity and lifetime of carried facts/storage, all reached consumers and
  their callers, the last legitimate consumer, and publication or retirement.
  Include branch/backend routes, duplicate authority, legacy reads, and
  bypasses where they participate in that chain; verify the map against source.
- When a reached owner reports only its first failure, enumerate the complete
  failure set on the fixed semantic input before choosing a contract, by
  instrumenting a scratch copy of that owner if needed. A fixed first failure
  is one data point, not the remaining change set.
- Fix a compact closure plan before implementation: current and intended
  ownership, every required owner/consumer change, affected signatures and
  transfer/restore/release obligations, old paths to delete, dependency order,
  acceptance gates, and falsifying cases. Record unknowns explicitly and
  investigate those that could change the ownership decision before editing.
  Keep this plan with the existing objective card or work directive; it is
  navigation, not a new semantic source of truth.
- Small patches and narrow tests are execution units within that complete
  plan, not the planning or completion boundary. Do not chase diagnostics one
  site at a time, accumulate local exemptions or adapters, add copies that
  sidestep the chosen ownership contract, or call a seam closed because the
  most recently touched files pass while its remaining owner/consumer
  obligations are still open. A copy is acceptable only when the plan chooses
  it as that contract, as with an explicit copy across a worker boundary.
- If an unplanned consumer or ownership dependency appears, revisit the chain
  map and remaining change set before extending the patch. Preserve one
  coherent ownership decision across the chain rather than letting successive
  local fixes choose conflicting contracts.
- Completion is measured against the whole planned chain: consumers use the
  admitted owner, missing facts fail closed, forbidden old paths are deleted,
  and relevant negative/integration gates ran. Keep executable substitution,
  installed-driver, and CI evidence explicit where the active rung requires
  them; a partial green slice is not whole-chain closure.

## Do Not Add These Anti-Patterns

- Keep `helper` narrowly literal: a helper may contain only minimal stateless,
  policy-free utility code with no semantic or backend decision, state/stage
  transition, registry, cache, fallback, ownership choice, or dispatch. Code
  that owns any such responsibility is an owner and must be named for it.
- Do not add unnecessary helper functions or new generic `*_helper*` buckets.
  A one-off wrapper that only hides local logic is debt. Existing legacy helper
  paths may be renamed into responsibility-named owners or removed, but must
  not justify another helper bucket.
- Do not add tests that check whether text exists or does not exist in the
  repository's own docs or source: required or forbidden doc phrases, a symbol
  that must be named in a file, a removed name or file that must not return,
  occurrence counts, file lists, CI step or test lists. They pin wording and
  layout, not behavior, and they were removed on 2026-10-13
  (`docs/agent_work_directives/test_text_scan_removal_2026-10-13.md`). A gate
  compiles or runs something and checks its result or the artifacts it
  emitted. The only static checks are generator drift (`render_* --check`),
  line-size caps, tree-wide hazard lints with a stated hazard (for example
  unsafe libc string calls), layer import rules, and link/encoding integrity.
- Do not add empty `try` / `catch` blocks, silent catch-all handlers, or
  "ignore and continue" error paths. Use `Result`, a structured diagnostic, an
  explicit invariant, or a documented panic boundary.
- Do not re-scan AST/program roots when a typed owner seam, MIR fact, AIR
  evidence node, or DAG metadata fact already owns the answer.
- Do not concatenate a large program-global fact serialization with per-routine
  local rows. Keep global and local facts in a structured view, preserve the
  owner's explicit lookup order, and measure the fixed compiler-scale input.
  A byte-equal output alone does not excuse repeated whole-program copies.
- Do not keep a borrowed `LLVMVarEntry *` from `llvm_scope_lookup()` across
  `llvm_scope_push`, `llvm_scope_pop`, or `llvm_scope_declare`. Snapshot
  `alloca` / `type` first; scope declarations may realloc the frame storage.
- Do not pass growable runtime container storage (`Array`, `Slice`, `List`,
  `Queue`, `Set`, `HashMap`) across `parallel` / `async` / worker boundaries by
  raw pointer. Use a channel/result boundary, an explicit copy, or a documented
  pinned read-only view owner. Rehash/grow plus concurrent read is UB.
- Do not let detached `async { ... }` capture local storage by pointer,
  including `Channel<T>`. `Channel<T>` is a mutex/condvar-backed value today,
  not a copyable shared handle. Use `parallel`, `async func`, or an explicit
  handoff boundary instead.

## Default Work Loop

1. Name the invariant and source-of-truth seam; survey the full affected chain.
2. Fix the objective card, closure boundary, complete required change set,
   dependency order, and acceptance/falsifying gates before implementation.
3. Implement the plan in small coherent slices that move the decision and its
   consumers behind the owner; do not substitute isolated diagnostic fixes.
4. Add or tighten a behavioral negative gate: an input the old path accepted
   or answered must now be refused or fail closed. Deleting the old code is
   the removal; do not add a text scan that it never returns. Run the narrow
   gate first; broaden after the slice is stable.
5. Check the entire planned chain at its integration boundary, including the
   last consumer and old-path deletion. Revisit the plan if new dependencies
   appear instead of silently extending a sequence of local patches.
6. Report closure only with the required evidence; otherwise identify the
   exact remaining obligation and update the handoff without claiming closure.

## Hard Self-Host Progress Guard

- Keep one active self-host rung in this order: production entrypoint, direct C
  bypass to delete, Pergyra fact owner, last orchestration consumer, focused
  parity/negative gate, and installed-driver evidence. Bounded optimization
  may unblock the next closure step under the policy below; it is not a
  separate track or a phase deferred until every SoT row is closed.
- Do not start a general query engine, cache architecture, library adoption, or
  unrelated SoT cleanup while an executable rung is open. Instrument only the
  reached Pergyra owner needed to identify the remaining falsifying cases of
  the active rung.
- SoT is a hard-substitution rung condition, not an independent cleanup track.
  Close only the semantic seam reached by the one active executable rung.
- Basic ownership closure has a fixed finish line: no leaks (V1 Scope, first
  condition), zero ownership refusals on the fixed DRV-2 input, admission of
  the full canonical program (changed only by the explicit `Clone`s the
  2026-10-25 decision allows), preserved positive/negative gates, and required
  compiler CI green on the same published commit, with bootstrap and
  installed-driver checks actually executed. Skipped jobs, reduced inputs or
  weakened safety are not green. Once met, finish this baseline; do not extend it for hypothetical precision
  or additional owner/model/fixture counts. Reopen refinement only for a
  reproducible failure in a real use case or an explicit user request. Name
  the missing fact, existing owner, last consumer and falsifier first; prefer
  repairing that owner over creating another. This scoped finish does not
  close every SoT row or establish whole-language memory safety.
- Do not make more than two consecutive SoT-only commits. Before a third, land
  an executable replacement delta or record the exact missing fact, owner,
  last consumer, and falsifying fixture as BLOCKED.
- Count progress only when a Pergyra implementation replaces a real C-owned
  compiler path. Owner files, tests, documents, and LOC are supporting evidence,
  not substitution progress by themselves.
- Treat a test as a falsifier of a named ownership claim, not as the objective
  function. A green row cannot excuse dual authority, an undeleted fallback,
  or repeated reconstruction of an admitted artifact.
- Count completeness and performance work by semantic execution target. When
  multiple inventory rows project to one import-composed program, execute that
  program once per stage/run, record unique checks and reuses, and attribute
  the result back to the rows. Validate a cumulative graph once at its owner
  boundary.
- Before delegating parallel work, fix the whole-chain map and closure plan,
  objective card, owner boundaries, independent edit scopes, and one shared
  integration gate. Do not use agent count, token volume, fixture count, or
  generated files as progress evidence, and do not open parallel
  implementation tracks on the active executable rung.
- Agent work directives are temporary coordination artifacts, not numbered
  architecture documents. Store them under `docs/agent_work_directives/` with
  descriptive filenames without a leading document number, and follow that
  directory's `README.md`.
  Put read-only findings under `docs/audits/`; neither location owns compiler
  semantics, progress, registry status, or a successor implementation rung.
- If wall time, memory, or artifact count grows faster than the semantic input,
  stop expansion and identify the repeated owned operation before adding a
  cache, shard, worker, timeout, or memory allowance.
- Budget the edit loop: 60 seconds for static owner gates, 5 minutes for focused
  parity, and 30 minutes for an integration shard. Full matrices belong at
  scheduled or merge boundaries.

## Closure-Blocking Optimization Policy

- SoT closure is the default work. Optimize only when observed execution cost
  blocks the next named closure step of the active executable rung within its
  existing validation budget. Do not defer all optimization until every SoT
  row is closed, or pursue performance as an independent objective.
- Before optimizing, record the exact revision/dirty source and executable,
  fixed semantic input, blocked gate, observed execution cost, reached fact
  owner, last consumer, and repeated owned operation. Source repetition alone
  is not a measured bottleneck; a timeout is incomplete evidence, not a
  semantic verdict or permission to mark a row CLOSED.
- Change only that blocking operation behind its existing owner. Preserve
  semantic identity, evidence lifetime, fail-closed admission, and negative
  gates. Reuse admitted facts only within their validated generation; do not
  replace a raw boundary check with an unchecked assumption.
- A currency check need not replay every premise on every read. Within one
  validated generation (sealed typed inputs, one demand) a successful replay
  may be reused, provided a verification mode replays every reuse and fails
  closed on a divergence, and a gate runs in that mode.
- A fail-closed analysis records the reason for its failure even when an
  earlier error exists. A silent fail-closed store turns one defect into a
  cascade whose cause cannot be found.
- Do not expand into general benchmarking, cache/query architecture, parallel
  implementation, weaker safety conditions, smaller correctness inputs, or
  larger time/memory allowances to make the blocked gate appear green.
- Re-run the named gate on the same semantic input with an identified new
  executable and its relevant parity/negative checks. Once it can establish
  the required closure evidence, return immediately to consumer migration,
  old-path deletion, and actual C-path substitution. Faster execution alone
  is not SoT closure or self-host replacement progress.

## Hard Pergyra-Native Dogfood Guard

- Follow `docs/self_hosted/17_pergyra_native_dogfood_contract.md`. A parsed or
  statically gated `world`, `zone`, `subject`, `action`, or `intent` is only
  surface support until a production self-host entrypoint reaches it.
- Record Pergyra-native evidence as `SURFACE`, `REACHABLE`, or `SUBSTITUTING`.
  Only `SUBSTITUTING` counts as hard self-host replacement progress.
- Do not use keyword counts, fixtures, generated projections, parser probes,
  readiness-only actions, or an unimported `world.pgy` as executable dogfood
  evidence.
- Keep pure computation and value facts in `func`/`struct` when that is their
  responsibility. Use `subject/action` for identity-bearing authority or
  state/stage transitions and `zone` for real resource boundaries. Use
  `intent` only when one real-world purpose is closed with explicit
  success/failure meaning and its participant, coordination, authority,
  effect, boundary, compensation, and trace obligations must be attributed to
  one source-level binder. Action count is neither necessary nor sufficient;
  follow `docs/language/01_intent_first_design.md` and
  `docs/semantics/173_intent_axis_strengthening.md` instead of inferring intent from a
  fixture's number of steps or actions.
- Each migration rung names the production entrypoint, the direct bypass being
  deleted, the existing fact owner, the last orchestration consumer, and one
  execution/parity/negative gate. Do not leave `Main -> old function` as a
  fallback beside the Pergyra-native path.
- `PgyCompilerWorld` is the executable composition root for the four
  installed-driver artifact routes: MIR input (`--mir-json` and
  `--mir-json-backend=c|llvm`), source-to-MIR
  (`--emit-mir-json-verified`), source-to-C (`intent CompilePergyraCArtifact`
  -> `DriverSourceCExecution.Compile`), and source-to-LLVM
  (`intent CompilePergyraProgram`). Its members are those four route zones;
  that is route-level `REACHABLE` dogfood. The stage topology in `world.pgy`
  (`LexerStage` through `ProgramEmitter`, the stage zones, and the stage
  intents) is declared target topology, not world members, and its
  readiness-only actions are not dogfood evidence. Inside a route action the
  stages still run as plain function calls and hand off through MIR JSON text.
  The target shape and its ordered rungs live in
  `docs/self_hosted/14_target_compiler_world.md`. Do not promote route
  reachability into stage-level or whole-compiler dogfood.
