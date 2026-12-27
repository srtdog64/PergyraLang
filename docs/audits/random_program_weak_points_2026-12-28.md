# 무작위 프로그램으로 찾은 약점

2026-12-28 KST · `acf012fd0`를 조사한 기록 · 1번의 결함 두 개는 고쳤고 나머지는 열려 있음

소유 값(문자열, 배열, 레코드, `Option`, `Result`, `enum`, `HashMap`, `List`)을 섞어
쓰는 프로그램을 자동으로 만들어 네이티브 C, 기본 C, 기본 LLVM으로 컴파일하고
실행했다. 출력은 세 경로를 서로 비교했고, 메모리는 네이티브 결과와 상관없이
ASan·LSan으로 따로 판정했다. 네이티브가 새면 네이티브도 약점으로 센다.

- 세 경로의 출력이 다른 프로그램과, 실행 중 이중 해제나 해제 후 접근이 난
  프로그램은 없었다.
- 가장 큰 약점은 누수다. 통과한 무작위 프로그램의 92~96%가 샌다.
- 네이티브 컴파일러 자신에게서 메모리 결함 두 개를 찾아 고쳤다. 하나는 컴파일러를
  죽였다. 저장소의 `.pgy` 2,745개로는 드러나지 않던 결함이다.
- 네이티브가 받는 프로그램을 self-host가 거부하는 일은 `Array<String>`의 원소와
  레코드 배열의 원소, `subject`의 배열 필드에 몰려 있다.

## 조건

- 소스: `acf012fd0` (`1680b0b98` 위에 커밋 다섯 개)
- 네이티브: `bin/pgy` SHA-256 `1900b7ea680702ce…`
- self-host 드라이버: SHA-256 `08021dc635fbbad2…`
- 판정: 생성된 C는 `gcc -fsanitize=address`, LLVM IR은 `clang -fsanitize=address`.
  네이티브 컴파일러의 메모리는 `make SANITIZE=1 PGY_SANITIZERS=address`로 따로
  빌드해 검사했다.

| 묶음 | 프로그램 | 내용 |
|---|---:|---|
| 무작위 | 600 | 시드 3, 4. 기능 이름표가 붙는다 |
| 무작위(초기) | 302 | 시드 1, 2. 규칙 위반 문장을 섞어 만들던 생성기라 비율 계산에서 뺐다 |
| 값과 쓰임새 격자 | 238 | 값 12종 × 쓰임새 20종. 리터럴이 없는 `HashMap`, `List` 두 칸은 비어 있다 |
| 도메인 격자 | 60 | 필드 4종 × `class`, `subject`, `zone`, `world`, `intent` 모양 15종 |

무작위 600개의 결과다.

| 경로 | 거부 | 통과 | 샘 | 깨끗함 | 통과 중 샘 |
|---|---:|---:|---:|---:|---:|
| 네이티브 C | 162 | 438 | 421 | 17 | 96% |
| 기본 C | 139 | 461 | 432 | 29 | 94% |
| 기본 LLVM | 148 | 452 | 414 | 38 | 92% |

네이티브가 받은 438개 중 기본 C는 39개, 기본 LLVM은 47개를 거부한다. 반대로
네이티브가 거부한 162개 중 기본 C는 62개, 기본 LLVM은 61개를 받는다. 이 프로그램들도
ASan에서 메모리 오류는 없었다.

## 1. 네이티브 컴파일러의 메모리 결함

다른 판정이 모두 네이티브를 기준으로 삼으므로 가장 먼저 고쳤다. 아래 설명은 고치기 전
코드의 것이다.

- 1-1은 `31cfffb9a`가 색인을 하나씩 따로 할당하게 바꿔 고쳤다.
- 1-2는 `7cb4c9d7f`가 필드 이름을 복사하게 바꿔 고쳤다.
- 두 프로그램은 `tests/cases/compiler_memory/`에 있고 `sanitizer_compile_smoke.sh`가
  메모리 검사를 켠 컴파일러로 실행한다.
- 색인 배열이 하나 늘 때마다 옮겨지게 만든 검사용 컴파일러로 프로그램 4,148개와 컴파일러
  소스 151개를 처리했을 때 메모리 오류가 없었다.

**1-1. 해제된 색인 읽기 (컴파일러가 죽음).**
`function_param_flow_program_point_index_build`는 늘어나는 배열의 원소 주소를
돌려준다. `function_param_flow_lent_argument_admitted`는 그 주소를 들고
`function_param_flow_loan_owner_unchanged`를 부른다(`type_checker_ownership_loan_admission.c:368`).
그 안에서 새 루틴의 색인이 만들어지면 배열이 `realloc`으로 옮겨지고, `:378`이 옛
주소를 읽는다. 배열은 8칸에서 시작하고, 아래 프로그램의 함수는 아홉 개다.
무작위 프로그램 두 개(시드 2의 `p0091`, 시드 4의 `p0296`)에서 났다. `p0091`은 배포용
빌드도 `Segmentation fault`로 죽인다. 아래처럼 줄이면 배포용 빌드에서는 옛 메모리가
우연히 남아 지나가고, 메모리 검사를 켠 빌드에서만 보인다.

