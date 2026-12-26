"""Exact stable String-window positive witnesses, no arbitrary executable source paths."""
import hashlib
from pathlib import Path

ROOT = Path("tests/cases/backend_compare")
PREFIX = "stdlib_string_window_"
# Source and independent expected stdout hashes, pinned from native-first witnesses.
PINS = {
    "stdlib_string_window_empty_view_boundaries": (
        "e4c6f6fee2ef9c4966c5a2a62e38e39437009709740aaa48609549d8662ef9d9",
        "88d70f4b058676da39f50c961d9f02f64cd64ebf5bb8ca5c06d1f2fa358224aa"),
    "stdlib_string_window_subcontains": (
        "1c4aaf06d824da66b21f4a75e3f1eb32b1380025aa913a289e0336665a893bf3",
        "f50fcbdede6acfa578942b5a4ad7e43cc738cd210311fcb6b60cb5562288da75"),
    "stdlib_string_window_subcontains_with_len": (
        "7a48962fac5e06f6f7ab02cee40aed491b916e923f3c22cf3bb6e82bed78183f",
        "f50fcbdede6acfa578942b5a4ad7e43cc738cd210311fcb6b60cb5562288da75"),
    "stdlib_string_window_subequals": (
        "73e4b7d9f7d659bc86bbbd952e4911def75cc7aa6031717d47480da207876dd1",
        "18934ab505b6a9159b8ff3d617420ba9788561589e992f0ef7b7eb3ce0bf1daf"),
    "stdlib_string_window_subequals_with_len": (
        "4f5fe48a351779c33824d7cf3dda3683b87ddcbe658c7410a1467c15b3a97327",
        "18934ab505b6a9159b8ff3d617420ba9788561589e992f0ef7b7eb3ce0bf1daf"),
    "stdlib_string_window_subindexof": (
        "56c3263c6da3b6c7dbd4341296f18088ac6d7bde6ca100745a0157f676b8e537",
        "d2378ad365c0f12106576355fd14dad3dbc7a92fec512aeeb29a9a8e28e0b57c"),
    "stdlib_string_window_subindexof_with_len": (
        "0829623e9a021f51d3e6e51f6e789cac528c005d33f848ba83289eaeca0cb47e",
        "d2378ad365c0f12106576355fd14dad3dbc7a92fec512aeeb29a9a8e28e0b57c"),
    "stdlib_string_window_substartswith": (
        "5079989fa27726660c57ed00c2e1c70910aa46086f1ff5d1d558d2ebf4aec57f",
        "77f50d512aeb35d06d3cb42abda0b6e4451fc541f5a11ce8a81caa7a7978b28a"),
    "stdlib_string_window_substartswith_with_len": (
        "42a5532faf003fcf86c81ac236fb125c00f9a53aefd6a1696f7c44603df65a20",
        "77f50d512aeb35d06d3cb42abda0b6e4451fc541f5a11ce8a81caa7a7978b28a"),
}


def sha(data):
    return hashlib.sha256(data).hexdigest()


def inputs(root):
    discovered = {p.name for p in (root / ROOT).glob(PREFIX + "*") if p.is_dir()}
    if discovered != set(PINS):
        raise ValueError("String-window fixture inventory differs from required pins")
    result = {}
    for name, (source_sha, oracle_sha) in PINS.items():
        folder = ROOT / name
        src, expected_path = folder / "main.pgy", folder / "expected.stdout"
        if any((root / p).is_symlink() for p in (folder, src, expected_path)):
            raise ValueError("String-window fixture cannot be a symlink: " + name)
        source, expected = (root / src).read_bytes(), (root / expected_path).read_bytes()
        if sha(source) != source_sha or sha(expected) != oracle_sha:
            raise ValueError("String-window fixture bytes drifted: " + name)
        result[name] = (src, expected, {
            "source_sha256": source_sha,
            "expected_stdout_sha256": oracle_sha,
        })
    return result
