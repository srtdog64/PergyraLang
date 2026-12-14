# String 반환값의 해제 책임 검증 · 2026-12-14 KST

[검사기](../../semantics/proofs/OwnershipStringReturn.v)는 소유값과 리터럴을
그대로 섞어 반환하는 호출을 거부했다. 같은 형태의 외부 MIR을 기존 셀프호스티드
드라이버에 넣자 C와 LLVM 모두 코드를 출력했다. 각 실행에서 16바이트가 남았다.
정상 소스에서 만든 대조군은 두 대상 모두 누수 없이 끝났다.

## 검증 입력

`sa-scan-reuse`의 `23ac5bfa9ab514bedbf2bc161276895af9d1736f`에 미커밋
증명과 감사를 더해 Ubuntu-C-WSL에서 검사했다. Rocq와 커널 검사기는 9.3.0,
Stdlib은 9.2.0, OCaml은 4.14.1이었다. 기본 OCaml 설치에서 `Stdlib`을 찾지
못해 Ubuntu의 `libstdlib-ocaml`과 `libstdlib-ocaml-dev` 4.14.1-1ubuntu1을
임시 경로에 풀고 `OCAMLLIB`을 지정했다. 시스템 설치와 승인 가정은 유지했다.

| 검증 대상 | SHA-256 |
|---|---|
| [반환과 해제](../../semantics/proofs/OwnershipStringReturn.v) | `247d1678f4b619e9bc20a3bb99617cbc1ae3cab9203e125a504487196578c7c5` |
| [자동 정리 코어 연결](../../semantics/proofs/OwnershipStringReturnCore.v) | `5fdbcfa0b79ca0544e06e198542d48f764ff0e9cf20cd07caa5310e56c7691f7` |
| [독립 감사](../../../tests/coq/OwnershipStringReturnAudit.v) | `a5a15849871ee6f35309b7bf69912511a430b5f1472fa456220b981507656ea4` |
| 추출 검사 입력 목록 `source.sha256` | `d50138d06b722c35f8715500b70a9790d9c042331ac58c708d836e5b10f66119` |
| 추출한 `ownership_refusal.ml` | `da979bc8ef626a39101c99ecb3f55045eca185f85eff9bf591a874eea47252ae` |

## 실행 결과

```bash
bash scripts/run_rocq_toolchain.sh bash tests/proof/formal_semantics_smoke.sh
bash scripts/run_rocq_toolchain.sh bash tests/ownership/ownership_refusal_explanation_smoke.sh
bash scripts/run_rocq_toolchain.sh bash tests/ownership/ownership_refusal_explanation_selftest.sh
bash scripts/run_rocq_toolchain.sh bash tests/ownership/ownership_cleanup_smoke.sh
bash scripts/run_rocq_toolchain.sh bash tests/proof/coq_kernel_check_selftest.sh
bash scripts/run_rocq_toolchain.sh bash tests/proof/rocq_toolchain_selftest.sh
```

- 변경 전 92개, 최종 95개 모듈이 커널 검사를 통과했다. 최종 구성은 증명
  파일 81개와 독립 감사 14개다. 승인 API 연결 검사도 통과했다. 가정은
  `SlotCalculus.MaxSlotId`와 `SlotCalculus.verify_token` 두 개다.
  기존 표기 폐기, 중첩 목록 귀납 원리, 이름 가림 및 로드 경로 경고가 있었다.
- 추출 검사에서 10개 모듈을 가정 0개로 검증했다. OCaml 검사 60개가 통과했다.
  로컬 영수증 `run.rXTZRb`의 소스와 산출물 해시를 다시 확인했다.
  기존 거부 원인 변조 세 건과 커널·도구 버전 음성 검사도 통과했다.
- 별도 복사본에서 추출된 OCaml의 조건을 하나씩 약화했다. 첫 반환만 검사,
  공유 무시, 오래된 복사 세대 허용, 해제 기록 무시, 초기 소유자 중복 허용을
  각각 빌드한 뒤 같은 `--selftest`가 다섯 번 모두 실패했다. 원본은 통과했다.
  `checked_core_release`의 결론을 `True`로 대체한 별도 Rocq 사본에서는
  증명 파일 자체가 컴파일돼도 독립 감사의 `replay_core`가 거부됐다.
- 기존 자동 정리 추출 검사도 5개 모듈에서 가정 0개로 통과했다. 결정 15건,
  거부 24건, 요약 10건, 소비·합성 43건, 읽기 전용 37건, 멤버 경로 9건,
  제어 흐름 종료 8건과 비용 입력 30건을 실행했다.

