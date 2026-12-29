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
