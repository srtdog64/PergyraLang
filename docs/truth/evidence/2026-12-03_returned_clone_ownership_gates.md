# Returned clone ownership verification

The installed test driver SHA-256 was
`3388b3d9f2bd1dc84a087c9c744d8db7b16dd8e263231286f7c63f2ef44601d3`.
Its Pergyra-built C artifact SHA-256 was
`caea94aa797da5bc64a56e20f75e65a166f8fd0aa688345c584310260decf238`.

The typed CFG validates the clone's fresh generation, its constructor field
and its last source use. A constructor whose source binding retires must
return that exact record on every exit it reaches. Its retirement recipe
owns the array backing and elements. The sibling String field observes an
element and carries no separate release obligation.

The collection replacement gate ran the current produced MIR and the same
program with the `retired` source and `kept` action that occur in the fixed
DRV-2 input. Both encodings emitted byte-identical output per backend and
printed `owner snapshot`. ASan and LSan passed, and the allocation observer
recorded four allocations, four frees and zero live allocations on both
backends. C released 94 bytes and LLVM released 70 bytes in this fixture.

Both backends refused a missing constructor action and an action naming the
wrong field. The prior Array<String> test also passed its missing push,
wrong callee, early retirement and field replacement checks. The component
contract and installed source smoke passed.

This receipt covers the focused ownership gates. The full fixed-input run
has its own executable and limits.
