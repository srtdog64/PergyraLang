# Pergyra

[English](../README.md) · [빠른 시작](#빠른-시작) · [문법](grammar/01_syntax.md) · [예제](#어떤-예제를-따라-해도-될까) · [문서 찾기](Main.md)

> 개발자가 즐거워야 유저도 즐겁다.

Pergyra는 C와 LLVM을 통해 실행 파일을 만드는 시스템 프로그래밍 언어입니다.
간단한 계산이나 출력은 함수 하나로 충분합니다. 여러 주체가 한 가지 일을 함께 처리할 때는
`intent`에 누가 참여하고 어떤 권한으로 무엇을 하며 어디까지 마쳐야 성공인지 적습니다.

가령 화물을 실었지만 배송지에서 받지 못했다면 배송은 끝난 걸까요?
[배송 예제](../examples/logistics_intent_probe/intents/logistics_intents.pgy)의
`RouteCargo`는 배송지에서 받은 수량이 0보다 클 때 성공합니다.
상차와 인계 단계에는 문제가 생겼을 때 어떤 동작으로 상태를 되돌릴지도 적혀 있습니다.

**Pergyra는 실험 단계의 알파 버전입니다.** 지금 쓸 수 있는 기능은 [베타 지원 범위](release/107_beta_stable_subset.md)에서,
컴파일러 작업이 어디까지 왔는지는 [현재 과제](truth/state/blocker.md)와 [검증 결과](truth/state/gates.md)에서 확인하세요.

## 빠른 시작

> **셀프호스티드 컴파일러는 구현 중입니다.** `pgy`는 기본으로 이 컴파일러를 사용합니다.
> 배송 예제와 `parallel` 또는 `pin` 블록을 쓰는 예제는 현재 네이티브 컴파일러에서만
> 실행할 수 있습니다. 이때는 명령에 `--native-pipeline`을 붙이세요.

### 필요 조건

Linux에서는 Bash, GNU Make, C11을 지원하는 GCC, Clang, LLVM 개발 패키지와 OpenMP를 준비하세요.
설치할 패키지 목록은 [Linux CI 설정](../.github/workflows/ci.yml)에서 확인할 수 있습니다.
Windows에서는 MSYS2와 MinGW를 사용합니다.

### 빌드 및 실행

저장소 최상위 디렉터리에서 아래 두 줄을 실행하세요.

```bash
make all
./bin/pgy examples/hello.pgy --run -v
```

`-v`를 붙이면 빌드 과정도 보입니다. 출력에서 `Hello, Pergyra!`를 찾아보세요.
[hello.pgy](../examples/hello.pgy)의 코드는 이게 전부입니다.

```pergyra
func Main() -> Void {
    Log("Hello, Pergyra!");
}
```

이어서 `./bin/pgy examples/basic.pgy --run`을 실행해 보세요.
[basic.pgy](../examples/basic.pgy)에서는 반복문으로 피보나치 수를 구합니다.
두 번째 줄에 `fib(10)=55`가 찍힙니다.

<details>
<summary>빌드 옵션과 WSL에서 실행 파일 찾기</summary>

- `make all`은 네이티브 컴파일러와 Pergyra로 작성한 컴파일러(self-host), 각각의 언어 서버를 빌드합니다.
  `pgy`는 기본적으로 self-host 드라이버를 호출합니다.
- `make all-with-tests`는 네이티브 컴파일러와 언어 서버, 프런트엔드와 런타임 테스트 실행 파일을 만듭니다.
  self-host 도구가 필요하면 `make all`도 실행하세요.
- [Makefile](../Makefile)은 기본으로 LLVM을 켭니다. C 백엔드만 빌드하려면
  `make LLVM_ENABLED=0 all`을 쓰세요. 이번에만 C로 실행하려면 `--backend=c`를 붙이면 됩니다.
- WSL의 `/mnt/` 아래에서는 빌드 결과가 `TMPDIR`에 놓일 수 있습니다.
  Linux 전용 작업 폴더에서 `./bin/pgy`를 그대로 쓰려면 `make BUILD_DIR=build BIN_DIR=bin all`로 빌드하세요.

</details>

## 문법 예제

`let`으로 선언한 이름에는 다른 값을 다시 대입할 수 없습니다. 아래 반복문에서는
`i`만 바뀌므로 `i`에만 `var`를 씁니다. `greeting.pgy`로 저장하고
`./bin/pgy greeting.pgy --run`을 실행하면 인사말이 두 번 나옵니다.

```pergyra
func Main() -> Void {
    let name: String = "Pergyra";
    let count = 2;
    var i = 0;
    while i < count {
        Log("Hello, " + name + "!");
        i = i + 1;
    }
}
```

[함수와 반환값](../README.md#functions) · [컬렉션](../README.md#built-in-collections) · [표준 라이브러리](../README.md#standard-library-use)

<a id="intent의-정적-의미"></a>

## 배송은 언제 끝날까?

[배송 예제](../examples/logistics_intent_probe/main.pgy)는 현재 네이티브 컴파일러에서만 실행됩니다.
셀프호스티드 컴파일러는 상차 단계의 `requires`에 조건을 여러 개 적으면 첫 번째 쉼표에서 멈춥니다.
실행 결과는 `examples/logistics_intent_probe/results.txt`에도 저장됩니다.

```bash
./bin/pgy examples/logistics_intent_probe/main.pgy --native-pipeline --run
```

출력에서 `[Intent] RouteCargo ok=true`를 찾으세요. 그 아래 실행 기록에 상차(`stage`)와
인계(`handoff`)가 차례로 나옵니다. 두 단계가 어떻게 한 건의 배송으로 묶였는지 코드에서 따라가 보세요.

| 알고 싶은 것 | 읽을 곳 |
|---|---|
| 언제 성공하나? 실패하면 무엇을 되돌리나? | [`RouteCargo`](../examples/logistics_intent_probe/intents/logistics_intents.pgy)의 `success`와 각 단계의 `compensate` |
| 어떤 구역이 함께 일하나? | [`LogisticsWorld`](../examples/logistics_intent_probe/world.pgy)의 `loading`과 `delivery` |
| 각 구역에서 누가 작업을 승인할 수 있나? | [`LoadingZone`](../examples/logistics_intent_probe/zones/loading.pgy)과 [`DeliveryZone`](../examples/logistics_intent_probe/zones/delivery.pgy)의 `authority` |
| 실제로 상태를 되돌리는 코드는 어디에 있나? | [`Courier`](../examples/logistics_intent_probe/subjects/units.pgy)의 `RollbackPrepare`와 `RollbackDelivery` |

컴파일러는 `intent` 선언을 기준으로 참여자와 실행 순서, 결과, 권한과 경계가 어느 목적에 속하는지
구분합니다. 이름이나 결과값만으로는 같은 목적에 속하는지 판단할 수 없습니다.
예를 들어 `who`와 `authorized by`에 같은 배송 기사를 적어도 그 기사가 배송에 참여한다는 이유만으로
승인 권한을 얻지는 않습니다. 권한은 별도의 규칙에 따라 확인합니다.

[Intent 설계](language/01_intent_first_design.md)에는 이 원칙을,
[구현 검토 기록](audits/2026-09-05_intent_graph_semantic_audit.md)에는 당시 검증한 범위와 남은 작업을 적었습니다.

<a id="예제-신뢰도"></a>

## 어떤 예제를 따라 해도 될까?

[예제별 지원 범위](release/65_stable_example_surface_board.md)에서 `compile-smoke covered`는
[네이티브 컴파일러로 확인하는 예제](../tests/repo/example_contract_smoke.sh)를 가리킵니다.
기본 self-host 드라이버는 같은 프로그램을 거부할 수 있습니다.

| 주제 | 예제 |
|---|---|
| 도메인 모델 | [화물 배송](../examples/logistics_intent_probe/), [주문 분석](../examples/order_analytics/), [전투](../examples/battle_simulator/), [생태계](../examples/biome_simulator/) |
| 상태를 읽거나 외부로 보낼 때 | [`subject`, `object`, `tobject`](../examples/subject_object_tobject.pgy) |
| 자원과 수명 | [슬롯](../examples/slots_simple.pgy), [비동기 작업](../examples/resource_scheduler_async_probe/), [함수 사이의 `own/ref` 전달](../examples/ownership_forwarding_probe/) |
| 직접 쓴 조건과 컴파일러가 유도한 조건 비교 | [Intent](../examples/intent_contract_pair_minimal.pgy), [승인](../examples/authority_contract_pair_minimal.pgy), [이전](../examples/transfer_contract_pair_minimal.pgy) |

[wasm_hello](../examples/wasm_hello/)는 `--emit-c`로 만든 C 코드를 WebGL 호스트와 연결하는 예제입니다.
Emscripten이 있으면 링크까지 검사합니다. `pgy.render.webgl`은 베타 이후 과제입니다.
[party_system_demo.pgy](../examples/party_system_demo.pgy)와
[world_roster_city.pgy](../examples/world_roster_city.pgy)는 설계 초안(`design sketch`)이므로
현재 문법은 [구문 레퍼런스](grammar/01_syntax.md)를 참고하세요.

<a id="사명"></a>

## 자원마다 같은 규칙을 쓰는 이유

> 서로 다른 자원을 같은 사고 체계로 다루기 위한 의미 통일 언어

자원마다 점유하고 돌려주는 방식이 다르면 메모리를 다루던 개발자가 장치를 연결할 때
새 규칙을 배워야 합니다. Pergyra는 최고 성능을 내는 것보다 이 차이를 줄이는 일을 우선합니다.
슬롯을 어디에서 쓰고 누가 접근하며 언제 돌려줄지 코드에서 알 수 있게 하는 것이 목표입니다.

## Slot 시스템

문자열을 출력할 때는 앞의 `hello.pgy`처럼 값을 그대로 씁니다.
자원을 점유했다가 정해진 시점에 돌려줘야 할 때는 슬롯을 씁니다.
`Slot<T>`, `SecureSlot<T>`, `DeviceSlot<T>`는 로컬에 고정된 핸들(anchored handle)입니다.

[슬롯 예제](../examples/slots.pgy)에서 `ComputeSum`은 직접 `Release`를 호출하고
`DemoWith`는 `with` 블록을 벗어나면서 슬롯을 돌려줍니다. `DemoParallel`에서는
서로 다른 두 슬롯에 병렬로 값을 씁니다. 출력은 차례로 `45`, `100`, `30`입니다.
이 예제의 `parallel` 블록은 현재 네이티브 컴파일러에서만 실행됩니다.

```bash
./bin/pgy examples/slots.pgy --native-pipeline --run -v
```

| 타입 | 접근 규칙 |
|---|---|
| `Slot<T>` | `ClaimSlot<T>()`로 점유하고 `Write(slot, value)`와 `Read(slot)`으로 값을 다룬 뒤 `Release(slot)`으로 반환합니다. |
| `SecureSlot<T>` | 읽기와 쓰기에 유효한 토큰이나 허용된 뷰가 필요합니다. |
| `DeviceSlot<T>` | 장치 자원에 접근합니다. `SubmitDeviceRead(slot)`은 `RemoteFuture<T>`를 돌려줍니다. |

원격 작업에는 슬롯을 직접 넘기지 않고 결과를 기다립니다. `Future<T>`를 `await`하면 `T`를,
`RemoteFuture<T>`를 `await`하면 실패 가능성을 담은 `Result<T>`를 받습니다.

함수에 슬롯을 넘기는 `own/ref` 규칙은 적용 범위가 한정돼 있습니다.
[전달 예제](../examples/ownership_forwarding_probe/main.pgy)에서 `ref Slot<Vec2>`와
`own SecureSlot<Vec2>`를 비교해 보세요. 고정된 핸들은 하나의 바인딩을 유지하며
이동 가능한 핸들은 명시적으로 옮깁니다.

<details>
<summary>토큰과 쓰기 뷰를 함께 쓰는 예제</summary>

`pin` 블록은 현재 네이티브 컴파일러에서만 실행됩니다.
[이 예제](../tests/cases/slot_contract/positive/secure_token_and_view/main.pgy)를
`secure.pgy`에 저장한 뒤 `./bin/pgy secure.pgy --native-pipeline --run`으로 실행하세요.
처음 읽은 값은 `5`이고, `pin` 블록 안에서 쓰기 뷰로 값을 바꾼 뒤 다시 읽으면 `8`이 나옵니다.

```pergyra
func Main() -> Void {
    let guarded: SecureSlot<Int> = ClaimSecureSlot();
    Write(guarded, 5, guarded_token);
    Log(Read(guarded, guarded_token));
    pin guarded as view: WriteView<Int> {
        Write(view, 8);
    }
    Log(Read(guarded, guarded_token));
    Release(guarded, guarded_token);
}
```

런타임은 아래 오류가 발생하면 `PGY_PANIC`으로 실행을 중단합니다.

- 해제 후 읽기/쓰기
- 이중 해제
- 잘못된 토큰 접근

</details>

### 일반 값의 메모리 정리

**소유권 기반 자동 메모리 관리**의 목표는 컴파일러가 값의 이동과 복사, 마지막 사용 시점을
판단해 필요한 해제 코드를 넣는 것입니다. 실행 중에 객체의 도달 가능성을 추적하는 GC를 쓰지 않습니다.
[핵심 모델의 증명](semantics/27_ownership_clean.md)은 전제를 만족하고 종료하는 프로그램을 다룹니다.
[실제 구현 범위](semantics/ownership_lifecycle_implementation_boundaries.md)와
[컴파일러 전체를 빌드할 때 남은 과제](truth/state/blocker.md)는 따로 확인할 수 있습니다.

Linux에서 [소유권 스트레스 검사](../tests/self_hosted/parity/ownership/ownership_cleanup_stress_owner.sh)를
실행하면 기본 경로와 검증된 MIR을 읽는 경로에서 프로그램을 C와 LLVM으로 각각 빌드합니다.
실행 결과는 네이티브 C와 비교합니다.
네 경로 모두 배열에서 이미 해제한 문자열을 읽는 예제 4개를 대여 오류로 거부해야 합니다.
[기준표](../tests/cases/ownership_cleanup_stress/baseline.tsv)에 기록된 누수량을 넘지 않으면
기존 누수가 그대로 남아 있어도 검사를 통과할 수 있습니다.
[실행 결과](truth/evidence/2026-12-26_ownership_review.md#stress-measurements)에서 경로별 누수량을 확인하세요.

```bash
bash tests/self_hosted/parity/ownership/ownership_cleanup_stress_owner.sh
```

<a id="기계층-주소의-증거와-접촉의-허가"></a>

## 장치 주소와 접근 권한

장치 주소를 안다고 그곳에 쓸 권한까지 생기지는 않습니다.
형식 모델은 선언된 범위(`Grant`), 그 안에서 유도한 주소의 근거(`Region`),
실제 상태 변화(`contact_step`)를 구분합니다. `Region`은 포인터가 아닙니다.
접근 권한과 유효한 사용 기간(lease), 접근 모드는 따로 확인합니다.

코드에서는 `DeviceSlot<T>`를 점유하거나 반환하고, 값을 읽고 쓰거나 읽기 요청을 보냅니다.
네이티브 컴파일러는 MIR에 기록한 정보를 AIR로 검증하고 그 결과를 반영해 C 또는 LLVM 코드를 만듭니다.
런타임은 주소 매핑을 검사합니다. 기본 대상은 호스트 시뮬레이션(host-sim)입니다.
매핑 검사를 통과해도 실제 보드의 메모리 매핑 입출력(MMIO)은 별도로 검증해야 합니다.
`Grant`와 `Region`을 직접 쓰는 문법, 실제 보드 연결과 하드웨어의 volatile/atomic 순서 규칙은
아직 확정되지 않았습니다. [기계층 설계와 구현 범위](semantics/proofs/MachineLayerCore.md)에서 전제를 확인하세요.

<a id="개요"></a>

## 컴파일러가 코드를 처리하는 과정

[파이프라인 가이드](compiler/20_compiler_pipeline_guide.md)에서 컴파일러가 코드를 처리하는 순서를 볼 수 있습니다.
C와 LLVM 백엔드는 제어 흐름과 정리 동작이 담긴 `MIR`을 받아 코드를 만듭니다.
[`AIR`](compiler/104_air_compiler_architecture.md)는 의도와 구현이 어긋나는지 확인하는 검증용 표현입니다.

첫 두 명령은 각각 기본 드라이버의 MIR과 네이티브 컴파일러의 AIR를 출력합니다.
마지막 명령은 LLVM을 켠 빌드에서 LLVM IR을 `hello.ll`에 저장합니다.

```bash
./bin/pgy examples/hello.pgy --mir
./bin/pgy examples/hello.pgy --native-pipeline --air
./bin/pgy examples/hello.pgy --emit-llvm -o hello.ll
```

### 핵심 특징

- `subject`는 상태를 가진 주체이며 `action`으로 상태를 바꿉니다. `class`는 메서드를 가진 값 타입입니다.
  컴파일러는 의미 분석과 코드 생성에서 둘을 구분합니다.
- `class Pair<T>` 같은 제네릭 클래스는 구체적인 타입별로 코드를 만듭니다. 예를 들어 `Pair<Int>`는 `Pair_Int`로 단형화합니다.
- `parallel` 블록에는 함께 실행할 작업을 적습니다. [비동기·동시성 가이드](concurrency/05_async_concurrency.md)는
  `async`, `await`, `spawn`, `Channel<T>`, `select`를 다룹니다.

## 프로젝트 구조

| 위치 | 내용 |
|---|---|
| [`src/pgy_driver.c`](../src/pgy_driver.c) | 명령행 옵션과 컴파일 경로 선택 |
| [`src/self_hosted/compiler/`](../src/self_hosted/compiler/) | Pergyra로 작성한 컴파일러 |
| [`src/lexer/`](../src/lexer/), [`src/parser/`](../src/parser/), [`src/semantic/`](../src/semantic/) | 토큰과 구문 트리 생성, 타입 검사, 슬롯 분석 |
| [`src/compiler/`](../src/compiler/), [`src/codegen/`](../src/codegen/) | 네이티브 컴파일 과정과 C·LLVM 코드 생성 |
| [`src/runtime/`](../src/runtime/) | 슬롯, 병렬 실행, 채널과 실험 단계의 큐비트 런타임 |
| [`examples/`](../examples/), [`docs/`](Main.md) | 예제와 설계 문서 |

## 테스트

`make example-test-smoke`로 예제의 실행 결과를 확인하세요. 기본 백엔드는 C입니다.
LLVM을 지원하는 빌드에서 두 백엔드를 함께 확인하려면 아래 명령을 씁니다.

```bash
PGY_EXAMPLE_BACKENDS="c llvm" make example-test-smoke
```

`make llvm-test-backend-compare`는 별도로 선정한 프로그램의 실행 결과를 비교합니다.
테스트를 통과했다면 해당 프로그램에서 두 백엔드가 같은 결과를 냈다는 뜻입니다.

<details>
<summary>기능별 테스트와 과거 실행 기록</summary>

```bash
# C/LLVM 결과 비교 회귀 테스트
make llvm-test-backend-compare

# 개별 테스트
make test           # 렉서
make test-parser    # 파서
make test-semantic  # 시맨틱 분석
make test-transpile # C 백엔드
make test-memory    # 메모리 레이아웃
```

```bash
make test-abi
make ir-pipeline-test-smoke
make fmt-test-smoke
make dogfood-webgl-test-smoke
```

2026년 4월의 한국어 README(`c50821b34`)에 기록된 결과입니다.
최근 실행 내역은 [검증 결과](truth/state/gates.md)와 [커밋별 CI 상태](truth/state/main.md)를 참고하세요.

- `make test-transpile` 통과 (`470 passed`)
- `make test-abi` 통과 (`56 passed`)
- `make llvm-test-backend-compare` 통과
- `make example-test-smoke` 통과
- `make ir-pipeline-test-smoke` 통과
- `make fmt-test-smoke` 통과

</details>

## 문서

| 궁금한 점 | 읽을 문서 |
|---|---|
| 문법과 표기 | [구문 레퍼런스](grammar/01_syntax.md) · [문법 정의](grammar/02_grammar.md) · [이름 짓기](grammar/03_naming.md) |
| 언어 설계 | [비전](language/00_vision.md) · [제네릭](language/04_generic_design.md) · [클래스](language/22_class_object_model.md) · [보안 모드](security/03_security_mode_design.md) |
| 컴파일러 구현 | [파이프라인](compiler/20_compiler_pipeline_guide.md) · [내장 함수 템플릿](intrinsic_templates/README.md) · [컴파일러 정보별 책임 모듈](semantics/sot_owner_spine_registry.md) |
| 이어서 작업할 때 | [인수인계](current_work_handoff.md) · [프로젝트 현황](truth/README.md) · [전체 색인](INDEX.md) |
| 지난 평가와 진행 지표 | [진행 지표 해석](release/00_progress.md) · [언어 상태 평가](release/18_language_status.md) · [개발 현황](release/17_development_status.md) |

<details>
<summary>베타 평가와 장기 과제</summary>

[2026년 6월 8일 평가](release/100_beta_readiness_checklist.md)에서는 기능 구현 체감도를
약 85%, 엄격한 베타 준비도를 약 83%로 추정했습니다. 지금의 지원 범위를 판단할 때는
[베타 계약](release/107_beta_stable_subset.md)과 해당 기능의 실행 검사를 확인하세요.

언어를 소개할 때는 [슬롯과 소유권 검토](runtime/118_slot_model_rigor_audit.md),
[다른 언어와의 비교](language/119_pergyra_lineage_positioning.md),
[구현된 기능과 목표의 구분](release/120_vision_and_capability_audit.md)을 기준으로 삼습니다.

<a id="todo"></a>

아래는 이전 README에 있던 장기 과제입니다. [V1의 목표](agent_work_directives/v1_scope_ownership_and_selfhost_generality_2026-10-14.md)는
소유권 자동화와 self-host 컴파일러의 범용성입니다.

- x86-64 슬롯 연산 최적화, LLVM 최적화와 지원 범위 확대
- `select`의 공정성, 시간 제한, 취소와 배압 처리
- I/O와 타이머 등 부수 효과의 타입 표현, 패턴 매칭 개선
- 표준 라이브러리와 모듈 안정화, 패키지 관리
- JNI를 통한 JVM 연동, WebAssembly 지원, 디버거와 런타임 통합

</details>

<a id="라이센스"></a>

## 라이선스

[BSD 3-Clause License](../LICENSE)를 따릅니다.
