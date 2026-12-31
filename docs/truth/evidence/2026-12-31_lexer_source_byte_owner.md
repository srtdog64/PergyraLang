# Lexer source-byte classification owner

Checked 2026-12-31 19:37 KST, Windows. Source commit `85da8f40958194300452c75ead17c0bd983b1eae`, tree `867efce7d4ab5fd77c421e230abeb3f5e9f8465d`, base `5e6d67bb81c19e1a0c5f57442a4a8b67a7721183`.

## Rule and scope

The lexer scanner and exact-token verifier consume the existing `SourceByteIsAlpha`, `SourceByteIsDigit` and `SourceByteIsAlphaNum` functions from `lib/source_scan_owner.pgy`. Delete the three private duplicate predicates, retaining `Ord` for punctuation. Twelve call sites switch to the same ASCII ranges and underscore rule. Byte indexing, EOF behavior, Unicode policy, token format, diagnostic behavior and numeric suffix rules are unchanged. Production diff: +14/-32, net -18 lines. No new authority row or admission route.

An independent source review verified all 12 callers, explicit imports, no cycle, caps 4/389/281 and the 261-input byte/sentinel predicate model. The exact staged tree matches the reviewed tree.

## Actual corrected executable evidence

- Historical native seed `6746f370bc57c5038aa7313ff87d46a9e520eedb561cf842d5960fb2583f288c`, native pipeline, fresh isolated lexer components. The original scratch application did not alter the three candidate source blobs; its comparison is **not** candidate evidence. Independent review caught the provenance error.
- Corrected archive from the Git tree above SHA-256 `1c10dbbec7d50b5eb7668b8f867bbbf1f3429923d620566106f21dde3838395b`. `candidate-source-provenance.json` SHA-256 `22eedeedf2403cd91cfe2ad3a211bc8a827d654aea6f46f75db7930010d7f11c`; all three modified blobs verified before and after each completed build, and independent review checked every archived source file against disk.
- Actual candidate C executable SHA-256 `1e48e954222210e8f69649441d5a8b98e7d92506391046dbe3fd4c28bddb194c`, LLVM `4eacb9f7fa153c2a4faf1b4a85bac478e5fba4f5c6d9902a5fc4061f5dfedeec`. Four lexer legs compared against the same relative inputs. All 65 inputs have identical corresponding baseline/candidate status, raw stdout and stderr in C and LLVM; 58 admitted, seven refused. Nine official token fixtures independently match the native oracle after normalizing line endings. Controls include EOF, no newline, high-byte UTF-8, digits/dot/range, invalid input and 32 deterministic randomized inputs. Native agrees overall on 54/65; the other 11 differences predate this change and are not claimed fixed.
- `probe.pgy` (SHA-256 `3985956a0113291c7a35b476ba96073f9675f59029c3e8729e363d84f2e5b230`) directly checks the existing malformed token contract and identifier/number exact-lexeme positives and negatives. The baseline C/LLVM and actual candidate C each printed `22 checks passed`, exit 0 and empty stderr. Candidate direct LLVM unit compilation was stopped before launch by the external-process resource guard; no result or retry claimed.
- The independent final reviewer checked 65/65 inputs, 325/325 raw legs and actual executable hashes and approved the bounded local source commit, not publication. Raw archive, build scripts, fixture output and unit receipts: `.tmp/dot-lexer-byte-1932-verified/`; corrected `replay-relative.json` SHA-256 `029013ba57ef3517a0526be99140ae14ecb4ddea09512715a4578d0356220762`, `unit-partial-receipt.json` SHA-256 `caf5df4e51f4faed801fcdb1e645b249de4c252c357c9456ed8eccd433726551`. Earlier erroneous base-vs-base runs remain in `.tmp/dot-lexer-byte-1928/` for audit only.

No new whole compiler build, current installed-driver, full official CI, strict LSan, performance timing, SoT-row closure or remote publication is claimed.
