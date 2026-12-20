# PergyraLang V1 통합 설계: DRV-2 소유권과 일반 MIR 백엔드

기준: 2026-12-21 KST, 확인한 공개 main 02799e5eb.
이 문서는 구현·통합 계획이다. 현재 상태와 단일 사실의 권위는
[truth](../truth/README.md), [기존 V1 결정](v1_scope_ownership_and_selfhost_generality_2026-10-14.md),
[잔여 작업 목록](v1_remaining_work_2026-12-05.md), 실행 검증에 있다. 이 문서만으로 완료 처리하지 않는다.

## 1. 목표와 범위

- 소유권 기반 자동 메모리 관리로 컴파일러 자신의 프로그램을 컴파일한다.
  고정 DRV-2 검증에서 소유권 거부가 없어야 하고, 본래 소스도 수동 drop 없이
  컴파일되어야 한다. 실제 공유에 한해 [승인된 Clone](../truth/decisions/2026-10-25_real_sharing_site_may_take_explicit_clone.md)을 허용한다.
- 설치된 self-host 드라이버의 일반 C·LLVM 경로가 native가 허용한 코퍼스를
  실행 결과가 같도록 컴파일한다. Native 거부를 새로 허용하지 않는다.
- 두 목표, gen2 == gen3, 필수 CI 실행을 **같은 공개 커밋**에 묶는다.
  키워드, 별도 모양별 라우트, 허용을 위한 검사 완화, 측정되지 않은 최적화는 제외한다.
- 우선순위는 의미·identity 보존 → 소유자 한 곳 → 기존 우회 제거 →
  안전하지 않은 대조군 거부 → 변경량이다. 줄 수는 완료 지표가 아니다.

## 2. 책임 경계

| 단계 | 소유하는 사실 | 다음 소비자·수명 |
|---|---|---|
| 파서·의미 분석 | 바인딩 identity, 호출 대상·전달 방식, 대여·이동·복사 근거 및 진단 | HIR·MIR 생산자. 이름이나 같은 타입만으로 다른 저장공간을 동일시하지 않는다. |
| MIR·검증된 입력 | 블록/엣지, SSA/LocalRef, 타입·레이아웃, 호출·저장공간 근거를 정확한 입력에 묶는다 | 공통 GraphPlan까지 전달한다. 검증 결과를 다른 다이제스트에 재사용하지 않는다. |
| 공통 GraphPlan·소유권 계획 | 기존 근거를 해석해 도달 가능한 각 종료 엣지의 반환·해제·유지 결정을 낸다 | 두 emitter가 마지막 소비자. 기존 MIR 소비를 위한 보완 분석은 이 경계에만 두고 장기적으로 앞단 권위로 이동한다. |
| C·LLVM emitter | 공통 결정과 ABI에 따른 이동·해제의 구현 | 백엔드 출력/실행 검증. emitter가 소유권을 다시 추론하거나 별도 결정을 만들지 않는다. |
| 런타임 | 지정된 레이아웃의 저장공간 해제 | 실행 종료까지. 빌린 값·리터럴·backing 없는 descriptor는 해제하지 않는다. |

진입점은 self-host driver의 driver_bootstrap_main.pgy다. 현재 연결을 확인할
지점은 DirectMirScalarCfgSealGraphPlan → 공통 문자열 결과 provenance →
DirectMirStaticSelectedRecordAt → DirectMirRecordVariantComposeExitPlan →
DirectMirOwnedLocalLifetimeFromPlan → C·LLVM의 공통 release-plan 소비다.
이 목록은 호출 순서를 단순화한 지도다. 특히 provenance를 **만드는 중**과
완성된 provenance를 **읽는 시점**을 섞으면 안 된다.
기존 MIR→AST 왕복은 누락된 소유권 근거를 재추론하는 우회 경로로 남겨두지 않는다.
일반 MIR 경로가 실제로 커버한 뒤 기존 분기와 두 번째 판정 권위를 지운다.

## 3. 현재 첫 거부: 고정 MIR의 HashMap 경로

고정 입력은 [현행 입력 결정](../truth/decisions/2026-12-17_fixed_drv2_input_owned_string_paths.md)과
[측정 상태](../truth/state/measurements.md)의 377,264,796 bytes,
SHA-256 9d809a103efffbf6c3227fe0a1671e5be73a0a02893a51b58c93a8c01c5cf183 이다.
f4cc874bc의 확인된 실행에서 C 10:10, LLVM 10:52, 모두 readiness 26으로 거부됐다.
02799e5eb의 CI 34개 성공은 이 입력의 통과 증거가 아니다.

고정 입력에서 호출자는 raw block 4에서 target.name으로 map_protocol.1을 정의하고,
block 8에서 return_kind를 검사하며, block 9에서 같은 target.name으로 결과 레코드를
만든다. 이후 constructed.ok에 따라 None 또는 Some(constructed.return_type)을 돌려준다.
producer에서 도달 가능한 생성자 성공은 정적 문자열을, 일부 실패는 새 진단 문자열과
빈 배열 descriptor를 반환한다. 아래 세 증명이 다 연결돼야 첫 경로를 진척했다고 본다.

