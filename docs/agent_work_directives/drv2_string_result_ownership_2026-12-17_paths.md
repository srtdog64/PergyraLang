# DRV-2 레코드·Option 결과 경로의 소유권 실행 계획

2026-12-17 · **1·2단계 착지, 3단계 진행** · [2026-12-13 설계](drv2_string_result_ownership_2026-12-13.md)의 B절을 실행한다.
사용자가 같은 날 생산자 변경 뒤 고정 DRV-2 입력 재생성을 승인했다.

## 목표 카드

| 항목 | 내용 |
|---|---|
| 목표 | 고정 DRV-2가 readiness 26에서 거부하는 String push 14건을 소유 증명으로 닫는다. 혼합 결과는 생산자가 정규화해 누수 없이 이동한다. |
| 우선순위 | 결과 경로의 출처 하나 → 생산자의 복사 위치 → 검증기 증명 → 반례 → 변경 크기 |
| 사실 소유자 | 프런트엔드: `ast_collection_fresh_string_result_plan_owner.pgy`(fresh 계획), `ast_collection_fresh_string_path_plan_owner.pgy`(payload·필드 경로), `ast_owned_string_result_return_domain_owner.pgy`(owned 판정). 검증기: `direct_mir_scalar_program_string_return_leaf_owner.pgy`, `..._string_result_field_path_owner.pgy`, `..._string_result_leaf_kind_owner.pgy`, `..._string_result_provenance_derivation_owner.pgy` |
| 마지막 소비자 | readiness 26의 push 판정(`..._collection_ownership_transition_plan_readiness_owner.pgy`)과 C·LLVM 원소 정리 |
| 금지 | 백엔드가 MIR에 없는 복사 추가, 혼합 결과를 소유로 승격, 타입·함수 이름만으로 허용, 고정 소스 수정 |

## 14건의 실제 모양 (`a1608bfb3` 소스)

- `JsonReadStringBounded`는 `Some(JsonStringRead("", e))`, `Some(JsonStringRead(StringWindowSubstring(..), e))`,
  `Some(JsonStringRead(StringJoin(..), e))`, `None`을 반환한다. 정적 `""`가 처음 섞이는 합류점이다.
- `JsonObjectStringFieldOptWithin`은 `Some(UnwrapOption(read).value)`로 레코드 필드를 꺼낸다.
- `MirObjectStringFactAtBounds`(12건)는 `""` 또는 `UnwrapOption(value)`, `JsonScalarToken`(1건)은
  `""`, `Substring`, `UnwrapOption(read).value`를 반환한다. `SemanticExpressionGraphScalarTypeName`(1건)은
  재귀와 Option<String> unwrap이 섞여 있다.
- 검증기는 Option<String> payload를 이미 추적한다. 빠진 것은 Option<레코드>·레코드 결과의 String 필드 경로다.

## 순서

1. 검증기: 반환 leaf 추적에 레코드 필드 경로(`UnwrapOption(local).field`, `Some(Record(..))`의 필드 인자)를
   더하고, 출처 표에 (루틴, 필드)별 종류를 둔다. 생산자 변경 전에는 혼합으로 분류되어 복사·누수된다.
2. 생산자: 같은 경로의 fresh 계획을 만든다. 경로를 읽는 Option 지역은 고정이고 IsSome·IsNone 말고는
   한 번만 읽혀야 한다(두 번 읽으면 같은 텍스트를 두 곳이 가진다). String 결과 도메인 고정점이 경로의
   owned 여부를 정한다: 출처 경로가 모두 owned이고 leaf가 리터럴·owned 경로 읽기·HeapOrNull이면 owned.
   owned 경로의 리터럴 leaf에만 도메인 판정 뒤 compiler `Clone`을 둔다. 결과는 소유가 되고 push는 이동한다.
3. 고정 입력 재생성과 C·LLVM 재생, 다음 거부 집합 기록. 결정 파일을 남긴다.

## 반례

게이트: `tests/self_hosted/parity/direct_mir/direct_mir_string_result_field_path_owner.sh`.

- `payload_chain`·`field_token`(위 모양의 축소판): 일반 C·LLVM에서 기대 출력, ASan·LSan 무결.
  네이티브는 오라클이 아니다. 레코드 필드의 정적 `""`를 소유로 해제해 첫 프로그램에서 SEGV가 난다.
- `lent_payload`(형식 인자를 빌려주는 Option payload): 소유로 승격되지 않는다. 네이티브는 이 모양에서
  이중 해제를 일으킨다.
- `lent_field`(빌린 필드), `rebound_option`(재대입된 Option 지역), `field_read_twice`(같은 필드를 호출자의
  레코드에도 넣음): 소유로 승격되지 않는다. 한 번 읽기 규칙을 끈 변종에서 `field_read_twice`는 C·LLVM
  모두 heap-use-after-free였다.
- `field_of_local`(해제되는 지역 레코드의 필드를 빌림): readiness 26에서 거부된다.
