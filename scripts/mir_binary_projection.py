"""Lower MIR schema writes to binary records while generating the compiler.

The sequential owners select rows and define field types. Only their output
operations and compile-time punctuation are specialized here. Field ordinals
are append-only within PGYM version 2. The decoder shares the same table.
"""
import json
import re
from pathlib import Path

# Side-effect-free subrecords used by the sequential destination.
PROJECTIONS = {
    'call_handoff_row_owner.pgy': 'SelfMirCallHandoffActionJson SelfMirCallHandoffMembersJson SelfMirCallHandoffObject',
    'collection_ownership_receipt_json_projection_owner.pgy': 'SelfMirCollectionOwnershipReceiptJsonForInstruction',
    'domain_runtime_assignment_json_owner.pgy': 'SelfMirDomainParticipantRoleJsonRow SelfMirDomainProjectionMemberJsonRow SelfMirDomainProjectionPathSegmentsJson SelfMirDomainRuntimeAssignmentsJsonPrefix',
    'domain_topology_fact_owner.pgy': 'SelfMirDomainTopologyJsonPrefix SelfMirDomainTopologyJsonRow SelfMirDomainTopologyNullableNameJson',
    'instruction_abi_receipt_json_projection_owner.pgy': 'SelfMirInstructionAbiJsonProjectionForRow',
    'intent_execution_json_projection_owner.pgy': 'SelfMirIntentCompensationJson SelfMirIntentStepJsonFields SelfMirIntentTerminalJson',
    'abi_layout_static_row_owner.pgy': 'SelfMirJsonAbiLayoutField SelfMirJsonAbiLayoutRow SelfMirJsonRuntimeValueAbiLayout SelfMirJsonStaticAbiLayout',
    'declaration_json_projection_owner.pgy': 'SelfMirJsonDeclaration SelfMirJsonDeclarationGenericParams SelfMirJsonDeclarationMethodContract SelfMirJsonDeclarationMethodParams SelfMirJsonDeclarationRequires SelfMirJsonDeclarationRoleImpls SelfMirJsonDeclarationRoleSlots SelfMirJsonDeclarationStringRange SelfMirJsonDeclarationZoneAuthorities',
    'destructure_type_json_projection_owner.pgy': 'SelfMirJsonDestructureTypeFacts',
    'generic_specialization_json_projection_owner.pgy': 'SelfMirJsonGenericSpecialization',
    'machine_layer_json_projection_owner.pgy': 'SelfMirJsonMachineLayer',
    'nominal_abi_layout_json_projection_owner.pgy': 'SelfMirJsonNominalAbiLayout SelfMirJsonNominalAbiLayoutForType SelfMirJsonOwnedAbiLayoutForType',
    'option_nominal_abi_layout_json_projection_owner.pgy': 'SelfMirJsonOptionNominalAbiLayout',
    'json_projection_support_owner.pgy': 'SelfMirJsonOptionalString',
    'parallel_capture_json_projection_owner.pgy': 'SelfMirJsonParallelCaptureBoundary',
    'routine_param_json_projection_owner.pgy': 'SelfMirJsonRoutineGenericConstraint SelfMirJsonRoutineParam',
    'required_map_backing_wire_schema_owner.pgy': 'SelfMirRequiredMapBackingRoutineFields',
}
SCHEMA = Path(__file__).with_name('mir_binary_fields.def')
FIELDS = SCHEMA.read_text(encoding='utf-8').splitlines()
if len(set(FIELDS)) != len(FIELDS) or len(FIELDS) > 4096:
    raise ValueError('invalid MIR field ordinals')


