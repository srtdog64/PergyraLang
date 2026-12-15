# 소유권 자동 정리 인수 체크리스트

2026-12-15 KST · 구현 담당자용 · 실행 결과, 이번 수정, 남은 항목

실행한 모든 경로에서 해제 후 접근과 이중 해제는 0건이었다. 관찰된 문제는
전부 누수였다. 원인은 두 갈래로 나뉜다.

- **일반 경로**(검증된 MIR에서 C·LLVM, 기본 LLVM)의 누수 두 가지는 이번 수정으로
  닫았다. `Array<Int>` `Clone` 지역에는 해제 방식이 없었다. 읽기만 하는 함수에
  레코드를 값으로 넘기면 호출자의 해제가 막혔다. 211줄 복합 사례도 이 경로에서
  잔존 0이 됐다. 수정 전에는 84,112바이트, 4,506개 블록이 남았다.
- **기본 C**의 누수는 정리 명령을 잃는 지점이 따로 없다. 기본 C는 일부 프로그램만
  일반 생성기로 보낸다. 나머지는 MIR→AST 왕복 경로가 C를 만든다. 왕복 경로의 출력에는
  사용자 함수의 정리 호출이 하나도 없다. 고치려면 왕복 경로를 지워야 한다.
  이는 V1의 남은 일(고정 DRV-2 입력의 readiness 26 거부)과 같은 작업이다.

수치와 실행 파일 해시는 [실행 기록](../truth/evidence/2026-12-15_observed_record_and_clone_release.md)에 있다.

## 1. 수정 후 확인할 순서

- [ ] **기본 C의 레코드 인계** · 원인은 확인했지만 고치지 못했다.
  `loop_constructor_handoff_retirement.pgy`는 구조체 선언이 있어 왕복 경로로 간다.
  원본은 15개 블록(400바이트), 1,024회 변형은 3,078개 블록(82,080바이트)이
  그대로 남는다. 일반 MIR C·LLVM과 기본 LLVM은 두 입력 모두 잔존 0이다.
  `Tally`가 넘긴 `slots`, `names`, `types`는 일반 경로에서 반복마다 한 번씩
  해제된다. 호출자가 다시 읽는 `source.weights`와 문자열 원본은 `Main` 끝에서 해제된다.
- [x] **기본 C와 일반 MIR의 차이** · 정리 명령이 처음 사라지는 지점은 없다.
  `driver_rung2_scalar_c_substitution_owner.pgy`의 선택 규칙에 따라 갈린다.
  일반 생성기는 타입 선언(`struct`, `class`, `enum`)이 없는 프로그램만 받는다.
  그리고 컬렉션 소유권 사실이 있거나, 식별자 또는 분해 임시값이 필요하면서
  모든 루틴이 선택돼야 한다. 그 밖의 프로그램은 왕복 경로가 C를 만든다.
  선택 규칙을 넓히는 방법은 쓸 수 없다. 같은 선택이 `--mir-json`에도 쓰인다.
  그래서 넓히면 일반 경로가 컴파일러 자신을 readiness 26에서 거부해 부트스트랩이 깨진다.
  먼저 일반 경로를 시도하고 실패하면 왕복 경로로 넘기는 방식은 금지된
  이중 경로다. 일부 거부는 `Die`로 끝나서 넘겨받을 수도 없다.

  | 입력 | 타입 선언 | 기본 C 경로 | 기본 C 정리 호출 | 일반 C 정리 호출 |
  |---|---:|---|---:|---:|
  | `writeback` | 0 | 일반 생성기 | 15 | 15 |
  | `filtered` | 0 | 일반 생성기 | 18 | 18 |
  | `records` | 2 | 왕복 | 0 | 12 |
  | `field` | 2 | 왕복 | 0 | 3 |
  | `clone_two_reads` | 0 | 왕복(소유권 사실 없음) | 0 | 6 |
  | 복합 사례 | 4 | 왕복 | 5 | 51 |

  정리 호출 수는 사용자 함수(`main`과 각 루틴) 본문 안의 `free`, `*_drop_*`, `*_release*` 호출이다.
  복합 사례의 기본 C 5개는 모두 식 안에서 `ToString` 인자 임시 문자열을 해제하는 호출이다.
  왕복 경로가 지역 변수를 정리하는 호출은 하나도 없다.
