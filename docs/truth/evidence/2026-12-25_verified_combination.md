# 2026-12-25 — verified combination and remaining scale/ownership gaps

Date of observation: 2026-12-25–26 KST. This is a run record, not a new V1
closure decision. Exact revision and workflow identities distinguish push CI,
PR synthetic CI, historical fixed replay, and unpublished candidate tests.

## Published integration and CI

| PR | Main merge | Push CI | Actual result |
|---|---|---|---|
| [#4](https://github.com/srtdog64/PergyraLang/pull/4) | `4c9e537e` | [51664208796](https://github.com/srtdog64/PergyraLang/actions/runs/51664208796) | 33 success, macOS capacity cancelled |
| [#6](https://github.com/srtdog64/PergyraLang/pull/6) | `4fe11b7e` | [51680953500](https://github.com/srtdog64/PergyraLang/actions/runs/51680953500) | 34 success, none skipped |
| [#5](https://github.com/srtdog64/PergyraLang/pull/5) | `5056459e` | [51700384367](https://github.com/srtdog64/PergyraLang/actions/runs/51700384367) | 33 success, macOS capacity cancelled |
| [#7](https://github.com/srtdog64/PergyraLang/pull/7) | `24191329` | [51731716151](https://github.com/srtdog64/PergyraLang/actions/runs/51731716151) | 34 success, none skipped |
| [#8](https://github.com/srtdog64/PergyraLang/pull/8) | `01ad360a9be95ee9226da2f7e0010d2e6c2f6ba3` | [51757201087](https://github.com/srtdog64/PergyraLang/actions/runs/51757201087) | 34 success, none skipped |
| [#9](https://github.com/srtdog64/PergyraLang/pull/9) | `ceb96d72a9fa78e96e6eb7fe9fe0362a4499ea2b` | [51766895675](https://github.com/srtdog64/PergyraLang/actions/runs/51766895675) | 33 success, macOS capacity cancelled; overall failure |
| [#10](https://github.com/srtdog64/PergyraLang/pull/10) | `cce152559ae394598c354edc63bfaea356298315` | [51795148961](https://github.com/srtdog64/PergyraLang/actions/runs/51795148961) | 28 success, 7 cancelled (capacity and newer main concurrency); no code failure inferred |

External follow-up `e25cd5552dc6fe3a739b8f1b1779b21202bc2553`
(tree `4de6f23273464bdaa59491dfb7aee02fecdb5337`) added six registered
test-only pairs: BFS/Prim, bracket/RPN, edit-distance/LIS, N-Queens/subset-sum,
sieve/modular, and Z/Manacher. The prior 28 registry rows and separate inout
contract were unchanged. All 34 source/stdout pins matched actual local bytes.
Registry SHA-256 `9afa6c0b71825bbe19713fd2083c802d9d6f7237c7bb2c32fcaf804d40b4da8e`.
[Main CI 51798719484](https://github.com/srtdog64/PergyraLang/actions/runs/51798719484)
completed 35/35 actual success, none skipped, including allocated macOS and
final fixed-point join. The prior PR #10 main run cancellation explicitly
cited higher-priority `ci-refs/heads/main` concurrency.

### Hosted 34 + 1 LSan on e25cd555

[Actual job 160153789932](https://github.com/srtdog64/PergyraLang/actions/runs/51798719484/job/160153789932)
and [artifact 17855099250](https://github.com/srtdog64/PergyraLang/actions/runs/51798719484/artifacts/17855099250):
both exact calibrated scopes passed. All 34 algorithms and 1 pinned inout
literal-copy contract passed the source C/default C/source LLVM/raw C/raw
LLVM exact LSan flags and the native oracle comparison; 850 + 25 legs
returned status 0, no failures. Algorithm receipt SHA-256
`68ba1666ea1d3905827fd6bdd7edf70f32d0b65f612890271bda08a9bf642052`;
inout receipt SHA-256
`67a31a9f937b57007b73fd3ccd5e24ff70e52dbca58111c5ffb6292421e6916a`.
Real LSan uses exit 87, use_stacks=0, use_registers=0; generated LLVM IR
access is not ASan-instrumented. This is scoped hosted evidence, not
global leak freedom.

The second external follow-up `39c81a47a3f05fe37df479a2452c0c37f253808d`
(tree `c105fe5d6b41f5a0d9c079555535b753a9cab7eb`) is current main.
Its exact 14 test-only paths (+472/-0) add six registered source/stdout
pairs: bipartite matching, bridges/articulation, BST operations,
heapsort/counting sort, Huffman/intervals, LCS/coin change. All prior
34 manifest entries are unchanged and all 40 source/stdout pins match
actual local bytes. Registry SHA-256
`098b9c74bf2167eccf44b7ab0e7aab312e3b32944ed366e80d88d876d13ad23f`.
The pinned inout contract is unchanged. [New main CI 51810126013](https://github.com/srtdog64/PergyraLang/actions/runs/51810126013)
was in progress at 01:03 KST; hosted 40 + 1 and full current main push
success are pending.

A capacity or supersession cancellation is not a code failure, but is not a fully green push.
PR #10 was merged by normal verified merge at 22:51 KST: parents
`ceb96d72a9fa78e96e6eb7fe9fe0362a4499ea2b` and
`e3c193a582d40c722b47482a297b21fb44eea1c5`, tested tree
`0e8ca094fb763554632168de5ccfdb65d18ce705`. The distinct synthetic merge
`0fd646b82ce4e73ef4f7fa01bf73ac09a5742c47` had the same parents and tree;
[PR run 51788167928](https://github.com/srtdog64/PergyraLang/actions/runs/51788167928)
finished 35/35 success, including actual seed bootstrap, native oracle and
fixed-point join, toolchain and all 20 comparison shards, sanitizers and
allocated macOS. Local canonical `D:/PergyraLang` fast-forwarded to the
published merge, clean; all 28 prior untracked algorithm source bytes
were verified equal to the incoming tracked blobs before backup and move.

### Narrow verified integration scopes

These summaries describe the individual PR body receipts, not a current
whole-language or like-sized corpus claim.

- #4: heap-owned String result projection, primitive HashMap named key
  snapshot, and operation-owned StringConcat retirement after Array<String>
  set copy. 13 focused and 1,255 cap checks; 2,446 runtime and 697 compile-only
  cases; BOTH 1,802 vs 1,803 was an output-order-only variation with unchanged
  artifacts, no deterministic regression or new negative publication.
- #5: exact returned-formal transfer/discard refusal, typed kept-reference
  fallback refusal, fresh enum payload retirement and shallow-alias own
  reader boundary. BOTH 1,805 vs 1,802 (two deterministic gains plus order
  variation); negative BOTH 64→54. Final corrected tree `fac8f36d`, branch
  ancestor and physical enum suppression control; 71 O4 compile-only rows
  include 43 native-refused source rejects, 20 native-valid both emit, seven
  MIR refusals and one both-backend refusal.
- #6: native-only mapped nominal contextual None correction, 42 focused,
  13 exact MIR controls, 13,729 unit checks with zero failures. Older
  source-context native C emission 32,191 errors→0; not fresh main proof.
- #7: exact returned-formal authority, retained nominal backing/Option
  alias refusals, Int→Long and inout reader/loan. Raw both 1,805→1,807,
  three deterministic gains and one ordering-only loss; 856 compile-only
  false BOTH 55→49 and MIR 174→166, zero new. Final tree `41130922`;
  full MIR/gen2 C/GCC and native C locally passed.
- #8: candidate tree `ea082fb9`, 2,446 runtime and 856 native-refused
  compile-only rows, BOTH comparable 1,807/2,280. See open scale and timing.
- #9: candidate tree `bfe929c6`, 72 controls; 856 negative compile-only
  MIR 166→164, C/LLVM/BOTH 49→47 (exactly two removed, no new admission):
  `tests/cases/function_param_flow_summary/array_local_owned_push_use_after_drop_invalid.pgy`
  and `tests/cases/function_param_flow_summary/array_result_owned_use_after_drop_invalid.pgy`.
  Comparable corpus 2,279, no deterministic gain/loss; the prior timing HOLD remained.

### Strict algorithm ownership gate on PR #10

[Actual job 160112371677](https://github.com/srtdog64/PergyraLang/actions/runs/51788167928/job/160112371677)
and [evidence artifact 17850387192](https://github.com/srtdog64/PergyraLang/actions/runs/51788167928/artifacts/17850387192):
ZIP SHA-256 `26898e3251ffaf96a7dfb890fe74a8e7080fefd456014c76747de0218d11d316`,
3,014 valid members. Separate calibrated scopes: all 28 registered algorithms
and one pinned inout literal-copy contract; both success true, failures empty.
Native C/LLVM and source C/default C/source LLVM/raw C/raw LLVM matched exact
expected stdout and status 0 for each fixture. Known leak exit 87 and known
freed exit 0 in both calibrations. LLVM generated IR itself is not access-ASan
instrumented; real LSan heap checking applies through the sanitized
runtime/link. Algorithm JSON SHA-256
`51a6049f8c30df01682ebb27e3fb44625b203fc89b824e2792d7582aea22ee03`;
inout JSON SHA-256
`6ec638afbecee8903d4849cb1cb750a562c8b40ce730080fe3da2de780d19fe8`.
Earlier R4 PR run had 24 fixtures with leak failures in both source/default C
(48 events) and one LRU source admission failure; no wrong-output claim
for those refusal/leak cases. R5 repaired them on the exact same original 28
algorithm sources. This is strict scoped LSan evidence, not general leak freedom.

Local R5 compiler-source MIR SHA-256
`8748a1e267cfdb42695dc966cd85088dc60a333bfc4cb3be1fe1125dd213b703`
emitted (3m26.160s), gen2 C artifact 35,414,063 bytes SHA-256
`c1dfa16e972de44c80f87e20a5be36f2de1b056337d8d2a551ca4e5b3185b379`
(10m38.472s; exit 0), 29 fixtures × 6 emitted artifacts all exact R4 bytes,
zero emission failures. These are measured local source-scale artifacts,
not new fixed DRV-2 timing or a matched-host speedup.

## Open scale and timing

PR #8 reports two compiler-source-scale LLVM emission attempts, both killed
with SIGKILL/exit 137, maximum observed HWM **8,270,776 KiB**, no artifact.
Cause not established. PR #9 and #10 do not add a successful full
compiler-source-scale LLVM artifact. This is not the historical 377 MB
frozen DRV-2 replay; that replay succeeded at `dd8683aeb`, but no fresh
frozen replay or whole-corpus census has been recorded for current `39c81a47`.

The 30 s HOLD is case 2373:
`tests/cases/raw_view_ownership/node_projection_probe.pgy`, source SHA-256
`72483f9795133f477a83c63197e61c264a36a886e111caabf8966ef77958c1ed`.
PR #8 first raw C timed out (124), raw LLVM emitted and ran with -6 equal to
native; same-bound retry both timed out. At 120 s, C 32.620s / LLVM 35.766s.
PR #9 raw both timed out (124), 120 s retries C 29.938s / LLVM 26.505s,
same C artifact prefix `1cc11997`, LLVM `2161a7eb`, empty stdout and -6
status equal native. Supplement receipt hashes PR #8
`a9bfddab819e2ed9a5377aeb30e3465e67d190230a3a6131b198b73891c8526a`,
PR #9
`451c864f8c335d9f67dce2e90df278787daf2484a854fff7bc0f691b87b715d5`.
These bounded retries demonstrate native-equivalent behavior, not closure
of the original time budget and not an algorithm wrong-output finding.

## Private hard-memory controls

Not yet published on main. Fresh compile-first, native-admitted three
positive algorithms, independent expected outputs, each seven execution
legs exact: buddy arena generation, Robin Hood string table (in-place
growth), and persistent ref-counted tree (automatic final cleanup).
Local ASan/UBSan C and runtime scope, generated LLVM access not instrumented,
LSan off locally: 21/21 exact, strict hosted LSan for these three is pending.
Buddy: 96 pressure cycles, 67 allocations and 67 retirements; persistent:
32 branches checksum 692, 139 slots all logically retired; Robin Hood:
64 live keys, delete/reinsert/grow, sum 37,667.
Source SHA-256: buddy `88fc6421af09901b6c6279bf8fa5866788b9d21dec3f99d3a4f6ad51e84194e6`,
Robin Hood `3ae21fed99b2f073774c1387360e46f62645ff0d69c55cc31b15e69f41282bd5`,
persistent `2be7767f66f58744ae674611c60ffe097b021f2312e5c77533cf0e27a1fd583c`.
Runtime receipt SHA-256 `6c183975efffe5e7da9c08c681c4c1d0fc4470df50eba1ee2160736228f53714`.

Original persistent explicit-drop source (SHA-256
`5bb2e9572ede68cfd82bdc1c8b2de4a4134746ba88380d2d63ae8cb636420d3e`)
is refused by all native compile routes, but currently admitted by five
self-host emission routes and source MIR. It was **never executed**. Native
diagnostic line 167:27: ArrayDropOwnedStrings requires preserved array
storage; debug failure flags descriptor=0, elements=1 mean descriptor
preserved, owned-element preservation **unproved**, not proven invalid
ownership. Keep as compile-only negative and fix typed proof, not a source
path exemption. The original Robin Hood descriptor-rebind variant is refused
by native and self-host, also compile-only.

Other unpublished narrow proofs: ordinary scalar current-source direct C
scope migrated 10 cases, scalar-only exact 20 controls/118 emitted legs and
9/9 genuine source/raw authority diagnostics both native and seed. Map loan
copy current-source witness passed two positives, 15/15 source/raw authority
diagnostics, direct source/default/raw C equality and source/raw LLVM equality;
physical five retirement categories in C/LLVM, 16/16 including suppressed
retirement controls. No real hosted LSan for Map scope yet. Neither claim is
published main coverage or global source-of-truth closure.
