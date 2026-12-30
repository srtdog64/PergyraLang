# Single-window numeric spelling copy (2026-12-31)

Base `74df47b2f822bffb3ce1bddcbeb08db32e06dc3f`,
tree `13696ba810ce4c09b3ded2c339b93f204e27c47f`.

ReadNumberWithin consumes the full input numeric extent, preserving
the cursor. Its emitted Float spelling discards trailing fractional
zeros while keeping at least one fractional digit. Compute the output
end in the same source window and copy once instead of materializing
an initial string and then a second substring/concatenation.
The complete fractional source is still consumed, and range dots
remain distinct from a decimal point. No new numeric parser or
semantic/ownership policy. The implementation removes six net lines
before the existing contract test extension.

Exact code/test tree `1c179ba1684bd2a8eb9f7bbbceee98d96cd58122`.
Native SHA `c9c57f8fceff46abef11765a3c5cf44f3b7ba346430531f3362285f7c4bc5e5a`.
Fresh C/LLVM source parser seeds each matched all198 fixture rows;
fixed ordinary 478-source sample 948/956 before and after, no
loss. Existing type boundary comparisons unchanged, official keyword
and preparation size pass. Actual C and LLVM executable calls to
ParserNumberSpellingContractReady passed, including new zero-tail
and range-cursor controls.

Five alternating pairs on 1000 synthetic number-heavy declarations:
C wall0.03->0.03 s, RSS13524->13432 KiB; LLVM0.02->0.02 s,
RSS13648->13496 KiB. Both retain native AST bytes. Real parser root
unchanged AST hashes, C wall0.20->0.20 s and LLVM0.18->0.18 s;
peak RSS differs by roughly 100 KiB. Timing does not show a
meaningful speedup; accept the simpler equivalent one-copy path,
not a blanket performance claim. Raw inputs, contract program and
receipts `.tmp/dot-pure-forward-1930/receipts-number-window-perf-dec31-0348`.
Direct maintainer review GO for this bounded simplification.
No installed self-host, full CI or SoT row closure claim.
