# Canonical MIR instruction ID scans (2026-12-29)

Base: `c3277b09a7a08da0f145b68db892e2041475a910`. Revised source patch: 4,986 bytes SHA256 `92d55d2c1f758630d1dacbd8c3e69bb0157d8218e828c7f8233b872be419fcf0`, exact staged source tree `dd4e1087e74e274e4b5bc529820a68597e450be4`; `src/self_hosted/mir/canonical_instruction_id_owner.pgy` blob `4ed73d9348ec8b892a035df0c3f304ce31e76e05`. Author: independent implementation worker; review: independent source and bounded execution reviewer coordinated by Dot. Retains all 30 fields; reduces duplicate canonical instruction-ID scans. Revised owner cap 80/90, first draft 102 rejected, no cap increase.

Actual component gate 2,781 entries rc 0; independent 155,008 Python model comparisons, seven native C/LLVM cases and nested retention native C/LLVM passed. No measured whole-driver speedup or peak-memory reduction claimed; full hosted CI, bootstrap, LSan and SoT closure pending.
