# README 예제 재검증 (2026-12-14, KST)

[앞선 검사](2026-12-14_readme_examples.md)에서 LLVM 코드 생성에 실패한
[컬렉션 예제](../../../README.md#built-in-collections)가 이번에는 셀프호스티드 컴파일러의
C와 LLVM에서 모두 실행됐다. [타이머](../../../README.md#standard-library-use)는
셀프호스티드 LLVM에서 계속 거부됐다.

## 입력과 실행 방법

Ubuntu-C-WSL에서 `0576ad4dbc4809c991d22ee0f313fc1d36b24bf4`의 `examples`와 `stdlib`을
별도 디렉터리에 풀었다. 게시할 [영문](../../../README.md)과 [한국어](../../README_ko.md)
README에서 뽑은 코드 블록 8개는 앞선 검사에 쓴 파일과 바이트 단위로 일치했다.
[`4717da2c0` 통합 검사](2026-12-14_queue_and_literal_general_emitter.md)에 쓴
기존 실행 파일을 사용했다. 이 검사에서 컴파일러를 다시 빌드하지는 않았다.

| 파일 | SHA-256 |
|---|---|
| `pgy` | `1be5d81a4a7adbd4215194e3e2c11fb56556a386c627f9deec380707cadcd109` |
| `pgy-self-driver` | `375695dfb91db15227042d63b7d6cbb82c29ea7845e2675bdcd3f7f1b4580802` |
| `pgy-self-driver.machine-layer-manifest.json` | `44872a80153f54b29a207a5b96abd746ef289b0ebbfdc4220bdfd28c8789b4f2` |

표의 각 입력을 `./bin/pgy FILE.pgy --backend=c --run`과 `--backend=llvm`으로 실행했다.
같은 두 명령에 `--native-pipeline`을 붙여 네이티브 실행 결과도 따로 확인했다.
네이티브 C와 LLVM은 여섯 입력 모두 표의 출력을 냈다.

| 입력 | 출력에서 확인한 값 | 셀프호스티드 C | 셀프호스티드 LLVM | 거부 진단 |
|---|---|---|---|---|
| [배송](../../../examples/logistics_intent_probe/main.pgy) | `[Intent] RouteCargo ok=true` | 거부 | 거부 | `expected_token`, [`requires`의 쉼표](../../../examples/logistics_intent_probe/intents/logistics_intents.pgy#L12)에서 `;`을 기대함 |
| [슬롯](../../../examples/slots.pgy) | `45`, `100`, `30` | 거부 | 거부 | `statement_native_pipeline_only`, `parallel` 34행 5열 |
| [슬롯 축약본](../../../examples/slots_simple.pgy) | `100`, `30` | 거부 | 거부 | `statement_native_pipeline_only`, `parallel` 14행 5열 |
| `secure.pgy` | `5`, `8` | 거부 | 거부 | `statement_native_pipeline_only`, `pin` 5행 5열 |
| `collections.pgy` | `42`, `10`, `1`, `2` | 통과 | 통과 | 없음 |
| `timer_demo.pgy` | `150` | 통과 | 거부 | `CODEGEN ERROR`, `stage=expression-kind node=4 row=2 source=AST_BINARY` |

README 프로그램 실행과 중간 표현 출력 등을 확인한 명령 40건이 성공했다.
이 중 11건에서 Clang이 모듈의 대상 트리플을 `x86_64-pc-linux-gnu`로 덮어쓴다고 경고했다.
표의 거부 9건은 별도로 실행해 종료 코드 1과 진단을 확인했다.
