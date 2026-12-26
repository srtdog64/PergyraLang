#!/usr/bin/env python3
"""Linux standalone transaction and identity gate under genuine ASan/UBSan/LSan."""
import hashlib
import json
import os
from pathlib import Path
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[2]
HERE = Path(__file__).resolve().parent / "type_registry_transaction_probes"
MANIFEST = HERE / "cases.json"
COUNTS = {"primitive": 4, "generic": 5, "slot": 4, "tuple": 7,
          "constructed": 9, "function-pr25": 7, "nominal-overlay": 4,
          "nominal-direct": 33, "identity": 1, "concurrent": 1, "sizeof": 1}
SUPPLEMENTAL = {"identity", "concurrent", "sizeof"}
OWNERS = ["src/semantic/" + p for p in (
    "type_system.c", "type_system_identity.c", "type_system_slot.c",
    "type_system_tuple.c", "type_system_function.c",
    "type_checker/type_checker_host_overlay.c")]
BASE = ["gcc", "-std=c11", "-O0", "-g", "-D_POSIX_C_SOURCE=200809L",
        "-D_XOPEN_SOURCE=700", "-D_DEFAULT_SOURCE", "-ffunction-sections",
        "-fdata-sections", "-fno-omit-frame-pointer",
        "-fsanitize=address,undefined", "-fno-sanitize-recover=all",
        "-Isrc", "-Isrc/semantic"]
LINK = ["-Wl,--gc-sections", "-pthread"]
WRAP = ["-Wl,--wrap=malloc,--wrap=calloc,--wrap=realloc"]


def require(cond, reason):
    if not cond:
        raise SystemExit("[type-registry-transaction] FAIL " + reason)


def run(argv, expected_out, expected_err, env, what):
    try:
        result = subprocess.run(argv, cwd=ROOT, env=env, timeout=90,
                                stdout=subprocess.PIPE, stderr=subprocess.PIPE)
    except (OSError, subprocess.TimeoutExpired) as exc:
        raise SystemExit(f"[type-registry-transaction] FAIL {what}: {exc}") from exc
    if (result.returncode != 0 or result.stdout != expected_out or
            result.stderr != expected_err):
        print(f"[type-registry-transaction] FAIL {what} rc={result.returncode}")
        print("argv:", repr(argv))
        print("expected stdout:", repr(expected_out))
        print("expected stderr:", repr(expected_err))
        print("actual stdout:", repr(result.stdout[-16384:]))
        print("actual stderr:", repr(result.stderr[-16384:]))
        raise SystemExit(1)


def calibrate(work, env):
    # Existing exact 37-byte freed/leaked witness from
    # tests/backend/algorithm_ownership_lsan_gate.py. The calibration is
    # independent of constructor observations; the fixture source is reused
    # verbatim and is not counted among the 76 regression legs.
    source = Path(work) / "ownership-calibration.c"
    source.write_text(
        "#include <stdlib.h>\n"
        "#ifndef DELIBERATE_LEAK\n#define DELIBERATE_LEAK 0\n#endif\n"
        "int main(void) {\n"
        "  unsigned char *p = malloc(37); if (!p) return 99;\n"
        "  *(volatile unsigned char *)p = 1;\n"
        "  if (!DELIBERATE_LEAK) free(p);\n"
        "  return 0;\n"
        "}\n", encoding="utf-8")
    for leaked in (False, True):
        exe = str(Path(work) / ("leaked" if leaked else "freed"))
        # Same sanitizer route, no PIE for the existing calibration witness.
        run(BASE + ["-no-pie", "-DDELIBERATE_LEAK=" + str(int(leaked)),
                    str(source), "-o", exe], b"", b"", env, "calibration compile")
        if not leaked:
            run([exe], b"", b"", env, "calibration freed")
            continue
        try:
            test = subprocess.run([exe], cwd=ROOT, env=env, timeout=90,
                                  stdout=subprocess.PIPE, stderr=subprocess.PIPE)
        except (OSError, subprocess.TimeoutExpired) as exc:
            raise SystemExit(f"LSan calibration infrastructure failure: {exc}") from exc
        require(test.returncode == 87 and not test.stdout and
                b"LeakSanitizer: detected memory leaks" in test.stderr and
                b"37 byte(s)" in test.stderr and
                b"ptrace" not in test.stderr.lower() and
                b"leaksanitizer has encountered a fatal error" not in test.stderr.lower(),
                "LSan calibration missing exact 37-byte positive control")
    print("[type-registry-transaction] LSan freed/leaked calibration passed")

