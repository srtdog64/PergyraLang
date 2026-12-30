# Native Float AST round-trip print (2026-12-31)

Base `4982c69e5bcb3a83d1624e9129811c221424f34c`,
tree `d3a7cbd5bd145dff1585aae02e30a4cb77419cb0`.

## Finding and change

Native compact AST printing used the default six-significant-digit
`%g` conversion for Float, projecting e.g. 1.2345678 to 1.23457 and
2147483520.0 to 2.14748e+09 while the source parser kept the input
value. The existing common AST number printer preserves the short
spelling when it decodes to the original parsed double; otherwise it
uses the existing C emission convention of 17 significant digits.
Integer/Long handling and Float-kind marker are unchanged. This is a
display projection of the same numeric source fact, not another parser
or a change to ownership, type checking, or backend lowering.

## Evidence

Exact code/test tree `325298e050d83d3a9f860721741b1c3c79792b2f`.
Native SHA-256 `b7e0dd22aeb1cca1362233b5247d1fb26532d96dba4b5c4dd3b0a3d0957afb15`.
Native parser unit suite passed, with the two literal regressions
added to the existing integral-float test. A deterministic 108-value
decimal oracle compared the IEEE double bits after re-reading AST text:
105 mismatches before, zero after. All 198 registered parser manifest
rows had unchanged native AST output. The original
`float_literal_round_trip` AST now matches both source parser seeds;
the original program executed under native C and LLVM before and
after with identical output. This does not impose matching textual
spelling for every numerically equal decimal/exponent representation.
Full repository size guard remains red on the unchanged
`test_mir_lexical_binding_identity.cases.h` (748, cap 699); the modified
parser test header counts 618, cap 699. No cap changes.
Raw logs `.tmp/dot-pure-forward-1930/receipts-native-float-ast-dec31-0305`.
Direct maintainer review GO for this bounded AST print correction.
No installed self-host, full CI or additional SoT row closure claimed.
