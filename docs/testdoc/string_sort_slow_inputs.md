# Testdoc: string_sort_slow_inputs

## 목적

`examples/string_sort_slow_inputs/`는 tczajka/slow-sort가 보인 문자열 정렬
적대적 입력(긴 공통 접두사, 한 글자 문자열 bulk 옆의 동일한 긴 문자열 두 개)을
Pergyra의 `ArraySort(Array<String>)`가 처리하는 최소 시나리오다.

## 파일 구성

- `examples/string_sort_slow_inputs/main.pgy` — 세 가지 모양을 만들고
  `ArraySort` 후의 결과를 출력
- `examples/string_sort_slow_inputs/expected_stdout.txt` — exact stdout golden

## 무엇을 검증하는가

- 2000개의 문자열이 64바이트 공통 접두사를 공유하는 경우
- `"b"` 200개와 304바이트 `'a'` 문자열 2개가 섞인 slow-sort 모양
- 빈 문자열·접두사·중복 경계

## 왜 이렇게 생겼는가

Pergyra runtime의 `pgy_array_sort_String`은 이전에 C library `qsort`와
`strcmp` comparator를 썼다. slow-sort는 비교 기반 정렬이 적대적 입력에서
quadratic이 될 수 있음을 보여주며, Pergyra 런타임도 C library 정렬 구현에
의존했다. 이 예제는 그 모양의 입력에서 `ArraySort` 결과가 정렬 순서
(unsigned byte, 짧은 접두사 우선)를 유지하는지 본다.

## 이 시나리오에서 고친 것

- `src/runtime/pgy_runtime_string_sort_core.h`의 3-way radix quicksort와
  공통 접두사 스킵으로 `pgy_array_sort_String`의 두 정의(native C inline,
  LLVM export)를 교체했다.
- self-host default C emitter도 같은 알고리즘(`pgy_as_sort_range`)을
  내보낸다.

## 남은 것

- 이 시나리오는 정렬 결과만 본다. 큰 slow-sort 모양의 시간 예산은
  `tests/runtime/string_sort_runtime_smoke.sh`가 본다.
- `ArraySort`의 `Array<String>`은 general-route LLVM 로우가 아직 없다.