def main():
    require(os.name == "posix" and os.uname().sysname == "Linux",
            "Linux sanitizer toolchain required")
    cases = json.loads(MANIFEST.read_text(encoding="utf-8"))
    require(set(cases) == set(COUNTS), "fixture inventory drift")
    require(set(p.name for p in HERE.glob("*.c")) ==
            {v["source"] for v in cases.values()}, "probe source inventory drift")
    env = os.environ.copy()
    for key in ("LD_PRELOAD", "LD_LIBRARY_PATH", "ASAN_OPTIONS",
                "UBSAN_OPTIONS", "LSAN_OPTIONS", "LSAN_SUPPRESSIONS"):
        env.pop(key, None)
    env.update(ASAN_OPTIONS="detect_leaks=1:halt_on_error=1:exitcode=86",
               LSAN_OPTIONS="exitcode=87:use_stacks=0:use_registers=0",
               UBSAN_OPTIONS="print_stacktrace=1:halt_on_error=1")
    # Existing Linux sanitizer job independently runs its witness, compiler
    # corpus/leak checks and unit battery BEFORE this additional step.
    # Never use the cloud replay's detect_leaks=0 for this hosted clean probe.
    total = 0
    with tempfile.TemporaryDirectory(prefix="pgy-type-registry-transaction-") as work:
        calibrate(work, env)
        for name, count in COUNTS.items():
            case = cases[name]
            path = HERE / case["source"]
            require(path.parent == HERE and path.name == name + ".c",
                    f"bad probe path {name}")
            require(hashlib.sha256(path.read_bytes()).hexdigest() == case["sha256"],
                    f"probe hash drift {name}")
            if name == "nominal-direct":
                expected_args = [(str(mode), str(target)) for mode in range(7)
                                 for target in range(4)] + [(str(mode), "0")
                                                          for mode in range(7, 12)]
            elif name in SUPPLEMENTAL:
                expected_args = [()]
            else:
                expected_args = [(str(target),) for target in range(count)]
            require(len(case["legs"]) == count and
                    [tuple(x["argv"]) for x in case["legs"]] == expected_args,
                    f"missing, duplicate or reordered leg {name}")
            # The identity and concurrent fixtures include type_system.c
            # directly to exercise the private saturating generation clock.
            if name == "identity":
                owners = ["src/semantic/type_system_identity.c",
                          "src/semantic/type_system_function.c"]
                wrappers = ["-Wl,--wrap=calloc,--wrap=free"]
            elif name == "concurrent":
                owners = ["src/semantic/type_system_identity.c"]
                wrappers = []
            elif name == "sizeof":
                owners, wrappers = [], []
            else:
                owners, wrappers = OWNERS, WRAP
            exe = str(Path(work) / name)
            run(BASE + [str(path)] + owners + wrappers + LINK + ["-o", exe],
                b"", b"", env, "compile " + name)
            for leg in case["legs"]:
                run([exe] + leg["argv"], leg["stdout"].encode("utf-8"),
                    leg["stderr"].encode("utf-8"), env,
                    "run " + name + " " + " ".join(leg["argv"]))
                total += 1
            print(f"[type-registry-transaction] {name}: {count}/{count}")
    require(total == 76, "total inventory drift")
    print("[type-registry-transaction] PASS 73 allocation + 3 identity/concurrency/ABI "
          "legs, ASan/UBSan/LSan required")


if __name__ == "__main__":
    main()
