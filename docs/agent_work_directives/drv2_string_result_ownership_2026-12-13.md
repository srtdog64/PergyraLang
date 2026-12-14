# DRV-2 문자열 반환과 배열 삽입의 소유권 설계

2026-12-13 · **PROPOSAL** · 구현 인계용. [기존 수명 계획](selfhost_owned_value_lifetime_execution_2026-11-18.md)의
[O1·O4 작업](v1_remaining_work_2026-12-05.md)이며, [현재 단계](../truth/state/blocker.md)와
[실측 기록](../truth/evidence/2026-12-13_string_push_receipts.md)을 기준으로 읽는다.
설계 기준은 `sa-scan-reuse`의 `acaeaf623f36e69199c894003ed907396c4dda23`이다.
대조한 공개 main은 `a2a5165dfc1a4eb1375ff876dbb501c5adcce6fe`다.

**먼저 `borrowed-branch`를 양쪽에서 거부하게 만들고, 그 다음 `indexed_loop`를 누수 없이 실행한다.**
첫 사례는 반환 경로 중 하나가 소유한 원본을 잃는다. 둘째는 결과용 할당자를 호출 경계 너머로
추적하지 못한다. 같은 검사에서 허용 범위만 넓히면 첫 문제가 가려진다.

## 목표와 책임

| 항목 | 설계 |
|---|---|
| 목표 | `ArrayPush(xs, F(args))`에서 결과와 배열의 실제 저장소를 마지막 읽기까지 보존하고 각 할당의 정리 책임을 정확히 한 번 소비한다. |
| 우선순위 | 저장소와 호출의 동일성 → 반환 출처와 삽입 효과의 단일 결정 → 기존 우회 판정 삭제 → 동작 반례 → 변경 크기 |
| 의미 소유자 | [소유권 계약](../semantics/27_ownership_clean.md)과 [등록부](../semantics/sot_owner_spine_registry.md)의 `semantic.hashmap_collection_ownership`, `semantic.function_param_flow_summary`. 프런트엔드가 의미와 복사 위치를 고르고 공통 MIR 검증기가 전달된 근거를 검사한다. |
| 마지막 소비자 | C·LLVM의 실제 저장, 교체와 pop, 배열·레코드 종료 정리, 반환이나 값-결과 인계 후 최종 호출자의 정리 |
| 금지 | 함수명·타입만으로 허용, 모든 반환값 복사, 누락을 대여로 간주, 영수증 승격, 백엔드별 추론, 수동 해제·주석 추가, 고정 입력 변경 |
| 검증 | 아래 정상·거부 쌍과 동일 드라이버로 고정 DRV-2 양쪽을 순차 재생한다. 원본 누수, 잘못된 해제, 소유자 없는 대여, 거부 뒤 산출물 교체 중 하나라도 실패다. |

구현은 [소유권 작업 범위](../truth/lanes/collection_field_cleanup.md)를 인계받은 담당자가 순차 진행한다.
공통 MIR 판정과 정리, 해당 프런트엔드 사실, 두 출력 경로의 소비자와 테스트를 함께 다룬다.
메인 구현 담당자가 통합을 맡는다. Intent 참여자·writeback, 부트스트랩, 공유 설치본과 CI는
메인 범위다. 이 문서로 레지스트리 상태나 언어 규칙을 변경하지 않는다.

## 1. 반환값과 저장 위치를 따로 판정한다

### 12월 14일 Rocq 검증 범위

기준은 `23ac5bfa9`다. O1에서 원소를 소유하는 삽입 한 건과 그 원소의 마지막 정리를
검증한다. 반환 경로와 실제 할당자 결합을 먼저 확인하고, 공유 분석의 배타성,
복사 위치, 마지막 소유자의 해제 순으로 확인한다. 기존 `OwnershipRefusalExplanation`이
공유를, `CollectionOwnershipTransfer`가 저장소별 소유와 해제를 결정한다.
마지막 소비자는 `OwnershipCleanCore`의 삽입, 관찰, 정리 명령이다. 원본을 이전하는
경우와 반환 또는 삽입에서 한 번 복사하는 경우 각각에 대해 기존 `elab`이 산출한
명령을 `texec`으로 실행해 배열을 해제한 뒤 남은 저장소까지 대조한다.
혼합 반환을 일괄 복사하거나 얕은 삽입을 소유 삽입으로 취급하지 않는다.
독립 감사에서 복사 없는 혼합 반환, 원본 누락, 다른 세대의 대여를 반례로 두고
기존 커널 게이트와 가정 예산으로 검사한다. 컴파일러 변경과 전체 DRV-2 재생은
구현 담당자의 통합 범위에 남는다. [검증 기록](../truth/evidence/2026-12-14_string_return_rocq.md)에서
모델과 양쪽 출력의 차이를 확인할 수 있다.

