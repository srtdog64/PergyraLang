#!/usr/bin/env python3
"""Derive a pure MIR JSON sink from the authoritative sequential file writers.

This is a bounded effect specialization, not a Pergyra compiler. The selected
row functions have one scalar output handle. Only that formal and the known
write operations change; all framing, row selection and refusal logic stay
owned by the original Pergyra functions. Compilation and byte parity validate
the generated consumer; --check prevents it becoming a second schema owner.
"""
from __future__ import annotations

import argparse
from collections.abc import Callable
from pathlib import Path
import re
import textwrap

ROOT = Path(__file__).resolve().parents[1]
MIR = ROOT / "src/self_hosted/mir"
SOURCES = {
    "program_json_artifact_writer_owner.pgy": "program_json_memory_projection.pgy",
    "instruction_json_artifact_writer_owner.pgy": "instruction_json_memory_projection.pgy",
    "expression_identity_json_projection_owner.pgy": "expression_identity_json_memory_projection.pgy",
    "local_ref_json_projection_owner.pgy": "local_ref_json_memory_projection.pgy",
    "runtime_call_abi_json_projection_owner.pgy": "runtime_call_abi_json_memory_projection.pgy",
    "intent_execution_json_projection_owner.pgy": "intent_execution_json_memory_projection.pgy",
}
TOKEN = re.compile(r'''"(?:\\.|[^"\\])*"|'(?:\\.|[^'\\])*'|//[^\n]*|/\*[\s\S]*?\*/|[A-Za-z_]\w*''')
FUNCTION = re.compile(r"\bfunc\s+([A-Za-z_]\w*)\s*\(")
OUTPUT = re.compile(r"\boutput\s*:\s*Int\b")


def masked(source: str) -> str:
    def erase(match: re.Match) -> str:
        token = match.group()
        if token.startswith(('"', "'", "/")):
            return ''.join('\n' if char == '\n' else ' ' for char in token)
        return token
    return TOKEN.sub(erase, source)


def rewrite_code(source: str, pattern: re.Pattern, transform: Callable[[re.Match], str]) -> str:
    """Match code alone, preserving the original bytes between changed spans."""
    chunks = []
    start = 0
    for match in pattern.finditer(masked(source)):
        chunks.extend((source[start:match.start()], transform(match)))
        start = match.end()
    return ''.join(chunks) + source[start:]


def row_functions(source: str) -> dict[str, str]:
    code = masked(source)
    result = {}
    for match in FUNCTION.finditer(code):
        name = match[1]
        if not name.endswith("WriteFile") or name == "SelfMirProgramJsonWriteFile":
            continue
        opening = code.index("{", match.end())
        depth, cursor = 1, opening + 1
        while cursor < len(code) and depth:
            if code[cursor] == '{':
                depth += 1
            elif code[cursor] == '}':
                depth -= 1
            cursor += 1
        if depth:
            raise ValueError(f"{name}: unclosed row function")
        header = code[match.start():opening]
        if len(OUTPUT.findall(header)) != 1 or 'with caps' in header:
            raise ValueError(f"{name}: unsupported output formal/effect declaration")
        body = code[opening:cursor]
        if re.search(r'\b(?:let|var)\s+output\b', body):
            raise ValueError(f"{name}: output formal is shadowed")
        result[name] = source[match.start():cursor]
    if not result:
        raise ValueError("schema owner contains no sequential row functions")
    return result


def program_destination(rows: dict[str, str]) -> dict[str, str]:
    """Keep the two nested program loops in the lifetime of the final builder.

    Only scalar indices change across these calls. The facts and both
    receipts are borrowed from the same frame. Reject a changed signature,
    early success or a different argument instead of guessing a binding.
    """
    rows = rows.copy()
    for child, parent, params in (
        ('SelfMirJsonBlock', 'SelfMirJsonRoutine',
         ['facts', 'block_index', 'output', 'emit_local_refs']),
        ('SelfMirJsonRoutine', 'SelfMirProgramJsonRows',
         ['facts', 'routine_index', 'backing', 'unique', 'output']),
    ):
        name = child + 'WriteFile'
        target = parent + 'WriteFile'
        signature, body = rows.pop(name).split('{', 1)
        if re.findall(r'\b(\w+)\s*:', signature) != params:
            raise ValueError(f"invalid program borrow boundary for {name}")
        body = body.removesuffix('}').rstrip()
        if not body.endswith('return true;') or masked(body).count('return true;') != 1:
            raise ValueError(f"unexpected early completion of {name}")
        body = textwrap.dedent(body.removesuffix('return true;').strip('\n').rstrip())
        call = re.compile(r'(?m)^( *)if !' + name + r'\(([^;]+?)\)\s*\{\s*return false;\s*\}')
        matches = list(call.finditer(masked(rows[target])))
        if len(matches) != 1:
            raise ValueError(f"expected one sequential call to {name}")
        m = matches[0]
        args = [arg.strip() for arg in m[2].split(',')]
        if (len(args) != len(params) or not args[1] or
                args[:1] + args[2:] != params[:1] + params[2:]):
            raise ValueError(f"non-identity forwarding to {name}")
        binding = f'let {params[1]}: Int = {args[1]};\n'
        rows[target] = rows[target][:m.start()] + textwrap.indent(binding + body, m[1]) + rows[target][m.end():]
    return rows