| 맡길 단위 | 구현 기준 | 꼭 거부할 대조군 |
|---|---|---|
| 호출 문맥 | 기존 unique definition, CFG reachability, typed member identity를 재사용한다. 같은 직접 호출 식별자, 같은 필드와 실제 인수, 선택 엣지가 모든 사용 경로에 필요함을 확인한다. record의 value 전달만 보고 저장공간 불변을 가정하지 않는다. | 우회·합류, 다른 인수/필드, 재바인딩·쓰기·escape, 효과가 불명확한 호출 |
| 실패 진단 String | 호출 결과가 fresh라는 근거를 기존 provenance 의존성 순서에 등록하고 먼저 분류한다. derivation 중 완성 전 plan.string_results를 읽지 않는다. 완료된 판정을 공통 retirement가 사용한다. Lent와 static은 서로 다른 상태다. | 빌린 진단값, allocator 근거 누락, 순환 또는 아직 분류되지 않은 호출 |
| 빈 배열 | []로 초기화된 exact binding과 필드 경로, 무변경·무escape를 확인한다. 서로 배타적인 반환이 backing 없는 descriptor를 내보내는 경우를 단일 backing 이동 규칙과 분리한다. 증명된 no-storage는 unknown과 다르다. | 길이는 0이지만 용량이 남은 배열, 처음과 다른 저장공간, 빌린 데이터, 별칭 |

세 갈래는 독립적으로 설계·검토하되 실제 입구는 하나다. Root가 공유 파일과
witness 스키마를 통합한다. 성공·실패 반환의 각 슬롯에 대해 행위가 하나여야 하며,
근거 불일치·누락은 거부한다. 함수 이름·파일 이름·raw block 번호는 조사 위치일
뿐이며 생산 판정에 사용할 수 없다. 28번 배열 저장공간 해제와 Intent·부트스트랩
통합은 기존 담당과 조율하며 이 변경에 섞지 않는다.

## 4. 실행 순서와 통합 기준

1. **첫 거부 전체 연결.** 세 수정안을 리뷰한 뒤 한 후보에서 통합한다.
   실제과 같은 작은 CFG로 C·LLVM 동작과 ASan/LSan, 위 거부 대조군을 실행한다.
   작은 테스트는 반증 도구이지, 고정 경로의 진척으로 계산하지 않는다.
2. **첫 거부가 움직였는지 확인.** 같은 후보·driver·manifest·입력 다이제스트를 적고,
   고정 MIR을 14 GiB·1,800초의 기존 제한으로 C 다음 LLVM 순서로 따로 돌린다.
   성공이 아니라면 첫 거부의 stable identity와 사유만 비교한다.
   두 백엔드가 서로 다른 이유로 멈추지 않도록 원인을 분리한다.
3. **나머지 소유권.** 26 전체 미통과, 첫 거부 이동, 26 통과, 고정 입력 전체 통과를
   별도로 기록한다. 28 담당자와 통합한 뒤 새로 도달한 거부를 처리한다.
   새 canonical 소스→MIR 검증은 고정 입력 재생과 별개의 결과다.
4. **일반화 완주.** 최신 커밋 native-admitted/거부 코퍼스를 다시 목록화하고,
   누락을 프로그램 개수가 아닌 owner 규칙 기준으로 묶는다. 두 일반 백엔드의
   실행 결과와 거부 경계를 대조한다. C 기본 경로가 AST 우회로 통과한 결과는
   일반 MIR 통과가 아니다. 과거 측정의 코퍼스 개수를 현재 수치로 쓰지 않는다.
5. **공개된 한 커밋에 증거 고정.** 새 후보의 bootstrap·설치·고정 입력·canonical·
   corpus 확인이 모두 같은 커밋에 맞아야 한다. 각 증거는 실행 ID/시간, 입력·출력
   식별자, 타깃, exit/readiness, stdout, sanitizer 결과로 남긴다. SKIPPED는 PASS가 아니다.

대표 실행 진입점:

- field-path 양성/거부 및 C·LLVM sanitizer:
  [직접 MIR 문자열 필드 검증](../../tests/self_hosted/parity/direct_mir/direct_mir_string_result_field_path_owner.sh),
  [독립 provenance 검증](../../tests/self_hosted/parity/direct_mir/direct_mir_owned_string_reachable_proof.sh).
- 구조/권위: make self-host-component-contract-test-smoke,
  language-keyword-registry-test-smoke, sot-authority-edge-test-smoke,
  sot-authority-adequacy-test-smoke.
- 완성: make self-host-codegen-bootstrap-test-smoke,
  self-host-driver-bootstrap-full-test-smoke, self-host-domain-runtime-zone-sync-test-smoke,
  self-host-preparation-contract-test-smoke. 같은 소스 트리에 bootstrap 중복 실행 금지.
  CI의 codegen 고정점과 설치 드라이버의 receipt-bound 고정점 둘 다 확인한다.

## 5. 바이너리 MIR과 속도

새 바이너리 경로는 표현·입출력 비용을 줄이는 별도 작업이다. 같은 의미·identity·
검증 오류를 전달해야 하며 blob을 다시 디코딩할 때 소유권을 새로 추론하지 않는다.
기존 JSON 고정 입력은 안정된 기준점으로 보존한다. 바이너리 검증은 등가 입력으로
별도 기록하고 포맷 변경만으로 26 통과를 선언하지 않는다.

측정은 입력 읽기/디코딩, MIR 검증, ownership plan, emitter, 생성 C/LLVM 컴파일을
분리한다. 같은 입력·후보·하드웨어에서 단계별 wall/RSS와 결과 동일성을 비교한다.
대기나 환경 연결 끊김은 실행 비용과 분리한다. 다음 진척은 변경 줄 수가 아니라
첫 거부 identity가 이동했는지와 새로 추가된 증거로 보고한다.
