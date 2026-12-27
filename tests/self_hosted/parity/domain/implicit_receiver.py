"""Check implicit host calls through verified MIR and native and self-hosted C/LLVM."""

import argparse
import json
import os
from pathlib import Path
import subprocess


GAME = """func StateLabel() -> Int { return 85; }
subject Scout {
    var rank: Int;
    func StateLabel(self) -> Int { return rank + 1; }
    func Summary(self) -> Int { return StateLabel(); }
}
world Campaign {
    shared day: Int;
    func CombatRoll(self, seed: Int) -> Int { return day + seed; }
    func RollChoice(self) -> Int {
        let pulse = CombatRoll(2);
        return pulse + CombatRoll(3);
    }
}
func Main() -> Void {
    let scout: Scout = Scout(3);
    let campaign: Campaign = Campaign(4);
    Log(scout.Summary());
    Log(campaign.RollChoice());
    Log(StateLabel());
}
"""

CALLABLE = """subject Scout {
    var rank: Int;
    func StateLabel(self) -> Int { return rank + 1; }
    func Summary(self, StateLabel: func(Int) -> Int) -> Int { return StateLabel(2); }
}
func Id(n: Int) -> Int { return n; }
func Main() -> Void { let a: Scout = Scout(3); Log(a.Summary(Id)); }
"""


def execute(command, output=None, refusal=False):
    args = [arg.as_posix() if isinstance(arg, Path) else arg for arg in command]
    if output is not None and output.exists():
        raise AssertionError(f"Stale output {output}")
    result = subprocess.run(args, capture_output=True, timeout=120)
    diagnostic = (result.stdout + result.stderr).decode(errors="replace")
    if result.returncode != (1 if refusal else 0):
        raise AssertionError(f"{args} exited {result.returncode}: {diagnostic[:1200]}")
    if output is not None and (output.exists() if refusal else
                               not output.is_file() or not output.stat().st_size):
        raise AssertionError(f"Unexpected artifact state for {args}: {diagnostic[:1200]}")
    return result


def check_calls(document, owner, method, callee, expected):
    caller, = (row for row in document["routines"] if row.get("owner") == owner and row["name"] == method)
    target, = (row for row in document["routines"] if row.get("owner") == owner and row["name"] == callee)
    count = 0
    for block in caller["blocks"]:
        for operation in block["instructions"]:
            nodes = (operation.get("expr0_graph") or {}).get("nodes", [])
            for call in nodes:
                if call["kind"] != "call":
                    continue
                head = nodes[call["left"]]
                if (call["call_target_kind"] != "member" or head["kind"] != "member_access"
                        or call["call_target_syntax_id"] != target["source_syntax_id"]
                        or call["call_target_name"] != f"{owner}_{callee}"):
                    raise AssertionError((method, call))
                receiver = nodes[head["left"]]
                if (receiver["text"] != "self" or receiver["binding_kind"] != "formal_parameter"
                        or receiver["binding_ordinal"] != 0
                        or receiver["binding_syntax_id"] != caller["params"][0]["source_syntax_id"]):
                    raise AssertionError((method, receiver))
                count += 1
    if count != expected:
        raise AssertionError((method, count, expected))


def verify(driver, source, path):
    path.write_text(source, encoding="utf-8", newline="\n")
    output = path.with_suffix(".mir.json")
    execute([driver, "--emit-mir-json-verified", path, "-o", output], output)
    return json.loads(output.read_text(encoding="utf-8-sig"))


def emit(driver, backend, path, output, refusal=False):
    if backend == "c":
        cmd = [driver, "--emit-c-artifact-verified", path, output]
    else:
        cmd = [driver, "--emit-source-llvm-ir-verified", path, "-o", output]
    return execute(cmd, output, refusal)