def specialize(source: str, names: dict[str, str]) -> str:
    """Keep each builder local. None propagates refusal, Some("") is a valid empty row."""
    opening = masked(source).index('{')
    signature = source[:opening]
    signature, n = re.subn(r'(?:,\s*output\s*:\s*Int\b|\boutput\s*:\s*Int\s*,\s*)', '', signature)
    if n != 1 or not signature.endswith('-> Bool '):
        raise ValueError(f"unexpected output signature: {signature}")
    signature = TOKEN.sub(lambda m: names.get(m[0], m[0]), signature)
    signature = signature.removesuffix('Bool ') + 'Option<String> {'
    body = source[opening+1:-1].strip('\n')
    # Do not acquire a destination for an omitted row.
    first_write = re.search(r'\b(?:CompilerArtifactWrite|\w+WriteFile)\(', masked(body))
    if first_write is None:
        raise ValueError("row has no output")
    split = body.rfind('\n', 0, first_write.start()) + 1
    guards = body[:split]
    if '{' in masked(body[split:]).split('\n')[0] or masked(guards).count('{') != masked(guards).count('}'):
        guards = ''
    body = body[len(guards):]
    returns = re.compile(r'\breturn (true|false);')
    guards = rewrite_code(guards, returns, lambda m: 'return None;' if m[1] == 'false' else 'return Some("");')
    if re.search(r'\breturn (?!None;|Some\()', masked(guards)):
        raise ValueError(f"unsupported guard return in {signature}")
    # The two site windows are evaluated sequentially with short circuiting.
    lanes = re.compile(r'(if !SelfMirJsonLaneSitesWriteFile\([^;]+?\)) \|\|\n +!')
    body = rewrite_code(body, lanes, lambda m: body[m.start(1):m.end(1)] + ' { return false; }\n    if !')
    literal = re.compile(r'return (JsonStringLiteralWriteFile\(output, value\));')
    body = rewrite_code(body, literal, lambda m: 'if !' + m[1] + ' { return false; }\n    return true;')
    body = TOKEN.sub(lambda m: 'TextBuilderAppend' if m[0] == 'CompilerArtifactWrite' else m[0], body)
    writes = re.compile(
        r'(?m)^( *)(\} else )?if (emit_local_refs && )?!(\w+WriteFile)\('
        r'([^;]*?)\)\s*\{\s*return false;\s*\}')
    calls = 0

    def child(match: re.Match) -> str:
        nonlocal calls
        calls += 1
        pad, otherwise, guard, name, _ = match.groups()
        arguments = body[match.start(5):match.end(5)]
        outputs = list(re.finditer(r'(?:,\s*output\b|\boutput\s*,\s*)', masked(arguments)))
        if len(outputs) != 1:
            raise ValueError(f"expected one destination in {name}")
        output = outputs[0]
        arguments = arguments[:output.start()] + arguments[output.end():]
        indent = pad
        prefix = suffix = ''
        if otherwise or guard:
            prefix = pad + ('} else {' if otherwise else 'if emit_local_refs {') + '\n'
            indent += '    '
            suffix = '\n' + pad + '}'
        args = arguments.strip()
        if name == 'JsonStringLiteralWriteFile':
            lines = [
                f'let text{calls}: String = {args};',
                f'let length{calls}: Int = StringLength(text{calls});',
                f'if !JsonStringLiteralLengthReady(length{calls}) {{ return false; }}',
                f'if JsonStringLiteralRequiresEscape(text{calls}, length{calls}, length{calls}) {{',
                f'    TextBuilderAppend(output, JsonStringLiteral(text{calls}));',
                '} else {',
                rf'    TextBuilderAppend(output, "\""); TextBuilderAppend(output, text{calls}); TextBuilderAppend(output, "\"");',
                '}',
            ]
        else:
            lines = [
                f'let part{calls}: Option<String> = {names[name]}({args});',
                f'if !IsSome(part{calls}) {{ return false; }}',
                f'TextBuilderAppend(output, UnwrapOption(part{calls}));',
            ]
        return prefix + '\n'.join(indent + line for line in lines) + suffix

    body = rewrite_code(body, writes, child)
    if re.search(r'\b\w+WriteFile\b|\b(?:break|continue)\b', masked(body)):
        raise ValueError(f"unhandled writer control flow in {signature}")
    # A single finish is required on every path. Propagate an early exit
    # through nested loops before the next schema operation.
    if re.search(r'\breturn\b(?! (?:true|false);)|\bfor\b', masked(body)):
        raise ValueError(f"unsupported writer exit or iteration in {signature}")
    lines = []
    # A failure inside a schema loop must exit every enclosing loop.
    # Track only loops whose bodies may actually refuse a contribution.
    loops = []
    inner_refusal = False
    depth = 0
    pending = False
    for line, code in zip(body.splitlines(), masked(body).splitlines(), strict=True):
        if re.search(r'\bwhile\b', code):
            if pending or not code.lstrip().startswith('while '):
                raise ValueError(f"unsupported nested loop in {signature}")
            pending = True
        if pending and '{' in code:
            loops.append((depth, False))
            pending = False
        if loops and 'return true;' in code:
            raise ValueError(f"early success inside a loop in {signature}")
        if loops and 'return false;' in code:
            inner_refusal = True
            loops = [(level, True) for level, _ in loops]
        failure = 'refused = true; break;' if loops else 'break;'
        lines.append(rewrite_code(line, returns, lambda m:
                     failure if m[1] == 'false' else 'complete = true; break;'))
        depth += code.count('{') - code.count('}')
        if loops and depth <= loops[-1][0]:
            level, may_refuse = loops.pop()
            if code.strip() != '}' or depth != level:
                raise ValueError(f"unsupported loop exit in {signature}")
            if may_refuse:
                lines.append(' ' * code.index('}') + 'if refused { break; }')
    # The only fall-through edge seals the row. It must be unconditional:
    # another iteration would duplicate a prefix. Earlier success breaks
    # immediately, and the declaration scope owns the single Finish.
    if depth or pending or loops or masked(body).splitlines()[-1].strip() != 'return true;':
        raise ValueError(f"unclosed writer in {signature}")
    lines[-1] = '    complete = true;'
    refusal_state = '    var refused: Bool = false;\n' if inner_refusal else ''
    return signature + '\n' + guards + """    let output: TextBuilder = TextBuilderNew(0);
    var complete: Bool = false;
""" + refusal_state + """    while !complete {
""" + textwrap.indent('\n'.join(lines), '    ') + """
    }
    let destination: Allocator = AllocatorResult();
    let bytes: String = TextBuilderFinish(output, destination);
    AllocatorDestroy(destination);
    if !complete { return None; }
    return Some(bytes);
}"""


