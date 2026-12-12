# Collection field cleanup

The user assigned this chat ownership automation and its related SoT on
2026-12-12. The main implementation chat retains Intent, bootstrap and
integration. The working split is at the verified DRV-2 MIR boundary.

- Scope here includes the direct MIR collection receiver, its lifetime
  evidence, C and LLVM consumers, and the focused ownership tests.
- The same replay reaches the synchronous borrow of a nested subject
  receiver. This lane checks its lifetime for ordinary read-only calls.
  Intent placement, participant writes and bootstrap stay with main.
- Keep the main chat's Intent changes in shared emitters. Validate in a
  separate Linux source snapshot. No change to main's installed binaries,
  CI, shared state files or published revisions.
- [State](../state/collection_field_cleanup.md) and
  [execution plan](../../agent_work_directives/selfhost_owned_value_lifetime_execution_2026-11-18.md).