- [x] **중첩 필드 복사 후 성장** · 일반 경로에서 닫았다.
  [기존 사례](../../tests/self_hosted/parity/fixture/collection_field_lifetime/exclusive_nested_copy_grown_read_landed_positive.pgy),
  `Log(Grow(outer));` 변형(`alias`), 명시적 `Clone(outer.inner.rows)` 대조군(`explicit`)을 돌렸다.
  모두 원본을 읽어 5를 출력하고 일반 MIR C·LLVM과 기본 LLVM에서 잔존 0이다.
  수정 전에는 각각 3개 블록, 52바이트가 남았다.
  - 16바이트: 키운 `Array<Int>` 사본은 `Clone` 결과인데 해제 방식이 없었다.
    `Array<Bool>` `Clone`만 해제 방식이 있었다.
  - 36바이트: `Main`의 `outer`를 읽기만 하는 함수에 값으로 넘기면 호출자의 해제가 막혔다.
    보존 판정이 배열 인자만 다뤘다.

  기본 C는 기존 사례 88바이트(4개), 변형 64바이트(3개)가 남는다. 원인은 위의 왕복 경로다.
- [ ] **중첩 필드 교체** · 기본 C만 남았다. `field`는 일반 MIR C·LLVM과
  기본 LLVM에서 잔존 0이다. 기본 C는 7개 블록(140바이트)이 남고, 원인은 왕복 경로다.
  네이티브도 C 116바이트, LLVM 140바이트(각 7개)가 남는다.
  [필드 교체 검사](../../tests/self_hosted/parity/ownership/direct_mir_owned_bare_retired_return_lifetime_owner.sh)에
  기본 C 경로는 넣지 않았다. 넣으면 알려진 누수를 기대값으로 고정하게 된다.
  왕복 경로를 지울 때 함께 넣는다.
- [ ] **반환 배열과 복사** · `returns`와 `snap`은 네 경로 모두 계속 거부한다.
  문자열 반환 레인의 일이다. 근거 없이 허용하거나 수동 해제로 통과시키지 않는다.
- [ ] **회귀 확인** · 실행은 했지만 두 사례 모두 목표 상태가 아니다.
  [문자열 반환 검증 기록](../truth/evidence/2026-12-14_string_return_rocq.md)의 재현을
  수정 전과 수정 후 드라이버로 다시 돌렸고, 결과는 기록과 같았다.
  - `shared_callee`는 실행된다.
  - `wrong-source`는 `collection_ownership_transition`에서, `wrong-target`과
    `missing-target`은 graph-root-mapping에서, `recursive-target`은 readiness 26에서 거부한다.
    네 사례 모두 이전 출력을 보존한다.
  - `indexed_loop`는 아직 readiness 26에서 거부하고 이전 출력을 보존한다.
    [지시서](../agent_work_directives/drv2_string_result_ownership_2026-12-13.md)의 목표는 누수 없는 실행이다.
  - `borrowed-branch`는 아직 C와 LLVM이 받아들인다. 각각 16바이트(1개)가 남고, 누수 검사 시 종료값은 23이다.
    목표는 양쪽 거부다.

  두 항목은 문자열 반환 레인의 일이다. 이번 수정은 두 사례의 결과를 바꾸지 않았다.
  누수 검사 중에 `borrowed-branch`의 표준 출력이 비어 보였는데, 이는 LSan 때문이다. 6절에 적었다.

## 2. 첫 사례 재현

Linux에서 검사할 리비전의 설치 드라이버와 같은 소스의 `bin/pgy`를 사용한다.
원본 [반복문 생성자 인계 사례](../../tests/self_hosted/parity/fixture/loop_constructor_handoff_retirement.pgy)의
마지막 `Tally` 호출 횟수만 바꾼다. 아래 명령은 저장소 루트에서 실행하며
Valgrind가 PATH에 있어야 한다.

```bash
set -eu
mkdir -p .tmp
out=$(mktemp -d .tmp/ownership-replay.XXXXXX)
src=tests/self_hosted/parity/fixture/loop_constructor_handoff_retirement.pgy
sed 's/Tally(source, names, types, 3)/Tally(source, names, types, 1024)/' "$src" > "$out/records.pgy"
printf '0\n9\n532992\n7\n' > "$out/expected"
export PGY_SELF_DRIVER_BIN="$PWD/bin/pgy-self-driver"
unset PGY_NATIVE_PIPELINE
for backend in c llvm
do
    exe="$out/records.$backend"
    bin/pgy "$out/records.pgy" "--backend=$backend" -o "$exe"
    rc=0
    valgrind --leak-check=full --show-leak-kinds=all \
        --errors-for-leak-kinds=definite,indirect --error-exitcode=89 \
        --log-file="$exe.vg" "$exe" > "$exe.out" || rc=$?
    printf '%s memcheck=%s\n' "$backend" "$rc"
    diff -u "$out/expected" "$exe.out"
    cat "$exe.vg"
done
printf 'Results in %s\n' "$out"
```