```pergyra
struct Bag { n: Int; xs: Array<Int>; name: String; }
func MakeRows(n: Int) -> Array<Int> { var xs: Array<Int> = []; return xs; }
func MakeBag(n: Int) -> Bag { return Bag(n, MakeRows(n), "b"); }
func Weigh(bag: Bag) -> Int { return 1; }
func Grow(xs: Array<Int>, v: Int) -> Array<Int> { var ys: Array<Int> = [1]; return ys; }
func NameOf(bag: Bag) -> String { return bag.name; }
func RowsOf(bag: Bag) -> Array<Int> { return Clone(bag.xs); }
func With(bag: Bag, xs: Array<Int>) -> Bag { return Bag(bag.n + 1, xs, bag.name); }
func Work(a: String, b: String) -> Array<Bag> {
    var text: String = b;
    return [Bag(9, [1], "lit"), MakeBag(7)];
}
func Run(n: Int) -> Int {
    var total: Int = n;
    var bag: Bag = With(Bag(n, [1], "q"), [1]);
    var first: String = "t";
    var name: String = NameOf(bag);
    var back: Array<Bag> = Work(first, name);
    total = total + Weigh(bag);
    total = total + StringLength(name);
    return total;
}
```

**1-2. 끝난 함수의 스택 읽기 (판정이 섞일 수 있음).**
`function_param_field_preservation_owner.c`는 필드별 판정을 기억할 때 필드 이름을
복사하지 않고 받은 주소를 그대로 둔다. `default_aggregate_move_owner.c:440`은 그
이름을 지역 변수 `field`에 만들어 넘긴다. 다음 질문이 같은 스택 자리를 쓰면 저장된
이름과 새 이름이 같은 메모리가 되어 비교가 언제나 같다고 나온다. 필드 `xs`의
"건드리지 않는다"는 판정이 `ys`에 돌아갈 수 있는 구조다. 무작위
프로그램 두 개(시드 4의 `p0155`, `p0194`)에서 났다. 이 결함이 발동하는 작은 프로그램
여섯 개를 만들어 실행했더니 출력은 모두 맞았다. 잘못 승인되는 프로그램은 만들지 못했다.

```pergyra
struct Two { xs: Array<Int>; ys: Array<Int>; }
struct Keep { rows: Array<Int>; }
func Hold(rows: Array<Int>) -> Keep { return Keep(rows); }
func Touch(inout two: Two, v: Int) -> Void { two.ys[0] = v; }
func Main() -> Void {
    var two: Two = Two([1], [2]);
    let kx: Keep = Hold(two.xs);
    let ky: Keep = Hold(two.ys);
    Touch(two, 8);
    Log(ky.rows[0]);
    Log(two.ys[0]);
}
```

## 2. 누수

격자에서 `·`는 깨끗함, `샘`은 누수, `거부`는 컴파일 거부다. 기본 LLVM의 결과다.

| 값 | 지역에 담기 | 바로 인자로 | 변수 덮어쓰기 | 필드 덮어쓰기 | 별칭 | 결과 버리기 |
|---|---|---|---|---|---|---|
| `String` | · | · | · | 샘 | 샘 | · |
| `Array<Int>` | · | 샘 | 샘 | 샘 | 샘 | 샘 |
| 레코드 | · | 샘 | 샘 | 샘 | 샘 | 샘 |
| `HashMap<String, Int>` | · | 샘 | 샘 | 샘 | 샘 | 샘 |
| `List<String>` | · | 샘 | · | 거부 | · | 샘 |
| 레코드 안의 레코드 | 샘 | 샘 | 샘 | 샘 | 샘 | 샘 |
| `Array<레코드>` | 샘 | 샘 | 샘 | 샘 | 샘 | 샘 |
| `Option`, `Result`, `enum`에 담은 값 | 샘 | 샘 | 샘 | 샘 | 샘 | 샘 |

기본 LLVM에서 새는 원인은 여섯 가지로 모인다.

1. 새로 만든 값을 변수에 담지 않고 인자로 넘기면 부른 뒤 해제하지 않는다.
2. 변수나 필드에 새 값을 넣을 때 앞의 값을 해제하지 않는다. 지역 `String`은 해제한다.
3. `Option`, `Result`, `enum`, 레코드 안의 레코드, `Array<레코드>`는 지역에 담기만 해도 샌다.
4. `let b = a;`처럼 별칭을 만들면 둘 다 해제하지 않는다.
5. 결과를 받지 않는 호출은 결과를 해제하지 않는다.
6. `class`와 `subject`의 필드는 대부분 해제되지 않는다. 도메인 격자에서 소유 필드를
   가진 45개는 기본 C에서 통과한 33개가 모두 샜고, 기본 LLVM에서는 통과한 22개 중
   20개가 샜다.

