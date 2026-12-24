# Static text, map loans and deferred changes, 2026-12-24

Status: landed on 2026-12-24 as `b1d5bc9c9` to `57598a885`; [evidence](../truth/evidence/2026-12-24_static_text_and_loans.md).
Base revision: `9642b25b1`. One lane (this session); no parallel tracks.

## Objective card

- Objective: every text and array of the general route has a release that is
  safe and proven, and a routine with a `defer` may change its own arrays.
- Priority: no read of released storage first, then less leak, then new programs.
- Fact owners: `direct_mir_scalar_program_static_text_owner.pgy` for the object
  that holds the literals, `owned_text_rebind_owner.pgy` for a local with several
  definitions, `owned_storage_holder_owner.pgy` for what a value may name,
  `ast_collection_exclusive_compiler_clone_owner.pgy` for which types Clone
  copies whole, `ast_collection_unshared_local_owner.pgy` for a local that no
  other name shares, `ast_collection_constructor_inline_literal_owner.pgy` for a
  literal of new texts.
- Last consumers: the release emitters of both targets and the collection
  ownership verdict of the front end.
- Forbidden: a release chosen by a routine's name, a Clone judged whole by its
  callee alone, a deferred change admitted because no copy was recorded.
- Gates: the gates of the evidence, the 2,746-program comparison, the
  integration battery.

## Rules

1. The text literals of an artifact are parts of one static object. Every text
   release skips an address inside that object.
2. A definition of a `String` local releases the text it held, unless a use may
   keep that text.
3. The result of `MapGet` names the storage of the map, never the key's.
4. `Clone(x)` keeps nothing of `x` when every part of its type is copied. The
   type decides, and an unknown part means no.
5. In a routine with a `defer`, a local array may change only when no other name
   shares it. A deferred body does not change it after a return handed it out.
6. An array literal owns its elements when each of them is a new text.
7. The rows of an operand table and of an array ABI fact are in order. A row out
   of order makes the table invalid.

## Next

Channels, `select` and `parallel` blocks on the self-host routes. The copies the
self-host producer does not land (work list O4) need a decision about the fixed
input.