작은 원본의 기대 출력은 순서대로 `0, 9, 30, 7`이다. 큰 입력의 합계는
각 반복에서 `7 + index + 2`를 더한 532,992다. 마지막 7은 호출 뒤에도
원본을 읽을 수 있는지 확인한다. 두 출력이 같더라도 메모리 보고서를 별도로 본다.

| 입력 | 기본 C | 기본 LLVM | 일반 MIR C / LLVM | 네이티브 C / LLVM |
|---|---|---|---|---|
| 원본, 마지막 호출 3회 | 15개, 400바이트 | 0 | 양쪽 0 | 7개 84바이트 / 7개 132바이트 |
| 마지막 호출 1,024회 | 3,078개, 82,080바이트 | 0 | 양쪽 0 | 1,028개 16,420바이트 / 1,028개 16,468바이트 |

이 표는 수정 전과 수정 후 드라이버에서 같다. 이 입력의 일반 경로 정리는 이미 맞았다.
큰 입력은 기본 컴파일 명령으로 만든 실행 파일에서도 Valgrind로 확인했다.
기본 C의 82,080바이트는 모두 `definitely lost`였다. 기본 LLVM은 잔존 0바이트, 오류 0건이었다.
네이티브 수치는 ASan 누수 검사(스택·레지스터 제외)로 다시 쟀다.

<details>
<summary>기본 C와 일반 MIR C의 차이를 좁히는 방법</summary>

위 명령을 실행한 셸에서 같은 입력으로 두 C 출력을 만든다.

```bash
bin/pgy "$out/records.pgy" --backend=c --emit-c -o "$out/default.c"
"$PGY_SELF_DRIVER_BIN" --emit-mir-json-verified "$out/records.pgy" -o "$out/records.mir.json"
"$PGY_SELF_DRIVER_BIN" --mir-json-backend=c "$out/records.mir.json" -o "$out/general.c"
"$PGY_SELF_DRIVER_BIN" --mir-json-backend=llvm "$out/records.mir.json" -o "$out/general.ll"
```

`default.c`의 `Tally`와 `main`에는 정리 호출이 없다. `general.c`에는 반복 끝과
조기 종료마다 `pgy_as_drop_storage`와 `free(...data)`가 있다.
기본 C가 어느 경로를 탔는지는 MIR의 `decls` 수와 위 선택 규칙으로 판단한다.

</details>

## 3. 정상 실행과 거부를 구분할 사례

수정 후 드라이버의 결과다. 출력은 모두 네이티브와 같았다.

| 시험 입력 | 관찰한 결과 | 다음 확인 |
|---|---|---|
| `writeback` | 네 경로 모두 잔존 0. 기본 C도 일반 생성기로 간다 | 재귀 전달, 교체, 삭제, 조기 반환 뒤에도 유지 |
| `filtered` | 네 경로 모두 잔존 0. 출력 64와 51 | 같음 |
| `alias`, `explicit` | 일반 MIR 양쪽과 기본 LLVM 잔존 0(수정 전 52바이트). 기본 C 64바이트 | 왕복 경로 삭제 |
| `field` | 일반 MIR 양쪽과 기본 LLVM 잔존 0. 기본 C 140바이트 | 왕복 경로 삭제 |
| `records` | 일반 MIR 양쪽과 기본 LLVM 잔존 0. 기본 C 82,080바이트 | 왕복 경로 삭제 |
| `replace` | 일반 MIR 양쪽과 기본 LLVM은 호출자의 필드 배타성 근거 부족으로 거부. 기본 C는 실행 후 63,240바이트(3,336개) 잔존 | 33개 원소를 만든 뒤 조건부 교체를 127회 반복. 호출 전후 소유자를 비교 |
| `returns` | 네 경로 모두 `Array<String> cleanup requires an admitted ownership row`로 거부 | `Make → Relay → CheckBatch`의 짧은 반환과 34개 원소 반환. 기대 출력 0, 1, 70, 1121 |
| `snap` | 네 경로 모두 루틴 허용 단계 `collection_ownership_transition`에서 거부 | 원본 길이와 첫 원소를 다시 읽고 원본과 사본을 독립적으로 정리 |
| [외부 보관 대조군](../../tests/self_hosted/parity/fixture/loop_local_collection_cleanup_escaped_invalid.pgy) | 일반 MIR 양쪽이 `cleanup refuses storage another holder still has`로 거부하고 출력 파일을 쓰지 않는다. 수정 전후 같다 | 인계 근거가 없는 반복문 끝 자동 해제를 허용하지 않음 |
| `batches`, `contacts` | 네 경로 모두 `returns`와 같은 소유 기록 부족으로 거부 | 문자열 반환 레인 |
| `cycles`, `fields`, `united`, `composed` | 일반 MIR 양쪽과 기본 LLVM은 `replace`와 같은 필드 배타성 근거 부족으로 거부. 기본 C는 실행되지만 각각 62,848, 165,243, 197,435, 200,929바이트가 남는다 | 필드 교체 근거와 왕복 경로 삭제 |
| `snapshot` | 네 경로 모두 `snap`과 같은 단계에서 거부 | 문자열 반환 레인 |
| `escape`, `inferred` | 네이티브가 거부한다. `escape`는 MIR 소유권 전이 검증, `inferred`는 이동된 `source`의 재사용 | 음성 대조군으로 유지 |

