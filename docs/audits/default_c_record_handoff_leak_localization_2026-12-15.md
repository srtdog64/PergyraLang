# 기본 C 레코드 인계 누수 위치 · 2026-12-15 KST

읽기 전용 재현과 위치 특정. 코드는 수정하지 않았다.

기준 체크아웃은 로컬 `sa-scan-reuse @ 23ac5bfa9`다. 빌드는 현재 소스로
새로 만든 네이티브 `bin/pgy`(12-15)와 `.tmp/verify-driver/pgy-self-driver`를
사용했다. 감사 체크리스트가 측정한 `6d8c281d` 소스와 exit·출력·누수 수치가
일치한다.

## 1. 재현

`tests/self_hosted/parity/fixture/loop_constructor_handoff_retirement.pgy`의
마지막 `Tally` 호출을 3에서 1,024로 바꿨다. 기대 출력은 `0`, `9`, `532992`,
`7`이다.

| 경로 | 출력 | ASan/UBSan/LSan |
|---|---|---|
| 기본 C `bin/pgy --backend=c` | 일치 | **82,080 byte / 3,078 allocation 누수** |
| 일반 MIR C `--emit-mir-json-verified` → `--mir-json-backend=c` | 일치 | 누수 0 |

기본 C의 누수는 `slots`(1024×32B), `names`(1024×32B), `types`(1024×16B),
`Main`의 `weights`·`names`·`types` 배열과 `"row"`·`"Int"` 문자열이다.
`pgy_as_push`의 `realloc`과 `Tally` 720·721줄이 보고된다.

## 2. 정리 명령이 사라지는 위치

기본 소스→C 경로는
`DriverSourceCExecution.Compile` → `CompileSourceToCVerified` →
`CompileMirJsonTextToCForTargetVerifiedObserved` →
`CompileMachineAdmittedMirJsonToCForTargetVerifiedObserved` 순서다.

1. 이 함수는 먼저 `DriverRung2ScalarCSubstitutionIfClaimed`를 부른다. 그
   owner는 `admitted.document.declarations`가 하나라도 있으면 `None`을
   돌려준다(`driver_rung2_scalar_c_substitution_owner.pgy` 20-22줄).
   이 픽스처의 MIR에는 `Context`와 `Bindings` 두 선언이 있다.
2. `DriverRung2NestedIntentCSubstitutionIfClaimed`도 거부하면 MIR→AST
   round trip(`MirProgramTreeEmission` → `CanonicalMirIdentityArtifactFromTreeTextOrDie`)
   을 지나 `GenerateCFromVerifiedSemanticArtifact`의 AST C 출력으로 간다.
   기본 경로는 direct MIR 경로의
   `CompileAdmittedDirectMirForTargetObserved`(다중 routine 일반 emitter
   dispatch)를 호출하지 않는다.
3. 방출된 기본 C에는 정리 **호출**이 하나도 없다. `pgy_ai_drop_storage`,
   `pgy_as_drop_owned`, `pgy_as_drop_storage`는 정의만 있고(107·172·188줄),
   `Tally`(711-728줄)와 `main`(730-742줄)에는 `free`/drop 호출이 없다.
4. 같은 MIR의 direct 경로는
   `EmitDirectMir` → `CompileMirJsonToDirectBackendVerifiedObserved` →
   3 routine이므로 `CompileAdmittedDirectMirMultiRoutineForTargetObserved`로
   가서 `pgy_as_drop_storage`/`free`를 방출한다(107-123, 154-172줄).
   누수는 0이다.

따라서 "정리 명령이 처음 사라지는 지점"은 라운드트립 AST C emitter 내부가
아니라 **기본 소스→C 경로의 route 선택**이다. 선언이 있는 MIR은 일반
MIR emitter로 가지 않고, round-trip AST C는 이 collection 필드의 정리
호출을 방출하지 않는다.

## 3. 재현 자료

- 기본 C 원본: `.tmp/handoff_probe/default.c` (33,566 byte)
- 일반 MIR C: `.tmp/handoff_probe/general.c` (10,138 byte)
- 재현 스크립트: `.tmp/handoff_falsifier_probe.sh`
- MIR 선언: `decls` 2개(`Context`, `Bindings`), routines 3개
  (`Count`, `Tally`, `Main`)

수정은 하지 않았다. 다음 확인은 기본 소스→C가 선언/다중 routine MIR을
일반 MIR emitter로 보내는 경로를 열 수 있는지 여부다. AST C emitter에서
정리 호출을 보충하는 것은 MIR ownership fact를 AST 쪽에서 재구성하는
두 번째 owner가 되므로 별도 결정이 필요하다.