def check_output(binary):
    result = execute([binary.resolve()])
    if result.stdout.replace(b"\r\n", b"\n") != b"4\n13\n85\n" or result.stderr:
        raise AssertionError((binary, result.stdout, result.stderr))


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("native", type=Path)
    parser.add_argument("driver", type=Path)
    parser.add_argument("out", type=Path)
    parser.add_argument("--runtime", type=Path)
    args = parser.parse_args()
    out, native, driver = args.out, args.native.resolve(), args.driver.resolve()
    out.mkdir(parents=True, exist_ok=False)
    game = out / "game.pgy"
    document = verify(driver, GAME, game)
    check_calls(document, "Scout", "Summary", "StateLabel", 1)
    check_calls(document, "Campaign", "RollChoice", "CombatRoll", 2)

    shadow = verify(driver, CALLABLE, out / "parameter.pgy")
    summary, = (row for row in shadow["routines"] if row["name"] == "Summary")
    call, = (node for node in summary["blocks"][0]["instructions"][0]["expr0_graph"]["nodes"]
             if node["kind"] == "call")
    if (call["call_target_kind"] != "direct" or call["call_target_name"] != "StateLabel"
            or call["call_target_syntax_id"] != summary["params"][1]["source_syntax_id"]):
        raise AssertionError(("callable parameter", call))

    nested = GAME.replace("return StateLabel();",
                          "if rank < 0 { let StateLabel: Int = 8; return StateLabel; } return StateLabel();")
    check_calls(verify(driver, nested, out / "scope.pgy"), "Scout", "Summary", "StateLabel", 1)
    base = GAME[GAME.index("subject Scout"):GAME.index("world Campaign")] + """
func Main() -> Void { let scout: Scout = Scout(3); Log(scout.Summary()); }
"""
    builtin = base.replace("StateLabel", "Max").replace("return Max();", "return Max(2, 8);")
    reserved = verify(driver, builtin, out / "reserved.pgy")
    summary, = (row for row in reserved["routines"] if row["name"] == "Summary")
    call, = (node for node in summary["blocks"][0]["instructions"][0]["expr0_graph"]["nodes"]
             if node["kind"] == "call")
    if call["call_target_kind"] != "direct" or call["call_target_syntax_id"] != 0:
        raise AssertionError(("reserved builtin", call))
    ordinary = verify(driver, base.replace("StateLabel", "ArrayLength"), out / "ordinary.pgy")
    check_calls(ordinary, "Scout", "Summary", "ArrayLength", 1)

    gcc = os.environ.get("PGY_SELFHOST_CC", "gcc")
    clang = os.environ.get("PGY_SELFHOST_CLANG", "clang")
    runtime = args.runtime or out / "runtime.o"
    if not args.runtime:
        execute([clang, "-DPGY_LLVM_ENABLED", "-Isrc", "-Isrc/runtime", "-c",
                 "src/runtime/pgy_runtime_lib.c", "-o", runtime], runtime)
    for backend in ("c", "llvm"):
        command = [native, "--native-pipeline", f"--backend={backend}", "--opt=dev"]
        binary = out / f"native-{backend}.exe"
        execute([*command, game, "-o", binary], binary)
        check_output(binary)
        artifact = out / ("game.c" if backend == "c" else "game.ll")
        emit(driver, backend, game, artifact)
        binary = out / f"self-{backend}.exe"
        if backend == "c":
            build = [gcc, "-std=c11", "-D_DEFAULT_SOURCE", "-fwrapv", "-fno-strict-aliasing",
                     "-Isrc", "-Isrc/runtime", "-x", "c", artifact]
        else:
            build = [clang, "-x", "ir", artifact, "-x", "none", runtime]
        execute([*build, "-pthread", "-lm", "-o", binary], binary)
        check_output(binary)
        for name, replacement, code in [
            ("arity", "return StateLabel(1);", "call_arity_mismatch"),
            ("shadow", "let StateLabel: Int = 8; return StateLabel();", "undefined_function"),
        ]:
            source = out / f"{name}-{backend}.pgy"
            source.write_text(GAME.replace("return StateLabel();", replacement), encoding="utf-8")
            binary = out / f"native-{name}-{backend}.exe"
            execute([*command, source, "-o", binary], binary, refusal=True)
            failure = emit(driver, backend, source, out / f"{name}.{backend}", refusal=True)
            if f"Code: {code}".encode() not in failure.stdout + failure.stderr:
                raise AssertionError((name, backend, failure.stdout, failure.stderr))
    print("implicit receiver: verified identities, native and self-host C/LLVM, refusals PASS")


if __name__ == "__main__":
    main()
