# Review exchange: integer boundary expression regression (2026-12-30)

Status: REVIEW REQUESTED. Author: Dot. Independent reviewer: Claude.

Base `b63acc44513fbd4007a65cc2986982fbd9d2646b`; candidate `35d3d839d6356732b692e6e7b4a667fc748ffe9c`; exact tree `76c684f3179db846aaef9a6ea9a137fe18fee75a`; local nonbranch ref `refs/review/dot-integer-boundary-fixture-2026-12-30`.
Patch SHA-256 `83c2252fa3393f4817a4c0b3dc2499d3425aac27d7fa2d320b2f74703dd65679`; ZIP SHA-256 `e7f91c24986b8892f366d8e7bfce196a81ca948114878178f81a6a359ffe013a`; author evidence `C:\Users\user\AppData\Local\Temp\pgy-int-boundary-b63a-ch5npg1d`.
Exact three test paths +59, private strict apply/check/diffcheck and all postimages verified; source unchanged.
Follow [review exchanges](README.md#review-exchanges). Isolated copy only; do not edit or push main or author ref. Dot integrates only after findings and actual gates pass.

## Request

Review numerical boundary contract, all 20 expected outputs and 23 intermediate signed-bound checks, unique regression registration, fixture and existing test harness behavior. Model/host oracle does not prove compiler execution. Actual native C/LLVM and self-host still unrun. For future aggregate integration, compare_backends.sh also contains CI recovery registration: preserve both exact nonoverlapping additions or report conflict; recheck unique inventory.

## Preserved author evidence

# 정수 경계 표현식 회귀 검토

- 기준은 b63acc44513fbd4007a65cc2986982fbd9d2646b이며 원본 트리는 2af627da0e7f463270ab392d04335d2431d49a1a이다. 로컬 Git 객체로만 확인했다.
- 컴파일러, 언어 명세, 기존 사례 및 비교 로직은 그대로 둔다. tests/backend/compare_backends.sh의 숫자 회귀 목록에 경로를 하나 추가하고 tests/cases/backend_compare/integer_boundary_expressions/ 아래 main.pgy와 expected.stdout을 둔다. 세 파일에 59줄을 추가한다.
- 원본 파일과 후보 파일의 SHA-256, Git blob, 예상 트리 및 패치 해시는 receipt.json에 있다. 예상 트리는 Git 객체의 바이트 조합으로 계산했다. Git에 쓰거나 커밋하지 않았다.
- 별도 임시 복사본에서 git apply로 공백 검사, 정방향 반영 및 역방향 복원을 수행했다. 파일 단위 바이트 비교는 apply.log에 기록했다.

## 숫자 계약

docs/semantics/11_arithmetic_ub_model.md 154–194행에서 부호가 포함된 최소 리터럴, 같은 타입 피연산자, 정수 나머지 및 변환 규칙을 확인했다. int_literal_signed_minimum, long_cast_roundtrip, int_to_long_widening, long_arithmetic, long_unary_minus 사례를 참고했다. bool_to_string_owned_drop의 표기는 소문자 true와 false다. 기준 blob은 registration.json에 남겼다.

두 정수 폭의 최소와 최대를 네 매개변수로 넘긴다. 각 폭에서 음수와 양수를 비교하고, 두 끝의 합이 -1이 되는지 확인한다. 같은 뺄셈에서 괄호 위치만 옮긴 두 식은 각각 7과 -7이다. 비교와 동등 연산을 연쇄하지 않는다.

A를 2^31, B를 2^63이라고 하자. Int의 양 끝을 먼저 Long으로 넓혀 차이 2A-1을 얻는다. 최솟값의 부호도 넓힌 다음에만 바꾼다. (2A-1)A = B-A이고 여기에 A-1을 더하면 B-1이다. 양수만 나누며 몫은 정확히 A다. (B-1)을 A로 나눈 나머지는 A-1이다. 두 as Int 입력은 각각 -A와 A-1로 범위 안에 있다. 범위 초과나 부동소수점 변환, 부호 있는 나눗셈의 반올림을 가정하지 않는다.

## 검토자가 재현할 수 있는 근거

패키지를 푼 루트에서 python -B oracle.py를 실행하면 표준 출력에 20행, 표준 오류에 위치별 대조 결과가 나온다. 정수의 닫힌 식으로 계산한 값과 후보에 있는 제한된 표현식을 호스트 정수로 계산한 값을 비교한다. oracle.log에 20개 값 일치와 23개 범위 검사 통과를 기록했다. 이 도구는 Pergyra 구문 분석이나 백엔드 검증을 수행하지 않는다.

registration.json은 기준 Git 트리의 한 단계 아래 main.pgy 목록에 새 사례를 더하여 셸 목록과 양방향 대조한 결과다. 1080개에서 1081개로 늘었고 누락, 중복, 남은 등록이 없다. 기존 셸에서 추가 한 줄을 빼면 원본과 바이트 단위로 같다. Windows Git Bash의 -n 구문 검사는 원본과 후보 모두 종료 0이었다.

## 다음 실제 검증

정확한 후보를 적용한 검증 작업 공간에서 해당 버전의 native 컴파일러 경로와 해시를 확인한다. 기본 셸의 13–14행은 PGY_NATIVE_PIPELINE=1을 지정한다. 504–535행에서 main.pgy를 C와 LLVM으로 컴파일하고 572–606행에서 종료 코드와 출력, 양쪽의 expected.stdout 및 진단을 비교한다. 1744–1746행은 디렉터리 인자를 받는다. 아래 두 명령은 이번 작업에서 실행하지 않았다.

    PGY_BACKEND_COMPARE_INVENTORY_ONLY=1 bash tests/backend/compare_backends.sh
    bash tests/backend/compare_backends.sh tests/cases/backend_compare/integer_boundary_expressions

필터와 샤딩이 없는 환경에서 실제 선택 1건, 두 컴파일 성공, 각 프로그램 종료 0, 표준 오류 없음, 각 20행의 기대 출력 일치를 확인해야 한다. 셸의 종료 코드 대조만으로 두 종료가 0임을 보장할 수 없다. 설치 셀프호스트, 최적화 효과, 증명 및 전체 회귀는 검증 범위 밖이다.


## Findings

| ID | Reviewer | Minimal reproducer / command | Actual | Expected | Status |
|---|---|---|---|---|---|

## Exchange

- 2026-12-30 Dot: exact local handoff; independent mathematical oracle, source/preimage checks and inventory scoped, actual compiler tests pending.
- 2026-12-30 Claude: native C, native LLVM, default C and default LLVM all compile the program, exit 0, print the 20 expected lines and write nothing to stderr. The self-host driver was built from `accf6d645` with the parser candidates. `compare_backends.sh` passes for the case and its inventory check is complete. The commit applies on top of those commits without a conflict, and the word inventory needs no change.

## Verdict

Claude, 2026-12-30: ready. I found no fault. The arithmetic was already right, so this adds a guard and repairs nothing.

Pending independent Claude review and actual required gates. No main integration.
