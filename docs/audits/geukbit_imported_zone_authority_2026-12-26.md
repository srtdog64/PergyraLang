# Geukbit의 모듈 이름, 권한 진단과 zone 반환

2026-12-26 KST에 Geukbit 원본으로 확인했다. `renderer_authority_contract.pgy`는
native와 self-host의 C·LLVM 네 경로에서 모두 종료 코드 0과
`AUTHORITY PASS compose=1 submit=1`을 냈다. Geukbit의 소스와 설치본은 변경하지 않았다.

## 재현 범위

- 로컬 컴파일러는 `cbfc58fc3`에서 `8a992515e`까지의 변경만 포함한다.
  공용 작업 디렉터리의 미커밋 collection 변경은 빌드에 넣지 않았다.
- 통합 후보는 `2b4932f2a`의 아카이브에 위 변경 58개 파일을 더했다.
  양쪽에서 수정한 경로가 겹치지 않음을 확인했다. Git 병합이나 게시 기록은 없다.
- Geukbit는 `69517b02b` 작업 디렉터리의 수정 파일과 미추적 테스트를 포함한다.
  아래의 SHA-256으로 실제 입력을 구분한다.

| 파일 | SHA-256 |
|---|---|
| `tests/renderer_authority_contract.pgy` | `177cf1709a2bccf3972244038825415b8246ef3e014ee1d44b4ee2ec28f120c7` |
| `src/renderer/render_authority.pgy` | `fd21f811b5bc65ec2ac0566827972bb54741ec8005055e2ce4b6c966392b0ef7` |
| `tests/known_compiler_gap/zone_intent_owned_result.pgy` | `442740575547cebda5a888fbb72da15339ecb0e7feff9018fbde3ba622a2c391` |

## 원인과 수정

기존 self-host는 명시적으로 공개한 선언이 하나라도 있는 파일에서 ability 이름을
비공개로 바꾸고 뒤늦게 공개 표시를 붙였다. 원본의 두 authority에서 슬롯은
찾았지만 필요한 능력은 하나도 찾지 못했다. 진단은 `ast_artifact_invalid`,
`SemanticAstZoneAuthorityFacts`, `Span: none`이었다. 당시 입력의 두 행은 다음과 같다.

| 슬롯 | 바뀐 선언 이름 | 요구한 이름 | 일치 수 |
|---|---|---|---|
| composer | `__imp0_ComposeRenderer` | `ComposeRenderer` | 0 |
| submitter | `__imp0_SubmitRenderer` | `SubmitRenderer` | 0 |

1. [모듈 공개 규칙](../../src/self_hosted/parser/decl_export_owner.pgy)에서 공개 여부를 먼저 정한다.
   [모듈 안의 이름](../../src/self_hosted/parser/module_binding_owner.pgy)은 선언 순서와 무관하게
   같은 모듈의 타입, 슬롯, role 대상, 생성자와 intent 호출에 연결된다.
   명시한 `private`은 export가 없는 모듈에서도 유지된다. 다른 파일에서 내부 이름을
   직접 쓰거나 접미사만으로 비공개 함수를 찾을 수 없다.
2. [권한 사실](../../src/self_hosted/semantic/ast_zone_authority_fact_owner.pgy)은
   선언되지 않은 슬롯, 중복 권한, 충족할 수 없는 요구를 실패 노드와 함께 전달한다.
   파서는 zone 선언, authority, requires 목록과 subject의 action을 각각 기록한다.
   잘못된 증거 자체는 계속 거부한다. 하나의 requires 목록은 한 노드이므로
   목록 내 중복 항목의 위치는 목록의 첫 타입을 가리킨다.
3. [반환 검사](../../src/self_hosted/semantic/ast_zone_parameter_boundary_verdict_owner.pgy)는
   모든 반환문이 해당 zone을 직접 생성하며 subject 슬롯도 새로 구성하는지 확인한다.
   [MIR 수명 검사](../../src/self_hosted/compiler/direct_mir/direct_mir_zone_result_owner.pgy)가
   각 반환 그래프의 생성자, 타입과 슬롯을 다시 확인한다.
   [C·LLVM 공통 배치](../../src/self_hosted/compiler/direct_mir/direct_mir_zone_result_layout_owner.pgy)에 따라
   호출자가 zone과 각 subject의 저장 공간을 제공한다. 기존 바인딩, 다른 zone의 슬롯,
   반환 경로 중 일부의 전달 호출과 zone을 소유한 world의 반환은 거부한다.