`writeback`은 [기존 재귀 전달 사례](../../tests/self_hosted/parity/fixture/inout_owned_string_writeback.pgy)의
`AppendAndInspect`와 기존 `Main`을 제외하고, `Check`의 재귀 깊이를 7로 늘린
변형이다. `Check(1,4)`, `Check(80,999)`, `Check(80,0)`, `Check(80,2)`,
`AppendAndReturn(4,33)` 및 77번 행의 추가·교체·삭제를 129회 실행했다.
기대 출력은 `1, 80, -1, -1, false, 129, -1`이다. 수정 전 완성 실행 파일의
Valgrind 집계는 C와 LLVM 모두 11,873건 할당과 해제, 오류 0건이었다.

<details>
<summary>임시 입력이 없을 때 변형을 다시 만드는 방법</summary>

**정상 대조군** · 위 `writeback`에서 `AppendAndInspect` 대신 아래 함수를 둔다.
기존 다섯 호출 결과에 이어 `Probe(77, 129)`와 `Probe(4, 3)`를 순서대로 출력한다.
마지막 호출은 배열에 원소를 쓴 직후 실패하는 경로다.

```pgy
func Probe(row: Int, rounds: Int) -> Int
{
    var count: Int = 0;
    var i: Int = 0;
    while i < rounds
    {
        var values: Array<String> = [];
        if !AppendForwarded(values, row, 4, 7) { return -1; }
        if values[0] != "contact:77" { return -2; }
        count = count + ArrayLength(values);
        i = i + 1;
    }
    return count;
}
```

**반환 거부 대조군** · `returns`와 `snap`은 아래 입력에서 시작한다.
먼저 복사 없이 실행하고, 다음에만 복사를 추가한다. 두 경우의 기대 출력은 같다.

```pgy
func Make(large: Bool) -> Array<String>
{
    var names: Array<String> = [];
    ArrayPushOwnedString(names, Concat("ba", "se"));
    if !large { return names; }
    var j: Int = 0;
    while j < 33
    {
        ArrayPushOwnedString(names, Concat("tag:", ToString(j)));
        j = j + 1;
    }
    return names;
}

func Relay(large: Bool) -> Array<String>
{
    return Make(large);
}

func CheckBatch(n: Int, stop: Int) -> Int
{
    var sum: Int = 0;
    var i: Int = 0;
    while i < n
    {
        var x: Array<String> = Relay(i % 2 == 1);
        if x[0] != "base" { return -2; }
        if i == stop { return sum; }
        if i % 2 == 1
        {
            if x[33] != "tag:32" { return -3; }
        }
        sum = sum + ArrayLength(x);
        i = i + 1;
    }
    return sum;
}

func Main() -> Int
{
    Log(CheckBatch(0, 4));
    Log(CheckBatch(2, 1));
    Log(CheckBatch(65, 4));
    Log(CheckBatch(65, 99));
    return 0;
}
```

`snap`에서는 `var x` 선언을 아래 다섯 줄로 바꾸고 합산할 때
`sum = sum + ArrayLength(x) - 1;`로 추가 원소 한 개를 제외한다.

```pgy
let original: Array<String> = Relay(i % 2 == 1);
var x: Array<String> = Clone(original);
ArrayPushOwnedString(x, "extra");
if ArrayLength(x) != ArrayLength(original) + 1 { return -5; }
if original[0] != "base" { return -4; }
```

**필드 교체 대조군** · 기존 `field-replacement.pgy`의 `Replace`에서
후보에 `"new"`를 한 번 넣던 부분을 33회 반복한다. `PublishMany(rounds)`는
`Holder(Names(["kept"]))` 하나를 만들고 매회 `Guarded(holder, i % 4 != 0, i % 3 == 2)`를
호출한다. 배열 길이에 호출 결과가 참이면 1, 첫 원소가 `"new"`면 5를 더해 누적한다.
0, 2, 3, 127회에서 기대하는 합은 각각 0, 3, 42, 4847이다.

</details>

## 4. 가장 복잡한 복합 사례

기존 `composed`는 세 경로가 거부했고 기본 C 계수기 용량을 넘었다. 그래서
네 경로가 모두 받아들이는 범위에서 가장 많이 겹친 입력을 따로 만들었다(211줄).

