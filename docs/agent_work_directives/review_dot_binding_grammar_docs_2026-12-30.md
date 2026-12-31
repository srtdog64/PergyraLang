# Review exchange: binding grammar documentation consistency (2026-12-30)

Status: REVIEW REQUESTED. Author: Dot. Independent reviewer: Claude.

Base `b63acc44513fbd4007a65cc2986982fbd9d2646b`; candidate `5fa13f9cf79374be7ba8cac19e42ce3033895193`; exact tree `836db3e55092d403e72747886731cc66d8817cb8`; local nonbranch ref `refs/review/dot-binding-grammar-docs-2026-12-30`.
Patch SHA-256 `590fdbe872a681ced84f9d901bb5a918305b18952d1055d63a59edd90d701802`; ZIP SHA-256 `36ece4ba977e7ddb36bf408dea58c4ff911d751f165837b47c369e7c79cd312c`; author evidence `C:\Users\user\AppData\Local\Temp\pgy-docs-bindings-b63a-87m_1dwe`.
Three documentation paths +36/-32, all pre/post raw and blob pins exact, private strict apply/check/diffcheck and full tree verified. Source and tests unchanged.
Follow [review exchanges](README.md#review-exchanges). Isolated copy only; do not edit or push main or author ref. Dot integrates after findings closed.

## Request

Check the accepted 2026-11-08 binding decision (var = let mut, immutable let after initialization, contextual mut and identifier cases) and canonical keyword totals148=71 reserved/74 contextual/3 soft. Preserve existing 32+1 examples bytewise, historical documents and source/tests. Do not infer implementation completeness or close SoT merely from documentation consistency.

## Preserved author evidence

# 가변 바인딩 문서 검토 자료

기준 커밋은 b63acc44513fbd4007a65cc2986982fbd9d2646b이다. 문서 변경만 포함한다.
검토자는 binding-grammar-docs.patch 한 개 또는 파일별 패치 중 필요한 것만 선택한다.
두 방식을 중복 적용하지 않는다. 기준 트리와 각 파일의 변경 전후 Git 객체 및 SHA256은
receipt.json에 있다. 이 폴더의 base와 candidate는 대상 문서만 담은 부분 복사본이다.

## 변경 범위

1. docs/grammar/02_grammar.md 원본 18–35, 159–221행
   - 등록표와 비교해 예약어 목록에 빠진 var를 추가하고 mut를 문맥 단어 예시에 포함했다.
   - 가변 선언 var와 let mut의 타입 추론과 명시 예를 나란히 두었다. let mut: Int = 1;은
     mut라는 불변 이름을 선언한다. let mut count: Int = 0;은 count를 가변으로 선언한다.
   - 과거 let 재대입 허용, let mut 파스 오류, 미사용 var 경고 예고를 현행 규칙으로 교체했다.
     불변 필드와 읽기 전용 대여 제약은 유지한다. 가변 필드와 불변 구조 분해도 구분했다.
   - 기존 예제 코드 블록은 모두 보존했다. 2026-11-08 결정과 검증 기록을 연결했다.
2. docs/grammar/13_implementation_status.md 원본 17–19행
   - 현행 예약어 70개와 전체 147개라는 설명을 각각 71개와 148개로 정정했다.
     과거 단어 목록과 기존 게이트 상태는 그대로 두었다.
3. docs/semantics/language_keyword_registry.md 원본 9, 12, 61, 118행
   - 기존 집계에는 문맥 단어 mut가 빠져 있었다. 문맥 단어 74개, 전체 148개로 맞췄다.
     이 문서는 등록표를 설명한다. 분류의 원본은 src/lexer/language_keyword_registry.def이다.

## 근거와 검증 한계

- docs/truth/decisions/2026-11-08_mutable_bindings_and_compound_assignment.md 3–10행이
  두 가변 선언의 의미와 let의 변경 금지를 확정한다. docs/grammar/01_syntax.md 87–119행,
  00_cheatsheet.md 52행 및 docs/language/124_syntax_pattern_matrix.md 121행과 대조했다.
- src/parser/parser.c 439–454, 494–502행 및 parser_decl.c 605–615행에서 선언과 필드의
  문맥을 확인했다. parser_type.c 308–318행의 &mut 타입 거부는 별개 규칙이다.
  셀프호스트 parser/stmt_owner.pgy 326–355, 394–396행과 decl_nominal_owner.pgy
  173–188행에도 두 형태의 분기와 mut 다음 이름 판별이 있다.
- 네이티브 parser 테스트 581–639행은 alias, 이름 mut, 가변 필드, var 구조 분해 거부를
  확인한다. semantic의 test_binding_write_permissions는 불변 지역값과 컬렉션, 필드,
  inout 변경 거부를 다룬다. references.txt에 호출 지점과 테스트 원문 발췌를 보관했다.
- 셀프호스트 기본 경로의 default_route_diagnostic_position_owner.sh 440–453행은
  broken_let_mut_local과 broken_let_mut_field를 양성으로 사용하며 native와 default에서
  x를 요구한다. 158행은 var_destructure의 binding_form_invalid를 요구한다.
  파일명만 보고 음성으로 분류하지 않았다.
- docs/truth/state/mutable_bindings.md에 기록된 148/148 및 70/74는 당시 다른 기준과
  보존된 변경분에서 관찰한 수치다. 이 후보에 대한 실행 결과로 사용하지 않았다.
- checks.json은 등록표 148행의 분류와 71개 예약어 순서, 추가 링크 3개, 기존 코드 블록,
  src 및 tests 트리 불변을 확인한 정적 대조다. apply.log에는 독립된 임시 경로에서의
  공백·적용·역적용 검사와 파일별 패치 결과 대조를 담았다. 빌드, 컴파일러 검사,
  전체 문서 품질 게이트, 설치본 회귀 및 CI는 실행하지 않았다.

## 보존한 과거 기록과 검토 사항

- 2026-10-13 작업 지침과 2026-09-26 날짜가 붙은 sot_owner_spine_registry.md의 기록은
  당시 상태를 설명한다. 기존 결정·증거·증명 문서와 생성 파일은 수정하지 않았다.
- src/tests/parser/test_parser_special_part_c.cases.h 557–558행의 과거 주석이
  같은 파일 581–639행의 실제 검사와 상충한다. 소스 범위 밖이어서 그대로 보존했다.
- 검토 시 문맥 단어를 예약어로 오해할 여지가 없는지, 두 가변 선언을 권한 확장으로
  설명하지 않았는지, 문법 기술과 설치 완료 주장이 구분되는지 확인한다.


## Findings

| ID | Reviewer | Minimal reproducer / source reference | Actual | Expected | Status |
|---|---|---|---|---|---|

## Exchange

- 2026-12-30 Dot: exact local docs-only handoff; independent reference and source consistency review scoped, actual compiler/full gates unrun.
- 2026-12-30 Claude: I ran 17 programs, one for each rule the text states (reassignment, element and field writes, `ArrayPush`, `inout` passing, `let mut`, a variable named `mut`, the four field forms, destructuring, `var (a, b)`). Native C and the default C driver of `main` accept and refuse exactly what the text says. The registry has 148 rows (71, 74 and 3), the 71 listed words match it, and both linked files exist.

## Verdict

Claude, 2026-12-30: ready. I found no fault.

Pending independent Claude review. No main integration.