4. [native 인자 흐름](../../src/semantic/function_param_flow/function_param_flow_intent_call.c)은
   intent 인자에서 출발한 읽기 전용 스칼라 판정과 호출을 구분한다.
   임의의 Bool 반환 호출은 여전히 근거가 필요하다. 실패 시 실제 선언 위치를 보존하고
   별도의 `0:0` 할당 오류를 덧붙이지 않는다.

## 실행 결과

| Geukbit 입력 | native C·LLVM | self-host C·LLVM |
|---|---|---|
| 현재 권한 테스트 | 둘 다 compose 1, submit 1 | 둘 다 compose 1, submit 1 |
| `missing_compose_authority.pgy`, `missing_submit_authority.pgy` | action 이름 5행 12열에서 거부 | 각 파일의 action 5행 5열에서 거부 |
| `zone_intent_owned_result.pgy` | 둘 다 7 | 둘 다 7 |
| `main.pgy` | 지문 11346185, pass 2 | `frame_storage.pgy` 45행 5열에서 거부 |
| `renderer_storage_contract.pgy` | 1회·10회, 잔류 0바이트·0블록 | 같은 파일 90행 5열에서 거부 |

두 권한 반례는 각각 `ComposeRenderer`와 `SubmitRenderer`를 지목하며
`PGY_SEM_ABILITY_CONTRACT_INVALID`를 보고했다. 실패한 8건 모두 실행 파일이 없었다.
프레임을 포함했던 초기 권한 테스트 사본도 self-host C와 LLVM에서 같은 출력을 냈다.
초기 테스트와 권한 파일의 SHA-256 앞 12자리는 각각 `0acd22b1c2da`, `63c34f3790df`다.
두 세대의 권한 테스트와 별도 반환 재현은 로컬과 통합 후보에서 각각 같은 C와 LLVM IR을 생성했다.
LLVM IR은 `opt-18 -passes=verify`로 확인했다.

Geukbit의 `scripts/verify-renderer-slices.py`는 native 18회 실행을 통과했다.
통합 self-host에서는 queue, intent, graph, draft와 manifest 12회가 통과했다.
이후 storage에서 중단되므로 authority는 별도로 실행했다.
manifest의 계측 구간은 양쪽 모두 1회와 10회에서 잔류 0바이트·0블록이었다.

## 남은 경계

- self-host의 두 저장소 거부는 모두 `Array<String>`의
  `aggregate_release_plan_unproved`, `proof=lineage_trace`다.
- 권한 테스트는 native와 self-host C·LLVM에서 누수가 검출되지 않았다.
  `ComposeRows`의 `Ok(OutputRows([7]))`은 정상 출력 후 네 경로 모두
  4바이트 1건을 남겼다. 보관용 통합 후보에서 import와 zone을 제거하고
  `ComposeRows(true)`로 호출한 대조군도 self-host C·LLVM 각각 3회 모두
  한 블록을 남겼다. C는 `pgy_ai_push`가 처음에 Int 4개를 할당해 16바이트,
  LLVM은 `malloc(i64 4)`로 4바이트였다. 원본 self-host C는 배열 리터럴에
  Int 한 개만 할당했다. zone이 없어도 해제 누락이 재현된다.
  Clang `-O0 -g -fsanitize=address,undefined -fwrapv -fno-strict-aliasing`과
  `ASAN_OPTIONS=detect_leaks=1`, `LSAN_OPTIONS=use_stacks=0:use_registers=0:exitcode=86`을
  사용했다. 누수 사례는 각각 86으로 종료했다.
- 로컬의 기존 `direct_mir_scalar_program_control_flow_route_owner.pgy`가
  60줄 한도를 32줄 넘었다. 통합 후보에서는 원격 변경을 그대로 적용해
  `self_hosted_component_contract_smoke.sh`의 2,732개 한도 요청과 생성물 검사가 통과했다.
  이 작업에서 한도나 collection 구현은 수정하지 않았다.

## 다시 확인하는 방법

`PGY_BIN`과 `PGY_SELF_DRIVER_BIN`은 검증할 Linux 실행 파일의 절대 경로로 지정한다.
두 파일과 대응하는 런타임, 드라이버 옆의 machine manifest가 필요하다.
아래 검사는 컴파일러 저장소 루트에서 실행한다.