- 재귀 `inout` 문자열 배열 되쓰기(깊이 7)와 77번 행의 추가·교체·삭제 129회
- `continue`, `break`, 조기 반환이 섞인 필터 두 개
- 1,024회 반복하는 레코드 생성자 인계(`Tally`)
- `Clone`한 `Array<Int>`를 키우고 조기 종료하는 `Spread` 두 번
- `Queue`, `Set`, `List`와 새로 만든 문자열을 함께 쓰는 `Drain` 두 번
- 마지막에 원본 레코드 필드를 다시 읽는다

기대 출력은 `1 80 -1 -1 false 129 -1 64 51 532992 751500 189756 8780 6086 7`이다.

| 경로 | 수정 전 | 수정 후 |
|---|---|---|
| 일반 MIR C | 84,112바이트, 4,506개 | 0 |
| 일반 MIR LLVM | 84,112바이트, 4,506개 | 0 |
| 기본 LLVM | 84,112바이트, 4,506개 | 0 |
| 기본 C | 935,212바이트, 31,909개 | 같음(왕복 경로) |
| 네이티브 C / LLVM | 729,205 / 777,317바이트, 각 32,969개 | 같음(이번 수정 범위 밖) |

모든 경로에서 출력은 네이티브와 같았고 ASan 메모리 오류는 0건이었다.
수정 전 일반 경로의 누수는 `Spread` 반복 횟수에 비례했다(반복당 약 56바이트).
네이티브가 일반 경로보다 많이 남기는 점은 따로 추적할 일이다.
이 입력은 컴파일러가 받아들이는 범위 안의 복합 사례일 뿐, 최대 복잡도의 증명은 아니다.

### 여러 겹 중첩

4단 레코드(`Root` → `Branch` → `Pair` → `Leaf`)를 만들었다. 각 층에 `Array<Int>`, `Array<String>`과
새로 만든 문자열 원소가 있다. 여섯 사례와 층을 하나씩 떼어 본 변형 18개를 네 경로에서 돌렸다.
모든 출력이 네이티브와 같았고, ASan 메모리 오류는 0건이었다.

| 사례 | 일반 MIR C·LLVM과 기본 LLVM, 수정 전 → 후 | 기본 C |
|---|---|---|
| 4단 트리 생성과 필드 읽기(호출 결과, 리터럴 모두) | 0 → 0 | 왕복 경로라 남음 |
| 4단 읽기 함수 사슬, `Array<Int>`만 읽음 | 0 → 0 | 왕복 경로라 남음 |
| 층마다 `Clone`해 키우고 감싸서 반환, 50회 | 6,781바이트(350개) → 0 | 6,706바이트 |
| `inout` 3단 되쓰기 | 64바이트(1개) → 0 | 368바이트 |
| 호출받은 함수가 레코드 안 `Array<String>`을 읽음 | 4단 288바이트, 200회 반복 68,891바이트, 수정 전후 같음 | 더 많이 남음 |
| 호출받은 함수가 받은 레코드를 생성자에 넣어 반환 | 한 번에 9개(113바이트), 수정 전후 같음 | 더 많이 남음 |
| 깊은 `Array<String>` 필드를 지역에 복사해 키움 | self-host 검사기가 `borrow_boundary_escape`로 거부 | 거부 |

- [x] **층 깊이** · 깊이 자체로 정리가 빠지지는 않는다. `Clone` 사슬은 이번 수정으로 닫았고,
  3단으로 줄인 판을 새 게이트의 양성 사례로 넣었다. 수정 전 드라이버에서는 480바이트(25개)가 남는다.
- [ ] **레코드 안 `Array<String>`을 읽는 호출** · 길이만 읽어도 호출자가 레코드 전체를 해제하지 않는다.
  같은 배열을 레코드 없이 넘기면 네 경로 모두 잔존 0이다. 일반 `Array<String>` 인자는 String 공유
  owner가 원소가 호출 밖으로 나가지 않는지 따진다. 이번 레코드 보존 판정에는 그 증명이 없어서
  `Array<String>` 필드 읽기를 보수적으로 막는다. 레코드 필드에도 같은 원소 증명을 붙여야 풀린다.
  네이티브도 같은 자리에서 68바이트(10개)를 남긴다.
- [ ] **생성자 인계 반환** · `Wrap(leaf) -> Pair(leaf, ...)`처럼 받은 레코드를 결과에 넣어 돌려주면
  호출자가 결과 전체를 해제하지 않는다. `Array<Int>`만 든 레코드도 16바이트(2개)가 남는다.
  그래서 [2026-11-15 결정](../truth/decisions/2026-11-15_handed_off_array_storage_is_not_released.md)
  (넘긴 `Array<String>`은 양쪽 모두 해제하지 않음)보다 넓은, 수정 전부터 있던 결함이다.
  결과가 새 값과 넘겨받은 인자로만 이루어졌다는 피호출자 요약이 필요하다. 네이티브도 같은 자리에서 남긴다.