## 무엇이 증명됐나

`validate_sound`는 주어진 모든 정상 반환에 공통 삽입 방법을 요구한다.
선택한 경로의 세대, 초기 소유자, 이전 해제 목록, 이동 경로와 실제로 제시한
해제 기록을 대조한다. 원소 소유자가 정리할 세대 한 개만 추가되어야 한다.
`copy_only_misses_owned_source`는 사본만 해제해도 소유자 유일성과 중복 해제
방지 조건이 유지되는 반례를 증명한다.

`checked_core_release`는 이 판정을 기존 `elab`과 `texec`에 연결한다.
코어에서 문자열 한 개는 한 블록의 값이다. 기존 배열에 값을 넣고 배열을
관찰한 뒤 해제하면 외부 소유자가 가진 블록만 남는다. 독립 감사는 비어 있지
않은 배열과 외부 저장소를 사용했다.

| 선택한 경로 | 코어가 수행한 복사 | 원소 해제 후 원본 |
|---|---|---|
| 독립 소유 | 없음 | 해제됨 |
| 이미 복사한 대여 | 반환 시 1회 | 유지됨 |
| 복사가 허용된 대여 | 삽입 시 1회 | 유지됨 |

임의 횟수의 소유자 인계는 원소별 기록에서 검증했다. 코어 실행 정리는
삽입 직후 관찰·해제하는 구간을 다룬다. 얕은 삽입의 수명은 주어진 각 시점에
대여 원본이 같은 세대로 살아 있는지 별도로 검사한다.

## 기존 드라이버와 대조

[기존 실행 파일](2026-12-14_readme_examples_4717da2c0.md)의 해시와
기계 계층 명세를 확인하고 [이전 재현 절차](2026-12-13_string_push_receipts.md)의
일곱 소스에서 MIR을 새로 생성했다. `4717da2c0`과 작업 기준 사이에
`src`, `tests`, `scripts`의 커밋 차이는 없다. 컴파일러를 다시 빌드하지 않았다.

| 외부 MIR | C와 LLVM에서 관찰한 결과 |
|---|---|
| `shared_callee` | 모두 정상 출력, ASan·UBSan·LSan 진단 없음 |
| `borrowed-branch` | 두 호출을 모두 `pgy_concat`으로 복사함. 각각 16바이트 한 건 누수, 종료값 23 |
| `indexed_loop` | 양쪽 모두 `program_readiness=26` 거부, 기존 출력 보존 |
| `wrong-source` | 양쪽 모두 `collection_ownership_transition` 거부, 기존 출력 보존 |
| `wrong-target`, `missing-target` | 양쪽 모두 `graph-root-mapping` 거부, 기존 출력 보존 |
| `recursive-target` | 양쪽 모두 `program_readiness=26` 거부, 기존 출력 보존 |

앞의 두 MIR은 이전 기록과 SHA-256이 같다. 이번 `indexed_loop`는
`d1c996149a37c6186dd3bee2d92aa51672677961738f0cfb0e29a213df14dab8`이다.
Clang 18.1.3에서 C11 레이블 뒤의 선언, `ATOMIC_VAR_INIT` 폐기 및 LLVM
타깃 트리플 변경 경고가 있었다.

두 대조 입력의 `Owned0` 반환 그래프 루트와 `Main`의 `owned-string-push`
두 행을 별도 스크립트로 읽었다. 수신자 ID 28과 호출 대상 ID 1을 확인하고
`Owned1` 직접 호출(ID 12)은 [함수 본문](../../../tests/self_hosted/fixtures/direct_mir_owned_string_result_composition_shared_callee.pgy)에
따라 독립 소유로, 리터럴은 읽기 전용으로 놓았다. 추출 검사기는 정상 입력의
두 경로에서 이동만 허용했다. 변조 입력은 두 경로 모두 이동과 삽입 복사를 거부했다.

이 대조에서 공유 그래프, 세대 및 예상 해제 기록은 시험값으로 제공했다.
전체 반환 목록, 실제 할당자와 복사, 수명, 출력의 정리 명령을 컴파일러가
정확히 내보냈는지 검증할 연결은 남아 있다. 이번에는 전체 DRV-2, 부트스트랩,
원격 CI를 실행하지 않았다. 외부 MIR 반례를 정규 컴파일러 프로그램의 누수로
해석할 근거도 없다.
