"""Hosted Windows typed-write runtime contract, no self-host or carried-ID claim."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import stat
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[2]
REPARSE = stat.FILE_ATTRIBUTE_REPARSE_POINT
NORMAL = b"err OpenFailed\nerr OpenFailed\nerr ResolveFailed\nok true\n"
ABSENT = b"err ResolveFailed\n" * 4
OUTSIDE = b"err ResolveFailed\n"

def need(value, reason):
    if not value:
        raise RuntimeError(reason)

def sha(data):
    return hashlib.sha256(data).hexdigest()

def is_reparse(path):
    return bool(path.lstat().st_file_attributes & REPARSE)

def ordinary_dir(path):
    return path.is_dir() and not is_reparse(path)

def seed(base, junction=False):
    root = base / "root"
    (root / "open-failure-dir").mkdir(parents=True, exist_ok=False)
    outside = base / "outside"
    outside.mkdir()
    need(ordinary_dir(root) and ordinary_dir(outside) and not list(outside.iterdir()),
         "nonempty or nonordinary scratch")
    if junction:
        link = root / "outside-link"
        need(not link.exists() and outside.resolve().parent == base.resolve(),
             "junction target is not the runner-owned sibling")
        # cmd receives only freshly generated absolute scratch paths with no
        # metacharacters. Never create a link to an existing external path.
        for path in (link, outside):
            need(not any(ch in str(path) for ch in '&|<>^%!\r\n"'),
                 "unsupported scratch path for mklink")
        # Unquoted drive paths with forward slashes are parsed by mklink
        # as switches (e.g. D:/a/...). Normalize both path operands.
        native_paths = [str(path).replace("/", "\\") for path in (link, outside)]
        cmd = [os.environ["COMSPEC"], "/d", "/c", "mklink", "/J", *native_paths]
        result = subprocess.run(cmd, capture_output=True, timeout=30)
        need(result.returncode == 0 and is_reparse(link) and
             link.resolve() == outside.resolve() and not list(outside.iterdir()),
             "required junction creation/identity failed: " + result.stderr.decode(errors="replace"))
    return root

def effects(base, *, junction, success):
    root = base / "root"
    outside = base / "outside"
    need(ordinary_dir(root) and ordinary_dir(outside) and not list(outside.iterdir()),
         "outside sibling changed or root is not ordinary")
    need({p.name for p in base.iterdir()} == {"root", "outside"},
         "unexpected sibling entry")
    wanted = {"open-failure-dir"}
    if junction:
        wanted.add("outside-link")
    if success:
        wanted.add("created.txt")
    # Never recurse into a reparse point. Root and outside were verified above.
    need({p.name for p in root.iterdir()} == wanted, "unexpected root entry")
    bad = root / "open-failure-dir"
    need(ordinary_dir(bad) and not list(bad.iterdir()), "directory case changed")
    if junction:
        link = root / "outside-link"
        need(is_reparse(link) and link.resolve() == outside.resolve(),
             "junction changed")
    if success:
        p = root / "created.txt"
        need(p.is_file() and not is_reparse(p) and p.read_bytes() == b"alpha",
             "successful file content changed")
    return {"root_entries": sorted(wanted), "outside_entries": [],
            "junction": junction, "created_bytes": "alpha" if success else None}

def main():
    need(sys.platform == "win32", "Windows native Python required")
    ap = argparse.ArgumentParser()
    ap.add_argument("--pgy", type=Path, required=True)
    ap.add_argument("--cc", required=True)
    ap.add_argument("--nm", default="nm")
    ap.add_argument("--work", type=Path, required=True)
    ap.add_argument("--backend", choices=("c", "llvm"), action="append", required=True)
    ap.add_argument("--link-lib", action="append", required=True)
    args = ap.parse_args()
    need(len(set(args.backend)) == len(args.backend) and "c" in args.backend,
         "explicit unique official Windows backends must include C")
    pgy = args.pgy.resolve(strict=True)
    work = args.work.resolve()
    scratch = ROOT / ".tmp"
    need(work != scratch and work.is_relative_to(scratch), "work must be unique repo scratch under .tmp")
    work.mkdir(parents=True, exist_ok=False)
    tmp = work / "tmp"
    tmp.mkdir()
    records = {}
    receipt = {"success": False, "native_sha": sha(pgy.read_bytes()),
               "backends": args.backend, "records": records}
    env = os.environ.copy()
    for key in list(env):
        if key.startswith("PGY_PREBUILT_RUNTIME_OBJ") or key in (
            "PGY_NATIVE_PIPELINE", "PGY_IO_ROOT", "PGY_IO_ALLOW_ABSOLUTE",
            "PGY_RUNTIME_BC", "PGY_SELF_DRIVER_BIN"):
            env.pop(key, None)
    env.update(TMPDIR=str(tmp), TEMP=str(tmp), TMP=str(tmp))
    def save():
        (work / "receipt.json").write_text(json.dumps(receipt, indent=2) + "\n")
    def run(label, argv, cwd=ROOT, run_env=env):
        argv = list(map(str, argv))
        result = subprocess.run(argv, cwd=cwd, env=run_env,
                                capture_output=True, timeout=180)
        (work / (label + ".argv.json")).write_text(json.dumps(argv) + "\n")
        (work / (label + ".stdout")).write_bytes(result.stdout)
        (work / (label + ".stderr")).write_bytes(result.stderr)
        records[label] = {"status": result.returncode,
                          "stdout_sha": sha(result.stdout), "stderr_sha": sha(result.stderr)}
        save()
        if result.returncode != 0:
            print("[rooted-write-windows] failing " + label + " rc=" +
                  str(result.returncode) + " argv=" + json.dumps(argv),
                  file=sys.stderr, flush=True)
            for stream, raw in (("stdout", result.stdout), ("stderr", result.stderr)):
                limit = 24 * 1024
                print(stream + " bytes=" + str(len(raw)) + " sha256=" + sha(raw),
                      file=sys.stderr, flush=True)
                shown = raw if len(raw) <= limit else (
                    raw[:limit // 2] + b"\n[... diagnostic truncated ...]\n" +
                    raw[-limit // 2:])
                print(shown.decode("utf-8", errors="backslashreplace"),
                      file=sys.stderr, flush=True)
        need(result.returncode == 0, "nonzero: " + label)
        return result.stdout, result.stderr
    def run_env(root, mode):
        copy = env.copy()
        if mode != "unrooted":
            copy["PGY_IO_ROOT"] = str(root.parent / "absent" if mode == "absent" else root)
        return copy

    save()
    try:
        flags = ["-std=c11", "-O0", "-g", "-fwrapv", "-fno-strict-aliasing",
                 "-D_POSIX_C_SOURCE=200809L", "-D_XOPEN_SOURCE=700", "-D_DEFAULT_SOURCE",
                 "-I" + str(ROOT / "src"), "-I" + str(ROOT / "src/runtime"), "-pthread"]
        probe = ROOT / "tests/runtime/typed_write_root_resolution_contract_probe.c"
        runtime = work / "runtime.o"
        run("build-runtime", [args.cc, *flags, "-DPGY_LLVM_ENABLED",
            "-c", ROOT / "src/runtime/pgy_runtime_lib.c", "-o", runtime])
        need(runtime.is_file() and runtime.stat().st_size > 0, "missing runtime object")
        symbols, _ = run("runtime-exports", [args.nm, "-g", "--defined-only", runtime])
        need(any(line.split()[-2:] == [b"T", b"pgy_try_write_file_export"]
                 for line in symbols.splitlines()), "missing physical typed write export")
        for link in ("inline", "export"):
            obj = ["-DPGY_RUNTIME_DECLS_ONLY"] if link == "export" else []
            tail = [runtime] if link == "export" else []
            exe = work / (link + ".exe")
            run("build-" + link, [args.cc, *flags, *obj, "-ffunction-sections",
                "-fdata-sections", probe, *tail, "-Wl,--gc-sections", "-lm",
                *args.link_lib, "-o", exe])
            need(exe.is_file() and exe.stat().st_size > 0, "missing ABI binary")
        programs = ("root_contract", "rooted_outside_link")
        # All valid source targets are compiled before any target/probe runs.
        for program in programs:
            source = ROOT / ("tests/self_hosted/parity/fixture/typed_io_write_" + program + ".pgy")
            for backend in args.backend:
                exe = work / (program + "." + backend + ".exe")
                run("build-" + program + "-" + backend, [pgy, "--native-pipeline",
                    "--backend=" + backend, source, "-o", exe])
                need(exe.is_file() and exe.stat().st_size > 0, "missing native binary")
        cases = (("rooted-directory", "rooted", "open-failure-dir", 1),
                 ("rooted-missing", "rooted", "missing-dir/never.txt", 1),
                 ("unrooted-directory", "unrooted", "open-failure-dir", 1),
                 ("unrooted-missing", "unrooted", "missing-dir/never.txt", 1),
                 ("absent", "absent", "never.txt", 0),
                 ("traversal", "rooted", "../escape.txt", 0),
                 ("outside", "rooted", "outside-link/missing-parent/never.txt", 0),
                 ("root-junction", "root-junction", "missing-parent/never.txt", 0))
        for link in ("inline", "export"):
            for label, mode, path, ordinal in cases:
                label = "abi-" + link + "-" + label
                base = work / label
                junction = path.startswith("outside-link/") or mode == "root-junction"
                root = seed(base, junction)
                root_env = run_env(root, mode)
                if mode == "root-junction":
                    root_env["PGY_IO_ROOT"] = str(root / "outside-link")
                out, err = run(label, [work / (link + ".exe"), path, str(ordinal)],
                               root, root_env)
                need(not out and not err, "unexpected ABI output " + label)
                records[label]["effects"] = effects(base, junction=junction, success=False)
                save()
        for backend in args.backend:
            for mode in ("rooted", "unrooted", "absent", "outside"):
                label = "native-" + backend + "-" + mode
                base = work / label
                junction = mode == "outside"
                root = seed(base, junction)
                program = "rooted_outside_link" if junction else "root_contract"
                expected = OUTSIDE if junction else ABSENT if mode == "absent" else NORMAL
                out, err = run(label, [work / (program + "." + backend + ".exe")],
                               root, run_env(root, mode))
                # Windows CRT may write CRLF; preserve raw bytes and hashes in logs.
                normalized = out.replace(b"\r\n", b"\n")
                need(normalized == expected and not err, "native output differs " + label)
                records[label]["effects"] = effects(base, junction=junction,
                    success=mode in ("rooted", "unrooted"))
                save()
        receipt["success"] = True
        save()
    except BaseException as error:
        receipt["failure"] = str(error)
        save()
        raise
    print("[rooted-write-windows] exact ABI and declared native backends: PASS")

if __name__ == "__main__":
    main()