def indexed_program(source: str) -> str:
    """Keep one row emitter. Record spans at the loop that owns each row.

    A local projection has a small metadata object followed by an independent
    array of member windows. The external writer retains its original order.
    """
    def replace(old: str, new: str) -> None:
        nonlocal source
        if source.count(old) != 1:
            raise ValueError(f"program projection boundary changed: {old}")
        source = source.replace(old, new)

    replace('func SelfMirProgramJsonRowsWriteMemory(',
            'func SelfMirProgramWriteStorage(')
    replace('ref backing: SelfMirRequiredMapBackingProjection\n)',
            'ref backing: SelfMirRequiredMapBackingProjection,\n'
            '    inout view: SelfMirMemberWindows\n)')
    replace('    var complete: Bool = false;', '    var offset: Int = 0;\n    var complete: Bool = false;')
    tail = re.search(r'        let (\w+): Option<String> = SelfMirIntentExecutionJsonWriteMemory\(facts.intent_execution\);'
                     r'.*?(?=        complete = true;)', source, re.S)
    if not tail:
        raise ValueError("missing intent section")
    # Both projections call the same intent writer exactly once.
    part = tail[1]
    seal = f'        TextBuilderAppend(output, UnwrapOption({part}));\n        TextBuilderAppend(output, "}}");\n'
    replace(tail[0], '        if !view.indexed {\n' + textwrap.indent(seal, '    ') + '        }\n')
    routines = r'        TextBuilderAppend(output, ",\"routines\":[");'
    replace(routines, tail[0].removesuffix(seal) + '        if view.indexed {\n' +
            textwrap.indent(seal, '    ') + '            view.header_end = offset;\n'
            '            TextBuilderAppend(output, "[");\n        } else {\n' + textwrap.indent(routines, '    ') + '\n        }')
    for anchor, name, shift, before in [
        ('let routine_index: Int = routine_i;', 'routine_starts', '', True),
        (r'TextBuilderAppend(output, ",\"blocks\":[");', 'blocks_starts', ' - 1', False),
        ('let block_index: Int = rows.block_starts[routine_index] + block_i;', 'block_starts', '', True),
        ('TextBuilderAppend(output, UnwrapOption(part2));', 'instruction_starts', '', True),
        ('instruction_i = instruction_i + 1;', 'instruction_ends', '', True),
        ('block_i = block_i + 1;', 'block_ends', '', True),
        (r'TextBuilderAppend(output, "],\"source_locals\":[");', 'blocks_ends', ' + 1', True),
        ('routine_i = routine_i + 1;', 'routine_ends', '', True),
    ]:
        indent = source[source.rindex('\n', 0, source.index(anchor)) + 1:source.index(anchor)]
        mark = 'if view.indexed { ArrayPush(view.' + name + ', offset' + shift + '); }'
        replace(anchor, (mark + '\n' + indent + anchor) if before else (anchor + '\n' + indent + mark))

    # Evaluate every chunk once. Count bytes, including escapes, only for
    # the typed index. Builder size is bounded by its Int ABI.
    pieces = []
    last = 0
    for i, call in enumerate(re.finditer(r'TextBuilderAppend\(\s*output,\s*(.*?)\);', source, re.S)):
        value = call[1].strip()
        pieces.append(source[last:call.start()])
        if re.fullmatch(r'"(?:\\.|[^"\\])*"', value):
            import json
            length = len(json.loads(value).encode('utf-8'))
            pieces.append(f'{call[0]} if view.indexed {{ offset = offset + {length}; }}')
        else:
            name = f'chunk{i}'
            pieces.append(f'let {name}: String = {value}; TextBuilderAppend(output, {name}); '
                          f'if view.indexed {{ offset = offset + StringLength({name}); }}')
        last = call.end()
    return ''.join(pieces) + source[last:]


