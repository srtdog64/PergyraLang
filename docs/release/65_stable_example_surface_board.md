# 예제 고르기

[첫 프로그램](../../examples/hello.pgy)에는 함수 하나와 `Log` 한 줄만 있습니다.
[기본 문법](../../examples/basic.pgy)으로 함수와 반복문을 익힌 뒤, 자원 수명이 궁금할 때
[슬롯 예제](../../examples/slots_simple.pgy)를 읽으세요. 값을 계산하거나 출력할 때마다
슬롯을 만들 필요는 없습니다.

저장소 최상위에서 `make all`을 마쳤다면 아래 명령으로 실행할 수 있습니다.

```bash
./bin/pgy examples/hello.pgy --run
./bin/pgy examples/basic.pgy --run
./bin/pgy examples/slots_simple.pgy --native-pipeline --run
```

첫 두 명령은 기본 드라이버로 실행합니다. 첫 예제는 `Hello, Pergyra!`를 출력하고,
두 번째는 `fib(10)=55`도 함께 출력합니다. 슬롯 예제의 결과는 `100`과 `30`입니다.

## 어떤 컴파일러로 실행할까?

**셀프호스티드 컴파일러는 구현 중입니다.** `pgy`는 기본으로 이 컴파일러를 사용합니다.
네이티브 컴파일러가 필요한 예제에는 `--native-pipeline`을 붙이세요.

