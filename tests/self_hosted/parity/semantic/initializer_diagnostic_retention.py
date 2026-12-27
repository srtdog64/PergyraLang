"""Ensure later environment consumers retain the first rejected initializer's span."""

from pathlib import Path
import subprocess
import sys
import tempfile


def check(driver, directory, case, lines, line_number):
    source = directory / (case + ".pgy")
    output = source.with_suffix(".mir.json")
    source.write_text("func Main() -> Void {\n    " + "\n    ".join(lines) + "\n}\n", encoding="utf-8")
    result = subprocess.run(
        [driver, "--emit-mir-json-verified", source.as_posix(), "-o", output.as_posix()],
        capture_output=True, text=True, encoding="utf-8", timeout=30, check=False,
    )
    text = result.stdout + result.stderr
    if line_number is None:
        if result.returncode or not output.is_file() or output.stat().st_size == 0:
            return f"{case} did not emit verified MIR\n{text}"
        return None
    expected = ("Code: undefined_function", "- func: Missing",
                f"Span: {source.name}:{line_number}:5")
    if (not result.returncode or output.exists() or "ast_artifact_invalid" in text
            or not all(row in text.splitlines() for row in expected)):
        return f"{case} lost its initializer diagnostic\n{text}"
    return None


def main(driver):
    missing = "let x = Missing();"
    cases = [
        ("single", [missing], 2),
        ("independent", [missing, "let y = 1;"], 2),
        ("dependent", [missing, "let y = x;"], 2),
        ("nested", [missing, "if true { let y = 1; }"], 2),
        ("assignment", ["var y = 0;", missing, "y = 1;"], 3),
        ("iteration", [missing, "for item in [1, 2] { Log(ToString(item)); }"], 2),
        ("destructure", ["let (a,b) = Missing();"], 2),
        ("valid", ["var z = 0;", "let x = 3;", "let y = x + 1;", "z = y;",
                   "for item in [1, 2] { z = z + item; }"], None),
    ]
    Path(".tmp").mkdir(exist_ok=True)
    with tempfile.TemporaryDirectory(dir=".tmp", prefix="init-retention-") as tmp:
        directory = Path(tmp).resolve().relative_to(Path.cwd())
        errors = [check(driver, directory, *case) for case in cases]
    failures = [message for message in errors if message]
    if failures:
        raise SystemExit("\n".join(failures))
    print(f"[initializer-diagnostic-retention] {len(cases)} cases passed")


if __name__ == "__main__":
    main(str(Path(sys.argv[1]).resolve()))
