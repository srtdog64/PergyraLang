# Grouped direct calls use the existing checked statement and signature owners

Checked 2026-12-31 KST. Source commit `518680af0cbf7fc7b16fd4a8ceb422dc35b01ce1`, tree `9c8f4521b0df377285b89aa10c29a284300a6fde`, base `80d3fd4adb94ee11a8e7be0551881603e09c9a0b`. The five dependent candidate changes landed atomically so the parser does not outrun the focused semantic checks. Combined patch SHA-256 `373a598268ebe5047c753aacc2c52f846ed70725f68355a5c17caeb72220df2a`. Exact seven source/test pre/post blobs and combined tree independently reviewed; current zone extent tests retained.

## Source authority and boundary

Grouped direct identifiers share the existing expression and statement classifier, including specialized direct-call kinds. The common semantic scanner strips comments through the existing source extent helpers without stripping quoted content or fusing neighboring tokens. Existing signature lookup/arity/type verification consumes the same identifier and argument span. The Exit parameter row is Int according to the documented single Int argument and native type check. It does not change the existing unknown return row (native Never vs a separate C table's Void), runtime, ownership or execution permissions. Existing malformed Log arity refusal remains. No fallback or new program-shaped admission.

## Actual focused verification

- Direct root replay of candidate C parser component on 197 graph/AST cases: all exit 0, exact archived stdout/stderr hashes. Parser harness rebuilt on the exact latest combined source, not a full installed driver.
- Direct root replay of the separate historical-seeded C semantic component: 122 existing fixture records and 18 ordinary/grouped checks unchanged from the stated candidate receipts. Original eight grouped false-clean errors now rejected in native comparison.
- Root replay of 63 common comment cases: 30 accepted, 33 refused, every archived raw output/status exact; author found 22 old missing diagnostics. Exit 45 cases: 15 accepted, 30 refused; 21 old errors restored and native emission verdict matches, with identical output per direct/group/double group spelling. Root compared actual component bytes to the archived native-comparison receipt; no programs executed.
- Dedicated positive AST calls 15 matched native; invalid Log arity and collection calls stay refused. New parity legs registered for each selected backend. Five touched source files count 440, 597, 589, 594 and 400 against 600. Independent source and focused C scope GO, actual root combined apply tree exactly matched.
- Full production compiler/LLVM, installed driver, return signature reconciliation, whole shell gates, LSan, CI, and registry SoT row closure not proven by these focused checks. Evidence retained at local `D:/pgy-group-0da56-f97/exit981/HANDOFF.md` and raw records.