### 반환 경로별 의무

[현재 검사](../../src/self_hosted/compiler/direct_mir/scalar_program/direct_mir_scalar_program_owned_string_result_fact_owner.pgy)는
모든 반환을 `allow_borrowed=false`로 한 번, 필요하면 `true`로 다시 검사한다.
두 번째 검사에는 새 할당도 통과한다. 한 분기가 새 문자열이고 다른 분기가 리터럴이면
[삽입 판정](../../src/self_hosted/compiler/direct_mir/scalar_program/direct_mir_scalar_program_collection_ownership_transition_plan_readiness_owner.pgy)이
둘 다 복사하도록 지시할 수 있다. 배열이 사본을 해제해도 새 할당의 원본은 남는다.

기존 반환 사실에 **모든 정상 반환 경로가 남기는 의무**를 보존한다.
아래 명칭은 설계 표기다. 새 문법이나 별도 직렬화 형식을 요구하지 않는다.

| 반환 경로 | 호출 지점에서 확인할 근거 | 허용되는 소비 |
|---|---|---|
| 독립 소유 | 현재 세대의 유일한 할당 또는 이미 실행된 전체 `Clone`, 호환되는 해제 방식 | 한 곳으로 이전하거나 마지막 사용 후 한 번 정리 |
| 정적 문자열 | 리터럴 또는 전 경로가 정적인 결과 | 대여 가능. 원소를 해제하는 배열에는 허가된 독립 복사가 필요 |
| 대여 | 형식 인자와 필드·인덱스·payload 경로를 실제 인자의 소유자 및 세대에 결합 | 소유자가 필요한 시점까지 생존하고 무효화되지 않는 경우만 읽기 |
| 할당자에 의존 | 형식 인자 ID·순번, 실제 인자와 도달 정의, 런타임 할당 규약 | 실제 인자를 대입한 뒤 위 분류 중 하나로 결정 |
| 근거 부족·충돌 | 빠진 경로, 식별자, 대여 범위 또는 해제 방식 | 해당 의무를 요구하는 소비 지점에서 거부 |

서로 다른 대여 출처는 가능한 출처를 모두 유지하고 전부 검사한다. 빈 집합과 미증명은 구분한다.
새 할당과 대여가 섞이면 반환 경계에서 이미 정규화된 근거가 있어야 한다.
원본을 소유하는 경로는 이전하고 대여 경로만 살아 있을 때 복사한다. 복사 위치는
[프런트엔드의 선택](../../src/self_hosted/semantic/ast_collection/ast_collection_static_string_return_clone_owner.pgy)과
[MIR의 실제 Clone 호출](../truth/decisions/2026-12-07_selfhost_mir_writes_compiler_copies_as_clone_calls.md)로 확인한다.
외부 MIR의 빠진 복사를 백엔드가 보충해서는 안 된다. 이미 정규화된 결과를 한 번 더 복사하지 않는다.

### 삽입 시점의 결정표

[전이 소유자](../../src/self_hosted/compiler/direct_mir/scalar_program/direct_mir_scalar_program_collection_ownership_transition_policy_owner.pgy)가
승인한 효과를 유지한다. 반환값에 대해 증명한 사실은 그 효과의 전제다.

