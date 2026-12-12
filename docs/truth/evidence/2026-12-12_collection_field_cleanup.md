# DRV-2 collection receiver and lifetime replay · 2026-12-12 KST

## Reproduction

Local dirty candidate on `sa-scan-reuse` at
`482f72075db54c3f2ffeb372896367a65dd0b7b3`. Linux working directory
`/root/pgy-ownership-drv2-20261212.zLHlbh/current`. The release build used
`tests/self_hosted/parity/driver/self_host_compiler_build.sh` with a private
output directory and driver. All 2,538 source graph entries were checked
against the Windows checkout. This build took 194.43 s and 5,647,956 KiB
peak RSS. The C compilation logged 231 discarded-qualifier warnings.

| Input or output | SHA-256 |
|---|---|
| Native launcher | `4af7f56148972d958d39cabcc649622024f9be7388e24a901c689ea617c9e99e` |
| Codegen seed | `d0f3f1af79a77e9843ee8fffdcc3d9a6425c338732f8dab25f12310d9454e942` |
| Source graph | `d9a694fd3edf58ba6bd8bb22391475b597d7976057156cda6bdc1390ee480407` |
| Generated driver C | `f77231f129fe031794be94c7dd639f7022ecb18c3a3c320bcff91c5ca3a7dcda` |
| Installed driver `bin/driver-rel11` | `db48dd8d1e14bb7f9d0b356588e4610c7a071ba487d2de0d9de0befc03d62426` |

From the [fixed source root](../decisions/2026-12-12_fixed_drv2_intent_clause_mir.md)
verify the specified MIR digest, then run the following with a fresh output
directory. Both processes used the original 14 GiB and 1,800 s limits.

```sh
timeout 1800 prlimit --as=15032385536 -- "$driver" --mir-json-backend=c .tmp/intent-clause/current.mir.json -o "$out/gen.c"
timeout 1800 prlimit --as=15032385536 -- "$driver" --mir-json-backend=llvm .tmp/intent-clause/current.mir.json -o "$out/gen.llvm"
```

Both exited 1 without publishing output. The verified plan reported
`program_readiness=30`. C took 64.54 s and 3,783,896 KiB, LLVM 72.67 s
and 3,783,704 KiB. See `rel11-{c,llvm}.log` and the adjacent time files
one directory above the Linux working directory.

## Diagnostic measurements

Scratch copies of the generated C collected each operation's first failing
predicate, then stopped before emission. The input has 8,905 routines and
143,998 instructions. A routine ordinal does not measure remaining work.
The initial collection expression census found 109 ArrayPushOwnedString
and 9 MapSet sites across 21 routines. After receiver, transfer, lifetime
and argument changes, terminal admission passed and the 82,072-operation
scan reported only the two calls identified in the
[handoff](../state/collection_field_cleanup.md). The initial expression
count and the operation count cover different predicates.

Further probes called downstream predicates independently on the refused
plan. They cannot establish production reachability, a total refusal count
or backend parity. The logs are local scratch artifacts.

- `post9-c.log` and `post10-c.log` observed a successful Array<String>
  boundary and 38 failed String result transfers in 24 callers of 16
  callees. MirObjectStringFactAtBounds accounted for 12, JsonStringLiteral
  for 10 and SelfMirDeclarationRawReturnType for 3. Fresh and borrowed
  return paths require an all-exit result lifetime and release proof.
- `loan11-c.log` found 11 distinct uses in the cell loan closure. After
  tying payload bindings to the matched operand, `loan13-c.log` found 4
  distinct uses in 3 iterations. Routines 8846 and 8847 pass the outcome
  to a readiness call at graphs 124462 and 124473 and return it at graphs
  124464 and 124475. The trace ended in the cell Clone frame refusal.
  Check outcome ownership through both return paths with the Intent owner.
- `array12-c.log` and `loan13-c.log` identified 41 release sites in 11
  routines. At 34 sites the initializer test encountered a value phi
  with no expression. Seven others return through graphs 2118 and 2171.
  Returning a live field and dropping it on a disjoint branch requires
  proof of the actual paths and the result's retirement.

## Focused execution

With the release driver above, the component gate passed all 2,716 cap
requests. The record storage sharing guard passed, including the new
`parity/ownership/collection_field_cleanup_owner.sh` suite. Its 21
positive programs ran through verified MIR, C and LLVM with output checks,
ASan, leak detection and UBSan. Twenty also matched native C. Native
rejects `loop_generation` at the empty birth with state 9, block 2,
binding 30 on both targets. Its expected self-host output is checked
directly. Seven rejected sources and 13 rejected projections preserved
the previous output. The enclosing record suite still records three
known leaks of 32, 160 and 24 bytes among its seven native neighbours.

The first payload control with a by-value enum formal reached a separate
unproved array result owner. The final two controls isolate a local
match with independent and borrowed payloads. The former now executes
on both targets and the latter retains the frame refusal. The formal
case remains open. Record field array ABI passed after restoring the
existing diagnostic. Its wrapped result leak-check exclusion still applies.
Subject Clone, aggregate storage retirement, collection replacement
(including ten mutation pairs), Int array readonly references, owned
String array terminal flow and synchronous Zone execution passed.
Logs use prefixes `rel11gate-` and `more11-`.

An earlier release before the match change
(`fec46767c7301627865047b7bf1ed4f370082db98154d54f1b9e7060c9606c4a`)
passed mutation receiver, alternative and callee identity, String array
cleanup facts, bare retired returns, HashMap runtime and signature checks,
and public and native sealed-input controls with six repaired-digest
mutations and restoration. Its component run exceeded the C expression
line cap by one. The later component run above passed. The semantic probes
checked owned generation order (5 positive and 10 negative) and statement
prefix lifetime (2 positive and 12 negative) per backend.

Two wider controls remain open. The owned String argument source run
timed out once and then native rejected `nary_field_positive.pgy` line 5
before driver execution. The owned String call result `fresh-transform`
control lacked a retirement row for routine 0 local 1 on both backends
with the previous and modified drivers. All four kept the output intact.
No publication, bootstrap comparison or CI run is represented here.