## 5. 이번 수정

- `owned_storage_result_recipe_owner.pgy`: `Array<Int>`의 `Clone` 결과에
  `Array<Int>` 리터럴과 같은 해제 방식(버퍼 해제)을 준다.
- `direct_mir_array_storage_call_preservation_owner.pgy`: 레코드 인자도 보존 판정에 넣는다.
  피호출자가 필드를 읽기만 하고, 읽은 필드가 저장소 없는 값이거나 같은 증명을 통과한
  배열·레코드 필드일 때만 보존으로 본다. 다음 경우는 계속 막는다.
  - 레코드를 저장하거나 반환한다.
  - 레코드를 생성자에 넣는다.
  - 필드 배열을 키운다.
  - 필드를 지역에 묶어 다른 곳으로 흘린다.
  - 정의를 모르는 레코드 값이 있다.
- `direct_mir_expression_graph_routine_owner.pgy`: 식 그래프와 루틴의 소유 관계 계산이
  두 owner에 따로 있었다. 하나로 합쳤다. 합치기 전후 드라이버의 코퍼스 출력 비교 결과가 같다.
- 새 게이트 `direct_mir_general_route_observed_record_release_owner.sh`(push CI 등록):
  - 양성 7개: 레코드 읽기 호출, `Clone` 전달, 반복 중 조기 종료, `Clone` 두 개,
    반환된 `Clone`(수정 전에는 일반 경로가 거부), 레코드 결과 안의 `Clone`,
    3단 레코드를 층마다 `Clone`해 감싸 반환하는 사슬.
    일반 C·LLVM에서 잔존 0이고 출력은 네이티브와 같다.
  - 반례 3개: 피호출자가 필드를 키우는 경우, 필드를 지역에 묶는 경우, 레코드를 저장하는 경우.
    기존 누수량을 유지하고 메모리 오류가 없어야 한다.
  - 수정 전 드라이버에서는 첫 양성 사례가 36바이트를 남겨 게이트가 실패한다.
  - 저장·반환 규칙을 레코드에만 끈 드라이버에서는 반례가 이중 해제로 실패한다.
- `collection_copy_landing_execution_owner.sh`: 중첩 복사 두 행의 기본 LLVM 누수
  기대값을 52바이트에서 0으로 낮췄다. 기본 C 88바이트 행은 그대로다.
- 전체 2,746개 프로그램에서 같은 MIR을 수정 전후 드라이버로 내보냈다.
  거부에서 허용으로, 또는 그 반대로 바뀐 프로그램은 없다. 출력이 달라진 C 12개와
  LLVM 9개는 모두 ASan에서 네이티브와 출력이 같았고 메모리 오류가 없었다.
  누수는 줄거나 그대로였다.

## 완료 판정

- [x] 일반 MIR C·LLVM과 기본 LLVM: 정상 대조군의 출력과 종료값이 유지되고
  수정 대상의 잔존 블록이 0이다.
- [ ] 기본 C: 선택 규칙 밖의 입력은 왕복 경로가 정리를 내지 않아 잔존 블록이 남는다.
- [x] 호출 생략, 교체 취소, 연속 교체, 반복 재진입, 조기 반환에서 중복 해제와
  해제 후 접근 진단이 없다. 사본을 키운 뒤에도 원본의 길이와 내용이 유지된다.
- [x] 정리 근거가 없는 입력은 계속 거부한다. 외부 보관 대조군, `returns`, `snap`,
  `replace`의 거부는 수정 전후 같다. 코퍼스 2,746개와 이번 사례 가운데 새로 받아들인 입력은
  `Array<Int>` `Clone`을 반환하는 `clone_returned` 하나다. 새 게이트가 이를 실행해 확인한다. 거부와 시간 초과는 실행 성공 집계에서 뺐다.
- [x] 새 결과에 소스 리비전, 실행 파일 해시, 진입점, 백엔드, 입력, 출력,
  잔존량을 [실행 기록](../truth/evidence/2026-12-15_observed_record_and_clone_release.md)에 남겼다.

## 6. 실행 환경과 증거 위치

- 수정 전 기준: 공개 main `6d8c281d2f8e4839e2b5c1dc79efaf7c41b1d284`와 같은 컴파일러
  소스의 `b1be49bae` 설치 드라이버다. `pgy` SHA-256은
  `ac9ff0b2fef2bfcece9bd651d8fed2c6de80a282e8314c52ee85bfa3746b1269`,
  `pgy-self-driver`는 `fc80c583c98604ab26714f29359b17fa05eb0aae226070a9bee5e87e28ec372d`다.
