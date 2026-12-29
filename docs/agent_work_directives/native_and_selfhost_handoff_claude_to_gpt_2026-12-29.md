# 인계: 네이티브 저장소 공유 결함과 self-host 저장소 흐름 (Claude → GPT, 2026-12-29)

상태: 인계. 사용자가 2026-12-29에 남은 구현을 GPT에게 맡겼다
([결정](../truth/decisions/2026-12-29_gpt_continues_the_remaining_work.md)).
기준: 이 문서가 들어간 `main`. 코드는 `cdd2fef64`와 같다.
이 문서의 후보는 구현 후보이고, 아직 어느 것도 승인된 상태가 아니다.

## 목표 카드

- 목표: 해제된 메모리를 읽거나 틀린 값을 출력하는 프로그램을 없앤다. `main`이 맞게 돌리던 프로그램의
  출력과 승인은 바꾸지 않는다.
- 우선순위: 사용자가 만드는 게임이 막히는 자리부터.
- 판정: 출력과 승인은 네이티브와 비교하고, 메모리는 ASan/LSan으로 따로 본다. 누수와 이중 해제는 네이티브가
  어떻든 0이 목표다.
- 금지: `direct_mir` 모양별 경로 추가, 시간·메모리·줄 수 한도 올리기, 거부 사례를 이유 없이 승인으로 바꾸기.
- 착지: [리뷰 주고받기](README.md#review-exchanges)를 거쳐 `main` 하나에 올린다.

## 받을 것

ref는 `D:\PergyraLang`의 로컬 ref이고 원격에는 없다. 지우면 WSL 트리에만 남는다.

| 일 | ref | 기준 | WSL 트리 | 상태 |
|---|---|---|---|---|
| 1. 반복 변수 이름 | 없음 | `main` | `/root/lc` (`cdd2fef64`, 빌드됨) | 원인만 찾음, 코드 없음 |
| 2. 한 식의 뒤쪽이 앞쪽 값을 바꾸는 결함 | `refs/review/operand-before-change` `d6498423d` | `cdd2fef64` | `/root/review/operand` | [리뷰 요청 중](review_operand_before_change_2026-12-29.md) |
| 3. 꺼낸 부분이 저장소를 나눠 쓰는 결함 | `refs/handoff/shared-part` `84a3f2f77` | `d6498423d` | `/root/co8` | 동작함, 게이트와 결정문 없음 |
| 4. self-host 저장소 흐름, 누수, 람다, 원소 복사 | `refs/handoff/storage-flow` `768b1dc69` | `5406afddc` | `/root/e1` | 진행 중인 묶음 |
| 5. 클래스 쓰기 (`inout self`) | `refs/handoff/class-writes` `8d06a1220` | `a93fc7356` | `/root/cw` | 네이티브만 됨 |

프로그램 생성기와 실행 스크립트는 WSL `/root/handoff-1229/`에 모았다. 아래에서 `d73/nl.py`처럼 적은 경로는
그 폴더 기준이다. 스크립트 안의 경로는 원래 Windows 임시 폴더를 가리키므로 읽고 고쳐 쓴다.

## 1. 반복 변수 이름 (먼저 할 것)

이름이 같은 반복문 두 개가 있고 앞 반복문의 몸체에 `if`, 안쪽 반복문, `while`, `match`, `continue`가 있으면
네이티브가 다른 반복문의 변수를 읽는다. `main`에 전부터 있던 결함이다.

```pgy
func Main() -> Void {
    for x in 0..3 { if x > 0 { Log(x); } }
    for x in 5..7 { Log(x); }
}
```

`1 2 5 6`이 나와야 하는데 네이티브 C는 첫 두 줄에 쓰레기 값을 출력한다. `d73/nl.py`가 만드는 320개로 잰
결과는 이렇다.

| 백엔드 | 틀린 출력 | 컴파일 실패 | 모양 |
|---|---:|---:|---|
| 네이티브 C | 120 | 80 | 범위 반복은 틀린 값, 배열 반복은 `_pgy_for_x_N undeclared` |
| 네이티브 LLVM | 80 | 0 | 범위 반복만 |
| self-host C, LLVM | 0 | 0 | |

원인: C는 `src/codegen/c/transpiler_mir_cfg_control_emit.c`의 `transpiler_mir_emit_for_in_body_binding`이
몸체의 첫 블록과 돌아가는 블록에서만 변수 이름을 정한다. 나머지 블록은 마지막에 출력한 반복문의 이름을 쓴다.
LLVM의 범위 반복(`src/codegen/llvm/llvm_mir_loop_control.c`의 `llvm_mir_emit_for_loop_body_binding`)도 같다.
LLVM의 `for in`은 `llvm_mir_for_in_body_region_contains`로 몸체 전체를 보므로 이 결함이 없다.

제안: "이 블록이 어느 반복문들의 몸체 안인가"를 MIR 쪽 한 곳에서 답하고(바깥 반복문부터), 두 백엔드가 블록을
시작할 때마다 감싼 반복문의 변수를 모두 그 이름으로 정한다. 원소를 읽어 오는 것은 몸체의 첫 블록에서만 한다.
네이티브 LLVM이 몸체의 블록마다 원소를 다시 읽는 결함(3번 후보에 수정이 있다)도 같은 자리다.
확인할 것: 이름이 같은 겹친 반복문, `match` 안의 반복문, 큰 함수에서 블록 수의 제곱으로 느려지지 않는지.

## 2. 한 식의 뒤쪽이 앞쪽 값을 바꾸는 결함

후보는 끝났고 리뷰를 기다린다. 남은 확인은 리뷰 문서의 마지막 기록에 적었다.

## 3. 꺼낸 부분이 저장소를 나눠 쓰는 결함

`o ?? d`, `UnwrapOption`, `match`의 값, `for`의 변수, `let`으로 받은 필드는 원래 값과 저장소를 나눠 쓴다. 한쪽이
저장소를 옮기면 다른 쪽이 해제된 메모리를 읽는다. 후보는 저장소가 옮겨질 때만 복사하거나 거부하고, 제자리
쓰기는 `main`의 결과를 그대로 둔다.

- 결과: 모든 생성 프로그램 묶음에서 메모리 오류가 3개 남는다(`w_method_grow`, `m_push_rem`, `m_push_set`.
  2번 리뷰 문서의 "이미 아는 것"과 같다). `lb.py`는 오류 0개이고 `main`은 7개다. 함수 요약 시험
  (`tests/ir/function_param_flow_summary_smoke.sh`)이 통과했고, `tests/ownership`에서 떨어진 것은 Rocq나 입력
  변수가 필요한 게이트뿐이다.
- 핵심 파일: `src/semantic/default_aggregate_{copy,change,exit,view,view_use}_owner.c`,
  `src/semantic/storage_name_write_owner.c`, `src/parser/ast_identity_api.c`(반복 변수의 복사를 넣는 자리).
- 아직 안 돌린 것: 이 판의 `lf la fm rf rr cl cl2` 묶음, 백엔드 비교 시험, 저장소 프로그램 7,499개 비교(`coc6.sh`),
  큰 프로그램 160개, 드라이버 부트스트랩, 줄 수 한도.
- 써야 할 것: 게이트와 시험 프로그램(`d74/fixt.py`가 약 26개를 만든다. 그중
  `loop_element_written_through_array_invalid`와 `loop_over_array_grown_by_routine_invalid`는 이제 승인되므로
  출력 시험으로 바꾼다), 결정문, 단어 목록 재생성, 리뷰 문서.
- `// want` 줄이 틀린 생성기: `fm`의 `for_rows_pushed_{a,b}`, `la`의 `nested_same`과 `text_set`.

## 4. self-host 저장소 흐름, 누수, 람다

한 트리에 여러 기능이 섞여 있다. 올릴 때는 나눈다: 누수, 저장소 흐름 규칙, 람다, 원소 복사, 필드 타입,
`Option<Long>` 게이트, 퍼저의 누수 세기.

- 드라이버 `/root/e1-m`은 이 소스로 만들었다. 이 소스를 컴파일할 수 있는 만든 쪽 드라이버는 `/root/e1-g`다.
  드라이버를 만드는 스크립트는 `d28/bbin.sh TREE DRIVER OUT`이고 8분쯤, 5.3 GB를 쓴다.
- `/root/e1-m`에 남은 메모리 오류: `mp.py`의 여섯 개(`l_loop l_op_rem l_op_set m_coal m_rec_rem m_rec_set`,
  `MapGet`/`ListGet`으로 읽은 글이 뒤의 변경으로 풀린다)와 `fr.py`의 `x_bag_unread_ipush`(이중 해제). 모두
  `main`에도 있다.
- 아직 안 돌린 것: 새 `stale_storage_access` 시험 프로그램, `relv.sh` 전체, 새 드라이버로 자기 소스를 C와
  LLVM으로 컴파일하기, 네이티브로 드라이버 전체 소스 컴파일하기, `fuzz_backend_parity_leaks.tsv` 생성,
  람다의 파서 AST 시험.
- `inout` 배열이 16개 넘는 함수의 거짓 거부를 고쳤지만 시험 프로그램이 없다. 하나 넣는다.

## 5. 클래스 쓰기

네이티브에서 `func Add(inout self, v: Int)`가 C와 LLVM 모두 된다. 클래스 값을 구조체처럼 다루는 규칙은
마지막 커밋에 따로 있고, 별도 변경으로 올린다. self-host는 파서 시그니처에서 막힌다
(`parser-owned signature is missing parameter_kind`). 닿는 자리는
[감사 문서](../audits/2026-09-06_class_receiver_surface_review.md)에 있다. 게임에서 지금 쓸 수 있는 방법은
`func Bag_Add(inout self: Bag, v: Int)` 같은 일반 함수이고 네 경로에서 모두 된다.

## 사용자의 답이 필요한 것

GPT가 정하지 않는다.

- [`inout self` 없는 메서드가 필드를 바꾸면](../truth/decisions/2026-12-29_open_class_method_changes_a_field.md)
- [반복 변수와 `match`의 값은 값인가 이름인가](../truth/decisions/2026-12-29_open_loop_variable_value_or_name.md)

## 그 밖에 찾은 결함

네이티브:

- `g[1][0] = 9`와 `Array<List<Int>>`의 반복 변수에 쓰는 `ListPush`/`ListGet`은 LLVM이 컴파일하지 못한다.
- 배열이나 `Slice`를 담은 튜플은 C가 컴파일되지 않는다. `defer` 안의 `defer`도 안 된다.
- `ArrayPush(a, MapGet(m, "k"))` 뒤에 맵을 바꾸고 `a[0]`을 읽으면 해제된 메모리를 읽는다.
- 넣은 `Clone`이 `Array<레코드>`와 `List`는 깊게 복사하지 못해, 그런 값은 복사 대신 거부된다.

self-host:

- `rows[0].items[0] = 9`의 기본 C가 컴파일되지 않는다.
- 반복 변수나 `match` 이름으로 제자리 쓰기를 하면 거부한다(`unproved_exclusive_member_mutation`).
- `ref names`가 있을 때 `o ?? names[0]`을 거부한다.

## 이 컴퓨터에서 조심할 것

- WSL은 31 GB를 다른 세션과 나눠 쓴다. 10 GB쯤 쓰는 작업은 두 개까지다(`/root/heavy.sh`). 직접 만든 드라이버는
  `prlimit --as=6000000000`으로 돌린다. ASan 바이너리에는 이 한도를 걸지 않는다.
- 드라이버 전체 부트스트랩은 `PGY_SELFHOST_FULL_MIR_BULKHEAD=1`로 돌린다. 이것 없이 돌려서 CI의 메모리 초과를
  놓쳤다.
- 게이트 스크립트는 `bin/pgy.exe`가 있으면 `bin/pgy`보다 먼저 쓴다. 오래된 것이 있는지 먼저 본다.
- 푸시 전에 Linux 푸시 묶음 네 개(`d28/psh.sh SHA`)와 전체 부트스트랩을 돌린다.
- macOS CI는 2026-12-31까지 그린 판정에서 뺀다. 잡은 지우지 않는다.
