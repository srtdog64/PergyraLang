# Untyped lambda header identity and compact printer sink

Checked 2026-12-31 KST. Two source commits on local sole main: `e8ad67d7a7055783cffd804135ebb9aa23accca7` / tree `b658fbde0cf41f3c3e54429e9af6e99b4f200040`; `03ff2b35adcba490d2970e7a5ce2f31fccd124c2` / tree `769d844cccd13509b151840e1c628d7f14a413ce`. Scoped independent source review GO; current combined tree independently recomputed and staged exactly.

## Authority, distinction and removal

The native current-format AST printer distinguishes an untyped lambda header with `lambda(=> x)` or `lambda(=>)` from an ordinary call named lambda. The self-host expression graph and existing wire parser retain this checked distinction, not a name-based admission or body inference. Typed and explicit result headers keep their existing path. Legacy ambiguous unmarked artifacts and lambda body/runtime support are not solved here. The existing compact printer's output/capture management is extracted unchanged to one sink module; Makefile registers it once. Lexical counted lines: printer 650 to 549, sink 103, internal header 25. No relaxation of line caps, reentrancy policy or capture contract.

## Replayed evidence

- Untyped patch SHA-256 `4954c383721341b917cdc3de6339049ef53222b3f22a0bdecb278ac18d0aac6b`; focused C component binaries pinned by hashes. Root replayed both actual binaries on all 197 registered AST/graph inputs with identical byte output and recorded hashes. Independently replayed 29 controls: 10 existing graph refusals return 0, all archived status/stdout/stderr hashes match. Ordinary named calls remain distinct; semantic refusal coverage in author receipt, not a new runtime admission.
- Sink split patch SHA-256 `1c8ca77d6099d43c068532863635eea2b39c654ec6085c03f0d00c90c4e800f8`. Root reran both actual native standalone AST harness binaries on 226 inputs (197 manifest plus 29 controls) and both capture harness binaries on 22 controls. All raw bytes, exit codes and hashes match. 189/197 standalone native outputs match historical golden; the eight import/namespace differences were identical before and after. Three existing refusals stay unchanged. Capture checks capture, stdout, and recapture from the same expression.
- Build inventory receipt adds exactly one source (1073 to 1074), both C-only native harness build/link legs pass; the focused probe and split candidate have separate historical base revisions. No claim of a whole compiler build on the combined final tree.
- Full matched current native C/LLVM, installed driver, semantic/runtime, bootstrap, CI and legacy AST migration remain pending. No SoT row promotion or V1 completion claimed.
