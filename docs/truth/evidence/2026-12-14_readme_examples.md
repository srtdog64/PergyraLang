# README 예제 실행 기록 (2026-12-14, KST)

[영문 README](../../../README.md)와 [한국어 README](../../README_ko.md)의 코드 블록 8개 중
첫 프로그램과 인사말이 두 문서에 공통으로 들어 있다. 서로 다른 프로그램 6개는 문서에 적은
경로로 실행하면 C와 LLVM에서 모두 예상한 값을 출력했다.

## 재현 조건

- Linux 환경은 Ubuntu-C-WSL이다. `acaeaf623f36e69199c894003ed907396c4dda23`에서
  `git archive`로 꺼낸 예제, 표준 라이브러리, 테스트와 작업 중인 README에서
  Markdown 파서로 꺼낸 코드를 별도 디렉터리에 두었다.
- 아래 두 조합은 기존 Linux 실행 파일을 사용했다. 이 커밋에서 새로 빌드한 결과나
  부트스트랩, CI 통과 여부는 이 기록으로 판단할 수 없다.
- 각 조합에서 `./bin/pgy FILE.pgy --backend=c --run`을 실행하고 같은 명령의 백엔드를 `llvm`으로 바꿔 실행했다.
  네이티브 실행은 별도 명령에 `--native-pipeline`을 추가했다. 기본 경로의 실패는 그대로 집계했다.

| 도구 | SHA-256 |
|---|---|
| A · `pgy` | `4af7f56148972d958d39cabcc649622024f9be7388e24a901c689ea617c9e99e` |
| A · `pgy-self-driver` | `447bb02b19673398271ece103e9f330ffb7cca76713665754fdc637eeac11758` |
| B · `pgy` | `3b435b6ef520014328d70ff7f97cb8423ad50f0603df865a0f31bf9c69ed6b9c` |
| B · `pgy-self-driver` | `9a35a0022a16d9728680954a0a3a90a0957f0b5285f6d79c8104ccf9c122e4bc` |
| 공통 · `pgy-self-driver.machine-layer-manifest.json` | `44872a80153f54b29a207a5b96abd746ef289b0ebbfdc4220bdfd28c8789b4f2` |

## 기본 드라이버로 다시 실행했을 때

첫 프로그램은 `Hello, Pergyra!`, 인사말은 같은 문장 두 줄, `Add(3, 4)`는 `7`을 출력했다.
두 조합에서 아래 여섯 입력의 결과도 일치했다. 표의 출력은 네이티브 C와 LLVM에서 확인한 값이다.
거부 위치는 당시 진단이 가리킨 곳이다.

| 입력 | 출력 또는 확인한 줄 | self-host C | self-host LLVM | 진단 |
|---|---|---|---|---|
| [배송](../../../examples/logistics_intent_probe/main.pgy) | `[Intent] RouteCargo ok=true` | 거부 | 거부 | `expected_token`, `intent_step_clause`, [선언](../../../examples/logistics_intent_probe/intents/logistics_intents.pgy#L12) 12행 27열 |
| [슬롯](../../../examples/slots.pgy) | `45`, `100`, `30` | 거부 | 거부 | `statement_native_pipeline_only`, `parallel` 34행 5열 |
| [슬롯 축약본](../../../examples/slots_simple.pgy) | `100`, `30` | 거부 | 거부 | `statement_native_pipeline_only`, `parallel` 14행 5열 |
| 한국어 `secure.pgy` | `5`, `8` | 거부 | 거부 | `statement_native_pipeline_only`, `pin` 5행 5열 |
| 영문 `collections.pgy` | `42`, `10`, `1`, `2` | 통과 | 거부 | `CODEGEN ERROR`, `stage=definition-projection local=items type=List<Int>` |
| 영문 `timer_demo.pgy` | `150` | 통과 | 거부 | `CODEGEN ERROR`, `stage=expression-kind node=4 row=2 source=AST_BINARY` |

배송 예제는 표준 출력과 `results.txt` 양쪽에서 `stage`와 `handoff` 시작 기록을 확인했다.
`let n: Int = 1;` 뒤에 `n = 2;`를 추가한 대조군은 두 경로, 두 백엔드에서 모두 거부됐다.
기본 드라이버의 진단은 `immutable_binding_write`였다.

## 함께 확인한 항목

- 각 조합에서 README 프로그램 6개를 기본 백엔드, C, LLVM으로 실행한 18회와
  입문 예제, 중간 표현 출력, LLVM 파일 생성 등 18회를 합쳐 36개 명령이 성공했다.
  조합 B에서는 Clang이 모듈의 대상 트리플을 `x86_64-pc-linux-gnu`로 덮어쓴다는 경고를 9회 출력했다.
- `--hir`, `--rir`, `--air`, `--air-json`은 기본 드라이버에서 거부됐다.
  `--native-pipeline`을 지정하면 모두 출력됐고 AIR JSON의 스키마는 `pgy.air.graph.v1`이었다.
  [AIR 스키마 검사](../../../tests/ir/air_json_schema_smoke.sh)도 통과했다.
- `PGY_BIN`에 각 조합의 `pgy` 절대 경로를 지정하고
  `PGY_EXAMPLE_BACKENDS="c llvm" bash tests/repo/example_contract_smoke.sh`를 실행했다.
  [네이티브 검사](../../../tests/repo/example_contract_smoke.sh)는 조합마다 C 49건,
  LLVM 49건과 결과 파일 검사 22건을 통과했다.
- [WebGL 검사](../../../tests/repo/dogfood_webgl_smoke.sh)는 호스트 연결용 C 코드를 생성했다.
  `emcc`가 없어 WebAssembly 링크 단계는 건너뛰었다.