| 승인된 효과 | 독립 소유 결과 | 정적 또는 대여 결과 |
|---|---|---|
| `owned-string-push` | 단일 소비와 원소 정리를 증명하고 이동. 호출자 임시값 해제 금지 | 해당 영수증과 호출 근거가 복사를 허용할 때만 즉시 한 번 복사. 원본은 기존 소유자에게 남김 |
| `shallow-mutation` | 저장 후 원본의 정리 책임을 별도로 입증해야 한다. 배열의 저장 공간 해제만으로는 부족하다 | 배열의 마지막 원소 읽기까지 대여를 증명한다. 반환·인계 시 받는 쪽까지 추적한다 |
| 명령 영수증 없음 | 기존 규칙으로 독립적으로 승인된 전이와 정리 근거가 모두 필요하다 | 같은 조건과 대여 범위를 함께 확인한다 |

마지막 두 행에서 근거가 부족하면 거부한다. 특히 `copyable`은 **지금 복사할 수 있음**만
뜻한다. 얕은 삽입 후 미래의 읽기까지 유효하다는 보장은 별도로 필요하다.
`source_binding_syntax_id=0`인 직접 호출은 [기존 소스 결합 규칙](../../src/self_hosted/compiler/direct_mir/scalar_program/direct_mir_scalar_program_collection_ownership_receipt_source_owner.pgy)에
따라 정확한 callable 행으로 확인한다. 영수증 자체가 없는 경우와 구분한다.

## 2. 호출부터 정리까지 한 판정을 전달한다

1. **입력과 식별자.** 설치 드라이버의 `--mir-json-backend=c|llvm`에서
   [공통 진입점](../../src/self_hosted/compiler/direct_mir/scalar_program/direct_mir_scalar_program_projection_owner.pgy)과
   [GraphPlan 조립](../../src/self_hosted/compiler/direct_mir/scalar_cfg/direct_mir_scalar_cfg_program_graph_admission_owner.pgy)을 따른다.
   기존 routine instance, operation, expression root, callable, receiver LocalRef 또는
   value-result 순번을 결합한다. 분기 후 저장소는 정의와 세대까지 구분한다.
   진단용 행 번호나 이름으로 호출 대상을 선택하지 않는다.
2. **반환 의무.** `DirectMirScalarProgramFunctionStringResultReady`의 두 모드 탐색을
   기존 소유자 안의 한 분석으로 교체한다. 형식 인자에 대한 조건과 반환 블록별 근거를 유지하고
   호출 노드에서 실제 인자를 대입한다. 같은 함수라도 서로 다른 할당자와 원본을 구분한다.
   `DirectMirScalarProgramOwnedStringFreshExpressionReady`의 직접 호출 분기와
   [임시값 정리](../../src/self_hosted/compiler/owned_expression_temporary_owner.pgy)도 같은 결과를 읽는다.
   소유 인자로 넘길 때는 기존 단일 소비자·인자 위치 검사를 유지한다.
3. **판정 순서.** [readiness 26](../../src/self_hosted/compiler/direct_mir/scalar_cfg/direct_mir_scalar_cfg_program_extension_admission_owner.pgy)은
   [완성된 로컬 수명](../../src/self_hosted/compiler/owned_local_lifetime_owner.pgy)보다 앞선다.
   앞에서 전체 수명 계산을 호출하면 cell 대여, 배열 반환, HashMap 검사가 서로 의존한다.
   검증된 CFG·호출·전이에서 먼저 반환 출처와 삽입 의무를 도출한다. 이 단계에서는 출구별
   할당 종류와 필요한 정리만 결정한다. 뒤의 수명 계산이 실제 해제 행과 소유자 인계를 결합한다.
   미해결 의무가 하나라도 남으면 출력 전에 거부한다.
4. **전달.** 기존 컬렉션 전이의 operation 행에 해당 호출의 소비 방식과 근거를 연결한다.
   전이가 없는 사이트는 합법적인 독립 근거를 먼저 찾아야 한다. 행이 없는 것을 이동으로 해석하지 않는다.
   GraphPlan을 봉인하는 시점에 파생 사실의 범위·유일성·근거 대응을 검증한다. 구조체를 확장하면
   생성, 빈 계획, digest, 복원, 변조 재검증을 같이 바꾼다. 이전 계획의 행을 재사용하지 않는다.
   [결과 수명](../../src/self_hosted/compiler/owned_result_lifetime_owner.pgy)과
   [저장소 정리](../../src/self_hosted/compiler/owned_storage_result_recipe_owner.pgy)는 같은 의무에서
   `fresh_returns`, 반환 별칭, 정리 행을 산출한다. `return_clones`의 기존 cell 수명 의무는 보존하되
   문자열 분기에 새 복사를 임의로 선택하는 경로는 이관 후 제거한다.
