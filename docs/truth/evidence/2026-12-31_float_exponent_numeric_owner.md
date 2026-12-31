# Float AST exponent decoding: checked numeric owner

Checked December 31, 2026 KST. Base `ebacf251689862484bd451b58fc68d461ae5924c`, source commit `6dc212dea8ae2b77ad36968d7174bc95683ea14d`, tree `449e7b16e7d960dbaf145a960b9bf9b26f53f29b`.

Actual official `build_source_inventory_smoke.sh` failed on the base with the direct integer exponent conversion in `src/parser/ast_print_misc.c` and its checked numeric owner assertion. The fix consolidates the conversion in `src/common/numeric_parse.c`, with signed exact-tail mode using the existing checked integer parser. Prefix and positive whitespace-strict modes keep their previous rules; the AST renderer retains the same exponent bound (-400 to 400), digits, fixed buffer and fallback. No new lexical literal syntax, runtime numeric behavior, special-case gate exclusion or duplicated parser.

- Root independently compiled two focused native C objects and linked the existing historical standalone AST harness with those replacements. 226 paired AST inputs (223 successes, three existing refusals) exactly matched stdout/stderr/status and archived hashes.
- The same deterministic 124-input prior numeric differential was regenerated; base/candidate AST text byte-identical and all parsed double bit patterns match the expected values.
- Direct exact signed tail test passes, with malformed/overflow values refusing without mutating output; previous prefix and positive whitespace-strict modes still pass. The exact exercised test body is registered in the parser test driver; the driver passes syntax compilation, not the full parser unit run. Moving it to the smaller driver leaves the already-large split test header unchanged.
- Independent narrow source review GO (same test body, source helper and renderer). The official build source inventory gate reran against the exact staged tree and exited 0. Raw local evidence: `.tmp/dot-component-cap-1812/inventory.stderr` and `.tmp/dot-float-numeric-owner-1815/`, including receipt and inventory-after stdout/stderr.
- This is closure of one concrete local inventory failure, not complete remote CI, installed C/LLVM, LSan or a registry SoT row closure.
