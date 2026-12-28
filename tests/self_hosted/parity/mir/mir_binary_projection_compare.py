"""Verify v2 typed records against the independent diagnostic producer."""
import json
from pathlib import Path
import sys

fields = Path('scripts/mir_binary_fields.def').read_text(encoding='utf8').splitlines()


def number(n):
    buf = bytearray(5)
    for i in reversed(range(5)):
        n, rem = divmod(n, 127)
        buf[i] = 1 + rem
    assert n == 0
    return bytes(buf)


def frame(data):
    h = (17 * 131 + len(data)) % (1 << 28)
    for x in data:
        h = (h * 131 + x) % (1 << 28)
    return b'PGYM\x02' + number(len(data)) + number((1 << 30) + h) + data


def check(path):
    raw = path.read_bytes()
    reference = path.with_suffix('.json').read_bytes()
    data = raw[15:]
    assert raw == frame(data) and len(raw) < len(reference)
    i = 0

    def expect(token):
        nonlocal i
        assert data.startswith(token, i), (path, i, token, data[i:i+32])
        i += len(token)

    def value(want):
        nonlocal i
        if isinstance(want, dict):
            expect(b'(')
            seen = set()
            for j in range(len(want)):
                if j:
                    expect(b';')
                expect(b'!')
                a, b = data[i:i+2]
                assert 63 <= a <= 126 and 63 <= b <= 126
                key = fields[(a-63)*64 + b-63]
                assert key in want and key not in seen, (key, path, i)
                seen.add(key)
                i += 2
                expect(b'\t=')
                # DIR uses an opaque decimal identity wider than Int.
                value(str(want[key]) if key == 'domain_graph_id' else want[key])
            expect(b')')
        elif isinstance(want, list):
            expect(b'<')
            for j, item in enumerate(want):
                if j:
                    expect(b';')
                value(item)
            expect(b'>')
        elif isinstance(want, str):
            expect(b'\t' + want.encode().replace(b'\r', b'\rR').replace(b'\t', b'\rT') + b'\t')
        elif want is None:
            expect(b'N')
        elif isinstance(want, bool):
            expect(b'T' if want else b'F')
        elif isinstance(want, int):
            expect(b'-' if want < 0 else b'+')
            digits = []
            n = abs(want)
            while n or not digits:
                digits.append(63 + n % 64)
                n //= 64
            expect(bytes(reversed(digits)))
        else:
            raise ValueError(want)

    value(json.loads(reference))
    assert i == len(data), i


if __name__ == '__main__':
    work = Path(sys.argv[1])
    for path in work.glob('*.pgym'):
        check(path)

