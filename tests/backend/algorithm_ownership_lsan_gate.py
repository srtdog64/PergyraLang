#!/usr/bin/env python3
"""Registered algorithm compiler/ownership regression gate (Linux, no skips).
Native C/LLVM are the output oracle; every admitted self-host artifact must
pass exact-output execution AND real ASan/UBSan/LSan (detect_leaks=1).
LLVM is emitted to a verified object by llc; its runtime/link is sanitized
and LSan observes heap allocations. Generated LLVM IR is not ASan-instrumented.
A calibration that cannot detect leaks is an infrastructure FAILURE.
"""
import argparse
import hashlib
import json
import os
from pathlib import Path
import re
import subprocess
import sys
import time
import formal_element_copy_stage1_contract as formal_stage1
import formal_element_copy_stage2_contract as formal_stage2
import string_window_regression_contract as string_window

def sha(data):
    return hashlib.sha256(data).hexdigest()

def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--root", type=Path, required=True)
    parser.add_argument("--native", type=Path, default=Path("bin/pgy"))
    parser.add_argument("--driver", type=Path, default=Path("bin/pgy-self-driver"))
    parser.add_argument("--work", type=Path, required=True)
    parser.add_argument("--gcc", default="gcc")
    parser.add_argument("--llc", default="llc")
    parser.add_argument("--scope", choices=("algorithms", "inout-literal-copy", "map-payload-copy", "formal-element-copy-stage1", "formal-element-copy-stage2", "string-window"),
                        default="algorithms")
    args = parser.parse_args()
    if sys.platform != "linux":
        parser.error("real Linux LeakSanitizer required; unsupported platform is not a pass")
    root = args.root.resolve()
    native = (root / args.native).resolve()
    driver = (root / args.driver).resolve()
    work = args.work
    if work.is_absolute() or not work.parts or work.parts[0] != ".tmp" or ".." in work.parts:
        parser.error("work must be a fresh relative .tmp directory")
    out = root / work
    if out.exists():
        parser.error("work must not exist")
    out.mkdir(parents=True)
    manifest = root / "tests/fixtures/algorithm_regression_manifest.json"
    receipt = {
        "schema": "pergyra.algorithm-regression-lsan-result.v1",
        "success": False,
        "scope": args.scope,
        "native_sha": sha(native.read_bytes()),
        "driver_sha": sha(driver.read_bytes()),
        "registry_sha": sha(manifest.read_bytes()) if manifest.is_file() else None,
        "machine_manifest_sha": None,
        "llvm_scope": "llc object + sanitized runtime/link; LSan real heap checker; generated IR access not ASan-instrumented",
        "calibration": {},
        "rows": {},
        "failures": [],
    }
    def checkpoint():
        (out / "receipt.json").write_text(json.dumps(receipt, indent=2) + "\n")
    checkpoint()

    sanitizer = ["-fsanitize=address,undefined", "-fno-omit-frame-pointer"]
    cflags = [
        "-std=c11", "-O0", "-g", "-fwrapv", "-fno-strict-aliasing",
        "-D_POSIX_C_SOURCE=200809L", "-D_XOPEN_SOURCE=700",
        "-D_DEFAULT_SOURCE", "-DPGY_RUNTIME_MAX_FILE_BYTES=2147483647u",
        "-Isrc", "-Isrc/runtime", "-pthread",
    ]
    env = os.environ.copy()
    for key in ("LD_PRELOAD", "LD_LIBRARY_PATH", "ASAN_OPTIONS",
                "UBSAN_OPTIONS", "LSAN_OPTIONS", "LSAN_SUPPRESSIONS"):
        env.pop(key, None)
    env["ASAN_OPTIONS"] = "detect_leaks=1:halt_on_error=1:exitcode=86"
    env["UBSAN_OPTIONS"] = "halt_on_error=1:print_stacktrace=1"
    # Not a suppression: ignore stale stack/register roots in this process-exit
    # gate. All algorithm results must be released, not merely stack-reachable.
    env["LSAN_OPTIONS"] = "exitcode=87:use_stacks=0:use_registers=0"
    receipt["sanitizer_options"] = {
        k: env[k] for k in ("ASAN_OPTIONS", "UBSAN_OPTIONS", "LSAN_OPTIONS")
    }
    if args.scope == "string-window":
        env.pop("PGY_NATIVE_PIPELINE", None)
        env["PGY_SELF_DRIVER_BIN"] = str(driver)
        env["PGY_DEBUG_PIPELINE_TIMING"] = "1"

    def run(folder, label, command, artifact=None):
        cmd = list(map(str, command))
        (folder / (label + ".command.json")).write_text(json.dumps(cmd) + "\n")
        if artifact is not None and artifact.exists():
            raise RuntimeError("refuse stale artifact: " + str(artifact))
        started = time.monotonic()
        try:
            p = subprocess.run(cmd, cwd=root, env=env, capture_output=True, timeout=180)
            status, stdout, stderr = p.returncode, p.stdout, p.stderr
        except subprocess.TimeoutExpired as e:
            status, stdout, stderr = 124, e.stdout or b"", e.stderr or b""
        except OSError as e:
            status, stdout, stderr = 127, b"", str(e).encode()
        (folder / (label + ".stdout")).write_bytes(stdout)
        (folder / (label + ".stderr")).write_bytes(stderr)
        (folder / (label + ".exit")).write_text(str(status) + "\n")
        row = {
            "status": status,
            "stdout_sha": sha(stdout),
            "stderr_sha": sha(stderr),
            "seconds": round(time.monotonic() - started, 3),
        }
        if artifact is not None:
            row["artifact_sha"] = sha(artifact.read_bytes()) if artifact.is_file() else None
        return status, stdout, stderr, row

    def successful(result, artifact=False):
        return result[0] == 0 and (not artifact or bool(result[3].get("artifact_sha")))

    def failure(kind, case, leg):
        receipt["failures"].append({"kind": kind, "case": case, "leg": leg})
        checkpoint()

    def infrastructure_fatal(stderr):
        lower = stderr.lower()
        return b"leaksanitizer has encountered a fatal error" in lower or b"ptrace" in lower

    def execute_kind(result, expected):
        if infrastructure_fatal(result[2]):
            return "lsan_infrastructure_failure"
        if b"LeakSanitizer: detected memory leaks" in result[2]:
            return "memory_leak"
        if b"AddressSanitizer" in result[2] or b"runtime error:" in result[2]:
            return "memory_or_undefined_behavior"
        if result[0] != 0:
            return "execution_failed"
        if result[1] != expected or result[2]:
            return "stdout_or_stderr_mismatch"
        return None

    driver_manifest = driver.with_name(driver.name + '.machine-layer-manifest.json')
    if not driver_manifest.is_file():
        failure('toolchain_failure', 'installed-driver', 'missing machine manifest')
        return 1
    receipt['machine_manifest_sha'] = sha(driver_manifest.read_bytes())
    for command in (args.gcc, args.llc):
        tool = run(out, Path(command).name + '-version', [command, '--version'])
        if tool[0] != 0:
            failure('toolchain_failure', 'toolchain', command)
            return 1
    checkpoint()

    # Real positive+negative LeakSanitizer calibration, no user code.
    cal = out / "calibration"
    cal.mkdir()
    cal_source = cal / "ownership.c"
    cal_source.write_text(
        "#include <stdlib.h>\n"
        "#ifndef DELIBERATE_LEAK\n#define DELIBERATE_LEAK 0\n#endif\n"
        "int main(void) {\n"
        "  unsigned char *p = malloc(37); if (!p) return 99;\n"
        "  *(volatile unsigned char *)p = 1;\n"
        "  if (!DELIBERATE_LEAK) free(p);\n"
        "  return 0;\n"
        "}\n"
    )
    for leaked in (False, True):
        label = "leaked" if leaked else "freed"
        exe = cal / (label + ".exe")
        build = run(cal, label + ".build",
                    [args.gcc, *cflags, *sanitizer, "-no-pie",
                     "-DDELIBERATE_LEAK=" + str(int(leaked)), cal_source, "-o", exe], exe)
        receipt["calibration"][label + ".build"] = build[3]
        if not successful(build, True):
            failure("lsan_infrastructure_failure", "calibration", label + ".build")
            return 1
        run_result = run(cal, label + ".run", [exe])
        receipt["calibration"][label + ".run"] = run_result[3]
        if leaked:
            ok = (run_result[0] == 87 and not run_result[1]
                  and b"LeakSanitizer: detected memory leaks" in run_result[2]
                  and b"37 byte(s)" in run_result[2]
                  and not infrastructure_fatal(run_result[2]))
        else:
            ok = run_result[0] == 0 and not run_result[1] and not run_result[2]
        if not ok:
            failure("lsan_infrastructure_failure", "calibration", label + ".run")
            print("FAIL: LeakSanitizer calibration did not observe the required result", file=sys.stderr)
            return 1
    # Independently calibrate the exact LLVM-object + sanitizer-link route.
    # No IR sanitizer attribute is needed for malloc/free interception.
    for leaked in (False, True):
        label = "llvm-leaked" if leaked else "llvm-freed"
        ir, obj, exe = cal / (label + ".ll"), cal / (label + ".o"), cal / (label + ".exe")
        ir.write_text(
            "declare ptr @malloc(i64)\n"
            "declare void @free(ptr)\n"
            "define i32 @main() {\n"
            "entry:\n  %p = call ptr @malloc(i64 37)\n"
            "  %nil = icmp eq ptr %p, null\n"
            "  br i1 %nil, label %failed, label %ok\n"
            "failed:\n  ret i32 99\n"
            "ok:\n  store volatile i8 1, ptr %p\n"
            + ("" if leaked else "  call void @free(ptr %p)\n")
            + "  ret i32 0\n}\n"
        )
        compiled = run(cal, label + ".object", [args.llc, "-filetype=obj",
                       "-relocation-model=pic", ir, "-o", obj], obj)
        receipt["calibration"][label + ".object"] = compiled[3]
        if not successful(compiled, True):
            failure("lsan_infrastructure_failure", "calibration", label + ".object")
            return 1
        build = run(cal, label + ".build",
                    [args.gcc, "-g", "-O0", *sanitizer, "-no-pie", obj, "-o", exe], exe)
        receipt["calibration"][label + ".build"] = build[3]
        if not successful(build, True):
            failure("lsan_infrastructure_failure", "calibration", label + ".build")
            return 1
        run_result = run(cal, label + ".run", [exe])
        receipt["calibration"][label + ".run"] = run_result[3]
        if leaked:
            ok = (run_result[0] == 87 and not run_result[1]
                  and b"LeakSanitizer: detected memory leaks" in run_result[2]
                  and b"37 byte(s)" in run_result[2]
                  and not infrastructure_fatal(run_result[2]))
        else:
            ok = run_result[0] == 0 and not run_result[1] and not run_result[2]
        if not ok:
            failure("lsan_infrastructure_failure", "calibration", label + ".run")
            return 1
    receipt["calibration"]["verified"] = True
    checkpoint()

    # Exact registration: adding a folder without its output and hash receipt,
    # deleting a registered folder, or editing either file fails the gate.
    try:
        registry = json.loads(manifest.read_text())
        if registry.get("schema") != "pergyra.algorithm-regression.v1":
            raise ValueError("invalid algorithm registry schema")
        entries = {}
        for row in registry["fixtures"]:
            name = row["case"]
            if not re.fullmatch(r"algo_[a-z0-9_]+", name) or name in entries:
                raise ValueError("invalid or duplicate algorithm case: " + str(name))
            entries[name] = row
        case_root = root / "tests/cases/backend_compare"
        discovered = {p.name for p in case_root.glob("algo_*") if p.is_dir()}
        if not entries or set(entries) != discovered:
            raise ValueError("algorithm registry differs from discovered fixture directories")
        inputs = {}
        for name, row in entries.items():
            folder = case_root / name
            src, expected_path = folder / "main.pgy", folder / "expected.stdout"
            if folder.is_symlink() or src.is_symlink() or expected_path.is_symlink():
                raise ValueError("algorithm fixture cannot be a symlink: " + name)
            source, expected = src.read_bytes(), expected_path.read_bytes()
            if sha(source) != row["source_sha256"] or sha(expected) != row["expected_stdout_sha256"]:
                raise ValueError("algorithm fixture bytes drifted: " + name)
            inputs[name] = (src.relative_to(root), expected, row)
    except (OSError, ValueError, KeyError, TypeError) as exc:
        failure("registry_failure", "registry", str(exc))
        print("FAIL:", exc, file=sys.stderr)
        return 1

    # Separate exact contract regression; never add or remove algorithm inventory
    # entries, and never accept an arbitrary input path for executable testing.
    if args.scope == "inout-literal-copy":
        name = "inout_borrowed_then_copy"
        src = Path("tests/self_hosted/parity/fixture/collection_field_lifetime/"
                   "inout_borrowed_then_copy_negative.pgy")
        expected = b"2\n"
        pin = {
            "source_sha256": "adad457c7770fb9d3b421c0e5ba75280301dfd11440c8e6baefdf456835059d8",
            "expected_stdout_sha256": sha(expected),
        }
        if (root / src).is_symlink() or not (root / src).is_file() or sha((root / src).read_bytes()) != pin["source_sha256"]:
            failure("registry_failure", name, "contract source bytes drifted")
            return 1
        inputs = {name: (src, expected, pin)}
    elif args.scope == "map-payload-copy":
        folder = Path("tests/self_hosted/parity/fixture/map_payload_copy")
        map_cases = (
            ("map_payload_copy_original", "original.pgy",
             "9d8f8f8cc035d1437ec71d33b109db848799a35479fe6f15906ec5f7cc6dada4", b"ab"),
            ("map_payload_copy_renamed", "renamed.pgy",
             "5b374c335b8092688bf16b282078e765299098783b79371596553a2cca9dd27d", b"hello world"),
        )
        inputs = {}
        for name, filename, source_sha, expected in map_cases:
            src = folder / filename
            if (root / folder).is_symlink() or (root / src).is_symlink() or not (root / src).is_file() or sha((root / src).read_bytes()) != source_sha:
                failure("registry_failure", name, "map contract source bytes drifted")
                return 1
            pin = {"source_sha256": source_sha, "expected_stdout_sha256": sha(expected)}
            inputs[name] = (src, expected, pin)
    elif args.scope == "formal-element-copy-stage1":
        try:
            inputs = formal_stage1.inputs(root)
        except (OSError, ValueError, KeyError, TypeError) as exc:
            failure("registry_failure", "formal-element-copy-stage1", str(exc))
            return 1
    elif args.scope == "formal-element-copy-stage2":
        try:
            inputs = formal_stage2.inputs(root)
        except (OSError, ValueError, KeyError, TypeError) as exc:
            failure("registry_failure", "formal-element-copy-stage2", str(exc))
            return 1
    elif args.scope == "string-window":
        try:
            inputs = string_window.inputs(root)
            receipt["string_window_contract_sha"] = sha(Path(string_window.__file__).read_bytes())
        except (OSError, ValueError, KeyError, TypeError) as exc:
            failure("registry_failure", "string-window", str(exc))
            return 1
    # Runtime objects used by native oracle (plain) and LSan self-host legs.
    native_rt = out / "native-runtime.o"
    self_rt = out / "sanitized-runtime.o"
    for label, rt, san in (("native-runtime", native_rt, []),
                           ("sanitized-runtime", self_rt, sanitizer)):
        result = run(out, label, [args.gcc, *cflags, *san, "-DPGY_LLVM_ENABLED",
                                "-c", "src/runtime/pgy_runtime_lib.c", "-o", rt], rt)
        receipt[label] = result[3]
        if not successful(result, True):
            failure("toolchain_failure", "runtime", label)
            return 1
    checkpoint()

    for name in sorted(inputs):
        src, expected, pin = inputs[name]
        folder = out / name
        folder.mkdir()
        rel = folder.relative_to(root)
        row = {
            "source_sha": pin["source_sha256"],
            "expected_stdout_sha": pin["expected_stdout_sha256"],
            "native_oracle_ready": False, "legs": {}, "pass": False,
        }
        if args.scope == "formal-element-copy-stage1":
            row["formal_stage1_mode"] = pin.get("formal_stage1_mode")
        if args.scope == "formal-element-copy-stage2":
            row["formal_stage2_mode"] = pin["formal_stage2_mode"]
        receipt["rows"][name] = row
        checkpoint()
        before = len(receipt["failures"])

        def leg(label, cmd, artifact=None):
            result = run(folder, label, cmd, artifact)
            row["legs"][label] = result[3]
            checkpoint()
            return result

        def build(label, kind, artifact, sanitized):
            exe = folder / (label + ".exe")
            san = sanitizer if sanitized else []
            if kind == "c":
                result = leg(label + ".build", [args.gcc, "-x", "c", *cflags,
                    *san, "-no-pie", artifact, "-o", exe, "-lm"], exe)
            else:
                obj = folder / (label + ".o")
                result = leg(label + ".object", [args.llc, "-filetype=obj",
                    "-relocation-model=pic", artifact, "-o", obj], obj)
                if not successful(result, True):
                    failure("llvm_object_failure", name, label)
                    return None
                rt = self_rt if sanitized else native_rt
                result = leg(label + ".build", [args.gcc, "-g", "-O0", *san,
                    "-no-pie", obj, rt, "-pthread", "-lm", "-o", exe], exe)
            if not successful(result, True):
                failure("artifact_build_failure", name, label)
                return None
            return exe

        def stage1_require_self_refusal():
            commands = (
                ("source-MIR.refuse", [driver, "--emit-mir-json-verified", src, "-o", rel/"source.mir.json"], folder/"source.mir.json"),
                ("source-C.refuse", [driver, "--emit-c-artifact-verified", src, rel/"source.c"], folder/"source.c"),
                ("default-C.refuse", [driver, src], None),
                ("source-LLVM.refuse", [driver, "--emit-source-llvm-ir-verified", src, "-o", rel/"source.ll"], folder/"source.ll"),
            )
            for label, command, artifact in commands:
                q = leg(label, command, artifact)
                if not formal_stage1.self_refused(name, src, q, artifact):
                    failure("formal_stage1_semantic_refusal_mismatch", name, label)
            row["compile_only_selfhost"] = True
            row["pass"] = before == len(receipt["failures"])
            checkpoint()
        # No self-host generated program runs before fresh native C+LLVM
        # agree with the committed exact stdout for that fixture.
        nc, nl = folder / "native.c", folder / "native.ll"
        cn = leg("native-C.emit", [native, "--native-pipeline", src,
                                  "--emit-c", "-o", nc], nc)
        ln = leg("native-LLVM.emit", [native, "--native-pipeline", src,
                                     "--emit-llvm", "-o", nl], nl)
        if pin.get("formal_stage1_mode") == "native-refused":
            nm = leg("native-MIR.refuse", [native, "--native-pipeline", "--mir-json", src])
            for label, q, artifact in (("native-C", cn, nc), ("native-LLVM", ln, nl), ("native-MIR", nm, None)):
                if not formal_stage1.native_refused(name, q, artifact):
                    failure("formal_stage1_native_refusal_mismatch", name, label)
            row["native_compile_only"] = True
            stage1_require_self_refusal()
            continue
        if not (successful(cn, True) and successful(ln, True)):
            failure("native_oracle_refused", name, "native.emit")
            continue
        ce, le = build("native-C", "c", nc, False), build("native-LLVM", "llvm", nl, False)
        if ce is None or le is None:
            continue
        cr, lr = leg("native-C.run", [ce]), leg("native-LLVM.run", [le])
        if any(q[0] != 0 or q[1] != expected or q[2] for q in (cr, lr)):
            failure("native_oracle_mismatch", name, "native.run")
            continue
        row["native_oracle_ready"] = True
        checkpoint()
        if pin.get("formal_stage1_mode") == "outside":
            stage1_require_self_refusal()
            continue

        mir, sc, sl = folder / "source.mir.json", folder / "source.c", folder / "source.ll"
        dc, rc, rl = folder / "default.c", folder / "raw.c", folder / "raw.ll"
        m = leg("source-MIR.emit", [driver, "--emit-mir-json-verified", src,
                                   "-o", mir.relative_to(root)], mir)
        c = leg("source-C.emit", [driver, "--emit-c-artifact-verified", src,
                                 sc.relative_to(root)], sc)
        l = leg("source-LLVM.emit", [driver, "--emit-source-llvm-ir-verified", src,
                                    "-o", sl.relative_to(root)], sl)
        default = leg("default-C.emit", [driver, src])
        if default[0] == 0 and default[1]:
            dc.write_bytes(default[1])
            row["default_c_artifact_sha"] = sha(default[1])
        routes = [("source-C", "c", sc, successful(c, True)),
                  ("source-LLVM", "llvm", sl, successful(l, True)),
                  ("default-C", "c", dc, default[0] == 0 and dc.is_file())]
        mir_ready = successful(m, True)
        if args.scope == "string-window" and mir_ready:
            try:
                doc = json.loads(mir.read_bytes())
                if not isinstance(doc, dict) or doc.get("schema") != "pgy.mir.v1":
                    raise ValueError("not canonical MIR schema")
            except (OSError, ValueError, UnicodeError) as exc:
                failure("string_window_mir_invalid", name, str(exc))
                mir_ready = False
        if mir_ready:
            rawc = leg("raw-C.emit", [driver, "--mir-json-backend=c",
                                    mir.relative_to(root), "-o", rc.relative_to(root)], rc)
            rawl = leg("raw-LLVM.emit", [driver, "--mir-json-backend=llvm",
                                       mir.relative_to(root), "-o", rl.relative_to(root)], rl)
            routes.extend([("raw-C", "c", rc, successful(rawc, True)),
                           ("raw-LLVM", "llvm", rl, successful(rawl, True))])
        else:
            failure("selfhost_source_mir_refused", name, "source-MIR")
        if args.scope == "formal-element-copy-stage1":
            try:
                if not successful(m, True):
                    raise ValueError("missing canonical MIR")
                doc = json.loads(mir.read_bytes())
                index = pin["formal_stage1_index"]
                landing = formal_stage1.check_landing(doc, src, index)
                row["formal_stage1_landing"] = landing
                row["formal_stage1_rejected_controls"] = formal_stage1.check_copy_controls(
                    doc, src, index, landing)
                if name == "original":
                    # Same expression, written Clone. Its runtime routes are
                    # measured independently by the cleanup stress suite.
                    explicit = folder / "explicit.mir.json"
                    q = leg("explicit-MIR.control", [driver, "--emit-mir-json-verified",
                            formal_stage1.EXPLICIT, "-o", explicit.relative_to(root)], explicit)
                    if not successful(q, True):
                        raise ValueError("missing explicit Clone control")
                    row["explicit_source_sha"] = formal_stage1.EXPLICIT_SHA
                    row["explicit_landing"] = formal_stage1.check_landing(
                        json.loads(explicit.read_bytes()), formal_stage1.EXPLICIT, index, inferred=False)
                for flag, original in (("c", rc), ("llvm", rl)):
                    replay = folder / ("raw.replay." + ("c" if flag == "c" else "ll"))
                    q = leg("raw-" + flag + ".replay", [driver, "--mir-json-backend="+flag,
                           mir.relative_to(root), "--verify-reuse", "-o", replay.relative_to(root)], replay)
                    if not (successful(q, True) and original.is_file() and replay.read_bytes()==original.read_bytes()):
                        raise ValueError("raw replay mismatch: "+flag)
                if not all(p.is_file() and p.stat().st_size > 0 for p in (sc, dc, rc, sl, rl)):
                    raise ValueError("one of five required artifacts missing")
                if sc.read_bytes()!=dc.read_bytes() or sl.read_bytes()!=rl.read_bytes():
                    raise ValueError("source/default C or source/raw LLVM artifact mismatch")
                row["formal_stage1_source_raw_c_equal"] = sc.read_bytes()==rc.read_bytes()
                if not row["formal_stage1_source_raw_c_equal"]:
                    failure("formal_stage1_direct_artifact_mismatch", name, "source/default/raw C")
            except (OSError, ValueError, KeyError, TypeError, IndexError) as exc:
                failure("formal_stage1_canonical_landing_failure", name, str(exc))
            checkpoint()
            if before != len(receipt["failures"]):
                continue
        if args.scope == "formal-element-copy-stage2":
            try:
                if not successful(m, True):
                    raise ValueError("missing canonical MIR")
                row["formal_stage2_landing"] = formal_stage2.check_landing(
                    mir, pin["formal_stage2_index"], pin["formal_stage2_mode"])
                source_replay = folder / "source.replay.mir.json"
                q = leg("source-MIR.replay", [driver, "--emit-mir-json-verified", src,
                        "--verify-reuse", "-o", source_replay.relative_to(root)], source_replay)
                if not (successful(q, True) and source_replay.read_bytes()==mir.read_bytes()):
                    raise ValueError("source MIR replay mismatch")
                for flag, original in (("c", rc), ("llvm", rl)):
                    replay = folder / ("raw.replay." + ("c" if flag == "c" else "ll"))
                    q = leg("raw-" + flag + ".replay", [driver, "--mir-json-backend="+flag,
                            mir.relative_to(root), "--verify-reuse", "-o", replay.relative_to(root)], replay)
                    if not (successful(q, True) and original.is_file() and replay.read_bytes()==original.read_bytes()):
                        raise ValueError("raw replay mismatch: "+flag)
                if not all(f.is_file() and f.stat().st_size > 0 for f in (sc, dc, rc, sl, rl)):
                    raise ValueError("one of five required artifacts missing")
                row["formal_stage2_source_raw_equal"] = (
                    sc.read_bytes()==dc.read_bytes()==rc.read_bytes() and sl.read_bytes()==rl.read_bytes())
                if not row["formal_stage2_source_raw_equal"]:
                    raise ValueError("source/default/raw C or source/raw LLVM mismatch")
                if name in ("named", "explicit"):
                    for mode, payload in formal_stage2.forged_payloads(root,mir):
                        forged=folder/(mode+".forged.mir.json")
                        if forged.exists():
                            raise ValueError("stale forged graph")
                        forged.write_bytes(payload)
                        for flag, ext in (("c","c"),("llvm","ll")):
                            outcomes=[]
                            for replay in (False,True):
                                label="forged."+mode+"."+flag+(".replay" if replay else "")
                                artifact=folder/(label+"."+ext)
                                cmd=[driver,"--mir-json-backend="+flag,forged.relative_to(root)]
                                if replay:cmd.append("--verify-reuse")
                                q=leg(label,cmd+["-o",artifact.relative_to(root)],artifact)
                                if q[0]!=1 or artifact.exists():
                                    raise ValueError("forged graph admitted: "+label)
                                outcomes.append(q[:3])
                            if outcomes[0]!=outcomes[1]:
                                raise ValueError("forged verify-reuse refusal drift: "+mode+"."+flag)
            except (OSError, ValueError, KeyError, TypeError, IndexError) as exc:
                failure("formal_stage2_canonical_landing_failure", name, str(exc))
                checkpoint()
                continue
            checkpoint()
        if args.scope == "string-window":
            # The direct LLVM source route must consume the same verified MIR.
            # Source/default C can still be a distinct legacy materialization;
            # check behavior on every route rather than require raw-C bytes.
            try:
                if not mir_ready or not all(p.is_file() and p.stat().st_size > 0 for p in (sc, dc, rc, sl, rl)):
                    raise ValueError("one of five required artifacts missing")
                original_mir_sha = m[3]["artifact_sha"]
                if sha(mir.read_bytes()) != original_mir_sha or sl.read_bytes() != rl.read_bytes():
                    raise ValueError("canonical MIR mutated or source/raw LLVM artifact mismatch")
                row["string_window_source_raw_llvm_equal"] = True
                row["string_window_source_raw_c_equal"] = sc.read_bytes() == rc.read_bytes()
                for target, original in (("c", rc), ("llvm", rl)):
                    replay = folder / ("raw.replay." + ("c" if target == "c" else "ll"))
                    q = leg("raw-" + target + ".replay", [driver, "--mir-json-backend=" + target,
                           mir.relative_to(root), "--verify-reuse", "-o", replay.relative_to(root)], replay)
                    if not successful(q, True) or replay.read_bytes() != original.read_bytes():
                        raise ValueError("raw replay mismatch: " + target)
                if sha(mir.read_bytes()) != original_mir_sha:
                    raise ValueError("raw replay mutated canonical MIR")
            except (OSError, ValueError, KeyError, TypeError) as exc:
                failure("string_window_artifact_contract_failure", name, str(exc))
            checkpoint()
            # Verify the public launcher too. The source artifacts can reuse
            # the strict direct artifact execution only with exact bytes.
            public_c, public_ll = folder / "public.c", folder / "public.ll"
            pc = leg("public-source-C.emit", [native, src, "--verbose",
                     "--emit-c", "-o", public_c.relative_to(root)], public_c)
            pl = leg("public-source-LLVM.emit", [native, src, "--backend=llvm",
                     "--emit-llvm", "-o", public_ll.relative_to(root)], public_ll)
            for label, kind, q, artifact, direct in (
                    ("public-source-C", "c", pc, public_c, sc),
                    ("public-source-LLVM", "llvm", pl, public_ll, sl)):
                log = q[1] + q[2]
                if not successful(q, True) or b"[pipeline timing]" in log:
                    failure("string_window_public_projection_failure", name, label)
                    continue
                if kind == "c" and (str(driver).encode() not in log
                        or b"--emit-c-artifact-verified" not in log):
                    failure("string_window_public_route_unproved", name, label)
                    continue
                same = direct.is_file() and artifact.read_bytes() == direct.read_bytes()
                row[label + "_direct_bytes_equal"] = same
                if same:
                    # The required five-route sanitizer execution below proves
                    # this exact emitted artifact too.
                    continue
                if kind == "llvm":
                    failure("string_window_public_llvm_artifact_mismatch", name, label)
                    continue
                # Legitimate distinct C materialization must execute its own
                # emitted bytes with the same sanitizer and independent oracle.
                exe = build(label, kind, artifact, True)
                if exe is not None:
                    problem = execute_kind(leg(label + ".run", [exe]), expected)
                    if problem:
                        failure(problem, name, label + ".run")
                    else:
                        row[label + "_exact_lsan"] = True
            public_default = folder / "public-default-c.exe"
            q = leg("public-default-C.compile", [native, src, "--verbose", "--backend=c",
                    "-o", public_default.relative_to(root)], public_default)
            log = q[1] + q[2]
            if (not successful(q, True) or b"[pipeline timing]" in log
                    or str(driver).encode() not in log
                    or b"--emit-c-artifact-verified" not in log
                    or public_default.read_bytes()[:4] != b"\x7fELF"):
                failure("string_window_public_default_compile_failure", name, "public-default-C")
            else:
                q = leg("public-default-C.run", [public_default])
                if q[0] != 0 or q[1] != expected or q[2]:
                    failure("string_window_public_default_output_mismatch", name, "public-default-C")
                else:
                    row["public_default_C_exact_output"] = True
            checkpoint()
        # These exact registered scalar and caller-owned array sources have a
        # verified current-source direct claim, rather than legacy reconstruction.
        if name in ("algo_circuit_breaker_retry", "algo_token_bucket_limiter",
                     "algo_inout_empty_array_growth", "algo_inout_literal_text_growth",
                     "algo_z_manacher_inout"):
            scalar_exact = (all(p.is_file() and p.stat().st_size > 0 for p in (sc, dc, rc, sl, rl))
                            and sc.read_bytes() == dc.read_bytes() == rc.read_bytes()
                            and sl.read_bytes() == rl.read_bytes())
            row["scalar_direct_source_raw_equal"] = scalar_exact
            if not scalar_exact:
                failure("scalar_direct_artifact_mismatch", name, "source/default/raw")
            checkpoint()
        # The two exact current-source Map loan copy witnesses must use the
        # same emitted direct artifact; a legacy fallback is a failure.
        if args.scope == "map-payload-copy":
            map_exact = (all(p.is_file() and p.stat().st_size > 0 for p in (sc, dc, rc, sl, rl))
                         and sc.read_bytes() == dc.read_bytes() == rc.read_bytes()
                         and sl.read_bytes() == rl.read_bytes())
            row["map_direct_source_raw_equal"] = map_exact
            if not map_exact:
                failure("map_direct_artifact_mismatch", name, "source/default/raw")
            checkpoint()
        # Every available self-host route executes real LSan; a refusal is a
        # failure, not an exemption. No known-refusal or sanitizer suppression.
        for label, kind, artifact, emitted in routes:
            if not emitted:
                failure("selfhost_artifact_refused", name, label)
                continue
            exe = build(label, kind, artifact, True)
            if exe is None:
                continue
            result = leg(label + ".run", [exe])
            problem = execute_kind(result, expected)
            if problem:
                failure(problem, name, label + ".run")
            else:
                row[label + "_exact_lsan"] = True
            checkpoint()
        row["pass"] = (before == len(receipt["failures"]) and len(routes) == 5
                       and all(row.get(label + "_exact_lsan") for label, _, _, _ in routes))
        checkpoint()

    receipt["success"] = (receipt["calibration"].get("verified")
                         and set(receipt["rows"]) == set(inputs)
                         and all(row["pass"] for row in receipt["rows"].values())
                         and not receipt["failures"])
    checkpoint()
    print(json.dumps({"success": receipt["success"], "fixtures": len(inputs),
                      "failures": receipt["failures"], "receipt": str(out / "receipt.json")}))
    return 0 if receipt["success"] else 1

if __name__ == "__main__":
    sys.exit(main())