| 예제 | 현재 실행할 수 있는 경로 |
|---|---|
| [화물 배송](../../examples/logistics_intent_probe/main.pgy) | 상차 단계에서 `requires`에 조건을 여러 개 적기 때문에 현재 네이티브에서만 실행됩니다. |
| [슬롯](../../examples/slots.pgy)과 [축약본](../../examples/slots_simple.pgy), [쓰기 뷰](../README_ko.md#slot-시스템) | `parallel`과 `pin` 블록은 현재 네이티브에서만 실행됩니다. |
| [타이머](../../README.md#standard-library-use) | LLVM에서는 네이티브만 지원합니다. C에서는 두 컴파일러 모두 사용할 수 있습니다. |
| [컬렉션](../../README.md#built-in-collections) | 두 컴파일러 모두 C와 LLVM에서 실행할 수 있습니다. |

[12월 14일 재검증 기록](../truth/evidence/2026-12-14_readme_examples_4717da2c0.md)에서
각 예제의 출력과 컴파일러가 거부한 위치를 확인할 수 있습니다.

## 이 목록을 읽는 법

- **회귀 검사 대상**(`compile-smoke covered`)은 테스트가 실제로 컴파일하고 실행 결과를 확인합니다.
  기본 self-host 드라이버가 같은 입력을 받아들이는지는 별도의 검사입니다.
- **설계 초안**(`design sketch`)은 향후 아이디어를 담습니다. **실험 기능**(`experimental`)은
  실행되더라도 베타에서 보장하는 범위에 들지 않습니다.
- **참고 예제**는 현재 문법을 쓰지만 아직 회귀 검사에 포함되지 않은 코드입니다.
  어디에도 분류하지 않은 파일은 `unclassified`로 남깁니다.

<a id="1-stable-examples-compile-smoke-covered"></a>

## 1. 네이티브 컴파일러로 검사하는 예제

[예제 검사](../../tests/repo/example_contract_smoke.sh)는 `PGY_NATIVE_PIPELINE=1`로
컴파일러를 선택합니다. `make example-test-smoke`는 기본적으로 C를 검사합니다.
LLVM도 지원하는 빌드라면 다음 명령으로 두 백엔드에서 각각 기대한 결과가 나오는지 확인할 수 있습니다.
일부 프로그램은 예제 폴더에 `results.txt`도 씁니다.

```bash
PGY_EXAMPLE_BACKENDS="c llvm" make example-test-smoke
```

아래 표는 주제에 맞는 예제를 고르기 위한 안내입니다. 각 프로그램에서 어떤 출력과 파일을
검사하는지는 위 스크립트가 정합니다. 한 예제가 통과해도 관련 기능 전체를 보장하지는 않습니다.

### 값, 자원, 모듈

| 예제 | 살펴볼 부분 |
|---|---|
| [슬롯과 배열](../../examples/beta_resource_slots.pgy) | 슬롯에 값을 쓰고 배열의 길이와 원소를 읽습니다. |
| [컬렉션](../../examples/collections_closure_probe.pgy) | `List`, `Set`, `HashMap`에 값을 넣고 다시 읽습니다. |
| [소유권 전달](../../examples/ownership_forwarding_probe/main.pgy) | 슬롯을 여러 함수로 넘길 때 `ref`와 `own`이 어떻게 다른지 비교합니다. |
| [비동기 작업](../../examples/resource_scheduler_async_probe/) · [원격 결과](../../examples/remote_future_result.pgy) | 작업을 나누고 결과를 회수합니다. |
| [모듈과 제네릭](../../examples/beta_modules_generics.pgy) · [제네릭 능력 제약](../../examples/generic_ability_requires_minimal.pgy) | 모듈을 불러오고 타입에 필요한 능력을 지정합니다. |
| [타이머와 장치](../../examples/iot_device_adapter_probe/main.pgy) · [Spray](../../examples/spray_device_probe/) | 타이머와 장치 연산을 확인합니다. 실제 GPU에서의 동작은 이 검사 범위 밖입니다. |

### 한 가지 작업에 여러 주체가 참여할 때

| 예제 | 살펴볼 부분 |
|---|---|
| [화물 배송](../../examples/logistics_intent_probe/) | `RouteCargo`의 상차와 인계, DIR·RIR·MIR에 남는 정보 |
| [주문 이행](../../examples/composite_intent_orchestration/) | 다른 Intent를 호출하는 단계와 결과 처리 |
| [결제와 환불](../../examples/shopping_mall_checkout_refund/) · [어댑터와 정책](../../examples/adapter_policy_stack/main.pgy) | 업무 처리와 외부 연동을 나누는 방법. `page`, `http`, `storage` 전체를 안정 기능으로 분류하지 않습니다. |
| [주문 분석](../../examples/order_analytics/) · [달력](../../examples/calendar_working/main.pgy) | 여러 파일을 함께 쓰는 응용 프로그램 |
| [전투](../../examples/battle_simulator/) · [생태계](../../examples/biome_simulator/) · [여관 캠페인](../../examples/dnd_tavern_campaign/) | 규모가 큰 프로그램의 상태와 실행 결과 |
| [공장](../../examples/fsm_factory/) · [레이드](../../examples/raid_graph_fsm/) · [캠페인](../../examples/campaign_graph_fsm/) | 상태 기계와 그래프를 사용한 전이 |
| [설계 패턴](../../examples/pattern_library_basics/) · [선언 조합](../../examples/six_item_alignment_demo.pgy) | 한 프로그램 안에서 여러 구성 요소를 조합하는 방법 |

<a id="11-contract-clause-density-source-of-truth"></a>

### 1.1 어떤 조건을 생략할 수 있나

긴 선언과 짧은 선언이 같은 의미인지 비교할 때는 아래 네 쌍부터 봅니다.
베타 전까지 이 네 종류의 비교 예제를 유지합니다.

1. [액션 계약](../../examples/intent_contract_pair_minimal.pgy)에서 `PatrolVerbose`와 `PatrolCompressed`를 비교합니다.
2. [승인 권한](../../examples/authority_contract_pair_minimal.pgy)에서 권한을 어디서 가져오는지 확인합니다.
3. [이전 계약](../../examples/transfer_contract_pair_minimal.pgy)에서 이전의 출발지와 도착지를 따라갑니다.
4. [투영과 문맥](../language/69_authoring_pair_examples.md)에서 같은 정보를 중복해서 적는 경우를 비교합니다.

한 규칙씩 살펴보려면 [액션 계약 재사용](../../examples/action_contract_inheritance_minimal.pgy),
[Intent 조건 유도](../../examples/intent_contract_derivation_minimal.pgy),
[이전](../../examples/transfer_move_minimal.pgy), [타입을 지정한 이전](../../examples/transfer_move_typed_minimal.pgy),
[구역 문맥](../../examples/zone_context_minimal.pgy)을 보세요.
[절 순서](../../examples/function_clause_order_minimal.pgy)와
[여러 축약을 합친 예제](../../examples/surface_compression_maximal.pgy)는 그다음에 읽으면 됩니다.

<a id="12-projection-contract-diagnostics-source-of-truth"></a>

### 1.2 투영과 진단

[`subject`, `object`, `tobject`](../../examples/subject_object_tobject.pgy)에서
상태의 원본, 내부에서 읽을 뷰, 외부로 보낼 값을 구분합니다.
[여러 뷰 연결](../../examples/projection_bind_group_minimal.pgy)과
[갱신과 발행](../../examples/projection_refresh_publish_group_minimal.pgy)은
[의미 분석 테스트](../../src/test_semantic.c)의 `test_projection_contract_diagnostics`와 함께 봅니다.
진단에는 대상과 출처, 투영 종류, 필드 경로나 매핑, `Reason`과 `Fix`가 남아야 합니다.

### 1.3 WebGL 호스트 연결

[wasm_hello](../../examples/wasm_hello/)는 [별도 검사](../../tests/repo/dogfood_webgl_smoke.sh)로 확인합니다.
`make dogfood-webgl-test-smoke`는 `--emit-c`로 만든 C 코드가 호스트 호출과 프레임 콜백을
보존하는지 검사합니다. `emcc`가 있을 때만 Emscripten 링크까지 실행합니다.
`pgy.render.webgl`, 렌더러 API, LLVM 기반 WASM과 실제 GPU 지원은 베타 이후 과제입니다.

<a id="2-design-sketch-examples"></a>

## 2. 설계 초안

[파티 시스템](../../examples/party_system_demo.pgy)과 [도시 명단](../../examples/world_roster_city.pgy)은
향후 문법을 검토하는 예제입니다. `&self`와 `inout self`, `Map`·`Filter`·`MaxBy`·`MapValues`,
`party/world/roster/context` 조합과 `parallel on (...)`, `every (...)`의 지원 여부를
이 두 파일만 보고 판단하지 마세요.

<a id="25-explicit-experimental-examples"></a>

## 2.5 실험 기능

[큐비트 예제](../../examples/beta_qubit_experimental.pgy)는 `QubitSlot`, `ClaimQubit`,
`Measure`, `Entangle` 일부를 검사합니다. 전체 양자 자원 모델은 `v2 / experimental`입니다.

<a id="3-reference-examples-real-surface-not-smoke-covered-yet"></a>

## 3. 참고 예제

현재 이 목록에서 참고 예제로만 분류한 파일은 없습니다.
새 예제를 등록할 때는 아래 기준을 따릅니다.

## 4. 운영 규칙

| 분류 | 등록 조건 |
|---|---|
| 회귀 검사 대상 | 예제 검사나 동등한 실행 검사에 포함합니다. 가능하면 파일 머리에 `compile-smoke covered example`을 적습니다. |
| 설계 초안 | 파일 머리에 `design sketch / not compile-smoke covered`를 명시합니다. 향후 설계를 설명할 때만 링크합니다. |
| 참고 예제 | 현재 구현과 맞는지 확인하고 파일 머리에 `not compile-smoke covered yet`을 적습니다. 회귀 검사 대상과 구분합니다. |

## 5. 다음 정리 대상

아직 표시가 없는 예제는 분류하고, 설계 초안은 파일 머리의 표기를 통일합니다.
README와 주요 모델 문서에는 회귀 검사로 확인하는 예제를 먼저 연결합니다.
선언을 줄이는 방법을 설명할 때는 위 네 쌍을 우선합니다.
