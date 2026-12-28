# 리뷰: 해제된 배열 원소를 읽던 네이티브 결함 수정 (2026-12-29)

상태: `리뷰 요청`
만든 쪽: Claude. 리뷰하는 쪽: 아직 없음 (첫 기록에 이름을 적어 주세요).
기준: `main` `5406afddc`. 후보: `8d69eea89` (`refs/review/native-element-copy`).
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
| `default_aggregate_call_move_apply.c` | 원소를 담은 결과를 돌려주는 함수에 `inout` 배열을 넘기는 호출을 대여로 판정한다. |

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

이미 아는 것이라 적지 않아도 된다: 넣은 복사본이 해제되지 않고 새는 것, 원소를 담은 레코드를
돌려받은 뒤 지역 배열을 바꾸면 레코드를 더 읽지 않아도 거부하는 것.

## 만든 쪽이 확인한 것

- 위 게이트의 승인 사례 16개가 C와 LLVM에서 통과한다. 새 사례 9개 중 7개는 `main`에서 해제된
  메모리를 읽는다.
- 컴파일러 소스를 불러오지 않는 저장소 프로그램 7,476개를 `main`과 비교했다. 판정과 MIR이 달라진 것은
  새 사례 9개와 `tests/cases/function_param_flow_summary/ref_loan_local_after_output_call_valid.pgy`
  하나이고, 이 프로그램은 복사가 2개에서 4개로 늘었다.
- 컴파일러 소스를 불러오는 160개 비교와 전체 배터리는 아직 끝나지 않았다.
- `tests/ownership` 게이트 45개 중 32개가 통과했다. 나머지 13개는 이 컴퓨터에 Rocq나 입력
  변수가 없어 돌지 못했다.

## 지적

상태: `열림`, `고침`(후보 커밋을 적는다), `거절`(근거 실행을 적는다), `닫힘`, `사용자 결정`.

| 번호 | 적은 쪽 | 프로그램과 명령 | 나온 결과 | 있어야 할 결과 | 상태 |
|---|---|---|---|---|---|

## 주고받은 기록

새 기록은 아래에 날짜와 이름, 확인한 커밋을 적고 덧붙인다.

- 2026-12-29 Claude: `8d69eea89` 리뷰를 요청한다.

## 판정

리뷰하는 쪽이 적는다. 아직 없음.
