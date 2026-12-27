"""Exercise imported and local aliases through verified MIR and the public driver."""

import json
import os
from pathlib import Path
import subprocess
import sys


CASES = {
    "imported": ("""import "money.pgy";
type Coin = Gold;
struct Account { gold: Coin; }
func Credit(x: Gold, y: Coin) -> Coin {
    let next: Coin = x + y;
    return next;
}
func Main() -> Void {
    let value: Account = Account(5);
    Log(Credit(value.gold, 3));
}
""", b"8\n"),
    "forward": ("""type Amount = Currency
type Currency = Int;
func Main() -> Void {
    let Currency: Amount = 4;
    Log(Currency + 1);
}
""", b"5\n"),
    "array": ("""type Currency = Int
type Values = Array<Currency>
func First(xs: Array<Currency>) -> Currency { return xs[0]; }
func Main() -> Void {
    let data: Values = [9, 1];
    Log(First(data));
}
""", b"9\n"),
}

REFUSALS = {
    "cycle": ("type First = Second\ntype Second = First", "type_alias_cycle"),
    "self_cycle": ("type Loop = Loop", "type_alias_cycle"),
    "nested_cycle": ("type Loop = Array<Loop>", "type_alias_cycle"),
    "duplicate": ("type Money = Int\ntype Money = Bool", "type_alias_redeclaration"),
    "collision": ("type Cost = Int\nstruct Cost { n: Int; }", "type_alias_redeclaration"),
    "bad_value": ("type Money = Int\nfunc Main() -> Void { let x: Money = true; Log(x); }",
                  "let_type_mismatch"),
}


def run(args, target, env, error=None):
    result = subprocess.run(args, env=env, capture_output=True, timeout=90)
    data = result.stdout + result.stderr
    if error is None:
        if result.returncode != 0 or not target.is_file() or target.stat().st_size == 0:
            raise AssertionError((args, result.returncode, data[-1400:]))
    elif not result.returncode or target.exists() or error not in data:
        raise AssertionError((args, result.returncode, target.exists(), error, data[-1400:]))
    return data


def check_receipt(cmd, target, env, code):
    public, cause, fix = {
        "type_alias_cycle": ("PGY_SEM_TYPE_DEPENDENCY_CYCLE", "semantic:type_resolution:cycle",
                             "break-cycle-via-indirection"),
        "type_alias_redeclaration": ("PGY_SEM_REDECLARATION", "semantic:scope:duplicate_symbol",
                                     "rename-or-remove-duplicate"),
    }[code]
    data = run([*cmd, "--error-format=json"], target, env, public.encode())
    for line in data.splitlines():
        if not line.startswith(b"[{"):
            continue
        for row in json.loads(line):
            if (row["code"] == public and row["cause_ir"] == cause and row["fix_source"] == fix
                    and "Code: " + code in row["message"]):
                return
    raise AssertionError((cmd, data[-1200:]))


def verify(driver, source, dest, name):
    path = dest / (name + ".mir.json")
    run([driver, "--emit-mir-json-verified", source.as_posix(), "-o", path.as_posix()],
        path, os.environ)
    document = json.loads(path.read_bytes())
    if name not in ("imported", "array", "generic"):
        return
    method, params, result = {
        "imported": ("Credit", ["Int", "Int"], "Int"),
        "array": ("First", ["Array<Int>"], "Int"),
        "generic": ("Identity", ["T"], "T"),
    }[name]
    routine, = (row for row in document["routines"] if row["name"] == method)
    if ([param["type"] for param in routine["params"]] != params
            or routine["return"] != result):
        raise AssertionError(routine)


def main(native, driver, dest):
    dest.mkdir(parents=True)
    env = dict(os.environ, PGY_SELF_DRIVER_BIN=str(driver.resolve()))
    env.pop("PGY_NATIVE_PIPELINE", None)
    (dest / "money.pgy").write_text("type Gold = Int\n", encoding="utf-8")
    generic = dest / "generic.pgy"
    generic.write_text("type T = Int\nfunc Identity<T>(x: T) -> T { return x; }\n"
                       "func Main() -> Void { Log(true); }\n", encoding="utf-8")
    verify(driver, generic, dest, "generic")
    for name, (source, output) in {**CASES, **REFUSALS}.items():
        file = dest / (name + ".pgy")
        if "func Main(" not in source:
            source += "\nfunc Main() -> Void { Log(true); }\n"
        file.write_text(source, encoding="utf-8")
        if name in CASES:
            verify(driver, file, dest, name)
        for backend in ("c", "llvm"):
            for mode in ("native", "self"):
                binary = dest / f"{name}-{mode}-{backend}.exe"
                cmd = [native]
                if mode == "native":
                    cmd.append("--native-pipeline")
                cmd.extend([file.as_posix(), "--backend=" + backend, "--opt=dev", "-o", binary.as_posix()])
                if name in REFUSALS:
                    error = b"" if mode == "native" else ("Code: " + output).encode()
                    run(cmd, binary, env, error)
                    if mode == "self" and output.startswith("type_alias_"):
                        check_receipt(cmd, binary, env, output)
                    continue
                run(cmd, binary, env)
                result = subprocess.run([binary.resolve()], capture_output=True, timeout=10, check=True)
                if result.stdout.replace(b"\r\n", b"\n") != output or result.stderr:
                    raise AssertionError((binary, result.stdout, result.stderr))
        print("alias", name, "PASS", flush=True)


if __name__ == "__main__":
    main(*(Path(arg) for arg in sys.argv[1:]))