def field(name):
    number = FIELDS.index(name)
    return '!' + chr(63 + number // 64) + chr(63 + number % 64) + '\t'


def header(literal):
    """Translate only constants, never a runtime document."""
    src = json.loads(literal)
    out = []
    at = 0
    markers = {'{': '(', '}': ')', '[': '<', ']': '>', ',': ';', ':': '=',
               'true': 'T', 'false': 'F', 'null': 'N', '0': '+?', '1': '+@'}
    while at < len(src):
        token = re.compile(r'"[^"]*"|true|false|null|[01{},:\[\]]').match(src, at)
        if not token:
            raise ValueError(f'unsupported MIR constant {literal!r}')
        item = token[0]
        at = token.end()
        if item.startswith('"'):
            name = item[1:-1]
            out.append(field(name) if src[at:at+1] == ':' else '\t' + name + '\t')
        else:
            out.append(markers[item])
    return json.dumps(''.join(out))


def binary_writes(source, names, token):
    # The length check still protects the String ABI. Escape only the two
    # reserved binary payload bytes. No JSON literal is built here.
    source = re.sub(
        r'if JsonStringLiteralRequiresEscape\((text\d+), [^;]+?\) \{\s*'
        r'TextBuilderAppend\(output, JsonStringLiteral\(\1\)\);\s*'
        r'\} else \{\s*TextBuilderAppend\(output, "\\""\); TextBuilderAppend\(output, \1\); '
        r'TextBuilderAppend\(output, "\\""\);\s*\}',
        r'TextBuilderAppend(output, MirPackedString(\1));', source)
    if 'JsonStringLiteralRequiresEscape' in source:
        raise ValueError('binary string projection contract changed')
    # This field's selector is an argument to the shared lane-site writer.
    source = re.sub(
        r'TextBuilderAppend\(output, ",\\""\);\s*TextBuilderAppend\(output, name\);\s*'
        r'TextBuilderAppend\(output, "\\":\["\);',
        'TextBuilderAppend(output, name);', source)
    keys = r'JsonEmitField(String|Bool|Number|Raw)\(\s*"(\w+)"\s*,\s*'
    def field_call(match):
        kind, key = match.groups()
        function = {'String': 'MirPackedStringField', 'Bool': 'MirPackedBoolField',
                    'Number': 'MirPackedFieldValue', 'Raw': 'MirPackedFieldValue'}[kind]
        return function + '(' + json.dumps(field(key)+'=') + ', '
    source = re.sub(r'(JsonEmitFieldNumber\(\s*"\w+",\s*)"0"', r'\g<1>MirPackedNumber(0)', source)
    source = re.sub(r'(JsonEmitFieldNumber\(\s*"\w+",\s*)(facts\.\w+\[row\])',
                    r'\g<1>MirPackedNumber(ToInt(\2))', source)
    source = source.replace('facts.domain_graph_id,', 'MirPackedString(facts.domain_graph_id),')
    source = re.sub(r'TextBuilderAppend\(\s*output,\s*("(?:\\.|[^"\\])*")\);',
                    lambda m: 'TextBuilderAppend(output, ' + header(m[1]) + ');', source)
    # Static prefixes in pure subrecords are the only framing outside
    # TextBuilderAppend. Process them before injecting encoded keys.
    def rewrite(m):
        t = m[0]
        if t in ('"expr0_region_sites"', '"expr1_region_sites"'):
            return json.dumps(';' + field(t[1:-1]) + '=<')
        if t.startswith('",\\"') or t in ('"}"', '"]"', '"null"'):
            return header(t)
        return names.get(t, t)
    source = token.sub(rewrite, source)
    source = re.sub(keys, field_call, source)
    if 'JsonEmitField' in source:
        raise ValueError('dynamic binary field id')
    return source


def field_table():
    # A lookup returns a borrowed schema name, without allocating a map on
    # each lookup. Group by 32 to bound the size of any one dispatch.
    lines = ['func MirPackedFieldCount() -> Int { return ' + str(len(FIELDS)) + '; }',
             '', 'func MirPackedFieldName(id: Int) -> String {']
    for i in range(0, len(FIELDS), 32):
        lines.append(f'    if id < {i+32} {{')
        for j, name in enumerate(FIELDS[i:i+32], i):
            lines.append(f'        if id == {j} {{ return "{name}"; }}')
        lines.append('    }')
    return '\n'.join(lines + ['    return "";', '}', ''])


def render(mir, rows, specialize, indexed, token, mask):
    names = {'JsonStringLiteral': 'MirPackedString', 'JsonEmitArray': 'MirPackedArray',
             'JsonEmitObject': 'MirPackedRecord', 'ToString': 'MirPackedNumber',
             'SelfMirJsonAbiLayoutId': 'SelfMirPackedLayoutId'}
    records = {}
    for owner, selected in PROJECTIONS.items():
        data = (mir / owner).read_text(encoding='utf-8')
        masked = mask(data)
        for name in selected.split():
            start = masked.index('func ' + name + '(')
            pos = masked.index('{', start) + 1
            depth = 1
            while depth:
                depth += (masked[pos] == '{') - (masked[pos] == '}')
                pos += 1
            records[name] = data[start:pos]
            names[name] = name.replace('SelfMir', 'SelfMirPacked', 1).replace('Json', '')
    program = 'program_json_artifact_writer_owner.pgy'
    writer_names = {k: k.removesuffix('WriteFile')+'WriteMemory'
                    for group in rows.values() for k in group}
    for name in writer_names.values():
        names[name] = name.replace('SelfMir', 'SelfMirPacked', 1).replace('Json', '')
    names['SelfMirProgramWriteStorage'] = 'SelfMirPackedStorage'
    notice = '// Generated by scripts/render_mir_json_memory_projection.py from MIR schema owners.\n'
    result = {'../lib/mir_packed_fields.pgy': notice + field_table()}
    dependencies = []
    for owner, selected in PROJECTIONS.items():
        section = '\n\n'.join(binary_writes(records[n], names, token) for n in selected.split())
        dependencies.append(section)
    groups = {'packed_types_projection.pgy': [], 'packed_declaration_projection.pgy': [],
              'packed_metadata_projection.pgy': []}
    for owner, body in zip(PROJECTIONS, dependencies, strict=True):
        if owner == 'declaration_json_projection_owner.pgy':
            dest = 'packed_declaration_projection.pgy'
        elif 'abi' in owner or owner == 'json_projection_support_owner.pgy':
            dest = 'packed_types_projection.pgy'
        else:
            dest = 'packed_metadata_projection.pgy'
        groups[dest].append(body)
    common = 'import "program_json_artifact_writer_owner.pgy";\nimport "packed_value_owner.pgy";\n'
    owner_imports = {
        'packed_types_projection.pgy': '',
        'packed_declaration_projection.pgy': 'import "packed_types_projection.pgy";\n',
        'packed_metadata_projection.pgy': 'import "packed_types_projection.pgy";\nimport "packed_declaration_projection.pgy";\n',
    }
    for path, fragments in groups.items():
        result[path] = notice + common + owner_imports[path] + '\n' + '\n\n'.join(fragments) + '\n'
    for owner, group in rows.items():
        def lower(body):
            return binary_writes(body, names, token)
        body = '\n\n'.join(specialize(source, writer_names) for source in group.values())
        body = indexed(body, lower) if owner == program else lower(body)
        path = owner.split('_json')[0] + '_packed_projection.pgy'
        deps = ['packed_metadata_projection.pgy']
        if owner == program:
            deps += ['member_windows_owner.pgy', 'instruction_packed_projection.pgy',
                     'intent_execution_packed_projection.pgy']
        elif owner.startswith('instruction_'):
            deps += ['expression_identity_packed_projection.pgy', 'local_ref_packed_projection.pgy',
                     'runtime_call_abi_packed_projection.pgy']
        imports = ''.join(f'import "{f}";\n' for f in deps)
        result[path] = notice + imports + '\n' + body + '\n'
    return result