def render() -> dict[str, str]:
    functions = {owner: row_functions((MIR / owner).read_text(encoding='utf-8'))
                 for owner in SOURCES}
    owners = {}
    for owner, rows in functions.items():
        for name in rows:
            if name in owners:
                raise ValueError(f"duplicate writer identity {name}")
            owners[name] = owner
    names = {name: name.removesuffix('WriteFile') + 'WriteMemory' for name in owners}
    program = 'program_json_artifact_writer_owner.pgy'
    functions[program] = program_destination(functions[program])
    generated = {}
    for owner, rows in functions.items():
        dependencies = set()
        for source in rows.values():
            for match in TOKEN.finditer(source):
                target = owners.get(match.group())
                if target is not None and target != owner:
                    dependencies.add(SOURCES[target])
        imports = [owner, *sorted(dependencies)]
        text = ('// Generated by scripts/render_mir_json_memory_projection.py. Do not edit.\n'
                f'// Schema owner: {owner}; only output effects are specialized.\n\n'
                + '\n'.join(f'import "{path}";' for path in imports) + '\n\n'
                + '\n\n'.join(specialize(source, names) for source in rows.values()) + '\n')
        if owner == 'program_json_artifact_writer_owner.pgy':
            if 'SelfMirProgramJsonRowsWriteFile' not in rows:
                raise ValueError('missing authoritative program row writer')
            text = indexed_program(text).replace(
                'import "program_json_artifact_writer_owner.pgy";',
                'import "program_json_artifact_writer_owner.pgy";\nimport "member_windows_owner.pgy";')
            text += '''
func SelfMirProgramJsonRowsWriteMemory(facts: SelfMirProgramFacts,
    ref backing: SelfMirRequiredMapBackingProjection) -> Option<String> {
    var view: SelfMirMemberWindows = SelfMirMemberWindowsEmpty(false);
    return SelfMirProgramWriteStorage(facts, backing, view);
}

func SelfMirProgramJson(facts: SelfMirProgramFacts) -> String {
    let empty: SelfMirRequiredMapBackingProjection = SelfMirRequiredMapBackingProjectionEmpty();
    return SelfMirProgramJsonWithBacking(facts,empty);
}
func SelfMirProgramJsonWithBacking(facts: SelfMirProgramFacts,
    ref backing: SelfMirRequiredMapBackingProjection) -> String {
    if !SelfMirProgramFactsReady(facts) { return ""; }
    let payload: Option<String> = SelfMirProgramJsonRowsWriteMemory(facts, backing);
    if !IsSome(payload) { return ""; }
    return UnwrapOption(payload);
}
'''
        generated[SOURCES[owner]] = text
    return generated


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    mode = parser.add_mutually_exclusive_group(required=True)
    mode.add_argument('--check', action='store_true')
    mode.add_argument('--write', action='store_true')
    args = parser.parse_args()
    for name, expected in render().items():
        path = MIR / name
        if args.write:
            path.write_text(expected, encoding='utf-8', newline='\n')
        elif not path.is_file() or path.read_text(encoding='utf-8') != expected:
            raise SystemExit(f'MIR JSON memory projection drift: {path.relative_to(ROOT)}; regenerate with --write')
    print('[mir-json-memory-projection] six pure projections match their file-schema owners')


if __name__ == '__main__':
    main()
