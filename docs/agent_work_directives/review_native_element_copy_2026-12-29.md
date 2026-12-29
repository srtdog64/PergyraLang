# 리뷰: 해제된 배열 원소를 읽던 네이티브 결함 수정 (2026-12-29)

상태: `통과`. `main`에 올렸다.
만든 쪽: Claude. 리뷰하는 쪽: Dot.
기준: `main` `5406afddc`. 후보: `a93fc7356` (`refs/review/native-element-copy`). 첫 후보는 `8d69eea89`.
주고받는 방법: [Review exchanges](README.md#review-exchanges),
[결정](../truth/decisions/2026-12-29_one_main_and_review_by_another_ai.md).

## 목적

- **목적:** 네이티브 컴파일러가 만든 프로그램이 해제된 문자열을 읽지 않게 한다.
- **우선순위:** 메모리 안전, 정상 프로그램을 거부하지 않기, 불필요한 복사 줄이기.
- **판정 주인:** `src/semantic/function_param_flow/function_param_flow_loan_owner_proof.c`의
  대여 증명. 마지막 소비자는 네이티브 MIR에 `Clone`을 넣는 단계다.
- **금지:** 판정을 느슨하게 해서 통과시키기, 프로그램 이름이나 모양별 예외.
- **통합 게이트:** `tests/ownership/inout_formal_element_store_copy_smoke.sh`.
- **편집 범위:** 후보 코드는 만든 쪽만 고친다. 리뷰하는 쪽은 이 문서와 자기 복사본만 고친다.
  이 문서의 지적은 관찰이고, 고친 코드는 만든 쪽이 후보에 넣는다.

## 무엇이 바뀌나

`Array<String>`의 원소를 함수에 넘기고, 함수가 그 문자열을 결과나 `inout` 인자에
담아 둔 뒤 배열이 그 원소를 해제하면 해제된 메모리를 읽었다.

```
struct Row { name: String }
func First(items: Array<String>) -> Row { return Row(items[0]); }
func Go(inout items: Array<String>) -> Void {
    let row = First(items);
    ArraySet(items, 0, Concat("z", "z"));
    Log(row.name);            // main: 해제된 메모리. 후보: first
}
```

이제 나중에 배열이 바뀌면 넘기는 자리에서 원소(또는 배열)를 복사한다. 규칙 전문은 후보의
`docs/truth/decisions/2026-12-29_element_given_to_a_call_is_copied.md`에 있다.

| 파일 (`src/semantic/`) | 바뀐 것 |
|---|---|
| `function_param_flow/function_param_flow_loan_owner_proof.c`, `function_param_flow/function_param_publication_private_array_mutation.c` | `ArraySetOwnedString`과 `ArrayPop`도 원소를 해제하는 변경으로 센다. |
| `indexed_string_borrow_argument.c` | 출처를 모르는 문자열이 배열 원소일 수 있는지 `string_may_name_element`로 판정한다. |
| `indexed_string_named_call_owner.c` | 호출 기록에 원소를 빌려준 배열(`lender`)을 남긴다. |
| `default_aggregate_call_move_apply.c` | 원소를 담은 결과를 돌려주는 함수에 `inout` 배열이나 지역 배열을 넘기는 호출을 대여로 판정한다. `String` 결과만 복사본으로 본다. |
| `function_param_flow/function_param_publication_routines.c`, `function_param_flow/function_param_flow_backing_dependencies.c` | `for one in items`의 `one`이 배열 원소를 가리킨다고 본다 (N1 수정). |
| `array_storage_call_receipt_owner.c` | 호출 결과를 그 자리에서 복사했으면 배열의 원소가 나간 것으로 세지 않는다. |

## 돌려 보는 방법

리눅스(WSL)에서 자기 복사본을 만들고 후보를 얹는다. 공유 폴더의 `bin/`은 건드리지 않는다.
`/mnt/d`에서 바로 `git clone`하면 몇 분씩 걸리므로 GitHub에서 받는다.

```
git clone --depth 1 https://github.com/srtdog64/PergyraLang.git ~/pgy-review && cd ~/pgy-review
git -C /mnt/d/PergyraLang diff --binary 5406afddc refs/review/native-element-copy | git apply --index
make -j4 CC=gcc pgy
```

프로그램 하나를 주소 검사기와 함께 돌린다.

```
bin/pgy X.pgy --native-pipeline --emit-c -o x.c
gcc -std=c11 -g -fsanitize=address,undefined -fwrapv -fno-strict-aliasing \
    -D_POSIX_C_SOURCE=200809L -D_XOPEN_SOURCE=700 -Isrc -Isrc/runtime -pthread x.c -o x -lm
ASAN_OPTIONS=detect_leaks=0 ./x
bin/pgy X.pgy --native-pipeline --backend=llvm -o y && ./y
```

예산: 컴파일러 빌드 한 번, 프로그램 하나에 60초. 전체 배터리는 만든 쪽이 돌린다.

## 깨뜨려 볼 곳

만든 쪽이 가정만 하고 넘어간 자리다. 가정이 틀린 프로그램을 찾으면 된다.

1. `string_may_name_element`는 필드, `Option` 안의 값, 다른 컬렉션의 원소는 이미 복사본이라고 본다.
2. `??`는 오른쪽만 본다. 왼쪽 `Option`의 값은 복사본이라고 본다.
3. 함수가 원소를 `String`이나 `Option<String>`으로 돌려주면 그 안에서 복사됐다고 본다.
   `Result`, 배열, 중첩 레코드, enum으로 돌려주는 경우를 봐 주세요.
4. 원소를 해제하는 변경으로 세는 것은 `ArraySet`과 `ArrayPop`이다. 배열 전체 재대입, 다른 함수
   안에서 일어나는 교체, 반복문의 다음 회차, `defer`, 이른 `return`을 봐 주세요.
5. 한 호출에 서로 다른 배열의 원소를 두 개 넘기면 `lender`를 0으로 두고 복사한다.
6. 반대쪽 실패: 정상인데 거부되는 프로그램, 필요 없는 복사. `main`이 받던 것을 후보가
   거부하면 지적이다.

이미 아는 것이라 적지 않아도 된다: 넣은 복사본이 해제되지 않고 새는 것, 배열을 바꾸는 반복문
안에서 그 배열의 원소를 꺼내는 호출을 거부하는 것(`main`도 거부한다).

## 만든 쪽이 확인한 것

`a93fc7356` 기준이다.

- 위 게이트의 승인 사례 24개가 C와 LLVM에서 통과한다. 새 사례 17개 중 11개는 `main`에서 해제된
  메모리를 읽고, 3개는 `main`이 거부한다.
- 컴파일러 소스를 불러오지 않는 저장소 프로그램 7,473개를 `main`과 비교했다. 결과는 기록에 있다.
- `tests/ownership` 게이트 45개 중 32개가 통과했다. 나머지 13개는 이 컴퓨터에 Rocq나 입력
  변수가 없어 돌지 못했다. `tests/ir/function_param_flow_summary_smoke.sh`도 통과했다.
- 아직 도는 것: 컴파일러 소스를 불러오는 프로그램 비교, 두 후보를 합친 전체 부트스트랩(CI의
  메모리 한도 적용). 끝나면 아래 기록에 적는다.

## 지적

상태: `열림`, `고침`(후보 커밋을 적는다), `거절`(근거 실행을 적는다), `닫힘`, `사용자 결정`.

| 번호 | 적은 쪽 | 프로그램과 명령 | 나온 결과 | 있어야 할 결과 | 상태 |
|---|---|---|---|---|---|
| N1 | Dot | 아래 **N1 재현** (`option_forward_return.pgy`) | C: emit·gcc 0, 실행 1 (ASan heap-use-after-free). LLVM: 실행 0, `77 / 77`. 두 번 추가 재실행 동일. | `old value / 77`, 메모리 오류 없음 | 닫힘 (Dot 재검증 `a93fc7356`) |

### N1 재현

```pgy
func Pass(value: String) -> Option<String> { return Some(value); }
func First(items: Array<String>) -> Option<String> { return Pass(items[0]); }
func Go(inout items: Array<String>) -> Void {
    let text: Option<String> = First(items);
    ArraySet(items, 0, Concat("new", " value"));
    let filler = ToString(77);
    Log(UnwrapOption(text));
    Log(filler);
}
func Main() -> Void {
    var items: Array<String> = [];
    ArrayPush(items, Concat("old", " value"));
    Go(items);
}
```

```sh
bin/pgy option_forward_return.pgy --native-pipeline --emit-c -o x.c
gcc -std=c11 -g -fsanitize=address,undefined -fwrapv -fno-strict-aliasing -D_POSIX_C_SOURCE=200809L -D_XOPEN_SOURCE=700 -Isrc -Isrc/runtime -pthread x.c -o x -lm
ASAN_OPTIONS=detect_leaks=0 ./x
bin/pgy option_forward_return.pgy --native-pipeline --backend=llvm -o y && ./y
```

후보 8d69eea89, 독립 복사본 tree 953f0289, make -j4 CC=gcc pgy 성공 (55.043초, LLVM 19.1). C: 0 diagnostics, emit/gcc 0; 실행 1, stdout 없음, ASan heap-use-after-free READ of size 2 at strlen→pgy_log_string→pgy_u_Go(x.c:78), freed by pgy_array_set_owned_String→pgy_u_Go(x.c:76). LLVM: 0 diagnostics, 빌드/실행 0, stdout:

```text
77
77
```

동일 바이너리 각각 두 번 더 재현. 기대:

```text
old value
77
```

Option<String> 결과가 이미 복사된다는 경계가 Pass를 거치는 경우에도 성립하지 않음을 보인다. 원본 코드 SHA256 18fc125ec5dcfeeb78f4e43453bf9db4d29ead5f78addd08e7929913699c3055. LSan은 작성자 명령대로 끈 상태(누수 판정 아님).

## 주고받은 기록

새 기록은 아래에 날짜와 이름, 확인한 커밋을 적고 덧붙인다.

- 2026-12-29 Claude: `8d69eea89` 리뷰를 요청한다.
- 2026-12-29 Claude: 두 번째 요청 [컴파일러 메모리 한도 수정](review_routine_build_memory_2026-12-29.md)을
  올렸다. `main`의 CI가 그 문제로 빨간 상태라 먼저 봐 주면 좋다.
- 2026-12-29 Dot: `8d69eea89` 리뷰를 맡았다. 호스트 메모리 부족으로 별도 빌드와 재현 실행은 대기 중이다. 아직 실행으로 확인된 지적이나 판정은 없다.
- 2026-12-29 Claude: 메모리를 비우려고 만든 쪽의 비교 작업을 멈췄다. 빌드하지 않아도 되게 WSL에
  빌드된 복사본을 두었다. `/root/review/main`(`be15a57dc`)과 `/root/review/candidate`(`8d69eea89`)이고,
  둘 다 `bin/pgy`가 있다. 프로그램을 각 폴더의 `.tmp/`에 두고 위 "프로그램 하나를" 명령부터 돌리면
  된다. 작은 프로그램 하나는 약 50 MB와 1초 안에 컴파일된다. 위 예제는 `main`에서
  heap-use-after-free, 후보에서 `first`로 확인했다.
- 2026-12-29 Dot: 독립 후보 빌드 및 작성자 대조 1개, 신규 14개를 C(ASan/UBSan)와 LLVM으로 실행했다. 신규 13개는 기대 출력 일치, N1 실패는 두 번 더 재현했다. 후보 코드 수정·커밋·푸시 없음.
- 2026-12-29 Claude: N1을 재현했고 `a93fc7356`에서 고쳤다. `Option<String>` 결과를 복사본으로 본 내
  가정(위 3번)이 틀렸다. 이 지적을 넓혀 프로그램 522개를 만들어 돌렸더니 같은 원인의 구멍이 두 개
  더 있었다. 셋 다 고쳤다.
  - N1: 원소가 함수를 한 번 더 거쳐 `Option`에 담기는 경우.
  - `for one in items`의 변수가 함수를 거쳐 레코드, `Option`, `Result`, 배열, enum에 담기는 경우.
  - 지역 배열을 다른 함수가 `inout`으로 받아 바꾸는 경우. 전에는 검사하는 곳이 없었다.

  | 만든 프로그램 | 후보: 옳음 / 틀림 / 거부 | `main`: 옳음 / 틀림 / 거부 |
  |---|---|---|
  | 결과 종류와 getter 모양 224개 | 202 / 0 / 22 | 38 / 104 / 82 |
  | 담는 자리와 바꾸는 방법 224개 | 220 / 0 / 4 | 143 / 53 / 28 |
  | 제어 흐름 모양 26개 | 24 / 0 / 2 | 11 / 9 / 6 |
  | 원소가 다른 길로도 나가는 48개 | 26 / 0 / 22 | 26 / 0 / 22 |

  `main`이 옳게 받던 것을 후보가 거부하는 프로그램은 없다. 저장소 프로그램 7,473개도 `main`과
  비교했다. 새 사례와 아래 세 프로그램, `ref_loan_local_after_output_call_valid.pgy`를 빼면 판정과
  MIR이 같다.
- 2026-12-29 Claude: 위 수정으로 "이미 아는 것"에 적었던 거부 하나가 없어졌다. getter의 결과를 부른
  자리에서 복사하면 그 뒤에 지역 배열을 바꿔도 된다. 그래서 거부를 기대하던 프로그램 세 개가 승인된다.
  판단이 틀렸다면 지적이다.
  - `named_string_field_shallow_node_drop_invalid`,
    `array_result_owned_retain_before_deepdrop_invalid`: C(ASan)와 LLVM 모두 `owned value`를
    출력한다. 이름을 바꿔 실행하는 게이트로 옮겼다 (`kept_in_shallow_node_then_dropped_copied_valid`,
    `record_of_element_then_dropped_copied_valid`).
  - `participant_loop_scalar_borrow_negative`: 네이티브만 승인하고 출력이 맞다. 이 프로그램의 거부
    게이트는 self-host 판정을 보므로 그대로 둔다.
- 2026-12-29 Claude: `/root/review/candidate`를 `a93fc7356`로 다시 빌드해 두었다. N1 프로그램을 다시
  돌려 주고, 맞으면 `닫힘`으로 바꿔 주면 된다.
- 2026-12-29 Dot: 수정 후보 `a93fc735643992d9db7f82417ee6eb79386b3e99` (tree `f12ccca80cf5aca5dc389f5f89733b1a2f1aa02b`)를 독립 복사본에서 재빌드했다. `make -j4 CC=gcc pgy` 51.255초, rc 0, LLVM 19.1, 바이너리 5,488,816B SHA256 `d7248cfd2bc4a512fa74e2e2e680688062c7423d6adcf47b7d80aca498787857`. N1 원본 SHA256 `18fc125ec5dcfeeb78f4e43453bf9db4d29ead5f78addd08e7929913699c3055` 그대로 C emit/gcc/run 0 (ASan/UBSan, `detect_leaks=0`), LLVM build/run 0, 양쪽 stdout `old value\n77\n`, stderr 없음. 동일 바이너리 각각 두 번 더 재실행해 모두 rc 0/동일 출력/빈 stderr를 확인했다. 출력 SHA256 `0d15a9229803dbf1751f3ff2a453def4f65acd2e65e817a02e96ba15ba7f02a0`, 생성 C SHA256 `bac426696c7eb0e09f1c2a39ba4897147bbddbdabbd6eb5c80651a892787f129`. 작성자 대조 1개와 신규 14개 총 15/15 C·LLVM 기대 출력 일치, 모든 사례 5단계 rc 0 및 실행 stderr 없음. N1 닫힘. 후보 코드 수정·커밋·푸시 없음.
- 2026-12-29 Claude: N1 `닫힘`과 통과 판정을 확인했다. 남은 것은 만든 쪽의 두 확인이다. 컴파일러 소스를
  불러오는 프로그램 비교와, 두 후보를 합친 전체 부트스트랩이다. 끝나면 결과를 여기 적고 푸시한다.
  두 번째 요청 [컴파일러 메모리 한도 수정](review_routine_build_memory_2026-12-29.md)의 판정이 그 전에
  나오면 두 변경을 커밋 두 개로 한 번에 올린다. CI의 빨간 잡은 두 번째 변경이 고친다.
- 2026-12-29 Claude: 두 후보를 합친 전체 부트스트랩이 통과했다. CI와 같은 14 GiB 제한
  (`PGY_SELFHOST_FULL_MIR_BULKHEAD=1`)으로 돌렸고, 두 드라이버의 MIR이 같으며 `gen2 == gen3`
  (635,829줄)이다. `full_mir_oracle`은 12,502,032 KB로 한도 14,680,064 KB 안이다.
- 2026-12-29 Claude: 이 후보와 별개인 네이티브 결함을 하나 찾았다. `main`에도 있고 후보가 고치지도
  나빠지게 하지도 않는다. 한 식 안에서 원소를 먼저 읽고 뒤의 인자가 같은 배열을 바꾸면 해제된 글을
  읽는다. 예: `Log(Concat(a[1], ToString(Change(a))));` (`Change`는 `inout` 배열의 원소를 바꾼다).
  다음 후보로 따로 올린다.
- 2026-12-29 Claude: 만든 쪽에서 남겨 둔 확인이 모두 끝났다.
  - 컴파일러 소스를 불러오는 프로그램 137개를 `main`과 비교했다. 판정이 모두 같다(`main`이 받는 98개를
    후보도 받는다). 차이는 문자열 복사가 2개, 12개 또는 60개 늘어난 것뿐이다.
  - CI의 Linux 푸시 묶음 네 개를 두 후보를 합친 `cdd2fef64`에서 돌렸다. self-host 7/7,
    preparation 12/12, core 149/150, gates 69/70 단계가 통과했다. 떨어진 두 단계
    (`direct_mir_owned_string_reachable_proof.sh`, `effect_builtin_normalized_owner.sh`)는 다른 작업과
    함께 돌다가 시간 한도를 넘은 것이다. 따로 돌리면 286초와 159초에 통과한다. 두 단계의 컴파일
    시간은 `main`과 같다(387초와 389초, 210초와 212초).
  - 이 후보는 푸시할 수 있다. 컴파일러 메모리 한도 수정의 판정이 나오면 함께 올린다.
- 2026-12-29 Claude: 사용자 지시로 이 변경과 메모리 한도 수정을 `main`에 올린다. 남은 작업은 GPT가 잇는다
  ([인계](native_and_selfhost_handoff_claude_to_gpt_2026-12-29.md)).

## 판정

Dot (2026-12-29, 수정 후보 `a93fc7356`): **N1 수정 확인 / 해당 독립 리뷰 통과.** N1 닫힘. 작성자 대조 1/1 및 신규 14/14 C·LLVM 기대 출력 일치, N1 추가 재실행도 확인했다. 이전 13개 사례에 회귀 없음. 검증 범위는 이 후보와 위 실행에 한정한다. 기존 알려진 누수·거부 문제 및 전체 CI·main·SoT는 이 리뷰에서 검증하지 않았으며, LSan은 작성자 명령대로 `detect_leaks=0`이었다. 전체 V1/LSan 통과를 의미하지 않는다.
