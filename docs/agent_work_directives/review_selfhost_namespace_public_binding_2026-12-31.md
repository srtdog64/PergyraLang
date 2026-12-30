# Imported namespace public declaration binding (2026-12-31)

Base `05eccb91b4e183ff1f6e4c776fe37eee5a109f52`,
tree `ee18fe531e9232015867e80df6c858645af90340`.

The actual source parser root left six same-namespace exported
call sites bare, although their declarations were emitted with
namespace-qualified names. Minimal imported namespace reproducer:
Numbers_Twice calls bare Next rather than Numbers_Next. The
existing module header binding owner now records public in-namespace
type/call names with their declaration's public namespace prefix;
private names keep the same existing private prefix. It uses the
same export verdict as declaration emission. Serialized input
still has empty lookup lists; global export behavior and namespace
private ordinal generation remain unchanged. No semantic type,
ownership, domain or backend rule is introduced.

Exact code tree `a04e9e67b986e9669ca25e078a37fb051234ef5c`.
Native SHA `c9c57f8fceff46abef11765a3c5cf44f3b7ba346430531f3362285f7c4bc5e5a`.
Fresh C seed SHA `c997f4febf199ef0305c4c89f636b8ed3928ed49ca5f193b1aa36b0b8d857130`,
LLVM `1f6da88770883d2b908c80a39bede2ba7b3d91439355970a95b8fb2ddc8152ff`.
Four real namespace controls (imported public, typed constructor,
mixed private/public, and ordinary root) matched native on both
seeds, 8/8. Native C/LLVM run three imported controls, six outputs
42. Real parser root old six unqualified public calls are now
qualified. Remaining root AST difference is only the native/source
producer-local private ordinal for PathCharAt (definition and five
references), not a cross-producer numeric identity contract.
All 198 registered native/source AST rows per seed match; after
the existing trailing-blank-line normalization all198 committed
expected rows also match. Existing beta_math_lib now exercises exported
AddAgain calling exported Add, and beta_modules_generics uses it;
both registered expected ASTs updated from exact native output.
Native C/LLVM beta program outputs 7. Fixed ordinary sample948/956
before/after, no losses; official focused language-word, keyword and
preparation size gates pass. Final code/test tree
`3bd6eb4caa46daef510b28be12fb660887e45e20`.
Raw receipts `.tmp/dot-pure-forward-1930/receipts-namespace-self-call-{baseline-dec31-0352,candidate-dec31-0353,final-dec31-0355}`.
Direct maintainer review GO for the parser-local header binding
correction, not whole symbol/type graph or SoT closure. No installed
self-host execution or remote CI green claim.
