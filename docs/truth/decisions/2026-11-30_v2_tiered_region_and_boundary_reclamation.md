# 2026-11-30: V2 uses tiered region and boundary reclamation

Decided by: the user, on 2026-11-30 ("그럼 v2에서는 그렇게 해라 그게 맞을듯").
Takes effect in V2, after V1 and the active SoT closure complete. Until then,
V1 scope and current ownership rules are unchanged.

## Rule

1. V2 does not rely on a single per-object reclamation mechanism across all
   complexity levels. The compiler selects reclamation by proved ownership and
   escape scope:
   - **Local, single-owner values**: stack promotion or unconditional last-use
     `TDrop` on proved CFG edges (no runtime drop flags on the default path).
   - **Short-lived and repeated temporaries**: routine and caller-owned region
     allocation with `O(1)` bulk reset, plus in-place reuse where last-use
     retirement and next allocation match.
   - **Large domain state graphs**: region-grouped borrowing and bulk boundary
     teardown aligned with Pergyra's `zone` and `intent` boundaries. This
     adapts region-grouped borrowing (as in Vale's Regions model) to Pergyra's
     existing domain boundaries without adding runtime generational checks to
     ordinary values.
   - **Explicit resource and transfer boundaries**: `tobject` publication and
     `Slot<T>` / `SecureSlot<T>` / `DeviceSlot<T>` lifecycle checks remain
     separate so escaping resources do not block internal bulk teardown.
2. Grouped region and boundary reclamation is a compiler-derived lowering and
   verification contract, not routine user-level memory ceremony. It preserves
   fail-closed admission and does not weaken V1 memory-safety rules.
3. Interprocedural performance work built on ownership facts (caller-owned
   region inference, in-place reuse, unique-ownership `noalias` emission)
   belongs to V2 and must be judged by measured large-scale workloads (starting
   with the self-hosted compiler itself), not claimed from abstract step counts
   alone.

## Why

At small complexity, hand-tuned manual C can match or beat individual compiler
drops. At high complexity, manual memory management breaks down into
`malloc`/`free`, defensive copies, or reference counting because humans cannot
thread arena lifetimes and aliasing invariants across hundreds of call sites.
Grouping reclamation by routine, caller region, and `zone`/`intent` boundary
keeps the static checker simpler than unbounded per-variable special cases while
giving ownership automation a concrete path to beat manual `malloc`/`free` at
scale.

## Not decided here

- The MIR/RIR representation of caller-owned regions or `zone`/`intent`
  teardown scopes.
- Whether `Slot<T>` runtime checks may later be elided inside a proved-immutable
  region or `zone`.
- Any change to V1 goals, active SoT closure order, or current language syntax.

Replaces: nothing.
