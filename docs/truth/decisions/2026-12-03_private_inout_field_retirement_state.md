# Private retirement state for an inout field

Status: ACCEPTED on 2026-12-03.

The user approved compiler-private retirement state for a field whose
preserving and publishing exits can carry different cleanup recipes.
This updates the earlier 1648 constraint in the
[execution plan](../../agent_work_directives/selfhost_owned_value_lifetime_execution_2026-11-18.md).

The admitted typed member path and the caller's existing storage recipe
identify the displaced field. The owning frame initializes the state.
An internal value-result call carries its address alongside the ordinary
argument. A forwarding call carries that same address. The body evaluates
the incoming value, retires the displaced backing with the current recipe,
installs the new descriptor and updates the state. The existing copy-out
publishes the value. An earlier exit preserves the field and its cleanup
state. The owning frame consumes that state during cleanup of the field.

The source and public Array contracts remain the interface. Missing owning
definitions, incompatible call paths and unproved sharing confer no
authority. The implementation handles one selected field per owning
binding.
