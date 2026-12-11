# Integrated Intent bootstrap at aeb467054

Observed 2026-12-12 KST in a detached Linux verification copy at
`aeb467054f19a4326a256f58b4db71da9652ec8f`. The native and installed
driver binaries match the [fixed replay](2026-12-12_intent_clause_fixed_drv2.md).
The bootstrap and focused gates ran on this checked-out commit.

| Gate | Observed result |
|---|---|
| Codegen seed bootstrap | `gen1.c` and `gen2.c` match at 130,851 lines, SHA-256 `e24bbd0d0caca4d927d83e2c01626a2eca19afaf33ce221a69f9c34177124f1c`. The seed gates passed with 19 native source warnings and zero errors. |
| Native oracle | Emitted and compiled 836,510 lines of C, with 29 native source warnings and zero errors. |
| Full driver MIR | The native and seed drivers emitted byte-identical MIR, 380,416,607 bytes, SHA-256 `e8f0a40e7201b514fdbd2d84496c338939319008fbf0c8d519dca6f1e20c8d83`. Peak RSS was 5,526,132 KiB for the seed and 9,017,368 KiB for the oracle. |
| Integrated MIR consumer | `gen2 == gen3` at 236,396 lines, SHA-256 `8456ebd523598646c19de258367ef666dc0f1b91a6a0fe853a264c45e61f9429`. Both ordinary MIR-to-C passes consumed the full verified input. |
| Installed execution gates | The source-to-C Intent action, legacy Intent execution and its 49 refusal checks, record Array ABI, and C/LLVM subject/zone state under ASan/LSan passed. The cell transfer kernel passed 46 checks across both MIR producers and both backends. |

The full bootstrap receipt records 16 phases in 1,708.428 s within the
1,800 s integration deadline. Native oracle source emission took 740.313 s.
The integrated run and its profile receipt are under
`/root/pgy-intent-core-20261211.DSvqMK/intent-clause-final/commit-verify.dtmBeX`.

The follow-up at `7553f4ac74eb848a98466f888a0000781ebaecb7` registers the
existing `SelfMirInstructionLocalRefRowsAttachLane` projection and aligns the
Intent missing-expression check with instruction graph admission. The Rocq
SoT model, SoT edge gate, documentation gate, and Intent phase carrier gate
passed with the follow-up. The initial edge failure reproduced on
`a2253cd94` before adding the registration. There are 80 authorities and
147 derived carriers.

The [fixed DRV-2 replay](2026-12-12_intent_clause_fixed_drv2.md) still refuses
record-field collection writes on both general backends. The local checkpoints
are unpublished. [Current remote revision and CI](../state/main.md)
