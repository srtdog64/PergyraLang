# One main, and a review by another AI before a change lands (2026-12-29)

Decided by the user on 2026-12-29.

- `main` is the only branch, locally and on the remote. One side pushes at a
  time. Each side works in its own copy and lands small changes, within a day
  of starting them.
- One area of the code has one editor at a time. Before that change is
  pushed, another AI tries to break it. The roles are swapped for the other
  side's changes.
- The two sides pass one document per change back and forth: the request, the
  findings, the answers and the fixes. The change lands when every finding in
  it is closed.
- A finding comes with a program that fails, and the program becomes a test.
  The two sides agree on what a run shows. A text both accept proves nothing
  by itself.
- Where the two sides disagree about what the language should mean, the user
  decides, and the answer becomes a file in this folder.

The reason: tests written by the author of a change share the author's
assumptions, so both can be wrong together.

The [review exchange](../../agent_work_directives/README.md#review-exchanges)
section describes the document. Who holds `main` does not change
([2026-11-19](2026-11-19_claude_takes_over_gpt_root_lane.md),
[lane](../lanes/claude.md)). This adds the review step to
[one main, integrated by one lane](2026-10-16_main_only_integration.md).

## Amendment (2026-12-29 11:04 KST)

2026-12-29 11:04 KST 사용자 결정: 기존 Claude 대신 Dot이 `main` 통합·CI·커밋·푸시의 단일 담당자가 된다. 여러 독립 대화 세션으로 작업을 분리하고 기존 one-main·한 편집자·독립 리뷰·실행 검증·사용자 의미 판정·작업물 보존 규칙은 그대로 유지한다. 기존 후보와 작성자 검증 결과를 보존하며 다른 진행 중인 작업을 강제로 종료하지 않는다.
