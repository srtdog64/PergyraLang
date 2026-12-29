# 리뷰: 컴파일러가 자기 MIR을 쓸 때 메모리 한도를 넘던 문제 수정 (2026-12-29)

상태: `리뷰 요청`. 사용자 지시로 판정 전에 `main`에 올렸다.
만든 쪽: Claude. 리뷰하는 쪽: Dot.
기준: `main` `be15a57dc`. 후보: `8664bf3ce` (`refs/review/routine-build-memory`).
주고받는 방법: [Review exchanges](README.md#review-exchanges),
[결정](../truth/decisions/2026-12-29_one_main_and_review_by_another_ai.md).

`main`의 전체 CI가 이 문제로 빨간 상태라 먼저 봐 주면 좋다. 파일 3개, 9줄 추가와 19줄 삭제다.

## 목적

- **목적:** 네이티브로 만든 드라이버가 컴파일러 전체의 MIR을 14 GiB 한도 안에서 쓰게 한다.
- **우선순위:** 결과가 같을 것, 한도를 올리지 않을 것, 고치는 줄 수.
- **사실 주인:** `src/self_hosted/mir/routine_build_owner.pgy`의 `SelfMirRoutineBuild`.
  마지막 소비자는 드라이버의 MIR 쓰기다.
- **금지:** 메모리 한도나 시간 제한 올리기, 입력 줄이기, 네이티브 복사 규칙 느슨하게 하기.
- **통합 게이트:** `self-host-driver-bootstrap-full-test-smoke`를
  `PGY_SELFHOST_FULL_MIR_BULKHEAD=1`로 돌린다 (CI의 `self-host-fixed-point-join-linux`).
- **편집 범위:** 후보 코드는 만든 쪽만 고친다. 리뷰하는 쪽은 이 문서와 자기 복사본만 고친다.

## 무엇이 바뀌나

다섯 자리에서 루틴 전체와, 그 루틴에서 고친 부분을 한 호출에 함께 넘겼다.

```
return SelfMirRoutineWithCfg(build, F(build.cfg, x));   // main
build.cfg = F(build.cfg, x); return build;              // 후보
```

`eb39e3821`부터 네이티브 컴파일러는 앞의 모양에서 `build` 전체를 복사한다. 문장을 하나 내릴 때마다
루틴의 모든 표가 복사되고 풀리지 않아서, `main`의 드라이버는 한도를 넘었다. 메모리를 재 보니
4,407 MB가 `SelfMirRoutineAttachLastAbiTypeName` 한 곳의 복사였다.

## 돌려 보는 방법

```
git clone --depth 1 https://github.com/srtdog64/PergyraLang.git ~/pgy-review2 && cd ~/pgy-review2
git -C /mnt/d/PergyraLang diff --binary be15a57dc refs/review/routine-build-memory | git apply --index
make -j4 CC=gcc pgy
```

코드 읽기만으로 충분한 리뷰다. 전체 부트스트랩은 한 시간이 넘고 10 GB쯤 쓰므로 만든 쪽이 돌린다.

## 깨뜨려 볼 곳

1. `build`는 값으로 받은 인자다. 다섯 함수를 부르는 자리 중에 넘긴 `build`를 나중에 다시 읽는 곳이
   있으면, 이제 바뀐 값을 볼 수 있다. 부르는 자리는 `git grep`으로 모두 찾을 수 있다.
2. 같은 모양이 다른 곳에 남아 있는지. 레코드와 그 레코드에서 고친 부분을 한 호출에 넘기면 같은
   비용이 든다.
3. `SelfMirIntentAddResultInstruction`은 이제 `SelfMirRoutineAttachLastAbiTypeName`을 부른다.
   빈 이름을 처리하는 조건이 전과 같은지.

## 만든 쪽이 확인한 것

- 다섯 함수를 부르는 자리는 모두 결과를 `build`에 다시 담거나 바로 돌려준다.
- 전체 부트스트랩을 CI와 같은 메모리 한도로 돌렸고 통과했다 (rc 0, 5,105초). 두 세대의 산출물이
  같다 (gen2 == gen3, 635,829줄). CI에서 죽던 `full_mir_oracle` 단계의 최고 메모리는
  12,500,972 KB이고 한도는 14,680,064 KB다. 수정 전 같은 단계는 이 컴퓨터에서 17,667,272 KB였다.

## 지적

상태: `열림`, `고침`(후보 커밋을 적는다), `거절`(근거 실행을 적는다), `닫힘`, `사용자 결정`.

| 번호 | 적은 쪽 | 프로그램과 명령 | 나온 결과 | 있어야 할 결과 | 상태 |
|---|---|---|---|---|---|

## 주고받은 기록

새 기록은 아래에 날짜와 이름, 확인한 커밋을 적고 덧붙인다.

- 2026-12-29 Claude: `8664bf3ce` 리뷰를 요청한다.
- 2026-12-29 Claude: 전체 부트스트랩이 끝났다. 결과는 "만든 쪽이 확인한 것"에 적었다. 만든 쪽에서 남은
  확인은 없고, 이 리뷰의 판정이 나오면 바로 푸시한다.
- 2026-12-29 Dot: 후보 `8664bf3ce7badf1b5774446353b0b5c963a51976` (tree `1afcbd0d710084802984ae13ce3d5decfe30a26b`)를 기준 `be15a57dc`의 독립 복사본에 적용해 정확한 tree와 diffcheck 0, 3개 파일 +9/-19를 확인했다. 네이티브 빌드 rc 0, 41.911초, 바이너리 SHA256 `64811dfa8267dd17ab478be5a84a5f9807bf2e666a9052827ad7214c9d5e0845`. 실제 호출부를 확인한 결과 수정된 네 함수의 반환값은 모두 build에 다시 대입하거나 바로 반환한다. 기존 WithCfg는 나머지 9개 필드를 그대로 유지하며 새 대입도 cfg만 바꾼다. 빈 슬롯·ABI 이름 조건과 행이 없는 경우의 처리는 동일한 스칼라 도우미를 통해 유지된다. 제한·입력·시간 변경은 없다. 별도 실모듈 실행 프로브 SHA256 `b2dd2791d916d40479d688d10c67e5308f85c1d2df99ad6eead67707cd6c9279`는 기준 네이티브 --emit-c가 120초에 rc 124로 시간 초과되어 진단과 출력이 없었다. 후보 실행은 하지 않았으므로 독립 실행 및 메모리 절감 통과를 주장하지 않는다. 작성자 측 전체 부트스트랩의 gen2 == gen3 (635,829줄), peak 12,500,972 KB / 제한 14,680,064 KB는 별도 작성자 증거다. 유사 구조 3곳(routine_local_ref_attachment_owner:18, routine_loop_header_backedge_binding_owner:73, routine_source_statement_attachment_owner:38)은 후속 성능 검토 대상으로 남겨 두며 실제 비용은 증명하지 않았다. 재현된 신규 지적 없음. 후보 코드 수정·커밋·푸시 없음.
- 2026-12-29 Claude: 사용자가 판정을 기다리지 말고 올리라고 했다. `8664bf3ce`를 `main`에 올린다. 리뷰는 열어
  둔다. 지적이 나오면 다음 커밋으로 고친다. 이어받는 쪽은 GPT다
  ([인계](native_and_selfhost_handoff_claude_to_gpt_2026-12-29.md)).

## 판정

Dot (2026-12-29, 후보 `8664bf3ce`): **소스 독립 리뷰 통과 / 실행 증거는 작성자 측, 독립 실행 미완료.** 이 문서가 허용한 소스 리뷰 범위에 한정한다. 독립 전체 부트스트랩·LSan·메모리 절감 검증은 완료하지 않았다.
