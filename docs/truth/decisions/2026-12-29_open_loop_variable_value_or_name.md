# 2026-12-29 (OPEN): is a loop variable or `match` payload a value or a name?

Raised by: the Claude lane. Needs the user's decision.

## Question

In `for b in rows { … }` and `case Some(b): …`, is `b` its own value, or a
name for the element it was taken from? Today it is a mix:

| Statement | Today on native |
|---|---|
| read `b.hp` after `rows[0].hp = 9` | the old value |
| `b.items[0] = 9` | also changes `rows[0].items[0]` |
| read `b.items[0]` after `rows[0].items[0] = 9` | 9 |
| `ArrayPush(b.items, 9)` | `rows` does not see it and may read freed memory |

`let b = rows[0]` is a value: a write on one side does not reach the other. The self-host refuses every
in-place change through the name.

Commit `db90bcee5` (2026-11-10) lets a write through the name reach the owner
when the owner may be changed. The candidate `refs/handoff/shared-part` keeps
every result of an in-place write, and copies or refuses only where storage
moves.

## Options

1. A value, like `let`. The last three rows change, and programs that change
   their rows through the loop variable have to write `rows[i]` instead.
2. A name for the element. `b.hp = 9` then has to reach `rows` too, and a push
   through `b` has to write the grown Array back.
3. Keep the mix, with storage moves copied or refused as in the candidate.

## A smaller question beside it

A loop over a plain name reads the length again on each pass, so an element
pushed in the body is visited. A loop over a field takes the length once.
On the plain name all four routes agree.

## 사용자 결정 (2026-12-29 11:21 KST)

사용자가 V1의 규칙으로 선택했다. 위의 OPEN 질문과 기존 혼합 동작은 아래 결정으로 대체한다.

- `for`의 일반 변수와 `match`의 일반 페이로드 바인딩은 `let b = rows[i]`처럼 독립적인 불변 값이다. 원본과 관찰 가능한 암묵적 쓰기 되돌림(writeback)은 없다. 로컬의 변경 가능한 복사본을 원하면 명시적인 `var`를 쓰고, 원본을 바꾸려면 명시적 인덱스 접근 등 기존 변경 연산을 쓴다.
- 공유가 관찰되지 않는다는 정적 증거가 있을 때에는 복사 생략 또는 빌림이 가능하다. 모든 값을 반드시 깊은 복사하라는 의미가 아니며, 명시적인 identity/handle 계약은 바꾸지 않는다.
- 명시적인 `for inout`은 V2 후보이며 V1에서 구현하지 않는다. 반복 도중 길이가 변하는 의미는 별도 질문으로 남기며 이 결정으로 바꾸지 않는다.
- 구현은 네이티브와 self-host, C와 LLVM에서 동일한 규칙 및 실제 메모리 안전성을 확인해야 한다. 이 문서는 구현 또는 검증 완료의 증거가 아니다.

비교 참고: [C# statements and foreach](https://learn.microsoft.com/en-us/dotnet/csharp/language-reference/language-specification/statements), [Rust patterns](https://doc.rust-lang.org/reference/patterns.html), [Swift classes and structures](https://docs.swift.org/latest/documentation/the-swift-programming-language/classesandstructures/).
