# 2026-12-29 (OPEN): a class method without `inout self` that changes a field

Raised by: the Claude lane. Needs the user's decision.

## Question

What should this mean?

```
class Bag {
    var hp: Int;
    var items: Array<Int>;
    func Hit() -> Void { self.hp = self.hp - 1; }
}
```

Native accepts it today, and the result depends on the field:

| Statement in the method | What the caller sees |
|---|---|
| `self.hp = 9` | nothing; the write is lost without a warning |
| `self.items[0] = 9` | the change |
| `ArrayPush(self.items, 9)` | may read freed memory |

## Options

1. Refuse the write and ask for `inout self`. Recommended by the Claude lane.
   A count over the repository's class programs outside the compiler found 15
   such writes in 15 files. 13 of the files would need the new spelling.
2. Treat `self` as a private copy. Every write is lost, and the array cases
   need a copy when the method starts.
3. Let every method write to the caller's value. Then `let b` could change
   through a method call.

## Until then

Behaviour stays as it is. A free function
`func Bag_Add(inout self: Bag, v: Int) -> Void` writes to the caller's value
on native and self-host, C and LLVM.

## 사용자 결정 (2026-12-29 11:21 KST)

사용자가 V1의 규칙으로 선택했다. 위의 OPEN 질문과 임시 동작은 아래 결정으로 대체한다.

- `self`를 통한 모든 변경(중첩 필드·컨테이너 변경, 변경하는 함수를 부르는 경우 포함)은 명시적 `inout self`가 필요하다. 호출자는 변경 가능하고 주소를 가질 수 있는 값이어야 한다.
- 읽기 전용의 평범한 `self`는 추가 표기 없이 유지한다. 컴파일러가 공개 메서드의 변경 계약을 추론하여 암묵적으로 허용하지 않는다.
- 구현은 네이티브와 self-host, C와 LLVM에서 동일한 규칙과 실제 메모리 안전성을 확인해야 한다. 이 문서는 구현 또는 검증 완료의 증거가 아니다.

비교 참고: [Swift methods](https://docs.swift.org/latest/documentation/the-swift-programming-language/methods/), [Rust method syntax](https://doc.rust-lang.org/book/ch05-03-method-syntax.html), [Hylo functions and methods](https://docs.hylo-lang.org/language-tour/functions-and-methods).
