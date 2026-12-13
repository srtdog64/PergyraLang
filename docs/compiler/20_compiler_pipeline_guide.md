# Pergyra 컴파일러 파이프라인 가이드

프로그램 하나를 컴파일할 때 어디에 중단점을 걸어야 할까? 먼저 실행한 명령을 확인한다.
`pgy`는 기본으로 설치된 self-host 드라이버를 호출한다. `--native-pipeline`을 붙이면
네이티브 컴파일러가 같은 프로세스 안에서 소스를 처리한다.
두 경로는 같은 입력에서도 결과가 다를 수 있다.

[실행 명령](#6-자주-쓰는-로컬-워크플로) · [소스 탐색 순서](#8-다음-주자가-처음-읽으면-좋은-파일-순서) · [컴파일러 구조와 변경 기준](180_compiler_logical_spine_handles_gates.md)

## 1. 한눈에 보는 파이프라인

[`src/pgy_driver.c`](../../src/pgy_driver.c)의 `main()`이 명령행 옵션을 읽고 처리 경로를 정한다.
`--backend=c`와 `--backend=llvm`은 생성할 코드의 종류를 정한다.
`--native-pipeline`은 어떤 컴파일러로 그 코드를 만들지 정한다.
기본 드라이버가 프로그램을 거부하면 진단을 반환하며 네이티브 경로로 다시 시도하지 않는다.

```text
pgy
  ├─ 기본 경로            → 설치된 pgy-self-driver → C 또는 LLVM
  └─ --native-pipeline   → driver_run_pipeline() → C 또는 LLVM
```

아래 표와 3절은 **네이티브 컴파일러**를 기준으로 읽는다.
소스에서 실행 파일까지의 순서는 [`driver_run_pipeline_timed()`](../../src/compiler/driver_app.c)에서 확인할 수 있다.
특정 단계만 출력하는 명령은 해당 지점에서 끝날 수 있다.

| 순서 | 처리하는 일 | 코드에서 찾을 이름 |
|---|---|---|
| 1 | 소스와 import를 읽고 구문 트리와 모듈 그래프를 만든다. | `module_loader_load_program_with_graph` |
| 2 | 타입과 자원 사용을 검사하고 분석 결과를 반영한다. | `semantic_analyze_landing_fixed_point` |
| 3 | 의미 분석 결과에서 HIR을 만들고 도메인 관계(DIR)와 자원 경계(RIR)를 검사한다. | `hir_lower_with_semantic_facts`, `dir_lower_with_hir_facts`, `rir_lower` |
| 4 | HIR·DIR·RIR로 AIR를 만들고 DAG에서 수집한 근거까지 검증한다. | `air_synthesize`, `air_collect_dag_evidence`, `air_verify` |
| 5 | 제어 흐름과 정리 동작을 담은 MIR을 만들고 검증한다. | `MIRLowerRequest`, `mir_lower`, `mir_validate` |
| 6 | MIR에서 수집한 근거를 AIR에 추가하고 다시 검증한다. | `air_collect_mir_evidence`, `air_verify` |
| 7 | 검증 결과를 반영한 계획과 MIR로 C 또는 LLVM 코드를 생성한다. | `c_runner_execute`, `llvm_runner_execute` |

`CompilerIRBundle`은 HIR·DIR·RIR·MIR을 담는다. [AIR](104_air_compiler_architecture.md)는
별도 인자로 전달된다. 예를 들어 어떤 병렬 캡처를 허용하는지 결정할 때는 검증된 근거가 필요하다.
실제 명령을 생성할 때 두 백엔드가 읽는 것은 MIR과 그렇게 만든 계획이다.

## 2. 어디서 시작하나

- **기본 경로에서만 실패한다면** [런처](../../src/pgy_driver.c)의 요청 분기와
  [self-host 드라이버 진입점](../../src/self_hosted/compiler/driver/driver_bootstrap_main.pgy)을 확인한다.
- **네이티브 경로에서 실패한다면** [`driver_app.c`](../../src/compiler/driver_app.c)의
  `driver_run_pipeline()`에서 시작한다. 단계별 시간이 필요할 때는
  `driver_run_pipeline_timed()`이 기록하는 값을 읽는다. 백엔드 시간은 `codegen`,
  `native_compile`, `link`로 나뉜다.
- **두 백엔드의 결과가 다르다면** 먼저 같은 입력과 컴파일 경로를 선택했는지 확인한다.
  네이티브 경로에서는 [C](../../src/compiler/compiler.c)와
  [LLVM](../../src/compiler/compiler_llvm.c)이 각각 MIR을 받는 지점을 대조한다.

<details>
<summary>선언 처리와 MIR 구현 파일 찾기</summary>

파서의 기본 도메인 생성자는 `ast_domain_constructors.c`에 있다. `world`, `intent`,
`zone`은 각각 `ast_world_constructors.c`, `ast_intent_constructors.c`,
`ast_zone_constructors.c`에서 만든다.

`mir.c`에서 `mir_lower`와 블록 구성을 따라가다가 필요한 단계로 이동한다.

- [명령 삽입](../../src/compiler/mir/mir_base_helpers.c)
- [RIR 자원 정보 반영](../../src/compiler/mir/mir_lower_population.c)
- [프로그램 검증](../../src/compiler/mir/mir_program_validate.c)
- [MIR 조회와 공개 정보 갱신](../../src/compiler/mir/mir_public_surface.c)

</details>

## 3. 단계별 설명

### 3.1 Lexer

관련 디렉터리:

- `src/lexer/lexer.h`
- `src/lexer/lexer.c`

역할:

- 소스 문자열을 `Token` 스트림으로 변환
- 키워드, 식별자, 리터럴, 연산자 인식
- 행/열 위치 추적
- 파서가 pull 방식으로 `lexer_next_token()`을 호출하게 지원

드라이버에서 `--tokens`를 주면 이 단계만 실행해서 토큰을 출력한다.

### 3.2 Parser

관련 파일:

- `src/parser/parser.h`
- `src/parser/parser.c`
- `src/parser/ast.h`
- `src/parser/ast.c`

주 진입점:

- `parser_create(Lexer *lexer)`
- `parser_parse_program(Parser *parser)`

파서는 재귀 하향 방식이다. `Parser` 구조체에는 단순 토큰 상태 외에도 문맥 플래그가 들어 있다.

- `in_parallel_block`
- `in_with_statement`
- `in_async_context`
- `in_select_statement`
- `in_extern_block`
- `scope_depth`

이 플래그들은 "현재 어떤 문맥에서 이 문법을 허용할지"를 관리할 때 쓰인다. 새 문법을 넣을 때 파싱 가능 위치가 문맥 의존적이면 이 구조체를 먼저 봐야 한다.

파서 결과는 `AST_PROGRAM` 루트를 가진 AST다. 실제 노드 종류는 `src/parser/ast.h`의 `ASTNodeType`에 거의 전부 모여 있다.

현재 AST가 담는 범위:

- 함수, 클래스, extern block
- `let`, `if`, `for`, `while`, `return`
- `with`, `parallel`
- async 관련 구문
- role / ability / party / world
- event 관련 구문
- unsafe / defer / bind
- 호출, 멤버 접근, 배열 접근, 대입, 람다 등 표현식

### 3.3 Import 해석

[모듈 로더](../../src/compiler/module_loader.c)의 `module_loader_load_program_with_graph`가
[import 해석기](../../src/compiler/import_resolver.c)의 `import_resolver_load_program_with_snapshot`을
호출한다. 해석기는 가져온 파일까지 합친 프로그램과 입력 스냅샷을 돌려준다.
로더는 이 프로그램에서 모듈 그래프를 만들고 입력 스냅샷을 그래프에 보관한다.

그래프를 만들 수 없으면 로더가 프로그램과 스냅샷을 정리하고 실패를 보고한다.
의미 분석을 다시 수행할 때는 `module_loader_reload_program_from_graph`가
이미 읽어 둔 입력을 사용한다.

### 3.4 Semantic

관련 파일:

- `src/semantic/semantic.h`
- `src/semantic/semantic.c`
- `src/semantic/type_checker.*`
- `src/semantic/slot_analyzer.*`

주 진입점:

- `SemanticResult *semantic_analyze(ASTNode *ast)`

네이티브 드라이버는 `semantic_analyze_landing_fixed_point`로 분석을 시작한다.
한 차례의 의미 분석에서 살펴볼 두 검사는 다음과 같다.

1. `type_check_program(ast, ctx)`
2. 에러가 없을 때 `slot_analyze_program(ast, sa)`

출력은 `SemanticResult`다.

- `success`
- `annotated_ast`
- `diagnostics`
- `error_count`
- `warning_count`

한 차례의 분석에서 `annotated_ast`는 타입 정보와 검증 결과를 붙인 AST를 가리킨다. HIR은 이 트리와 의미 분석 결과를 함께 참조한다.

### 3.5 DIR Lowering

관련 파일:

- `src/compiler/dir.h`
- `src/compiler/dir.c`

`dir_lower_with_hir_facts`는 의미 분석을 거친 AST와 HIR을 받아 도메인 선언과 관계를 그래프로 만든다.
드라이버는 `dir_validate`로 그래프를 검증한 뒤 RIR을 만든다.

현재 DIR가 하는 일:

- `ability`, `role`, `party`, `roster`, `world`, `relation`, `effect`, `zone`, `intent`를 node로 수집
- `role -> for type`, `role -> impl ability`, `party -> ability slot`, `world -> zone`, `zone -> effect/relation slot` 같은 declaration edge를 수집
- owner-qualified slot contract node를 직접 만든다
  - `party-slot`
  - `zone-slot`
  - `projection-slot`
  - `authority-slot`
- slot contract edge도 직접 수집한다
  - `party -> party-slot -> ability`
  - `zone -> zone-slot -> nominal type`
  - `owner(relation/effect/zone) -> projection-slot -> nominal type`
  - `projection-slot -> source slot`
  - `zone -> authority-slot -> subject-slot/ability`
- `intent`는 별도 `participant/step` 메타로 정리
  - `where`
  - `using`
  - `who`
  - `requires`
  - `authorized by`
  - `causes`
  - `transfer`
  - step predecessor dependency
- intent 관련 edge도 직접 수집
  - `participant -> type`
  - `step -> zone`
  - `step -> who alias`
  - `step -> required ability`
  - `step -> authorized-by alias`
  - `step -> causes effect`
  - `step(n) -> step(n+1)` dependency

DIR은 도메인 선언 사이의 관계를 기록한다. 실행 순서에 따라 달라지는 상태는 아래의 RIR과 MIR에서 살펴본다.

### 3.6 RIR Lowering

RIR에는 어떤 자원을 점유하고 옮기거나 돌려주는지 기록한다.
[`rir_lower`](../../src/compiler/rir/rir_builder.c)는 의미 분석을 마친 AST를 받는다.
[`rir_enrich_with_hir_flow`](../../src/compiler/rir/rir_flow_enrichment.c)가 제어 흐름을 보완하면
드라이버는 [RIR 자체의 규칙](../../src/compiler/rir/rir_validation.c)과
[DIR 선언과의 일치 여부](../../src/compiler/rir/rir_validation_dir.c)를 차례로 검사한다.

자료구조는 [`rir.h`](../../src/compiler/rir.h), 상태 전이는 [`rir.c`](../../src/compiler/rir.c),
연산 수집은 [빌더](../../src/compiler/rir/rir_builder.c), 분기 처리는 [흐름 분석](../../src/compiler/rir/rir_flow.c)에서 확인한다.

RIR에서 추적하는 항목은 다음과 같다.

- scope 수집
  - `function`
  - `method`
  - `intent`
  - `zone`
  - `relation`
  - `effect`
  - `world`
- fact 수집
  - `resource`
  - `projection`
  - `authority`
  - `capability`
  - `intent-policy`
  - nominal `relation/effect/zone/world` handle
- op 수집
  - `Claim`
  - `Read`
  - `Write`
  - `Release`
  - `Move`
  - `ProjectRefresh`
  - `ProjectPublish`
  - `AttachEffect`
  - `DetachEffect`
  - `LinkRelation`
  - `UnlinkRelation`
  - `Authorize`
  - `AwaitLocal`
  - `AwaitRemote`
  - `CommitIntent`
  - `AbortIntent`
  - `CompensateIntentStep`
  - `using:` / `transfer:`에서 파생되는 conservative handle op
- `DIR` slot-contract graph와의 교차 검증
  - `zone-slot`은 matching `RIR` resource fact/state를 가져야 한다
  - `projection-slot`은 matching resource fact/state를 가져야 한다
  - `projection-slot -> source` 선언 edge가 있으면 matching projection fact도 가져야 한다
  - `authority-slot`은 matching authority fact와 capability fact를 가져야 한다

추가로, 현재 RIR는 scope별 normalized state summary를 만든다.

- tracked resource/projection마다 `initial_state`
- linear scan 이후 `final_state`
- 마지막 관련 op
- transition error 여부

위 요약은 연산을 순서대로 읽은 결과다. 분기에 따라 자원의 상태가 달라진다면
HIR의 제어 흐름을 반영한 `flow-block[...]`을 읽는다.
[텍스트 출력](../../src/compiler/rir/rir_public_surface.c)에서 필드 이름은 다음과 같이 줄어든다.

| 확인할 정보 | 필드 | 출력 |
|---|---|---|
| 블록 진입과 종료 시점의 상태 | `entry_state`, `exit_state` | `entry=`, `exit=` |
| 분기 합류와 루프에서의 확장 | `merged_from_join`, `widened_by_loop` | `join=`, `widened=` |
| 진입과 종료 시점의 충돌 | `entry_conflict`, `has_merge_conflict` | `entry-conflict=`, `exit-conflict=` |

자원 상태가 없는 블록에도 투영이나 Intent·world 간 인계가 있을 수 있다.
이 경우 범위의 `semantics=`와 블록의 `sem-entry=`, `sem-exit=`에 표시한다.
정리 경로와 예외 경로가 합쳐지는 지점은 MIR에서 추적한다.

상태를 합칠 때는 자원의 종류도 고려한다.

- `zone/world handle`은 ownership/borrow 중심으로 병합
- `relation/effect handle`은 detach/sync/dirty lifecycle 중심으로 병합
- move/release와 live state가 섞이면 보수적으로 conflict + invalid로 간다
- `authority` / `projection` / `world-handoff`는 별도 conservative semantic flag로 OR-merge한다

### 3.7 MIR Lowering

관련 파일:

- `src/compiler/mir.h`
- `src/compiler/mir/mir_program.h`
- `src/compiler/mir/mir_types.h`
- `src/compiler/mir/mir_decl.h`
- `src/compiler/mir.c`

MIR 헤더 책임은 다음처럼 분리한다. `mir_types.h`는 instruction, block,
routine 및 CFG/SSA 표현 fact를 소유하고, `mir_decl.h`는 구조화된 declaration
metadata를 소유한다. `mir_program.h`는 이 fact들을 한 lowered program
inventory로 묶는 `MIRProgram`만 소유한다. `mir.h`는 이 소유자들을 노출하는
public operation API/umbrella이며 저장 구조를 다시 선언하지 않는다.

주 진입점:

- `MIRProgram *mir_lower(const MIRLowerRequest *request, char **error_message)`;
  callers initialize the versioned `pergyra.compiler-lowering-api` request
  through `mir_lower_request_init`.

현재 MIR의 역할은 "RIR와 HIR CFG를 붙여 실행-지향 블록/명령 스켈레톤을 만드는 시작점"이다.

현재 MIR가 하는 일:

- routine 수집
  - `function`
  - `method`
  - `intent`
- block 수집
  - HIR CFG가 있으면 block/predecessor/reachability를 그대로 가져옴
  - 없으면 단일 entry block 생성
- instruction 수집
  - RIR op를 `resource-op` instruction으로 entry block에 배치
  - block-local SSA def는 `def` instruction으로 materialize
  - intent의 `CompensateIntentStep` / `AbortIntent`는 rollback block에 배치
  - intent의 `using/transfer` cleanup은 invalidation block에 `DetachInvalidation` marker로 배치
  - HIR phi skeleton은 실제 `phi` instruction으로 반영
- SSA-prep 보강
  - HIR `local_defs`를 block-local renamed value로 materialize
  - HIR `phi` incoming predecessor를 MIR `phi` incoming value 목록으로 materialize
  - versioned name (`score.1`, `score.2`, ...)를 통해 최소 SSA rename skeleton을 유지
  - block별 `ssa_entry_versions` / `ssa_exit_versions`를 유지
- cleanup edge 보강
  - cleanup block이 있는 intent routine은 reachable normal block마다 explicit cleanup successor edge를 가짐
  - richer exceptional CFG:
    - normal block -> cleanup root
    - cleanup root -> rollback block
    - cleanup root -> invalidation block
    - rollback block -> invalidation block
    - block별 `cleanup` / `rollback` / `invalidation` successor 여부를 dump
- terminator 반영
  - HIR branch/return terminator를 MIR `branch` / `return` instruction으로 기록
- use-def 보강
  - phi incoming values는 versioned use로 materialize
  - branch/return은 terminator expression에서 identifier use를 수집
  - resource-op / cleanup instruction도 AST 기반 identifier use를 수집
  - block별 `entry:` / `exit:` version dump를 유지
  - routine-level value summary를 만들어 `def_block`, `def_inst`, `use_count`, `live_in/out block count`, `reaches_cleanup`, `slot_anchor`를 후속 pass가 직접 읽을 수 있게 유지
- slot anchor 보강
  - `resource-op` / `cleanup` instruction은 matching `RIR` op의 `slot_anchor`를 직접 유지
  - `def` / `phi`와 value summary는 base local 이름을 `slot_anchor`로 유지
  - validator는 slot-aware cleanup/resource instruction과 value summary가 slot anchor를 잃는 것을 허용하지 않음
- 실제 pass
  - lowering 중 `liveness` 재계산 수행
  - dead `def` / dead `phi` 제거 DCE pass 수행

C 백엔드는 지원하는 함수의 분기와 반환, Intent 정리 경로를 MIR 블록과 종결 명령에서 읽는다.
정리 동작을 확인할 때는 [`pgy_mir_cleanup_op_export`](../../src/runtime/pgy_runtime_lib_mir_trace_exports.c)
호출만으로 판단하면 안 된다. 이 함수는 `PGY_MIR_TRACE`가 켜져 있을 때 추적 정보를 출력한다.
어떤 자원을 실제로 해제하는지는 생성된 코드의 해제 동작까지 따라가야 한다.

### 3.8 HIR Lowering

관련 파일:

- `src/compiler/hir.h`
- `src/compiler/hir.c`

주 진입점:

- `hir_lower_with_semantic_facts` (네이티브 드라이버에서 호출)
- `void hir_dump_mode(const HIRProgram *hir, FILE *out, HIRDumpMode mode)`
- `bool hir_run_block_pass(HIRProgram *hir, HIRBlockPass *pass, char **error_message)`

HIR은 최상위 선언과 함수별 요약에 색인을 붙인다. 이후 분석은 `decl index`와
`routine summary`에서 필요한 선언이나 블록을 찾을 수 있다.

`HIRProgram`이 갖는 핵심 버킷:

- `externs`
- `types`
- `abilities`
- `roles`
- `parties`
- `rosters`
- `worlds`
- `subjects`
- `events`
- `functions`
- `executables`
- `items`

여기서 `items`는 선언 순서를 보존하는 ordered top-level 목록이고, 나머지 배열들은 종류별 빠른 접근용 버킷이다.

추가로, 지금 HIR는 아래 인덱스를 제공한다.

- `decls`
  - 모든 top-level declaration/executable에 대해 stable `id`, `kind`, `phase`, `name`, `ast`를 기록한다.
- `routines`
  - `func`와 `intent`를 별도 summary로 모은다.
  - `direct_calls`
  - `signature_type_refs`
  - `has_control_flow`
  - `is_hosted`
  - `is_action_like`
  같은 최소 분석 결과를 담는다.
  - `func`는 추가로 `cfg`를 가진다.
    - `basic block`
    - `branch/goto/return/unreachable terminator`
    - `loop header` 표식
    - natural loop depth
    - predecessor edge
    - reachability bit
    - dead block count
    - reverse-post-order index
    - immediate dominator
    - dominance frontier
    - dominator tree children
    - block-local def set
    - phi-candidate placement skeleton
    - phi-node skeleton (incoming predecessor list only)
- `callee_routine_ids`
  - direct call name을 실제 routine index로 연결한 call-edge 목록
- `is_entry_reachable`
  - `Main`, exported function, top-level intent를 root로 잡아 계산한 보수적 reachability bit

`hir_run_routine_pass(...)`와 `hir_run_block_pass(...)`는 위 요약에서 분석할 함수와
블록을 선택한다. 새 분석을 추가할 때는 이미 계산한 선행 블록, 지배 관계, 루프 깊이,
지역 정의와 phi 후보를 먼저 확인한다.

**HIR이 참조하는 AST의 수명**에 유의한다. 각 항목은 `ASTNode *`를 보관한다.
[드라이버의 정리 순서](../../src/compiler/driver_app.c)는 `hir_destroy`,
`semantic_result_destroy`, `ast_destroy` 순이다.

관련 모듈은 HIR을 만들기 전에 로더가 읽는다. `AST_IMPORT_DECL`은 이 단계에서
건너뛰고, `Main`의 존재 여부는 `has_main_function`에 기록한다.

### 3.9 Backend: LLVM과 C

네이티브 드라이버는 MIR 검증을 마친 뒤 출력 요청을 처리한다.
기본값은 LLVM을 지원하는 빌드에서는 LLVM이고 C 전용 빌드에서는 C다.
두 경로를 비교할 때는 `--backend=llvm`과 `--backend=c`를 명시한다.

#### LLVM 백엔드

[`llvm_runner.c`](../../src/compiler/llvm_runner.c)에서 출력 요청을 나눈다.
[`compiler_llvm.c`](../../src/compiler/compiler_llvm.c)의 `compiler_emit_llvm_ir()`와
`compiler_emit_llvm_ir_to_file()`은 `llvm_codegen_from_mir_with_projection_plans`로 IR을 만든다.
실행 파일을 요청하면 `compiler_build_native_llvm()`이
`llvm_codegen_to_object_from_mir_with_projection_plans`로 목적 파일을 만들고 링크한다.

#### C 백엔드

[`c_runner.c`](../../src/compiler/c_runner.c)는 C 소스만 요청하면 `compiler_emit_c()`를,
실행 파일을 요청하면 `compiler_build_native()`를 호출한다.
[`compiler.c`](../../src/compiler/compiler.c)에서 `transpile_from_mir_with_projection_plans`에
`bundle->mir`과 검증한 계획을 전달한다. 실행 파일이 필요하면 생성된 C 코드도 컴파일한다.

C는 부트스트랩과 회귀 비교의 기준으로도 쓴다.
[두 백엔드의 역할](51_c_backend_reference_policy.md)과
[LLVM 전환 계획](52_llvm_native_first_roadmap.md)에서 적용 범위를 확인할 수 있다.

### 3.10 Runtime / Link

기본 런타임으로 실행 파일을 만들면 두 경로 모두
[런타임 구현](../../src/runtime/pgy_runtime_lib.c)과 연결한다.
새 내장 함수나 ABI를 추가할 때는 [런타임 선언](../../src/runtime/pgy_runtime.h)과
양쪽 백엔드의 호출 규약을 함께 확인한다.

## 4. 디렉터리별 책임

```text
src/
  lexer/       토큰화
  parser/      AST 생성
  semantic/    타입 검사, 슬롯 분석, 진단
  compiler/    네이티브 컴파일러, 중간 표현과 검증
  self_hosted/compiler/  Pergyra로 작성한 컴파일러
  codegen/     LLVM / C 백엔드
  runtime/     런타임 심볼과 헬퍼
  lsp/         LSP 서버
  pgy_driver.c 명령행 옵션과 컴파일 경로 선택

examples/      예제 입력
tests/         회귀 테스트, 백엔드 비교 스크립트
docs/          설계 문서와 상태 문서
```

## 5. 새 문법이나 기능을 넣을 때 체크리스트

1. [정보별 책임 모듈](../semantics/sot_owner_spine_registry.md)과 실제 호출 경로를 확인한다.
   어떤 정보를 어디서 결정하고 마지막으로 어디서 쓰는지, 누락되면 무엇을 거부할지 정한다.
2. 새 토큰이나 노드가 필요하면 렉서, `src/parser/ast.h`, 생성과 파괴 코드, 파서 문맥을 검토한다.
3. 타입 검사와 심볼 등록, 진단을 맞춘다. 슬롯 상태가 바뀐다면 슬롯 분석도 함께 검토한다.
4. 필요한 정보를 HIR·DIR·RIR에서 MIR까지 전달한다. 검증에 필요한 근거는 AIR에서 확인한다.
5. C와 LLVM이 같은 MIR 정보로 코드를 만들도록 하고, 런타임 호출과 ABI가 일치하는지 확인한다.
6. 정상 입력과 잘못된 입력을 모두 실행한다. 같은 프로그램을 두 백엔드에서 비교하고,
   self-host 구현이라면 설치된 드라이버에서도 따로 확인한다.

## 6. 자주 쓰는 로컬 워크플로

저장소 최상위에서 실행한다. `make all`은 네이티브 도구와 self-host 도구를 함께 빌드한다.
WSL에서 빌드 결과가 다른 디렉터리에 생기면 [빌드 옵션](../../README.md#quick-start)을 확인한다.

```bash
make LLVM_ENABLED=1 all
./bin/pgy examples/hello.pgy --run -v
```

`Hello, Pergyra!`가 출력되면 같은 소스에서 토큰, 구문 트리, 도메인 관계와 MIR을 비교해 본다.
마지막 명령은 LLVM IR을 `hello.ll`에 쓴다.

```bash
./bin/pgy examples/hello.pgy --tokens
./bin/pgy examples/hello.pgy --ast
./bin/pgy examples/hello.pgy --dir
./bin/pgy examples/hello.pgy --mir
./bin/pgy examples/hello.pgy --emit-llvm -o hello.ll
```

HIR의 제어 흐름과 지배 관계, SSA, 자원 정보와 검증 근거는 네이티브 경로에서 출력한다.
[슬롯 예제](../../examples/slots.pgy)의 `parallel` 블록도 이 경로로 실행한다.

```bash
./bin/pgy examples/hello.pgy --native-pipeline --hir
./bin/pgy examples/hello.pgy --native-pipeline --hir-cfg
./bin/pgy examples/hello.pgy --native-pipeline --hir-dom
./bin/pgy examples/hello.pgy --native-pipeline --hir-ssa
./bin/pgy examples/hello.pgy --native-pipeline --rir
./bin/pgy examples/hello.pgy --native-pipeline --air
./bin/pgy examples/slots.pgy --native-pipeline --run -v
```

LLVM 테스트 묶음은 `make llvm-test-all`로, 두 백엔드의 실행 결과 비교는
`make llvm-test-backend-compare`로 실행한다. 한쪽에서만 실패했다면 사용한
컴파일 경로와 백엔드를 각각 기록한다.

## 7. 현재 구조에서 꼭 알아야 할 제약

<a id="71-hir는-아직-얕다"></a>

### 7.1 HIR에서 확인할 수 있는 범위

HIR에 있는 phi 후보와 선행 블록 목록만으로는 모든 표현식의 SSA 값이 확정되지 않는다.
함수 간 호출 관계와 블록 구조는 [HIR](#38-hir-lowering)에서, 구체적인 정의와 사용,
정리 경로를 거치는 값은 [MIR](#37-mir-lowering)에서 확인한다.

<a id="72-import는-드라이버-책임이다"></a>

### 7.2 import를 다시 읽을 때

네이티브 드라이버는 모듈 로더가 보관한 입력으로 프로그램을 다시 구성한다.
동일한 분석 중에 다른 파일을 읽지 않도록 [모듈 그래프](#33-import-해석)의 수명을 확인한다.

### 7.3 annotated AST가 프론트엔드의 실질 기준 구조다

semantic 단계 이후에도 많은 정보는 AST에 달려 있다. 따라서 AST 구조를 바꾸면 semantic, HIR, 백엔드가 함께 영향을 받는다.

HIR도 여전히 이 annotated AST를 참조한다. 즉 현재의 HIR는 "AST와 분리된 독립 IR"이 아니라 "AST를 빌려 쓰는 pass-friendly view"에 가깝다.

<a id="74-llvm가-기본이지만-런타임-의존은-남아-있다"></a>

### 7.4 LLVM과 런타임 링크

기본 런타임을 쓰는 빌드에서 LLVM은 목적 파일을 만들고, 링커는 이 파일을 C 런타임과 연결한다.

### 7.5 C 백엔드는 아직 중요한 참조 구현이다

기본 백엔드는 LLVM이지만, 기능 확인과 회귀 비교에서는 C 백엔드가 여전히 기준점 역할을 한다.

## 8. 다음 주자가 처음 읽으면 좋은 파일 순서

1. [런처](../../src/pgy_driver.c)에서 옵션을 따라 [네이티브 드라이버](../../src/compiler/driver_app.c)로 들어간다.
2. [파서](../../src/parser/parser.h)와 [AST](../../src/parser/ast.h)를 확인한 뒤 [의미 분석](../../src/semantic/semantic.h)과 [타입 검사](../../src/semantic/type_checker.c)를 읽는다.
3. [HIR](../../src/compiler/hir.h)과 [MIR](../../src/compiler/mir.h)에서 같은 함수가 어떻게 표현되는지 비교한다.
4. [LLVM](../../src/compiler/compiler_llvm.c)과 [C](../../src/compiler/compiler.c)에서 MIR을 넘겨받는 지점을 찾는다.
5. [백엔드 비교 스크립트](../../tests/backend/compare_backends.sh)에서 실제로 실행한 입력과 비교 방법을 확인한다.
