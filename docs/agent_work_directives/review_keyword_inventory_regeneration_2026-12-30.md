# Review: regenerate keyword implementation inventory (2026-12-30)

Status: scoped mechanical CI recovery; local integration only.
Base: `64ea8b086ebaa6ae6242e15b87312d1446c73af1`, tree `1867e39c170d21316f7447f284b5f71d3e2cf10f`.
Tested generated-only tree: `2a5fcd17a0f9c61b78fdee94301a2380f4c3652d`.

## Finding

The unchanged official `tests/registry/language_keyword_registry_smoke.sh` exits 1 on the base: "language-word implementation inventory drifted; regenerate with --write". This also matches the recorded published CI failure step. The generator is the owner of this generated view.

## Correction and review

Run the existing generator on the exact isolated source with its documented write option:

```sh
python3 -B scripts/render_language_keyword_registry.py \
  src/lexer/language_keyword_registry.def \
  src/self_hosted/lexer/language_keyword_registry_projection_owner.pgy \
  --write --textmate-grammar editors/vscode-pergyra/syntaxes/pergyra.tmLanguage.json \
  --implementation-inventory docs/semantics/language_word_implementation_inventory.generated.md
```

Only the generated implementation inventory changed, nine existing rows and one fixture-count column in each (+9/-9). No registry, parser, fixture, documentation classification, projection, or gate definition changed. The integration owner directly reviewed all differing columns and reran the original gate at the user's direction. No independent review of this new generated projection is claimed.

## Execution verdict

Original official gate returns 0 after regeneration: registry render check, fixture projections, parser selector consistency and native probe. No safety/semantic authority is relaxed. Raw stdout/stderr and exact patch saved under `.tmp/dot-pure-forward-1930/receipts-keyword/` and `keyword-inventory.patch`. The other published CI failures remain unresolved; no published green or SoT closure claimed. Local integration only.