5. **출력.** `DirectMirScalarProgramCollectionOwnershipOperationRequiresValueCopy`는
   승인된 삽입 결정을 읽는다. C·LLVM 각각의 local 및 value-result push, concat 선언·빈 문자열 상수,
   [배열 종료 정리](../../src/self_hosted/compiler/direct_mir/scalar_program/direct_mir_scalar_program_array_string_cleanup_policy_owner.pgy)가
   같은 행을 소비한다. 표현식은 한 번 평가한다. 복사가 필요하면 원본이 살아 있을 때, 배열 성장과
   원본 정리 전에 완료한다. 명시적 `ArrayPushOwnedString` 및 MapSet의 런타임 복사와 중복하지 않는다.
   이전 두 Bool의 조합 및 백엔드의 재탐색을 삭제한다.

## 3. 구현 순서와 중단 조건

### A. 혼합 반환을 구분하고 할당자 인자를 대입한다

먼저 아래의 두 작은 시험을 재현한다. `borrowed-branch`는 소비되는 원본이 분기별로 달라지는
외부 MIR이다. 처리되지 않은 혼합 경로는 26에서 거부한다. 합법적인 혼합 소스는 필요한
분기에만 `Clone`이 있는 MIR을 발행하고, 그 결과가 양쪽에서 한 번씩 해제되는지 확인한다.

`indexed_loop`의 경로는 `Owned0 → JsonStringLiteral → JsonStringLiteralWithAllocator → TextBuilderFinish`다.
현재 검사기는 마지막 호출의 할당자를 지역 변수로만 인정한다. 기존
[할당 영역](../../src/self_hosted/semantic/ast_owned_string_result_domain_owner.pgy)과
[실제 인자 대입](../../src/self_hosted/semantic/ast_owned_string_allocation_domain_owner.pgy)을 기준으로
형식 인자 ID·순번과 호출 인자 위치를 결합한다. 지역 `AllocatorResult()`가 유일한 도달 정의이고
재바인딩·변경 가능한 노출이 없을 때만 독립 저장소로 인정한다.
[다른 할당자](../truth/decisions/2026-10-19_finished_text_borrows_its_allocator.md)는 소유자의 수명에 묶인다.
동일한 함수에 pool과 결과용 할당자를 각각 전달해 판정이 섞이지 않는지 확인한다.
`escaped` 같은 중간 할당과 최종 반환을 따로 세고, 전자는 마지막 append 후에 정리한다.

### B. Option과 레코드의 실제 출처를 보존한다

- `MirObjectStringFactAtBounds`는 같은 callee가 두 삽입 효과에 쓰이는 대조군이다.
  `JsonReadStringBounded → JsonStringRead.value → Some → UnwrapOption`에서
  빈 리터럴, 부분 문자열, `StringJoin`을 각각 추적한다. 소유 여부를 구별할 정보가 사라지는
  최초의 합류점에서 정규화 근거를 확인한다. 바깥쪽 빈 반환만 복사해도 내부 합류가 남는다.
- `SelfMirDeclarationRawReturnType`의 `Some(arena.atom_table[type_atom])`은
  arena에 매인 값이다. [Option 출처](../../src/self_hosted/semantic/ast_collection/ast_collection_option_payload_loan_owner.pgy)와
  [반환 경로](../truth/decisions/2026-10-20_call_result_holding_formal_storage_is_its_path.md)를 따라
  실제 원본, variant, payload, 필드 경로, 마지막 사용을 결합한다. `Some`이거나 unwrap이
  성공했다는 사실만으로 소유권은 생기지 않는다. 인계 뒤 원본이 먼저 사라지면 그 경로를 거부한다.
