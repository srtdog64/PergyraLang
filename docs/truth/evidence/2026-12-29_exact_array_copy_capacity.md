# Exact array copy capacity (2026-12-29)

Base: `c3277b09a7a08da0f145b68db892e2041475a910`. Exact reviewed patch: 2,667 bytes SHA256 `c3a70d8685f3b5c3593cb1acc44457ae85de7806f116348ac99696060aea456f`. Header `src/runtime/pgy_runtime_memory_array_slot_inline.h`, preblob `44eadea95bd267203e355ea068bcda1aea5eed5c`, postblob `f175807f4b3466b4d72ac3dbb7e8161c7d7feb14`. Author: independent implementation worker; separate source and C/UBSan reviewer coordinated by Dot, source SHA256 `a19a95fd84c8e876d20e5c6f83f1034816a1a780701c829a7d0da11546fcd44e`.

Actual worker and independent before/after C+UBSan controls passed for five scalar types, custom struct, nested/String, pool/nonzero offset/empty; oversized and invalid descriptors preserved exit 134. Instrumented 4,096 clones plus 4,096 slice copies: capacity checks 8,192 to 0, backing allocations 2 to 2, growth 0 to 0. GCC assembly pgy_realloc callsites 2 to 0. Official local production-header-size gate rc 0, target lexical count 567 to 568 under cap 600.

No measured latency improvement, backing allocation reduction, whole-driver or LSan result claimed; no change to admitted semantics or SoT closure.