기본 C에는 원인이 하나 더 있다. 일반 생성기를 거치지 않고 MIR→AST 왕복 경로로 가는
프로그램은 정리 코드를 받지 못한다. 격자에서 왕복 경로로 간 72개가 모두 샜다. 일반
생성기로 간 114개는 81개가 샜다. 일반 생성기 쪽 원인은 LLVM과 같다. 왕복 경로의
누수는 그 경로를 지우면 없어진다.

### 게임 루프에서 프레임마다 새는 양

같은 문장을 1,000번과 2,000번 돌려 잰 값의 차이를 1,000으로 나눴다. 단위는 바이트다.

| 프레임마다 하는 일 | 네이티브 C | 기본 C | 기본 LLVM |
|---|---:|---:|---:|
| `hud = Concat("score ", ToString(i));` | 16 | 11 | 0 |
| `xs = Step(xs);` (새 배열을 돌려받음) | 16 | 16 | 16 |
| `sum = sum + Total(Collect(i));` (배열을 바로 인자로) | 16 | 16 | 16 |
| `match Find(i) { case Some(name): … }` | 7 | 4.5 | 4.5 |
| `subject`의 `String` 필드를 다시 쓰는 `action` | 15 | 9 | 9 |
| `Step(xs);` (`inout`으로 제자리 수정) | 0 | 0 | 0 |
| `Advance(e);` (`inout` 레코드의 `Int` 필드 수정) | 0 | 0 | 0 |

고치기 전까지 게임 쪽에서는 배열과 레코드를 `inout`으로 제자리에서 고치는 모양이 안전하다.

## 3. self-host가 거부하는 흔한 문장

모두 네이티브가 받아 실행까지 되는 프로그램이다. 각 줄은 `Main` 안의 문장이고
`Bag`은 `struct Bag { n: Int; name: String; }`이다.

| 문장 | 기본 C | 기본 LLVM | 메시지 |
|---|---|---|---|
| `var ns = ["a", "b"]; ns[0] = Concat("b", "c");` | 거부 | 거부 | `collection_ownership_transition` |
| `var ns = [Concat("a", "b")]; ns = Clone(ns);` | 거부 | 거부 | `collection_ownership_transition` |
| `var bs = [Bag(1, "a")]; bs[0] = Bag(2, Concat("b", "c"));` | 통과 | 거부 | `graph-use-completeness` |
| `bs[0].name = "z";` 또는 `bs[0].n = 5;` | 거부 | 거부 | `ast_artifact_invalid` |
| `let cs: Array<Bag> = Clone(bs);` | 거부 | 거부 | `array kind code requires …`, `builtin-call` |
| `class`나 `subject` 메서드 안에서 `ArrayPush(rows, v);` | 거부 | 거부 | `borrow_boundary_escape` |
| 배열 필드가 있는 `subject`를 만들기만 함 | 통과 | 거부 | `identity cell declaration inventory` |
| `let ok = Work(desk, desk.clerk);` (`intent`에 zone의 `subject`를 넘김) | 거부 | 통과 | `inout argument must be a variable` |
| `Array<Array<Int>>`, `Array<Option<Int>>`에 `ArrayPush` | 거부 | 거부 | `nominal record array usage facts`, `value type plan` |
| `let l: List<String> = Make();` | 거부 | 통과 | `List<T> initializer must be ListNew` |
| `let b = UnwrapOr(Check(3), Bag(9, "z"));` | 통과 | 거부 | `referenced-enum` |
| `func Renew(inout v: Option<Int>, n: Int)` | 통과 | 거부 | `parameter-type-or-carriage` |
| `let t = nest.tags;` 뒤에 `nest.tags`를 다시 읽음 (`Array<String>` 필드) | 거부 | 거부 | `move_from_released` |

네이티브가 받은 무작위 프로그램에서 거부 비율이 높은 기능은 레코드 배열 `Clone`(5개 중
C 5, LLVM 5), 레코드 배열 원소 바꾸기(9개 중 C 5, LLVM 9), `Array<String>`에
`ArrayPush`(14개 중 C 9, LLVM 9), `Array<String>` 원소 바꾸기(22개 중 C 10, LLVM 11)다.

도메인 격자에서 `intent` 모양 16개는 기본 C에서 전부 거부된다. 기본 LLVM은 필드가
`Int`나 `String`이면 받고, 배열이나 레코드면 거부한다.

아래 프로그램은 진단 형식 없이 내부 문구만 남기고 실패한다. 사용자는 어느 문장이
문제인지 알 수 없다. 기본 C와 기본 LLVM 모두 `MIR collection ownership receipt identity
did not attach exactly once`를 낸다.

