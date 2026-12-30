# Container written type argument boundaries (2026-12-31)

Base `750b9c0eb199adb04c51bf61d124f3540c7058bf`,
tree `d95b6f5956db0492b2058969b3a836d902f1fba8`.

Native admits a single trailing comma in a nonempty generic type
argument list; both source seeds previously refused simple and
nested forms. Native explicitly refuses container-internal ability
intersections, while the source type reader consumed the
intersection suffix even inside generic arguments. The written type
reader now carries one syntax context through the same primary and
suffix production, including nested groups/callbacks, and does not
consume intersection suffixes in container arguments. All existing
non-container callers retain their original contract. No role-slot,
semantic permission, ownership, backend or type admission rule is
changed. No empty generic-list or callback label gap is hidden.

Exact code tree `81b53bfbe0b28c8e7246828185183ce863d1ee18`;
native SHA `2c072b9ac72d225795997ab344f5749f5964855b2eedb835a21e941ffe961d19`.
C source parser SHA `8522a4d71c327c3f3098ef14270356fae4aba0dc588ed8f8f46eb9b35f455c9d`,
LLVM `2a40ac19e8f81e9ae8e385b1729237b163fba5302691c0341c8f2e467718fe45`.
Four valid controls, 8/8 native AST matches; seven malformed forms,
14/14 refusals. Empty generic arguments remain refused 2/2. Two
older callback-in-generic label disagreements remain unchanged on
both seeds (4/4 explicit holds). Manifest396/396, ordinary 478-source
sample946/956 before and after, no loss. Extended the existing
focused positive and two malformed negatives; official focused gate,
actual C/LLVM positive2/2 negative4/4, keyword and preparation size
pass. Five alternating parser-root pairs: identical AST hash,
C wall 0.20->0.20 s, CPU0.16->0.14 s, RSS93752->93620 KiB;
LLVM wall0.18->0.18 s, CPU0.12->0.14 s, RSS94272->94296 KiB.
Short measurements, no meaningful overall performance claim.
Final code/test/generated tree `3e0ed2784bc2c210121ba259ed1b2cf13327133a`.
Raw receipts `.tmp/dot-pure-forward-1930/receipts-type-argument-separators-{baseline-dec31-0328,candidate-dec31-0331,final-dec31-0332}`.
Direct maintainer review GO for this written grammar boundary only.
No installed-driver, full CI, ownership or SoT closure claim.
