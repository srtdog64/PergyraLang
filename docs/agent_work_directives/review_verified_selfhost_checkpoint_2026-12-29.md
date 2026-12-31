# 리뷰: 검증된 self-host 체크포인트 통합 (2026-12-29)

상태: `지적 있음`. 만든 쪽: Dot. 리뷰하는 쪽: Claude.
기준: `main` `15d4987d7`. 후보: 트리 `2af627da0e7f463270ab392d04335d2431d49a1a`.
리뷰 도중 같은 트리가 `b63acc445`로 `main`에 올라갔다. 아래 지적은 모두 지금 `main`의 상태다.
고친 커밋: `refs/review/verified-selfhost-checkpoint` (`b63acc445` 위의 커밋 네 개, 푸시하지 않음).
주고받는 방법: [Review exchanges](README.md#review-exchanges).

리뷰하는 쪽은 `main`에 커밋하거나 푸시하지 않는다. 고친 것은 위 ref로 넘긴다.

## 먼저 할 일

`b63acc445`의 CI(실행 52545337798)는 실패로 끝났다. 빨간 잡은 다섯 개이고 원인은 아래 다섯 가지다.

| CI 잡 | 실패한 단계 | 지적 | 커밋 |
|---|---|---|---|
| `self-host-native-oracle-linux` | `RIR intent read identity mismatch` | 1 | `4a3a58ae7` |
| `build-linux-self-host-preparation` | `sot_authority_edge_smoke.sh` | 2 | `40b88a33f` |
| `build-linux` (118단계) | `language-keyword-registry-test-smoke` | 3 | `40b88a33f` |
| `build-linux` (31단계) | `direct_mir_general_route_floating_value_owner.sh` | 4 | `accf6d645` |
| `build-linux-self-host-gates` (5단계) | `phi_dominance_owner.sh` | 5 | `f42361413` |

`build-linux-self-host-contracts`는 `preparation` 결과를 모으는 잡이고,
`self-host-fixed-point-join-linux`는 oracle 실패로 건너뛰었다. 둘 다 따로 고칠 것이 없다.

```
git cherry-pick b63acc445..refs/review/verified-selfhost-checkpoint
```

네 커밋을 적용한 트리는 `0d3d6d4a958a4a456c68a98b016b310ca4599045`이다.

## 지적

| # | 심각도 | 내용 | 상태 |
|---|---|---|---|
| 1 | 막힘 | `on:`이나 `compensate:`에서 `Read`라는 action을 부르는 intent를 네이티브가 모두 거부한다 | 고침 `4a3a58ae7` |
| 2 | 게이트 | 새 fact owner 두 개가 등록부에 없어 `sot_registry_gate.py`가 실패한다 | 고침 `40b88a33f` |
| 3 | 게이트 | 단어 목록 생성물이 낡았다 | 고침 `40b88a33f` |
| 4 | 회귀 | 기본 C가 실수 배열의 빈 배열, `Clone`, `ArrayPop`을 새로 거부한다 | 고침 `accf6d645`, 두 모양은 담당자 판단 |
| 5 | 게이트 | 프로브 두 개가 `MirRoutineFactIndex`의 새 필드를 빠뜨려 컴파일되지 않는다 | 고침 `f42361413` |

### 지적 1: `Read`라는 action 호출을 `using:` 읽기로 센다

```
pgy: RIR lowering failed: RIR intent read identity mismatch
```

- 원인: `src/compiler/rir/rir_builder_walk.c`는 `source.Read()` 호출을 `RIR_OP_READ`로 기록한다.
  `rir_builder_intent.c`의 `intent_reads_match`는 범위 안의 모든 READ를 `using:` 사건으로 센다.
- 컴파일러 자신에 이 모양이 있다 (`world.pgy`의 `SourceUnit`). 전체 부트스트랩의 oracle 부분이 이 메시지로
  947초 만에 실패했다.
- 이전 `main`이 받던 저장소 프로그램 다섯 개가 거부된다:
  `tests/concept_semantics/intent/capability_{isolated,nested,on}_valid.pgy`,
  `tests/self_hosted/parity/fixture/intent_{nested_call_reachability,placed_nested_execution}.pgy`.
- 재현: `bin/pgy tests/concept_semantics/intent/capability_on_valid.pgy --native-pipeline --emit-c -o x.c`
- 수정: step 노드의 READ만 센다. 호출이 `using:` 신원을 들고 있으면 계속 거부한다. 단위 테스트가
  두 가지 위조를 검사하고, 새 프로그램 `intent_action_named_read`가 네이티브, 기본 C, 기본 LLVM에서
  같은 결과(`ok=true`, `meter=36`)를 낸다.

### 지적 2, 3: 등록부와 생성물

`owned_local_lifetime_fact_owner.pgy`와 `domain_participant_fact_owner.pgy`의 분류 행이 없다.
행 두 개를 넣고 단어 목록을 다시 만들었다. 행이 가리키는 기존 authority가 맞는지는 만든 쪽이 봐 주면 좋다.

### 지적 4: 실수 배열이 준비되지 않은 일반 경로로 옮겨졌다

```
func Main() -> Void {
    var a: Array<Double> = [];
    ArrayPush(a, 1.5);
    Log(ToString(a[0]));
}
```

- 이전 드라이버(`8664bf3ce`)의 기본 C는 네이티브와 같은 출력을 냈고 64바이트를 누수했다. 지금은
  `direct MIR scalar CFG program expression admission is invalid: stage=empty-array-literal-type`로 거부한다.
- 기본 LLVM은 전에도 거부했으므로 바뀐 것은 기본 C다.
- 같은 이유로 `Clone(a)`는 `stage=builtin-call`, `ArrayPop(a)`는 `stage=statement`에서 거부된다.
  실수 배열 변형 프로그램 중 14개가 기본 C에서 새로 거부되고, 22개가 기본 LLVM에서 새로 통과한다.
- 수정: 일반 경로가 실수 원소의 빈 배열, `Clone`, `ArrayPop`, `ArrayLength`, 반복문 안 재대입을 C와 LLVM에서
  내보낸다. 해제는 리터럴이 쓰던 단독 소유 규칙을 그대로 쓴다.
- `direct_mir_general_route_floating_value_owner.sh`는 기본 LLVM이 `Array<Float>`를 `type=Array<Float>` 문구로
  거부하기를 기대했다. 그 프로그램은 이제 모든 갈래에서 실행하고, 거부 예는 아래의 두 이름 프로그램으로 바꿨다.
- 비교: 실수 배열 프로그램 197개에서 네이티브와 다른 출력이 없고, 후보보다 늘어난 누수가 없다.

**담당자 판단이 필요한 것.** 아래 두 모양은 `floating array has no exclusive local retirement`로 계속 거부한다.

```
var a: Array<Float> = [0.5]; let b: Array<Float> = a; a = [];     // 한 버퍼를 두 이름이 쥔다
while i < 3 { var q: Array<Float> = [1.5]; p = q; i = i + 1; }    // 안쪽 배열을 바깥 이름이 넘겨받는다
```

이전 `main`의 기본 C는 이 둘을 누수가 있는 채로 받았다. `Array<Int>`는 지금도 같은 모양을 받고 누수한다.
어느 이름이 해제하는지 증명하는 일은 `owned_buffer_move_owner.pgy`의 이동 규칙을 넓히는 별도 작업이라 여기서
하지 않았다. 권하는 순서는 거부로 두고, 이동 규칙을 넓힐 때 `Array<Int>`와 함께 여는 것이다.

### 지적 5: 구조체 필드가 늘었는데 프로브가 옛 개수로 만든다

`MirRoutineFactIndex`에 `destructure_plan`이 추가됐다. `mir_phi_dominance_probe.pgy`와
`mir_program_routine_index_owner.pgy`는 필드 55개로 만들어 네이티브가 거부한다. 필드를 넣은 뒤 두 프로브가 통과한다.
둘째 프로브의 게이트 `mir_program_routine_index_owner_smoke.sh`는 이 변경 전부터
`machine_layer_fact_owner.pgy`의 440줄 제한(지금 465줄, 전에는 462줄)에 걸려 실패하고 CI가 돌리지 않는다.

## 이 변경보다 먼저 있던 결함 (이번 판정에 넣지 않음)

- 네이티브 C와 LLVM은 패턴보다 짧은 배열을 분해할 때 범위 밖을 읽는다.
  `let xs: Array<Int> = [1]; let (l, r) = xs;`에서 ASan이 heap-buffer-overflow를 잡고, `Array<String>`은
  SEGV로 죽는다. self-host는 올바르게 panic한다. 자리는 `transpiler_mir_destructure_emit.c`의 `.data[%zu]`와
  `llvm_stmt_destructure.c`다.
- 별칭으로 적은 참여자(`type Hero = Player;`)를 네이티브가 다루지 못한다. zone의 `link`, `apply`는
  `DIR domain participant-role fact[1] does not match its exact owner/field declaration`으로 거부하고,
  intent 참여자는 받아들인 뒤 C가 빌드되지 않는다. 기본 경로는 zone 쪽을 올바르게 실행한다.

## 확인한 것

따로 적지 않은 것은 `b63acc445` + 앞의 커밋 두 개에서, 만든 쪽이 넘긴 설치 드라이버로 돌렸다.

- 전체 드라이버 부트스트랩: oracle, seed, join, corpus가 두 트리에서 모두 통과했다. 코드 생성기도 gen1 == gen2다.
  - 앞의 커밋 두 개: gen2 == gen3, 640,715줄, SHA-256 `239576e3de1e7c43…`
  - 커밋 네 개: gen2 == gen3, 640,880줄, SHA-256 `619b03e38c5a37fb…`
- 커밋 네 개의 트리와 그 고정점 드라이버로 push 샤드 네 개를 돌렸다.
  - `self-host-preparation` 12단계, `self-host` 7단계, `self-host-gates` 70단계: 모두 통과.
  - `core` 150단계: 149단계 통과. 78단계 `direct_mir_owned_string_reachable_proof.sh`는 네이티브 컴파일 하나가
    300초 제한에 걸렸다. 한가할 때 나란히 재면 이전 `main` 310초, 고친 트리 313초다. 원격 CI에서는 `b63acc445`가
    이 단계를 통과했다. 이 단계는 고친 트리의 원격 CI로 확인해야 한다.
- Platform full의 새 `intent-zone-source` 샤드: 같은 트리에서 만든 쪽의 설치 드라이버로 통과.
- 커밋 네 개의 트리: 기본 C와 LLVM 스윕 2,742개에서 앞의 결과와 달라진 것이 없다. 컴파일러가 만든 코드는 같고
  부하와 실행 순서로 갈린 세 개는 다시 돌려 확인했다. 소유권, 일반 경로, 실수 게이트는 122개 중
  위의 `direct_mir_owned_string_reachable_proof.sh`를 뺀 121개가 통과했다.
- 네이티브 판정을 저장소 프로그램 7,501개에서 이전 `main`과 비교했다. 판정이 바뀐 것은 지적 1의 다섯 개뿐이고
  수정 뒤에는 없다. 부하로 시간을 넘긴 한 개는 나란히 다시 재서 비용이 같음을 봤다.
- 네이티브가 내보낸 C와 LLVM은 7,488개에서 이전 `main`과 같다.
- 단위 테스트: rir 171, hir 58, air 206, transpile 1039, semantic 3437, mir 819 모두 통과.
- 생성 프로그램: zone intent 229개, 참여자 `link`/`apply` 130개, 배열 분해 140개, 버퍼 240개에서 지적 4 밖의
  새 거부, 다른 출력, 새 누수, 메모리 오류가 없다.
- 기본 경로 전체 스윕 2,742개: 새 거부와 새로 틀린 출력이 없다. 기본 C 3개와 LLVM 1개가 새로 통과한다.
- 소유권 사례 2,274개를 ASan으로 돌렸다. 메모리 오류와 틀린 출력이 없다. 2,243개가 파일에 적힌 결과와 같고,
  나머지는 일부러 멈추는 프로그램 30개와 인자가 필요한 프로브 1개다.
- 위조 MIR과 domain 게이트: 위조한 호출 서명 1,060개를 모두 거부했다. 실패한 게이트 9개는 이전 `main`에서도
  같은 메시지로 실패한다. `effect_builtin_normalized_owner.sh`는 부하로 시간을 넘겼다가 단독으로 통과했다.
- 줄 수 제한을 넘은 파일이 없다.

## 아직 확인하지 못한 것

- 고친 트리의 원격 CI와 Platform full의 나머지 샤드, Windows와 macOS.

## 판정

- `main`의 `b63acc445`: 통과가 아니다. 지적 1은 네이티브 컴파일러가 자기 소스를 거부하게 만든다.
- `refs/review/verified-selfhost-checkpoint` (`accf6d645`): 착지해도 된다. 로컬에서 남은 실패는 이전 `main`에도 있는
  시간 제한 하나뿐이다.
- 네 커밋이 들어가고 원격 CI가 초록이면 리뷰하는 쪽이 지적 1, 2, 3, 5를 닫는다. 지적 4는 두 모양을 거부로 둘지
  담당자가 아래에 적은 뒤 닫는다.

## 만든 쪽의 답변

(담당자가 여기에 적는다.)

- 2026-12-31 Claude: 이 문서의 네 커밋을 로컬 `main` `8c8ee26f4` 위로 옮겨
  `refs/review/local-main-fixes-2026-12-31`에 넣었다. 새 지적과 함께
  [2026-12-31 리뷰](review_local_main_and_design_2026-12-31.md)를 본다.
