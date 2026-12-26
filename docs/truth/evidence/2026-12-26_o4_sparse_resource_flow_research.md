# O4 sparse resource-flow research 쨌 2026-12-26 KST

**OPEN, synthetic only.** The isolated experiments below do not prove
PergyraLang ownership semantics, establish production speed, or close
O4. No compiler source, regression fixture, or CI gate was changed.

## Conditional model

A finite powerset of absent, owned, borrowed, static, discharged,
forwarded, and error alternatives has union as its join. Error is
absorbing and is not hidden by a guard. Transfer distributivity
(114,688 pairs), monotonicity (15,309 comparable pairs), and guard
distributivity (2,097,152 pairs) were checked exhaustively.
The projection retains entry, exit, events, guard endpoints,
branches and merges. Only unguarded one-predecessor/one-successor
identity chains may be omitted; skipped states reconstruct exactly
from their retained predecessor. Unreachable identity cycles remain
bottom. The model excludes cross-resource relational predicates,
alias/loan identity, nonlocal call effects, and widening.

## Experimental receipts

The first Python solver matched dense in/out states on 400
deterministic random graphs; evaluation counts fell 38,267 ??26,912.
Guarded owned/borrowed/static alternatives, forwarding, iterative
loop SCC, double-drop, and borrowed-drop negatives passed.
But full projection and reconstruction were slower overall:
linear 7.080 ??9.048 ms, branch-loop 8.155 ??11.583 ms, high-event
2.028 ??3.267 ms. All spreads exceeded 20%.

A shared skeleton then cached resource-specific adjacency and queried
retained observations. On 150 random graphs 횞 2 initial masks,
observed states and full reconstruction matched the dense oracle.
The standalone C port (UCRT64 GCC 16.1.0, `-std=c11 -O2 -Wall -Wextra -Werror`)
matched the same synthetic controls and checksums.

| Five-query control | Dense evaluations | Shared evaluations |
|---|---:|---:|
| 650 nodes 횞 8 resources, linear | 26,000 | 680 |
| 650 횞 8, branch/loop | 26,000 | 2,360 |
| 250 횞 6, high-event | 7,500 | 7,440 (7,500 adaptive dense) |

Python warm single-query cached dense ??shared medians were
1.571 ??0.053 ms (linear) and 1.684 ??0.161 ms (branch/loop),
with spreads at most 18.3%; cold/repeated measurements were unstable.
In the C experiment, seven alternating samples 횞 500 batches
used Windows QPC with checked checksum and volatile accumulation.
Most spreads exceeded 20%; one stable linear cold five-query pair
was 0.112461 ??0.010975 ms (dense ??adaptive; spreads 9.1%/14.0%).
Branch cold five queries 0.156469 ??0.023898 ms was unstable, and
high-event fallback cost 0.039948 ??0.043920 ms. No general speed
claim follows. RSS was not measured.

Scratch source and receipt SHA-256 pins (not repository fixtures):

| Artifact | Source SHA-256 | Receipt SHA-256 |
|---|---|---|
| Python projection | `345e19cb46fffe816db151ec1614e0a1637e9df4653291665654ba1a697c156f` | `8074c721eabfdeb246b6d7e0c43f5142ecab45466a6fc91961b0990638a9d716` |
| Python shared skeleton | `12d6811f8a8fbbe6f54216215c5101cf6461ff914f58155318a524f1d5851e65` | `1438aabe525a229dd9d03a30b49e88f0eb9ff96417be12efadfa7fc211ca9d49` |
| C shared skeleton | `5debe5cf0ad4493066b0522ac85af29b8234f934ac0f903905f63cef2857b372` | `dd0a2934c4bf6f1003a9b24149c032f078c3b1795976c7169db5d2a27fcff781` |

## Production gate

Seal routine CFG identity, call occurrence identity, typed ownership
facts, edge guards, merge and refusal observations before projection.
Keep unknown calls, alias/loan effects, relational guards and unproved
transfers dense. Preserve first refusal and reconstructible facts;
absence of proof is not identity. Preselect dense at high event
density. Require exact real AIR/MIR dense-oracle parity, frozen DRV-2
C and LLVM, sanitizer and SoT gates on the same published SHA.
Measure alternating real compiler cold/warm wall and RSS before
claiming an optimization. O4 remains OPEN.
