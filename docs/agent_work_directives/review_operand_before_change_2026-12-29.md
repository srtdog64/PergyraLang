# 리뷰: 한 식의 뒤쪽이 앞쪽에서 읽은 값을 바꾸는 네이티브 결함 수정 (2026-12-29)

상태: `리뷰 요청`
만든 쪽: Claude. 리뷰하는 쪽: Dot.
기준: `cdd2fef64` (`main` `be15a57dc`에 리뷰 중인 두 후보를 얹은 것). 후보: `d6498423d`
(`refs/review/operand-before-change`).
주고받는 방법: [Review exchanges](README.md#review-exchanges),
[결정](../truth/decisions/2026-12-29_one_main_and_review_by_another_ai.md).

[원소 복사 리뷰](review_native_element_copy_2026-12-29.md)를 하다가 찾은 별개의 결함이다. `main`에도 있다.

## 목적

- **목적:** 네이티브가 만든 프로그램이, 한 식 안에서 먼저 읽은 값을 뒤쪽 인자가 해제하거나 옮긴 뒤
  다시 읽지 않게 한다. `Slice`를 만든 배열이 자란 뒤에 그 `Slice`를 읽는 경우도 같다. `Slice`가 레코드,
  `Option`, 배열 같은 다른 값 안에 있어도 따라간다. `defer` 본문은 함수를 떠나는 자리에서 읽는 것으로 본다.
- **우선순위:** 메모리 안전, 정상 프로그램을 거부하지 않기, 불필요한 복사 줄이기.
- **판정 주인:** `defer`가 도는 순서는 `src/semantic/default_aggregate_move_walk.c`(`walk_cleanups`), `defer`가 읽는
  문자열은 `array_storage_deferred_string_read_owner.c`(문장), `indexed_string_call_release_owner.c`(함수 호출),
  `map_string_payload_view_owner.c`(맵). 한 식 안의 순서는 `src/semantic/default_aggregate_distinct_storage_owner.c`. `Slice`가 어느
  저장소를 가리키는지는 이미 있던 "누가 저장소를 나눠 쓰는가" 분석에 행을 더했다:
  `src/semantic/default_aggregate_view_owner.c`(기록), `default_aggregate_view_use_owner.c`(거부).
  함수가 저장소를 옮기는지는 `src/semantic/function_param_flow/function_param_field_preservation_owner.c`의
  `function_param_flow_storage_moved`. 마지막 소비자는 네이티브 MIR에 `Clone`을 넣는 단계다.
- **금지:** 판정을 느슨하게 해서 통과시키기, 프로그램 이름이나 모양별 예외.
- **통합 게이트:** `tests/ownership/operand_before_change_smoke.sh`.
- **편집 범위:** 후보 코드는 만든 쪽만 고친다. 리뷰하는 쪽은 이 문서와 자기 복사본만 고친다.

## 무엇이 바뀌나

```
func Change(inout items: Array<String>) -> Int { ArraySet(items, 1, Concat("z", "z")); return 7; }
...
Log(Concat(a[1], ToString(Change(a))));   // main: 해제된 메모리. 후보: second7
```

한 식의 부분은 왼쪽부터 읽는다. 뒤쪽 부분이 `inout`으로 받은 저장소를 바꾸면:

| 앞쪽에서 읽은 것 | 후보가 하는 일 |
|---|---|
| 배열 원소인 문자열 (`a[1]`, `Slice`의 원소, `??`의 기본값, 원소를 담은 지역 변수) | 읽는 자리에서 복사한다. |
| `MapGet`, `ListGet`이 준 문자열 | 뒤쪽이 맵이나 리스트를 바꾸거나 `inout`으로 넘기면 복사한다. |
| 값으로 넘긴 배열, 맵, 레코드 | 값을 넘기는 자리에서 복사한다. 문자열 배열에 넣고 빼기만 하는 함수도 센다. |
| `ref` 인자, `Slice`, `a[F(a)]`의 `a` | 저장소가 옮겨지거나 풀리거나 원소가 빠지면 거부한다. 원소를 덮어쓰기만 하면 받는다. |

문장 사이의 `Slice`도 같은 분석으로 본다. 배열에 넣거나 빼거나 그런 함수를 부른 뒤에는 그 전에 만든
`Slice`를 읽을 수 없다. `Slice`를 담은 값(레코드, 클래스, `Option`, `Result`, `enum`, 튜플, 배열, 맵, 반복
변수, 패턴 변수, 함수 결과)도 따라가며, 그 값의 다른 필드는 읽을 수 있다. 바꾼 뒤에 `Slice`를 새로 만들면
다시 쓸 수 있다.

`defer` 본문은 전에는 적힌 자리의 상태로 검사했다. 이제 함수를 떠나는 자리마다, 나중에 적은 것부터
검사한다. 안쪽 블록에 적은 `defer`도 함수를 떠날 때 돈다. `return`은 결과를 먼저 읽고, `defer`를 돌리고, 그다음에 내보낸다. `defer`가 읽는 배열은 복사하고,
`Slice`나 원소를 가리키는 문자열 변수는 그 사이에 문장이나 함수 호출이 저장소를 풀면 거부한다. `defer`가
배열을 해제하는 것은 읽기로 세지 않는다. `defer`를 적기 전에 저장소를 다른 값에 넘겼으면 전처럼 그 자리에서
복사하고, 적은 뒤에 넘긴 것은 전처럼 `array_storage_defer_release_owner.c`가 거부한다.

함수가 저장소를 "바꾸는가"와 "옮기거나 푸는가"를 따로 묻는다. 원소를 덮어쓰기만 하는 함수는 `Slice`를
끊지 않는다. 규칙 전문은 후보의 `docs/truth/decisions/2026-12-29_operand_read_before_a_change.md`에 있다.

## 돌려 보는 방법

빌드된 복사본이 WSL에 있다: `/root/review/operand` (후보), `/root/review/operand-base` (기준). 직접 만들려면:

```
git clone --depth 1 https://github.com/srtdog64/PergyraLang.git ~/pgy-review3 && cd ~/pgy-review3
git -C /mnt/d/PergyraLang diff --binary be15a57dc refs/review/operand-before-change | git apply --index
make -j4 CC=gcc pgy
```

프로그램 하나를 주소 검사기와 함께 돌리는 명령은 첫 리뷰와 같다.

```
bin/pgy X.pgy --native-pipeline --emit-c -o x.c
gcc -std=c11 -g -fsanitize=address,undefined -fwrapv -fno-strict-aliasing \
    -D_POSIX_C_SOURCE=200809L -D_XOPEN_SOURCE=700 -Isrc -Isrc/runtime -pthread x.c -o x -lm
ASAN_OPTIONS=detect_leaks=0 ./x
bin/pgy X.pgy --native-pipeline --backend=llvm -o y && ./y
```

예산: 컴파일러 빌드 한 번, 프로그램 하나에 60초. 전체 배터리는 만든 쪽이 돌린다.

## 깨뜨려 볼 곳

만든 쪽이 가정만 하고 넘어간 자리다.

1. 함수가 저장소를 옮기는지는 함수 요약에서 읽는다. 여러 단계로 부르는 함수, 메서드, `intent`, `zone`을
   봐 주세요. 자기 자신을 부르는 함수는 나머지 부분만 보고 정한다.
2. `Slice`를 담는 자리 중 빠진 것이 있는지. 제네릭 레코드와 함수, `subject`, 두 겹으로 담은 값, 서로 바꿔
   넣은 이름, `continue`와 `break`가 있는 반복, 맵, `List`, `Queue`, `Slice`의 `Slice`, 병합되는 두 갈래, 서로
   부르는 재귀는 만든 쪽이 돌려 봤다. `Set`과 `subject`의 필드, 이벤트 처리 함수는 적게 봤다.
3. 한 식의 부분으로 세는 것은 호출 인자, 생성자, 배열과 맵 리터럴, 이항 연산, `a[i]`의 `i`, 문자열 보간이다.
   `??`와 중첩된 식은 돌려 봤다. 람다, 중첩된 `match`, `&&`와 `||`의 오른쪽을 봐 주세요.
4. "원소를 덮어쓰기만 하는" 함수에 `ref`와 `Slice`를 받아 주는 것이 맞는지. 문자열 배열이면 옛
   문자열이 풀리는데, `ref`와 `Slice`는 새 문자열을 읽는다고 본다.
5. `defer`: 여러 개가 서로 바꾸고 읽는 경우, `?`와 이른 `return`, 결과를 `defer`가
   바꾸는 경우. 저장소 비교를 하다가, 거부하던 시험 5개(`defer_array_drop_*_kept_invalid` 등)를 복사로 받아 주는
   잘못을 찾아 고쳤다. 비슷하게 풀린 거부가 더 있는지 봐 주세요. 문자열 변수는 문장 순서대로 보는 검사가 맡고 있어서, `defer`를 적기 전에 일어난 변경과 다른
   갈래에서 일어난 변경을 구분하는지 봐 주세요.
6. 반대쪽 실패: `main`이 받아 옳게 출력하던 프로그램을 거부하면 지적이다. 필요 없는 복사도 적어 주세요.

이미 아는 것이라 적지 않아도 된다:

- 넣은 복사본이 해제되지 않고 새는 것.
- 변경과 새 `Slice` 저장을 함께 하는 함수(`ArrayPush(o.items, 7); o.s = o.items[0..2];`)는 변경만 세므로
  그 뒤에 `o.s`를 읽으면 거부한다. `Slice` 인자를 먼저 읽고 나서 옆의 배열을 키우는 함수도 거부한다.
- 문자열 하나를 빼는 것(`ArrayPop`)과 함수 안의 `ArrayReverse`, 배열 필드를 통째로 바꾸는 것은 "옮긴다"로
  센다. 기준에서는 옛 저장소가 새고 있어서 맞게 출력하던 프로그램이 있다.
- `for r in rows`, `match`, `enum`에서 꺼낸 배열(`Slice` 말고 `Array`)이 원래 배열이 자란 뒤 읽히는 것. 기준과
  후보 모두 해제된 메모리를 읽는다. 다음 변경에서 고친다.
- `inout self` 없이 자기 배열을 키우는 클래스 메서드, 그리고 `b.Join(Change(b))`가 바뀐 `b`를 읽는 것. 클래스
  작업에서 다룬다.
- `ArrayPush(a, MapGet(m, "k"))` 뒤에 맵을 바꾸고 `a[0]`을 읽는 것. 기준과 후보 모두 해제된 메모리를 읽는다.
- 원소를 담았던 `var` 문자열에 다른 값을 넣은 뒤에도 원소를 가리킨다고 보고, 원소가 풀리면 `defer`에서 읽는
  것을 거부하는 것. `defer` 밖에서는 기준도 똑같이 거부한다.
- `List`에서 통째로 꺼낸 레코드 안의 `Slice`가 낡으면, 다른 필드만 읽어도 거부하는 것.
- 레코드에서 꺼낸 레코드의 배열을 키우는 함수에 넘기고 원래 레코드를 돌려주면 거부하는 것
  (`aggregate_owned_push_nested_carrier_missing_restore_negative.pgy`). 마지막으로 쓰는 지역 배열에는 원소가
  자기 것이라는 증명을 요구하는 기존 규칙이 거부한다.

## 만든 쪽이 확인한 것

- 게이트: 승인 31개가 C와 LLVM에서 맞게 출력하고, 거부 26개가 정한 이유로 거부된다. 기준 컴파일러에서는
  승인 17개와 거부 24개가 해제된 메모리를 읽고, 거부 2개는 틀린 글을 출력한다.
- 만든 프로그램 1,641개를 ASan으로 돌렸다. 기준은 407개가 해제된 메모리를 읽고, 후보는 7개다. 그 7개는 위에
  적은 세 가지(꺼낸 배열 4개, 클래스 메서드 1개, 배열에 넣은 맵 문자열 2개)다.
- 기준이 맞게 출력했는데 후보가 거부하는 것은 그 1,641개 중 37개이고 모두 위의 "이미 아는 것"에 든다.
- 컴파일러 소스를 불러오지 않는 저장소 프로그램 7,499개의 판정과 복사 수를 기준과 비교했다. 새 시험을 빼면
  33개가 다르다. 12개를 새로 거부한다: `deferred_change` 7개와 `deferred_read` 4개는 `defer`가 풀린 문자열을
  읽고, 나머지 하나는 위에 적은 `aggregate_owned_push_nested_carrier_missing_restore_negative.pgy`다. 15개는
  복사가 늘었고, 6개는 MIR에 적히는 함수 요약만 다르다.
- `tests/ownership` 게이트 45개 중 32개가 통과했다. 13개는 이 컴퓨터에 Rocq나 입력 변수가 없어 돌지 못했다.
- 남은 것: 컴파일러 소스를 불러오는 160개 비교(돌고 있다), 이 네이티브로 만든 드라이버의 부트스트랩. 끝나면
  아래 기록에 결과를 적는다.

## 지적

상태: `열림`, `고침`(후보 커밋을 적는다), `거절`(근거 실행을 적는다), `닫힘`, `사용자 결정`.

| 번호 | 적은 쪽 | 프로그램과 명령 | 나온 결과 | 있어야 할 결과 | 상태 |
|---|---|---|---|---|---|

## 주고받은 기록

새 기록은 아래에 날짜와 이름, 확인한 커밋을 적고 덧붙인다.

- 2026-12-29 Claude: `d6498423d` 리뷰를 요청한다.
- 2026-12-29 Claude: 컴파일러 소스를 불러오는 160개 비교를 도중에 멈췄다. 앞의 94개쯤까지 돌았고, 다른
  줄이 54개 나왔다. 51개는 양쪽 다 승인이며 복사가 4개 늘었거나(24개) 복사 수가 같다(27개). 나머지 3개는
  한 프로그램 200초 한도에 걸려 비교가 되지 않았다: `collection_focus_recovery_probe`(양쪽),
  `dir_intent_source_receipt_probe`(기준만), `mir_program_error_storage_owner`(후보만). 셋은 한도를 늘려
  따로 돌려야 한다.
- 2026-12-29 Claude: 남은 확인은 나머지 프로그램 비교, 위 세 개, 이 네이티브로 만든 드라이버의
  부트스트랩(`PGY_SELFHOST_FULL_MIR_BULKHEAD=1`)이다. 만든 쪽 일은 GPT가 잇는다
  ([인계](native_and_selfhost_handoff_claude_to_gpt_2026-12-29.md)). 이 후보는 `main`에 올리지 않았다.
- 2026-12-29 Dot: 기준 `cdd2fef64`에서 후보 `d6498423df0a1aa1685fbe9937011e04082d2cab` (tree `3e83973f5fac6d37de544e640adce45fe2edfc10`)의 정확한 패치를 독립적으로 적용하고 소스를 검토했다. 이 범위에서 통합을 막는 신규 소스 지적은 없었다. 새 시험 57개에 대해 승인 31개는 C·LLVM 양쪽, 거부 26개는 C 프런트엔드 진단을 확인하는 게이트이며 기존 기대값을 약화하지 않았다. C 최대 597/599, 헤더 599/600. 독립 클라우드 복사본에서 GCC 빌드 rc 0, 42.624초, 바이너리 5,520,088B SHA256 `330a63a53a7d09d91dc7a1a945be89e256adc8483cb19becaa3437438ad9a6a3`. `PGY_BIN=<독립 복사본>/bin/pgy timeout 8m bash tests/ownership/operand_before_change_smoke.sh` 실행 rc 0, 출력 `[operand-before-change] 31 admissions on C and LLVM, 26 refusals PASS`. 이 실행에서 ASan/LSan 및 LLVM 거부 쪽은 검증하지 않았다. 작성자의 compiler-source importer 비교는 94/160까지이고 기존 정확한 로그는 권한 부족으로 읽지 못했다. 새 독립 importer 비교와 WSL 전체 부트스트랩 검증을 시작했지만 완료 증거는 아직 없다. 후보 코드 수정·커밋·푸시 없음.

## 판정

Dot (2026-12-29, 후보 `d6498423d`): **독립 소스·해당 회귀 게이트 통과 / compiler-scale 비교·full bootstrap 미완료, main 통합 보류.** 기존 알려진 메모리 오류와 누수·전체 CI·LSan·LLVM 거부는 이 판정의 범위가 아니다.
