# Shared generic where syntax and ability display (2026-12-31)

Base `368651431c7d9c4c8d6d841374a34e4fd9f0b42f`,
tree `8758f9607d18ff783d7975795490ad65bf5be7ad`.

## Finding and correction

Function and ability source parsers previously copied the entire written
where-clause substring verbatim. Fourteen malformed clauses (seven
shapes in each declaration family: missing parameter/colon/bound,
trailing plus/comma, reserved name, placeholder) were refused by native
but accepted by both source seeds. Comments and spaces also produced
different compact ASTs. Both use one ordered generic where reader now,
with the existing written type reader for each bound. Nested type
commas belong to their type, not the outer constraint list. Native
ability AST display uses the same Constraints row as native functions
and classes, consuming its existing WhereClause. No new semantic
constraint authority, specialization, nominal/role admission, or
backend policy was added.

## Evidence

Code tree `be9322fa40a5851ff72e94c7872ae685a5d18b4f`.
Fresh native SHA-256 `2c072b9ac72d225795997ab344f5749f5964855b2eedb835a21e941ffe961d19`.
Parser fresh C SHA-256 `5af1901c4d1e2a7ef661279e9b9429b31dbffb164f46f77becb7f38e296a10a8`,
LLVM `260541d9c65554143eccec8881fc80f2b1c85e153a16bd486fce41a455de321c`.
Eight valid clause inputs (canonical, spaced, comment, nested type,
across function and ability) matched on both seeds: 16/16. All
fourteen malformed inputs now refuse on both: 28/28. The native
parser fixture manifest remains 198/198 per backend; original
generic_multi_bound_defaults AST matches both. Extended the existing
language-word positive fixture and its refusal loop (two negative
files). Official focused gate, actual C/LLVM new positive 2/2 and
negative 4/4, native parser units, preparation size gate, and regenerated
keyword inventory pass. No cap increases. Final code/test/generated
tree `c1de949ff68f0816c77c019a78c9caf28d2d8061`.
Raw receipts `.tmp/dot-pure-forward-1930/receipts-where-syntax-{baseline-dec31-0306,candidate-dec31-0308,final-dec31-0309}`.
Direct maintainer review GO for bounded written grammar and display.
Full semantic constraint checking, nominal/role where carriage,
installed driver, runtime and SoT row closure remain unverified.
No known-red push.