```pergyra
func Make() -> Array<String> { var ns: Array<String> = []; ArrayPush(ns, Concat("a", "b")); return ns; }
func Main() -> Void {
    var ns: Array<String> = Make();
    if ArrayLength(ns) > 3 { ArrayPush(ns, StringJoin(ns, "-")); } else { ns = Clone(ns); }
    Log(ArrayLength(ns));
}
```

## 4. 관계없는 선언이 판정을 바꿈

아래 프로그램은 네이티브, 기본 C, 기본 LLVM이 모두 거부한다. 빌린 글자 `"a"`가 있는
배열에 새로 만든 글자를 넣기 때문이다.

```pergyra
func Main() -> Void {
    var ns: Array<String> = ["a"];
    ArrayPush(ns, Concat("b", "c"));
    Log(ns[1]);
}
```

- 부르지 않는 `func Grow(xs: Array<Int>) -> Array<Int> { return [1]; }`를 더하면
  네이티브가 받는다. `Array`를 값으로 받아 새 `Array`를 돌려주는 함수일 때만 그렇고,
  `Main` 앞에 두든 뒤에 두든 같다. 원인은 아직 모른다.
- 쓰지 않는 `struct Bag { n: Int; name: String; }`를 더하면 기본 C가 받는다. 타입 선언이
  있으면 일반 생성기 대신 왕복 경로로 가기 때문이다.

받은 쪽의 출력은 맞고 메모리 오류도 없다. 문제는 예측이다. 코드 한 곳을 고쳤는데
다른 함수의 통과 여부가 달라진다.

## 5. 네이티브의 거부와 늦은 실패

- `xs = Grow(xs, 2);` 뒤에 `Add(xs, 4);`(`inout`)를 부르면 `Array argument call requires
  preserved array storage`로 거부한다. self-host 두 경로는 받는다.
- 레코드의 배열 필드를 그대로 돌려주는 함수(`return row.xs;`)를 거부한다. self-host 두
  경로는 받는다. 어느 쪽이 맞는지는 [열린 결정](../truth/decisions/2026-10-19_open_by_value_getter_lend_or_move.md)에
  달려 있다.
- `Option`에 `UnwrapOr`를 쓰면 진단이 틀린다. `Log(UnwrapOr(v, 1));`은 `Slot escape analysis
  failed closed`를 내고, `let b: Bag = UnwrapOr(Find(3), MakeBag(9));`는 오류 0개로 검사를
  마친 뒤 C 생성에서 멈춘다. self-host는 두 경우 모두 `builtin_arg_type_mismatch`로 거부한다.
- `xs.Length`는 검사를 통과하지만 생성된 C가 컴파일되지 않는다.
- `Log(Make(4).n);`처럼 호출 결과의 필드를 바로 `Log`에 넘기면 네이티브 C가 컴파일되지
  않는다. `pgy_log` 매크로가 인자를 두 개로 읽는다.
- `m = MapNew();`로 `HashMap` 변수를 다시 채우면 self-host는 `assign_type_mismatch`로
  거부하고, 네이티브는 검사를 마친 뒤 늦게 실패한다.
- `Print(3);`은 네이티브가 거부한다. 기본 C는 받아서 실행 중에 `SIGSEGV`로 죽는다.

## 다음 순서

1. 일반 생성기의 누수 원인 1과 2를 고친다. 무작위 프로그램에서 가장 자주 나오고
   게임 루프에서 프레임마다 쌓인다. C와 LLVM이 같은 해제 계획을 쓰므로 한 번에 닫힌다.
2. `Array<String>` 원소 바꾸기, 레코드 배열 원소 바꾸기, 메서드 안 `ArrayPush`를 받는다.
3. `Option`, `Result`, `enum`에 담은 값과 `subject` 필드의 해제를 넣는다.
4. 매일 도는 fuzz 생성기(`src/self_hosted/fuzz/backend_parity_generator`)에 이 값 종류를
   더하고 누수를 실패로 센다. 지금 생성기는 `Array<Int>`, `String`, `Array<String>`,
   레코드 하나만 만들고 누수를 세지 않는다. 1과 3이 끝나기 전에 켜면 매일 빨갛다.

## 보지 않은 것

- `parallel`, `async`, `Channel`, `extern`, 파일 입출력, `Set`, `Queue`, 제네릭 함수.
- `subject`, `zone`, `intent`는 정해진 모양 15종만 봤고 무작위로 섞지 않았다.
- 네이티브가 거부한 프로그램은 C와 LLVM의 출력만 서로 비교했다.
- 생성기와 축소기는 저장소에 넣지 않았다. 이 문서의 프로그램은 그대로 붙여 넣어 재현할 수 있다.