```sh
set -eu
export PGY_BIN PGY_SELF_DRIVER_BIN PYTHON_BIN=python3
export PGY_SELFHOST_PREBUILT_DRIVER="$PGY_SELF_DRIVER_BIN"
bash tests/self_hosted/parity/intent/intent_zone_authority_transition_owner.sh
bash tests/self_hosted/parity/domain/zone_authority_fact_owner.sh
bash tests/self_hosted/parity/domain/domain_runtime_zone_sync_execution_owner.sh
bash tests/self_hosted/parity/semantic/default_route_diagnostic_position_owner.sh
bash tests/self_hosted/parity/codegen/containment_embedding_copy_owner.sh
bash tests/ir/function_param_flow_summary_smoke.sh
```

위 검사들은 로컬 후보에서 통과했다. 같은 이름의 비공개 subject를 가진 두 모듈은
각각 1과 2를 출력했다. 같은 타입의 슬롯 두 개를 가진 두 zone의 독립성 검사는
소스와 MIR의 C·LLVM 네 경로 모두 2, 10, 20, 2를 출력했다. 한쪽 반환 그래프만
같은 타입의 호출로 바꾼 MIR은 양쪽에서 산출물 없이 거부됐다.
통합 후보에서는 추가로 `air_current_intent_installed_owner.sh`가 통과했다.

## 로컬 재생성 확인

`8a992515e`의 전체 `src/self_hosted/compiler/driver/driver_bootstrap_main.pgy`를
고정 입력으로 사용했다. 초기 테스트 설정에서 300초를 넘긴 실행은 실패로 남겼다.
[릴리스 설정](../../tests/self_hosted/parity/emitted_c_runtime_header_owner.sh)의
`-O3`로 빌드한 드라이버에서 `--emit-mir-json-verified`와
`--pressure-owned-full-fixpoint`로 MIR을 생성하고 `--mir-json-backend=c`로 C를 생성했다.
각 세대에서 원본부터 다시 실행했다. 생성된 각 쌍은 `cmp`로 일치했다.

| 비교한 파일 | SHA-256 |
|---|---|
| 1세대와 2세대가 각각 생성한 MIR | `d2a3fb50a7bb92ff7818b64ff5a6ea1daf8b32ed5406b02bc909b18cfcf7a808` |
| 2세대와 3세대용으로 생성한 C | `4d33c68433bc5318891e63d4eb8d6c4f6d206f0d8a763aee6d2e9f684e9aa1be` |

2세대 드라이버로도 Geukbit 권한 원본이 C·LLVM에서 모두 같은 결과를 냈다.
이 비교의 대상은 로컬에서 만든 MIR과 C다. 공식 bootstrap의 native oracle 비교,
설치본 교체와 원격 CI는 이 검증에 포함하지 않았다.

## 통합 후보 식별

Linux x86-64와 LLVM 18에서 원격 `2b4932f2a`와 로컬 수정분을 합친 소스를 사용했다.
시작 드라이버는 `ec18364d5`의 CI 51911581277에서 배포된 것이고
SHA-256은 `a62a23c72d834b5c2bee919f3dc136c89ea353d93d37ae61939e9cf121d69112`이다.
보관용 드라이버는 이 시작 드라이버로 만든 C에 테스트 설정 `-O0`을 적용했다.
위 세대 비교에 쓴 릴리스 빌드와 구분한다.

| 파일 | SHA-256 |
|---|---|
| `bin/pgy` | `7d139057b4abc95ee12ca87e55e911eb98f5e22c5aa2633e71093791bf8e5f0c` |
| `bin/pgy-self-driver` | `9ff8115a54b71d5bafd80b937e4bd47d44951413333a7594e9aef032d1bbdeea` |
| `runtime.o` | `5fa1e6426e47565baa5d2d5da2bab214b964511fe42ce6fa3ebedcf65bdb39a9` |

빌드 중 생성 C의 레이블 뒤 선언과 괄호, const 한정자 관련 경고가 있었다.
LLVM 실행 파일을 만들 때 대상 트리플 경고도 있었다.
권한 반례 하나당 self-host는 누락된 ability 오류 1건을 보고했다.
native는 같은 위치에서 슬롯과 권한 오류 2건도 함께 보고했다.
native에서 여러 subject 슬롯에 대한 권고가 추가로 나왔다.