- `shallow-mutation`의 새 할당은 마지막 독자까지 살아 있는 소유자가 필요하다. 로컬일 때는
  기존 출구 계획, 레코드로 넘길 때는 정확한 필드와 받는 호출자의 정리까지 연결한다.
  보관을 위해 복사가 필요하면 [기존 삽입 규칙](../truth/decisions/2026-10-19_string_landing_copy_then_move.md)으로
  프런트엔드가 선택하고 MIR에 남긴다. 기존 [배열에 연결된 복사본](../../src/runtime/pgy_runtime_string_array_payloads.h)은
  해당 효과가 증명된 경우에만 쓴다. 빌린 원소나 외부 할당자의 저장소를 일괄 해제하지 않는다.
- `chunks`는 배열 리터럴에서 시작해 두 종류의 호출 결과를 넣고 `StringJoin`에서 읽는다.
  초기 원소와 모든 쓰기를 같은 배열 세대에 결합한다. 영수증이 없는 한 곳만 따로 허용하거나
  전부 소유하는 배열이라고 추정하지 않는다. 필요한 사실을 고정 MIR에서 도출할 수 없으면
  정확히 빠진 사실과 최초 생산자를 기록하고 아래 O4 절차를 따른다.

### C. 반복과 재귀를 닫는다

반환된 지역값은 사용 지점에 도달한 정의를 따른다. phi는 모든 유효한 선행 간선을 검사하고,
반복 진입 시 새 할당과 이전 값의 마지막 사용을 분리한다. 이전 세대의 해제 의무가 다음 세대로
넘어가면 거부한다. `SemanticExpressionGraphScalarTypeName`에는 자기 호출과 직접 재귀 반환이
함께 있다. 재귀 성분에서 실제 출구가 주는 가능한 출처를 합집합으로 전파하고 수렴 뒤
모든 정상 반환을 다시 확인한다. 경로를 넓히다 미증명에 닿으면 그 의무는 남는다.
기저 없는 순환, 서로 맞지 않는 필드 경로, 누락된 선행 간선은 거부한다. 방문 표시나 반복 횟수는
증명으로 쓰지 않는다. 이미 완료한 공통 callee를 재방문하는 경우는 순환과 구별한다.

### D. O4에서 반환 출처를 이관한다

[네이티브 매개변수 요약](../../src/semantic/function_param_flow/function_param_flow_summary.c)의
효과 mask와 `array_preserved`만으로는 정확한 payload 경로나 독립 할당을 증명할 수 없다.
셀프호스트의 기존 할당 영역·인자 노출·대여·실제 복사 판정을 한데 결합해 필요한 관계만
기존 MIR 발행 경로로 전달한다. 선언 및 인스턴스, 결과 경로, 원본 형식 인자와 경로,
할당자 조건, 이미 수행한 복사를 구분한다. 기존 필드로 표현할 수 없는 관계는 등록부와
프로토콜을 먼저 검토한다. 임의의 mask 비트나 별도 명세를 만들지 않는다.

[루틴 색인](../../src/self_hosted/mir_lower/routine_fact_index_owner.pgy)에서 누락·중복·범위·세대와
실제 반환 그래프의 일치를 검증한다. 새 필수 사실이 없으면 소비 단계에서 거부한다.
기존 [반환 매개변수](../../src/self_hosted/compiler/owned_return_parameter_origin_owner.pgy)와
[멤버 교체](../../src/self_hosted/compiler/owned_member_replacement_owner.pgy)의 출처 재구성은
소비자를 이관하는 변경에서 함께 삭제한다. 실제 저장소 보존·별칭·해제 검사는 유지한다.
payload enum의 값 매개변수도 같은 요약을 읽어야 한다. 원본과 변경된 행을 구별하는 거부 시험을 둔다.

**고정 MIR과 생산자 변경을 분리한다.** O1은 현행 스키마의 이미 승인된 정의·호출·전이만 쓴다.
O4의 필수 행을 구 입력이 담지 않는다면 그 입력에서 새 계약을 통과했다고 보고하지 않는다.
종전 입력의 마지막 결과와 동일 소스를 새 생산자로 발행한 결과를 별도 기록한다.
새 입력 지정은 [기존 결정 절차](../truth/decisions/2026-12-12_fixed_drv2_intent_clause_mir.md)를 따른다.
행이 없을 때 옛 본문 탐색으로 돌아가는 호환 분기는 두지 않는다.

## 4. 확인 순서와 합격 조건

