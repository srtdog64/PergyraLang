# Release of texts a call leaves behind, 2026-12-23

Status: landed on 2026-12-23 as `f6244a805`; the run record is in
[the evidence](../truth/evidence/2026-12-23_left_text_release.md). Base revision: `5a8b9c435`. One lane (this session); no
parallel tracks.

## Objective card

- Objective: the general C and LLVM routes free a String that a call only
  read, and an `Array<String>` that a call returned, wherever one owner is
  proved.
- Priority: memory safety, then the leaks of the emitted compiler, then
  patch size.
- Fact owner: `owned_text_formal_retention_owner.pgy` for what a callee does
  with a String formal, sealed once with the plan's String result table.
  Releases stay with `owned_local_lifetime_owner.pgy` and, for unnamed
  arguments, with `owned_call_operand_retirement_owner.pgy`.
- Last consumer: the C and LLVM expression owners and the exit release plan.
- Forbidden: copies the MIR lacks, a routine or module exemption, a use the
  walk does not know counted as a read, a runtime comparison of pointers.
- Gates: `direct_mir_left_text_release_owner.sh`, the existing cleanup and
  sharing gates, the 2,746-program sweep under ASan and LSan against the
  previous driver, the leak census of the emitted compiler, the fixed DRV-2
  replay, the integration battery.

## Reproduction

A by-value String formal blocked every release of the caller's local, even
when the callee only took its length. The compiler emitted from the fixed
input passes 3,732 String formals, 3,104 of which neither keep nor return the
text. It leaks 1,536,410 bytes while it writes the MIR of a small program.

## Rules

1. A callee keeps a formal's text when the text can reach a place that
   outlives the call: a formal it writes through, a container, or a call that
   keeps it. It returns the text when its result can name it. A node the walk
   does not know keeps the text.
2. A by-value String formal that is neither kept nor returned is a read. The
   caller's local stays the owner, and its exit release applies.
3. A fresh String given directly to such a formal has no name. The call site
   frees it after the call has produced its value.
4. A routine that returns an `Array<String>` says whether every return hands
   over the elements or the buffer only. A caller's local takes the release
   that answer allows. Mixed answers allow none.
5. A routine whose result is `Void` releases its `Array<String>` locals by
   the same proof as any other routine.

## Chain

1. The plan is verified first, so a rewritten row is refused before the walk
   reads it.
2. The walk goes back once from each place that outlives a routine and from
   each returned value, over expression nodes, locals and formals of the whole
   program. Its answer is one Bool per formal in the sealed plan.
3. The lifetime adds the read formals to the ones that preserve a local. The
   holder graph, the withdrawal of held releases and the stale-access flow run
   unchanged after it.
4. Both backends ask the same owner which arguments a call retires.

## Not in this slice

Texts inside records passed by value, texts a callee returns on one path
only, locals bound again to a fresh text, map lookup keys, and `TextBuilder`
results stay unreleased.
