# 2026-12-07: a function value borrows its arguments

Decided by: Claude, on 2026-12-07, under the user's standing instruction
to choose the option that is better in the long term and to make the
scheduled Platform full CI green. The user may replace it.

## Problem

`examples/pattern_library_basics` passes a `StrategyContext` to a
function-typed parameter (`scorePolicy(base, ctx)`). A call through a
function value cannot name its callee, so the parameter flow walks marked
the frame incomplete whenever an argument held storage. Every routine that
called a function value with such an argument then counted as keeping that
argument, and its callers were refused (`'ctx' cannot be used after
'ApplyInjectedStrategyScore' let its storage escape`). The program is
refused although no function in it keeps anything.

`tests/cases/backend_compare/lambda_param_member_access` worked around the
same gap with an explicit `Clone` (6fb4b2345). That `Clone` copied a value
no callee kept.

## Rule

A call through a function value borrows each argument for that call. The
function keeps, returns, changes and releases none of the argument's
storage, and its result shares none of it.

The compiler checks this where a function becomes a value
(`function_value_borrow_owner.c`):

- A named function used as a value: each formal that can hold storage must
  have a parameter flow summary of at most READ. A function that returns,
  stores, changes or releases such a formal, or has no complete summary,
  is refused there.
- A lambda: it captures only copies, so its parameters are the only
  storage it receives. Each use of a storage-holding parameter must be one
  whose value is only read: a field read of a scalar, an operand of an
  operator with a fresh result, an argument the callee only reads (its
  summary, its published builtin relation, or another function value), or
  a value its caller only reads. Any other use is refused.

An event's own name, a handler named in `+=` or `-=`, and the function
`spawn` runs are not function values. Event invocation and spawn each keep
their own argument boundary; a handler that keeps its argument is copied
for there (`array_result_owned_element_event_retaining_handler_landed_valid`).

Given that check, the parameter flow walks read every argument of a
function-value call and give its result none of the arguments' storage
(origin, consumer and destination walks).

## Why this rule and not callee sets

The other option was to compute, for each function-typed binding, the set
of functions that can reach it and join their summaries at each call. That
needs a whole-program value-flow equation like the callable capability
solver, and it ties every caller's summary to every place a function value
can come from. Borrowing is one local rule that each function proves once.
A function that keeps its argument is still callable directly, where its
summary moves the argument as usual.

## Consequences

- `pattern_library_basics` compiles and prints its expected output on C
  and LLVM with no source change.
- The `Clone` in `lambda_param_member_access` is removed.
- A function or lambda that returns its argument (for example
  `(c: Ctx) => c`) can no longer be passed as a value with a
  storage-holding parameter type. Before this rule, the caller of such a
  call was refused instead.
- Owners other than the parameter flow walks still treat a function-value
  call as unknown and fail closed (Array storage receipts, collection
  ownership facts).
