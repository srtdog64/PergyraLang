# Owned String push receipt regression

The `sanitizers-linux` job for `588f13191` reproduced a missing-receipt
regression. The returned Array<String> lifetime gate removed the push
receipt from the `Forward` call-result fixture. C emission accepted the
modified MIR. [GitHub job](https://github.com/srtdog64/PergyraLang/actions/runs/47069428035/job/144140931160)

The correction limits the CFG-derived explicit push effect to the
String-transfer singleton birth class. The CFG already validates the typed
singleton definition and receiver identity. An owned push on a call result
still requires its operation receipt.

The Pergyra-built test driver SHA-256 was
`cc8ac684cc755653ae06237c6970a03b30024db0c208b830b6324ffeb239e15b`.
It was installed from C artifact SHA-256
`e98db496618d985959dfb7dbcc204260d9c29a144aab35c591cf1301f23b257f`.

- The component contract and installed source smoke passed.
- The returned Array<String> gate passed on C and LLVM, including missing
  push, wrong callee, exit cleanup and field replacement checks.
- The exact inout field restoration gate passed on C and LLVM, including
  its invalid MIR control.
- The explicit owned-push singleton still emitted and ran on both backends
  with ASan and LSan, producing `header: ownership check done`. Clang warned
  that the generated C places a declaration after a label.

The [previous fixed-input replay](2026-12-03_drv2_owned_push_replay.md)
identified the next refusal at 3817. This record covers the regression and
the focused correction checks.
