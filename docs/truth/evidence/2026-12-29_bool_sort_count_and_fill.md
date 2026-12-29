# Bool sort count and fill (2026-12-29)

Exact reviewed source patch: 3,331 bytes SHA256 `0146586a73fc22a156b81d47f32e6d13e167266a14c679e8a70dce002a8838fb`. Local parent `4fa4f9456f22a9d9f7eaa97d1439d09ad63e422d`, upstream base `c3277b09a7a08da0f145b68db892e2041475a910`. Independent implementation worker and separate reviewer coordinated by Dot; three runtime headers, including a new Bool-only core, shared count-and-fill implementation and no allocation/ABI change.

Actual direct C and LLVM exhaustive cases 131,071 each; independent C/UBSan 6,000 subranges passed. For the measured instrumented case, qsort comparisons 35,042 versus 4,096 inspections + 2,012 writes in the new algorithm. These counts are not a latency result. Four packaging dependency modes passed scoped checks; a full installation and clean/full CI are not established.

Local official inc-size, production-header-size and build-source-inventory gates rc 0; staged diffcheck0. No cap increase, general sorting semantics change, measured whole-driver speed or SoT closure claimed.

Exact source postblobs:
- `src/runtime/pgy_runtime_array_sort_inline.h`: `b7075052bb1f35a1274e75f2cb27241f058cf198`
- `src/runtime/pgy_runtime_lib_array_map_exports.h`: `50f810090ad8e0f1234223fedd52f5a189e96bab`
- `src/runtime/pgy_runtime_bool_sort_core.h`: `868aa0657afa110e0f27e17edbf76fd4ed3ae425`