- 수정 후 드라이버와 리비전은 [실행 기록](../truth/evidence/2026-12-15_observed_record_and_clone_release.md)에 있다.
- `self`는 기본 소스 진입점, `native`는 `--native-pipeline`,
  `general`은 `--emit-mir-json-verified` 뒤 `--mir-json-backend=c|llvm`이다.
  Clang 18.1.3으로 ASan·UBSan 실행 파일을 만들었다. LLVM IR 함수에는 `sanitize_address`를 붙였다.
- 누수는 `LSAN_OPTIONS=use_stacks=0:use_registers=0`로 센다. 기본 설정은 스택과
  레지스터에 남은 포인터를 살아 있는 것으로 보아 적게 센다.
- **LSan이 출력을 지운다.** 누수가 있으면 LSan은 프로그램 종료 시점에 종료 코드를 바꾸며 끝낸다.
  이때 파이프로 받은 표준 출력의 버퍼가 비워지지 않는다. `borrowed-branch`는
  `detect_leaks=0`에서 `owned-string-result-composition-ready`를 출력한다.
  누수 검사를 켜면 같은 실행 파일의 출력이 비고 종료 코드가 23이 된다.
  출력 비교는 `detect_leaks=0` 실행에서, 누수는 별도 실행에서 본다.
- Ubuntu-C-WSL의 기존 실험 경로는 `/root/pgy-auto-20261215.AT9y0GL0/`이다.
  `auto/<이름>.pgy`에 시험 입력이 있다. 수정 단계의 복합 사례, `Clone`·레코드 사례,
  반례와 실행 스크립트는 `/root/pgy-own-20261215/tools/`에 있다. 두 경로 모두 로컬 임시 사본이다.
- [교체·인계 검사](../../tests/self_hosted/parity/ownership/collection_replacement_cleanup_owner.sh)와
  필드 교체 검사는 통과했다. 일부 기존 입력에는 수동 해제가 있다.
  이번 결과는 실행한 경로에 한정된다.

## 7. 최대 복잡도 스트레스 판정

컴파일러가 받아들이는 범위에서 가장 어려운 정리를 모은 판정 묶음이다. 프로그램마다 수백 번
반복하므로, 해제가 틀리면 ASan이 잡고 해제가 빠지면 누수량이 쌓인다.

- 양성 14개: 5단 레코드 트리를 매번 다시 만들고 층마다 교체(s01), 복사와 `Clone` 별칭망(s02),
  문자열 원소 교체·`ArrayPop`·`Clone`(s03), List·Set·Queue·HashMap 혼합과
  `continue`·`break`·조기 반환(s04), 레코드 Array(s05), inout 24단 재귀(s06),
  재귀 생성(s07), Option·Result `match`(s08), `defer`와 네 갈래 반환(s09),
  생성자 인계(s10), 레코드 안 `Array<String>` 읽기(s11), 탈출 함정(s12),
  `ListGet` 사본(s13), 레코드 Array를 든 레코드의 `Clone`(s14).
- 거부 대상 4개: 빌린 원소를 `ArrayPop`, `ArraySet`, inout 교체, 순회 중 교체로 해제한 뒤
  읽는다. 네이티브는 넷 다 해제 후 접근으로 거부한다.
- 판정 규칙: 받아들인 경로에서 출력이 다르거나 메모리 오류·충돌·시간 초과가 하나라도 나오면
  안전 실패다. 거부 대상을 받아들인 경로는 ASan에서 메모리 오류가 없어야 한다.
  누수는 경로별 점수로만 센다.

수정 후 드라이버(`b85dd8bf…`)로 돌린 결과다. 판정에 44초 걸렸다.

| 경로 | 받아들임 | 누수 0 | 누수 합 |
|---|---|---|---|
| 네이티브 C | 14 | 0 | 998,488 B |
| 네이티브 LLVM | 14 | 0 | 1,035,604 B |
| 일반 C | 8 | 1 | 334,395 B |
| 일반 LLVM | 8 | 1 | 334,395 B |
| 기본 C | 11 | 0 | 913,996 B |
| 기본 LLVM | 8 | 1 | 334,395 B |

- 안전: 통과했다. 메모리 오류와 출력 차이가 없고, 거부 대상 4개는 네 경로 모두 거부했다.
- 정리: 받아들인 8개 가운데 누수가 0인 것은 s13 하나다. 일반 경로의 누수 합은 네이티브의
  약 3분의 1이다.
- 수정 전 드라이버와 비교하면 나빠진 곳이 없다. s12는 일반 경로에서 새로 받아들여졌다
  (`Clone` 반환).