격리된 Linux 저장소에서 설치한 한 쌍의 절대 경로를 `PGY_BIN`, `PGY_SELF_DRIVER_BIN`에 지정한다.
읽기 전용 조사, 격리 빌드, 아래 기존 시험과 고정 재생이 작업 범위다.
정적 검사는 60초, 집중 시험은 건당 5분, 통합은 한 대상당 30분과 14 GiB 한도다.

```bash
set -eu
: "${PGY_BIN:?}" "${PGY_SELF_DRIVER_BIN:?}"
export PGY_BIN PGY_SELF_DRIVER_BIN
timeout 300 bash tests/self_hosted/parity/direct_mir/direct_mir_owned_string_result_composition.sh
timeout 300 bash tests/self_hosted/parity/direct_mir/direct_mir_owned_string_call_result_owner.sh
timeout 300 bash tests/self_hosted/parity/direct_mir/direct_mir_owned_string_argument_source.sh
timeout 300 bash tests/self_hosted/parity/ownership/collection_field_cleanup_owner.sh
timeout 300 bash tests/self_hosted/parity/ownership/collection_aggregate_release_source_owner.sh
```

첫 스크립트는 앞선 실패에서 멈춘다. [독립 실행 기록](../truth/evidence/2026-12-13_string_push_receipts.md)을 따라
정상·거부 검사를 따로 실행해 두 결과를 모두 확인한다. ASan·UBSan과 누수 검사를 양쪽에 적용한다.

| 통과해야 할 동작 | 함께 거부하거나 검출할 반례 |
|---|---|
| 공통 callee, 무관한 함수 추가, 선언 순서 변경, 긴 호출 사슬 | 수신자와 source 바꾸기, 잘못된 target, 빠진 target, 근거 없는 재귀, 복사 없는 혼합 반환 |
| 바른 할당자 전달과 이미 복사된 정적 반환 | 인자 순번 교환, pool 해제 뒤 읽기, 재바인딩, 두 번 복사한 원본 누수 |
| 같은 callee를 local과 value-result에서 사용, 대여와 실제 이전 분리 | 잘못된 payload·다른 필드·성장 후 예전 별칭·인계 뒤 원본 조기 해제 |
| 반복 성장, 교체, pop, 빈 배열, 조기 반환 | phi 선행자 누락, 이전 세대 재사용, 원본과 사본의 이중 해제, 정리 없는 새 원소 |
| 출구별 단일 정리, 성공 시 레코드 인계와 실패 시 로컬 해제 | 한 경로에서 인계와 해제를 동시에 수행, 호출자 정리 누락, frame 밖의 Intent 대여 |

진단은 기존 거부 코드와 최초 실패를 유지하고 호출자·명령·callee·반환 블록·원본과 빠진 근거를
같은 판정에서 얻는다. 재봉인한 변조 입력도 검사한다. 정상 결과는 기준 출력과 실제 정리 횟수를,
거부는 진단과 산출물 정책을 확인한다. 타임아웃은 거부 증거가 아니다.

**공동 통합 게이트**는 [원본 재생 명령](../truth/evidence/2026-12-12_collection_field_cleanup.md)의
고정 입력을 동일한 설치 드라이버로 C, LLVM 순서로 실행하는 것이다. 해시와 산출물, 첫 실패,
전체 미해결 집합을 기록한다. 26 이후 23·24·22·25·27·28·29와 실제 출력을 확인한다.
이전 탐색의 배열 반환 그래프 2118·2171과 Intent 8846·8847은 해당 검사에 실제로 도달할 때
재검증한다. 이 숫자를 26의 거부 수에 합산하지 않는다.

마지막에는 전체 canonical 소스의 수동 해제 제거와 [허용된 Clone](../truth/decisions/2026-10-25_real_sharing_site_may_take_explicit_clone.md)만
남았는지 같은 소스·AST 경계에서 확인한다. 복사 증가분의 원인, 마지막 소비자와 제거 조건을 기록한다.
메인 담당자가 같은 공개 커밋의 부트스트랩, 설치 드라이버와 필수 CI를 확인한다.
이 단계만으로 전체 언어의 메모리 안전성이나 V1 범용성을 선언하지 않는다.
