# Native temporary String and scalar map lifetime

The native temporary String lane tested local main at
`746ac8b9412f7c5af839a321cac8e93ab7df273e` on 2026-12-27. The Linux CI
wiring is `dc32332cd`. The 43 unrelated worktree entries, including the
self-host collection changes, were excluded. Publication belongs to the
main worker.

## Release decisions at 746ac8b94

- [String MIR](../../../src/compiler/mir/mir_string_result.c) uses checked
  semantic allocation and flow facts after DCE. A successful return can
  forward a fresh field or an independent TextBuilder buffer. Each eligible
  return edge contributes its own proof, including mixed producer functions.
  Closed local readers track independent struct and Option clone fields.
  C and LLVM release only populated slots. Public calls keep their ABI.
- [Map MIR](../../../src/compiler/mir/mir_loop_collection_cleanup_synthesis.c)
  proves private scalar map storage or the same fresh map on every normal
  return before assigning the final caller a typed release. A return bit
  alone never transfers ownership. MapKeys snapshots own their String keys.
- Qualified value variants use the checked constructor identity. Only
  storage-free values can lose the backing dependency. Moved and borrowed
  storage still require their respective ownership checks.

## Local evidence at 746ac8b94

- Ubuntu-C-WSL, both native backends. Alrescha's original edit repro and
  measured-edit/repeat each verified 1,000 replacements with text 420,
  caret 1 and anchor 1. Both retained 0 B. Local and returned scalar maps
  retained 0 B. All 24 supported map key and value pairs ran clean.
- The pinned IME snapshot fell from 4,105 B to 0 B and text composition
  from 4,141 B to 0 B per backend with unchanged output. Mixed direct and
  forwarded returns fell from 4,000 B per 1,000 calls to 0 B.
- Two snapshots of Alrescha's working tree at base `0a3f2ccf6` passed
  separately. Each ran 66 cases per backend under ASan and LSan. All 132
  were clean and the 17 B control exited 86. The 44 CLI output pairs
  matched and 30 emit checks passed. Generated C had unused variable warnings.
- 3,421 semantic and 771 MIR tests passed. The String, map, value enum,
  region, borrow, move and negative gates passed. The readonly map gate
  ran 24 positives, 26 copy admissions, 32 negatives and its fact unit.
- Package, source hashes, logs and replay scripts are in
  `.tmp/alrescha-native-746ac8b94/`. Both packaged replays passed.
  The workflow reachability gate at dc32332cd had zero undeclared scripts.

## Remaining boundary at dc32332cd

- Next falsifier is a loop-carried record clone with a retained alias.
  The closed local reader proof excludes loops and unproved escapes.
  Maps with owning values and arbitrary nested ADTs remain outside this proof.
- The repository size gate fails on the unchanged self-host
  `ast_collection_ownership_verdict_owner.pgy` at 600 counted lines, cap 599.
  Native headers and semantic C pass. No Windows run, self-host substitution,
  bootstrap, installed-driver or remote CI result is claimed for this build.
