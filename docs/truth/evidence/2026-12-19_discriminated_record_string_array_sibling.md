# Readiness 26: selected record field with an owned Array sibling

Local main `0baa5e15f`, 2026-12-19 KST. The
[reduced fixture](../../../tests/self_hosted/fixtures/direct_mir_readiness26_discriminated_record_result.pgy)
models the first rejecting path, not the entire fixed DRV-2 program.

- `Shape` returns a record with a fresh String on true, or forwards a
  record with a static String on false. The Array sibling is empty on
  one true path and populated with two owned Strings on another.
- Native reference SHA-256
  `80314e45abe9bd17470dc17bc38df883e72b62bcffc9ae195e20814263a89b3f`:
  `pgy <fixture> --native-pipeline --run -o <temp>/native`
  produced exactly `x!,y!,none`.
- Baseline self-host producer `43a45c764867c09bc70c8039f94ab47ffb1d783bf144c58afd0201eda9fa3abf`
  and named-initializer candidate
  `87778af0b81d981fd3fc814a99c75c3ee2220209b52777d9403001364504b775`
  produced byte-identical verified MIR at the same fixture path:
  `87277a36b118f93006dc1500745beff3d5a3badb99be2a6550ed7fb91a89b457`.
  All three String Array pushes had shallow-mutation receipts, source 0.
- Replaying each MIR with the named-initializer candidate
  (`--mir-json-backend=c` and `--mir-json-backend=llvm`) exited 1 at
  readiness 26 and wrote neither artifact. The test without any sibling
  also refused, so sibling cleanup cannot by itself explain admission.
- The fixture and this run record do not change the pinned 377,264,796-byte
  DRV-2 MIR or readiness 28. No self-host sanitizer verdict is possible
  until both artifacts are emitted.

The required ownership argument links the exact record binding, selected
Bool field and reachable constructor exits, including a forwarded invalid
exit. Move the String at most once on true; never retire a static String;
retire the Array sibling, including owned elements, exactly once on
each applicable exit. Consume the resulting fact in both general emitters
and keep the negatively tested alias, borrowed field and double transfer
paths refused. The full push still needs its remaining return leaves
checked; a single successful reduced fixture is not a fixed-DRV-2 pass.