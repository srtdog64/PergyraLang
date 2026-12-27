#!/usr/bin/env python3
"""Bounded failure receipts for selected self-host contract gates."""
import argparse
import hashlib
import json
import re
from pathlib import Path

DIRECTORIES = re.compile(r"(?:direct-owned-collection|collection-ownership-carrier|dir-intent-source-receipt)\.[A-Za-z0-9]+")
DIR_INTENT_DIRECTORY = re.compile(r"dir-intent-source-receipt\.[A-Za-z0-9]+")
# Only exact controlled receipt names; never archive AIR JSON, source or executables.
DIR_INTENT_FILES = re.compile(
    r"(?:typed-inputs\.sha256|failure\.run|"
    r"(?:ordinary|domain|typed)\.(?:case\.run|air\.err|air\.check\.(?:err|out)|"
    r"(?:c|llvm)\.(?:raw|err|out|install\.(?:err|out))))"
)
SAFE_NAME = re.compile(r"[A-Za-z0-9_.-]{1,180}")
MAX_FILES = 768
MAX_FILE_BYTES = 16384
MAX_INPUT_BYTES = 128 * 1024
REDACT = re.compile(
    r"(?i)(?:authorization\s*:\s*(?:bearer|basic)\s+\S+|"
    r"(?:github_token|gh_token|access_token|password|client_secret)\s*[:=]\s*\S+|"
    r"github_pat_[A-Za-z0-9_]{20,}|gh[pousr]_[A-Za-z0-9]{20,})"
)


def collect(source: Path, output: Path):
    # Neither the producer nor this collector follows a symlink.
    if source.is_symlink() or (source.exists() and not source.is_dir()):
        raise ValueError("invalid receipt source")
    if output.exists() or output.is_symlink():
        raise ValueError("receipt destination already exists")
    output.mkdir(parents=True)
    paths = []
    if source.is_dir():
        for directory in source.iterdir():
            if (not DIRECTORIES.fullmatch(directory.name) or directory.is_symlink()
                    or not directory.is_dir()):
                continue
            for path in directory.iterdir():
                if path.is_symlink() or not path.is_file() or not SAFE_NAME.fullmatch(path.name):
                    continue
                dir_intent = DIR_INTENT_DIRECTORY.fullmatch(directory.name) is not None
                if dir_intent:
                    if not DIR_INTENT_FILES.fullmatch(path.name):
                        continue
                elif path.name != "typed-inputs.sha256" and path.suffix not in (".err", ".out", ".run"):
                    continue
                stat = path.stat()
                # Most recent nonempty stderr first, then other evidence and
                # empty receipts. Pending failure should remain visible at cap.
                priority = 0 if (path.name == "typed-inputs.sha256" or
                                 (dir_intent and path.name == "failure.run")) else (
                    1 if stat.st_size and path.suffix == ".err" else
                    2 if stat.st_size else 3)
                paths.append((priority, -stat.st_mtime_ns, directory.name, path.name, path))
    paths.sort()
    manifest = {"candidate_count": len(paths), "file_limit": MAX_FILES,
                "file_byte_limit": MAX_FILE_BYTES, "records": []}
    for _, _, directory, name, path in paths[:MAX_FILES]:
        # Only the immediate exact test receipt path, and only a regular file
        # within the selected directory. Recheck the generated path before reading.
        if path.is_symlink() or path.parent.is_symlink():
            continue
        size = path.stat().st_size
        record = {"path": directory + "/" + name, "source_bytes": size}
        if size > MAX_INPUT_BYTES:
            record["omitted"] = "source exceeds bounded input size"
            manifest["records"].append(record)
            continue
        with path.open("rb") as stream:
            raw = stream.read(MAX_INPUT_BYTES + 1)
        if len(raw) != size or len(raw) > MAX_INPUT_BYTES:
            record["omitted"] = "source changed or exceeded bounded input size"
            manifest["records"].append(record)
            continue
        record["source_sha256"] = hashlib.sha256(raw).hexdigest()
        if b"\0" in raw or b"-----BEGIN " in raw:
            record["omitted"] = "binary or private key-like content"
            manifest["records"].append(record)
            continue
        try:
            text = raw.decode("utf-8")
        except UnicodeDecodeError:
            record["omitted"] = "not UTF-8 text"
            manifest["records"].append(record)
            continue
        text = REDACT.sub("[redacted credential-like segment]", text).encode("utf-8")
        if len(text) > MAX_FILE_BYTES:
            note = b"\n[receipt truncated; original source hash in manifest]\n"
            head = 4096
            tail = MAX_FILE_BYTES - head - len(note)
            text = text[:head] + note + text[-tail:]
            record["truncated"] = True
        target = output / directory / name
        target.parent.mkdir(exist_ok=True)
        target.write_bytes(text)
        record["artifact_bytes"] = len(text)
        record["artifact_sha256"] = hashlib.sha256(text).hexdigest()
        manifest["records"].append(record)
    (output / "manifest.json").write_text(json.dumps(manifest, indent=2) + "\n")
    print(json.dumps({"candidate_count": len(paths), "records": len(manifest["records"]),
                      "output": str(output)}, sort_keys=True))
    return manifest


if __name__ == "__main__":
    ap = argparse.ArgumentParser()
    ap.add_argument("--source", type=Path, required=True)
    ap.add_argument("--output", type=Path, required=True)
    args = ap.parse_args()
    collect(args.source, args.output)