누수 원인은 기능 하나씩 떼어 낸 탐침으로 확인했다. 일반 C·LLVM과 기본 LLVM에서 같고,
네이티브는 탐침 14개 모두에서 샌다.

| 원인 | 최소 탐침 | 영향 |
|---|---|---|
| 필드 덮어쓰기·레코드 재대입: 이전 값과 레코드 전체가 남는다 | p13, p03 | s01, s10, s12 |
| 레코드 Array: 버퍼와 원소가 모두 남는다(`Array<Int>`만 든 레코드도) | p07, p06 | s05 |
| String 필드가 있는 레코드를 읽기 함수에 넘긴다 | p05 | s01 |
| 리터럴일 수도 있는 String 필드 | p12 | s07 |
| inout 함수가 넣은 `Array<String>` 원소 | p09, p08 | s06 |
| 생성자 인계 반환 | `handint/h5` | s10 |
| 레코드 안 `Array<String>` 필드 읽기 | `readdiag/e2` | s11 |

- inout으로 채운 원소는 [11-15 결정](../truth/decisions/2026-11-15_handed_off_array_storage_is_not_released.md)
  범위 밖이다. 그 결정은 값으로 넘긴 배열만 다루고, inout에서는 호출자가 배열을 계속 가진다.
  버퍼는 풀리고 원소만 남는다.
- 누수 0을 확인한 형태는 다음과 같다. 호출 결과 레코드 지역(p01), String 필드 지역 읽기(p02),
  호출을 인자로 받은 생성자(p04), 피호출자 지역 레코드(p10), 재귀 생성(p11, p14),
  `ListGet` 사본(s13), 원소 복사 반환·필드 `Clone` 반환·복사본 분리(s12).

일반 경로가 거부한 6개는 네이티브가 받아들인다. V1 목표 2(네이티브가 받는 프로그램은
self-host도 컴파일한다)의 격차다.

- s02: 코드 생성 단계의 `collection_ownership_transition`.
- s03: MIR 생성 단계의 `collection ownership rows are missing or inconsistent`.
- s04: `program_readiness=27`(`program-extension`).
- s08: `LocalRef declaration role or owner is invalid`.
- s09: `defer` 등록 뒤의 배열 변경을 검사기가 `borrow_boundary_escape`로 거부한다.
  `Array<Int>`인데 사실에는 `type: Array<String>`이 붙는다. 최소 재현은
  `findings/f03`이다. 기본 C도 같은 이유로 거부한다.
- s14: 레코드 Array를 든 레코드의 `Clone`을 일반 경로는 `builtin-call` 식 판정에서 거부하고,
  기본 C 왕복 경로는 `array kind code requires ... got: Array<Item>`에서 멈춘다.
  복사 착지(`8cf70d196`) 뒤로 컴파일러가 넣는 `Clone`도 같은 곳에서 멈춘다.

그 밖에 발견한 것:

- 네이티브는 inout으로 채운 `Array<String>`에 `= []`를 재대입하면 MIR 검증에서
  `invalid-empty-birth`로 거부한다(`findings/f01`).
- 네이티브는 순회 중인 Array에 같은 루프에서 push하는 프로그램을 받아들인다. 루프가 늘어난
  원소까지 보므로 끝나지 않고 메모리 부족으로 죽는다(`findings/f02`). 메모리 오류는 아니어서
  거부 대상에서 뺐다.

판정은 push 게이트
[`ownership_cleanup_stress_owner.sh`](../../tests/self_hosted/parity/ownership/ownership_cleanup_stress_owner.sh)가
맡는다. 입력과 기준선은 [`tests/cases/ownership_cleanup_stress/`](../../tests/cases/ownership_cleanup_stress/)에 있다.
게이트는 네이티브 C를 정답으로 삼고 네 경로만 판정하며, 31초 걸린다.

- 안전 위반은 바로 실패한다.
- 프로그램·경로별 결과를 `baseline.tsv`와 비교한다. 받아들이던 프로그램을 거부하거나
  누수가 1바이트라도 늘면 실패한다.
- 나아지면 통과하고 고칠 행을 보여 준다. `PGY_OWNERSHIP_STRESS_WRITE_BASELINE=1`로 돌리면
  기준선을 다시 쓴다.
- 수정 전 드라이버로 돌리면 s12가 세 경로에서 다시 거부되어 게이트가 실패한다. 메모리 오류,
  오출력, 오라클 거부, 누수 1바이트 증가를 넣은 판정 행도 모두 실패로 처리됐다.

네이티브 누수를 함께 보여 주는 원래 판정기와 탐침(`probe/`), 발견 사례(`findings/`)는
`/root/pgy-own-20261215/tools/stress/`에 있다. 로컬 임시 사본이다.
