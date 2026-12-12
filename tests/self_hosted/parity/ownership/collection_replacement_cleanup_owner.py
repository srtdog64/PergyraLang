import hashlib
import json
import os
from pathlib import Path
import re
import shutil
import subprocess
import tempfile

root = Path(os.environ['PGY_TEST_ROOT']).resolve()
driver = Path(os.environ.get('PGY_SELF_DRIVER_BIN', root / 'bin/pgy-self-driver')).resolve()
native = Path(os.environ.get('PGY_BIN', root / 'bin/pgy')).resolve()
clang = shutil.which(os.environ.get('CLANG_BIN', 'clang'))
if not driver.is_file() or not native.is_file() or not clang:
    raise SystemExit('collection-replacement: native compiler, installed driver and clang are required')
(root / '.tmp/self_hosted').mkdir(exist_ok=True, parents=True)
work = Path(tempfile.mkdtemp(prefix='collection-replacement.', dir=root / '.tmp/self_hosted'))

def run(name, args, *, env=None, timeout=60):
    result = subprocess.run([str(a) for a in args], cwd=root, env=env,
                            capture_output=True, timeout=timeout)
    (work / (name + '.out')).write_bytes(result.stdout)
    (work / (name + '.err')).write_bytes(result.stderr)
    return result

def require(ok, message):
    if not ok:
        raise SystemExit(f'collection-replacement: {message}; evidence={work}')

cases = [
    ('join', 'tests/self_hosted/parity/fixture/loop_local_collection_cleanup_join_shadow_restored.pgy', b''),
    ('exits', 'tests/cases/collection_replacement/owned_string_exits.pgy', b'5\n0\nalpha\nalpha\nalpha\n3\n'),
]
flags = [clang, '-O0', '-g', '-fwrapv', '-fno-strict-aliasing',
         '-fsanitize=address,undefined', '-fno-omit-frame-pointer', '-pthread',
         '-I' + str(root / 'src/runtime'), '-I' + str(root / 'src')]
env = os.environ.copy()
env['ASAN_OPTIONS'] = 'detect_leaks=1'
runtime = work / 'runtime.o'
compiled = run('runtime', flags + ['-DPGY_LLVM_ENABLED', '-c', root / 'src/runtime/pgy_runtime_lib.c', '-o', runtime])
require(compiled.returncode == 0, 'LLVM runtime build failed')
summary = {'driver_sha256': hashlib.sha256(driver.read_bytes()).hexdigest(),
           'native_sha256': hashlib.sha256(native.read_bytes()).hexdigest(), 'runs': []}

proof_source = 'tests/self_hosted/parity/fixture/collection_replacement_mode_proof.pgy'
for backend in ['c', 'llvm']:
    exe = work / ('mode-proof.' + backend + '.exe')
    built = run(backend + '.mode-proof.build', [native, '--native-pipeline', proof_source,
                '--backend=' + backend, '--opt=dev', '-o', exe.relative_to(root)])
    require(built.returncode == 0, backend + ' replacement proof did not compile')
    executed = run(backend + '.mode-proof.run', [exe], timeout=10)
    require(executed.returncode == 0 and executed.stderr == b'' and
            executed.stdout == (b'true\ntrue\nfalse\nfalse\nfalse\ntrue\nfalse\nfalse\ntrue\ntrue\n'
                                b'true\nfalse\nfalse\nfalse\ntrue\nfalse\nfalse\nfalse\nfalse\nfalse\n'),
            backend + ' missing/forged replacement authority was accepted')

mir = work / 'exits.mir.json'
emitted = run('exits.mir', [driver, '--emit-mir-json-verified', cases[1][1], '-o', mir.relative_to(root)])
require(emitted.returncode == 0 and mir.exists(), 'exit-control typed MIR production failed')
original = json.loads(mir.read_text())
mutations = []
for mutation in ['missing-borrowed-owner', 'unsupported-entrypoint']:
    changed = json.loads(json.dumps(original))
    for routine in changed['routines']:
        if mutation == 'missing-borrowed-owner':
            if routine['name'] == 'Repeated':
                require(any(f['origin'] == 'borrowed-literal' for f in routine['collection_ownership_facts']),
                        'exit control has no borrowed-literal evidence')
                routine['collection_ownership_facts'] = []
                routine['collection_ownership_fact_count'] = 0
        elif routine['name'] == 'Main':
            routine['return'] = 'Bool'
    target = work / (mutation + '.mir.json')
    target.write_text(json.dumps(changed, separators=(',', ':')))
    mutations.append((mutation, target))

replacement_mir = work / 'replacement.mir.json'
emitted = run('replacement.mir', [driver, '--emit-mir-json-verified',
              'tests/cases/collection_replacement/owned_string_rhs.pgy', '-o', replacement_mir.relative_to(root)])
require(emitted.returncode == 0 and replacement_mir.exists(), 'replacement control MIR production failed')
replacement = json.loads(replacement_mir.read_text())
routine = next(routine for routine in replacement['routines'] if routine['name'] == 'Main')
require(routine['collection_ownership_fact_count'] == 1, 'replacement control has no unique ownership row')
routine['collection_ownership_facts'] = []
routine['collection_ownership_fact_count'] = 0
unknown_replacement = work / 'missing-replacement-row.mir.json'
unknown_replacement.write_text(json.dumps(replacement, separators=(',', ':')))

handoff_source = 'tests/self_hosted/parity/fixture/loop_constructor_handoff_retirement.pgy'
handoff_mir = work / 'handoff.mir.json'
emitted = run('handoff.mir', [driver, '--emit-mir-json-verified', handoff_source, '-o', handoff_mir.relative_to(root)])
require(emitted.returncode == 0 and handoff_mir.exists(), 'constructor handoff MIR production failed')
ownership_mutations = []
for mutation in ['missing-constructor-handoff', 'wrong-constructor-field']:
    document = json.loads(handoff_mir.read_text())
    ledger = next(routine['call_handoff'] for routine in document['routines'] if routine['name'] == 'Tally')
    actions = [row for row in ledger['actions'] if row['row'] == 'handed-off']
    require(len(actions) == 2, 'expected both names and types handoff actions')
    action = actions[0]
    if mutation == 'missing-constructor-handoff':
        ledger['actions'].remove(action)
        ledger['action_count'] -= 1
    else:
        action['parameter_index'] += 10
    target = work / (mutation + '.mir.json')
    target.write_text(json.dumps(document, separators=(',', ':')))
    ownership_mutations.append((mutation, target))

early_exit = work / 'exit-before-handoff.pgy'
early_exit.write_text((root / handoff_source).read_text().replace(
    '        let bindings: Bindings =',
    '        if index == count - 1 { return total; }\n        let bindings: Bindings =', 1))
early_exit_mir = work / 'exit-before-handoff.mir.json'
emitted = run('exit-before-handoff.mir', [driver, '--emit-mir-json-verified', early_exit.relative_to(root),
              '-o', early_exit_mir.relative_to(root)])
require(emitted.returncode == 0 and early_exit_mir.exists(), 'early exit control MIR production failed')

skip_handoff = work / 'repeat-before-handoff.pgy'
skip_handoff.write_text((root / handoff_source).read_text().replace(
    '        let bindings: Bindings =',
    '        if index == 0 { index = index + 1; continue; }\n        let bindings: Bindings =', 1))
skip_handoff_mir = work / 'repeat-before-handoff.mir.json'
emitted = run('repeat-before-handoff.mir', [driver, '--emit-mir-json-verified', skip_handoff.relative_to(root),
              '-o', skip_handoff_mir.relative_to(root)])
require(emitted.returncode == 0 and skip_handoff_mir.exists(), 're-entry control MIR production failed')
ownership_mutations.append(('repeat-before-handoff', skip_handoff_mir))

explicit_push_mir = work / 'explicit-owned-push.mir.json'
emitted = run('explicit-owned-push.mir', [driver, '--emit-mir-json-verified',
              'tests/self_hosted/parity/fixture/explicit_owned_string_push.pgy',
              '-o', explicit_push_mir.relative_to(root)])
require(emitted.returncode == 0 and explicit_push_mir.exists(), 'explicit owned push MIR production failed')

returned_clone_mir = work / 'returned-clone.mir.json'
emitted = run('returned-clone.mir', [driver, '--emit-mir-json-verified',
              'tests/self_hosted/parity/fixture/returned_clone_field_borrow.pgy',
              '-o', returned_clone_mir.relative_to(root)])
require(emitted.returncode == 0 and returned_clone_mir.exists(), 'returned clone MIR production failed')
document = json.loads(returned_clone_mir.read_text())
routine = next(routine for routine in document['routines'] if routine['name'] == 'MakeSnapshot')
clone = next(row for row in routine['collection_ownership_facts'] if row['origin'] == 'clone')
ledger = routine['call_handoff']
action = next(row for row in ledger['actions'] if row['binding_syntax_id'] == clone['binding_syntax_id'])
require(clone['element_ownership'] == 'owned-elements' and clone['disposition'] == 'handed-off' and
        action['row'] == 'handed-off', 'returned clone has no exact constructor transfer')
# Replay the retained constructor input representation used by the fixed DRV-2 input.
clone.update(element_ownership='retired', disposition='retired')
action.update(row='kept', action='KEEP_ROW_STATE', divergence='SELF_RETIRED_CONSTRUCTOR_INPUT_KEPT')
retired_clone_mir = work / 'retired-constructor-clone.mir.json'
retired_clone_mir.write_text(json.dumps(document, separators=(',', ':')))
action['parameter_index'] = 0
wrong_clone_field_mir = work / 'wrong-returned-clone-field.mir.json'
wrong_clone_field_mir.write_text(json.dumps(document, separators=(',', ':')))
ownership_mutations.append(('wrong-returned-clone-field', wrong_clone_field_mir))
ledger['actions'].remove(action)
ledger['action_count'] -= 1
missing_clone_capture_mir = work / 'missing-returned-clone-capture.mir.json'
missing_clone_capture_mir.write_text(json.dumps(document, separators=(',', ':')))
ownership_mutations.append(('missing-returned-clone-capture', missing_clone_capture_mir))

writeback_mir = work / 'owned-inout-writeback.mir.json'
emitted = run('owned-inout-writeback.mir', [driver, '--emit-mir-json-verified',
              'tests/self_hosted/parity/fixture/inout_owned_string_writeback.pgy',
              '-o', writeback_mir.relative_to(root)])
require(emitted.returncode == 0 and writeback_mir.exists(), 'inout writeback MIR production failed')
document = json.loads(writeback_mir.read_text())
callee = next(routine for routine in document['routines'] if routine['name'] == 'Append')
for mutation, kind in [('missing-inout-append-receipt', 'owned-string-push'),
                       ('missing-inout-pop-receipt', 'owned-string-pop')]:
    matching = [instruction for block in callee['blocks'] for instruction in block['instructions']
                if (instruction.get('collection_ownership_receipt') or {}).get('kind') == kind]
    require(matching, 'writeback control needs a ' + kind + ' receipt')
    receipt = matching[0]['collection_ownership_receipt']
    matching[0]['collection_ownership_receipt'] = None
    target = work / (mutation + '.mir.json')
    target.write_text(json.dumps(document, separators=(',', ':')))
    ownership_mutations.append((mutation, target))
    matching[0]['collection_ownership_receipt'] = receipt

for backend, extension in [('c', 'c'), ('llvm', 'll')]:
    extra = [] if backend == 'c' else [runtime]
    for name, source, expected in cases:
        stem = name + '.' + backend
        artifact = work / (name + '.' + extension)
        mode = ['--emit-c-artifact-verified', source] if backend == 'c' else [
            '--emit-source-llvm-ir-verified', source, '-o']
        emitted = run(stem + '.emit', [driver, *mode, artifact.relative_to(root)])
        require(emitted.returncode == 0 and artifact.is_file(), stem + ' emission failed')
        exe = work / (stem + '.exe')
        observer = [root / 'tests/cases/collection_replacement/observe_alloc.c',
                    '-Wl,--wrap=malloc,--wrap=realloc,--wrap=free']
        if name == 'exits':
            observer += ['-DPGY_EXPECT_ALLOCATIONS=4', '-DPGY_EXPECT_BYTES=128', '-DPGY_EXPECT_PEAK=2']
        built = run(stem + '.build', flags + [artifact, *extra, *observer, '-lm', '-o', exe])
        require(built.returncode == 0, stem + ' artifact did not compile')
        executed = run(stem + '.run', [exe], env=env, timeout=10)
        require(executed.returncode == 0 and executed.stdout == expected,
                stem + ' runtime output or sanitizer failure')
        expected_memory = b'ownership: allocations=6 frees=6 live=0 freed_bytes=72 peak=3\n' if name == 'join' else b'ownership: allocations=4 frees=4 live=0 freed_bytes=128 peak=2\n'
        require(executed.stderr == expected_memory, stem + ' physical release observation drifted')
        summary['runs'].append({'input': name, 'backend': backend,
                                'artifact_sha256': hashlib.sha256(artifact.read_bytes()).hexdigest(),
                                'memory': executed.stderr.decode().strip()})

        # Mutate emitted artifacts, not compiler source spelling. Removing the
        # actual release calls must let the independent sanitizer find a leak.
        if name == 'join':
            text = artifact.read_text()
            pattern = r'(?m)^\s*pgy_as_drop_owned\(&pgy_local_\d+\);[^\S\n]*$' if backend == 'c' else r'(?m)^\s*call void @pgy_as_drop_owned\(ptr %pgy\.local\.\d+\)[^\S\n]*$'
            suppressed, changed = re.subn(pattern, '', text)
            require(changed > 0, stem + ' has no release for the leak control')
            mutant = work / ('suppressed.' + extension)
            mutant.write_text(suppressed)
            mutant_exe = work / ('suppressed.' + backend + '.exe')
            built = run(stem + '.suppressed.build', flags + [mutant, *extra, '-lm', '-o', mutant_exe])
            require(built.returncode == 0, stem + ' leak control did not compile')
            leaked = run(stem + '.suppressed.run', [mutant_exe], env=env, timeout=10)
            require(leaked.returncode != 0 and b'LeakSanitizer: detected memory leaks' in leaked.stderr,
                    stem + ' sanitizer failed to detect the suppressed cleanup')
        elif backend == 'c':
            text = artifact.read_text()
            pattern = r'(?m)^(    pgy_as pgy_replacement_\d+ = [^\n]+;\n)(    pgy_as_drop_storage\(&pgy_local_\d+\);\n)'
            reordered, changed = re.subn(pattern, r'\2\1', text)
            require(changed > 0, 'no fresh RHS/release pair for the ordering control')
            mutant = work / 'premature.c'
            mutant.write_text(reordered)
            mutant_exe = work / 'premature.c.exe'
            built = run('premature.build', flags + [mutant, *observer, '-lm', '-o', mutant_exe])
            require(built.returncode == 0, 'ordering control did not compile')
            premature = run('premature.run', [mutant_exe], env=env, timeout=10)
            require(premature.returncode != 0 and b'peak=1' in premature.stderr,
                    'physical observer missed cleanup before RHS evaluation')

    for name, source, expected in [('handoff', handoff_mir, b'0\n9\n30\n7\n'),
                                   ('exit-before-handoff', early_exit_mir, b'0\n0\n19\n7\n'),
                                   ('explicit-owned-push', explicit_push_mir, b'header: ownership check done\n'),
                                   ('returned-clone', returned_clone_mir, b'owner snapshot\n'),
                                   ('retired-constructor-clone', retired_clone_mir, b'owner snapshot\n'),
                                   ('owned-inout-writeback', writeback_mir, b'1\n4\n-1\n-1\nfalse\n1\n')]:
        stem = name + '.' + backend
        artifact = work / (name + '.' + extension)
        emitted = run(stem + '.emit', [driver, '--mir-json-backend=' + backend,
                      source.relative_to(root), '-o', artifact.relative_to(root)])
        require(emitted.returncode == 0 and artifact.exists(), stem + ' lowering failed')
        sanitized = artifact
        if backend == 'llvm':
            text, changed = re.subn(r'(?m)^(define [^{]*\))([^{]*)\{[^\S\n]*$',
                                    r'\1\2 sanitize_address {', artifact.read_text())
            require(changed > 0, stem + ' has no functions to sanitize')
            sanitized = work / (name + '.asan.ll')
            sanitized.write_text(text)
        exe = work / (stem + '.exe')
        memory = b''
        observer = []
        if name in ('returned-clone', 'retired-constructor-clone'):
            freed_bytes = 94 if backend == 'c' else 70
            observer = [root / 'tests/cases/collection_replacement/observe_alloc.c',
                        '-Wl,--wrap=malloc,--wrap=realloc,--wrap=free', '-DPGY_EXPECT_ALLOCATIONS=4',
                        f'-DPGY_EXPECT_BYTES={freed_bytes}', '-DPGY_EXPECT_PEAK=4']
            memory = f'ownership: allocations=4 frees=4 live=0 freed_bytes={freed_bytes} peak=4\n'.encode()
        elif name == 'owned-inout-writeback':
            observer = [root / 'tests/cases/collection_replacement/observe_alloc.c',
                        '-Wl,--wrap=malloc,--wrap=realloc,--wrap=free', '-DPGY_EXPECT_ALLOCATIONS=59',
                        '-DPGY_EXPECT_BYTES=1149', '-DPGY_EXPECT_PEAK=7']
            memory = b'ownership: allocations=59 frees=59 live=0 freed_bytes=1149 peak=7\n'
        built = run(stem + '.build', flags + [sanitized, *extra, *observer, '-lm', '-o', exe])
        require(built.returncode == 0, stem + ' sanitizer build failed')
        executed = run(stem + '.run', [exe], env=env, timeout=10)
        require(executed.returncode == 0 and executed.stdout == expected and executed.stderr == memory,
                stem + ' failed output, memory, or lifetime check')
        summary['runs'].append({'input': name, 'backend': backend,
                                'artifact_sha256': hashlib.sha256(artifact.read_bytes()).hexdigest(),
                                'memory': memory.decode().strip() or 'ASan/LSan clean'})
    for mutation, source in ownership_mutations:
        artifact = work / (mutation + '.' + extension)
        rejected = run(backend + '.' + mutation, [driver, '--mir-json-backend=' + backend,
                       source.relative_to(root), '-o', artifact.relative_to(root)])
        require(rejected.returncode != 0 and not artifact.exists() and
                b'stage=collection_ownership_transition' in rejected.stdout + rejected.stderr,
                backend + ' accepted or misdiagnosed ' + mutation)

    refused = work / ('retaining.' + extension)
    source = 'tests/self_hosted/parity/fixture/loop_local_collection_cleanup_join_shadow_invalid.pgy'
    mode = ['--emit-c-artifact-verified', source] if backend == 'c' else ['--emit-source-llvm-ir-verified', source, '-o']
    rejected = run(backend + '.retaining', [driver, *mode, refused.relative_to(root)])
    require(rejected.returncode != 0 and not refused.exists() and
            b'borrow_boundary_escape' in rejected.stdout + rejected.stderr,
            backend + ' retained storage was admitted or failed for another reason')
    unknown = work / ('unknown-replacement.' + extension)
    rejected = run(backend + '.unknown-replacement', [driver, '--mir-json-backend=' + backend,
                   unknown_replacement.relative_to(root), '-o', unknown.relative_to(root)])
    require(rejected.returncode != 0 and not unknown.exists() and
            b'Array<String> cleanup requires an admitted ownership row: routine=0 local=0' in rejected.stdout + rejected.stderr,
            backend + ' guessed ownership for an unproved replacement')
    for mutation, source in mutations:
        artifact = work / (mutation + '.' + extension)
        rejected = run(backend + '.' + mutation,
                       [driver, '--mir-json-backend=' + backend, source.relative_to(root), '-o', artifact.relative_to(root)])
        reason = {
            'missing-borrowed-owner': b'Array<String> replacement requires its admitted ownership row',
            'unsupported-entrypoint': b'stage=entrypoint routine=0 name=Main parameter=-1 type=Bool',
        }[mutation]
        require(rejected.returncode != 0 and not artifact.exists() and
                reason in rejected.stdout + rejected.stderr,
                backend + ' accepted or misdiagnosed ' + mutation)

(work / 'result.json').write_text(json.dumps(summary, indent=2) + '\n')
print(f'[collection-replacement] PASS: installed C/LLVM, RHS-before-release, exits, constructor handoff, leak controls and negative checks; evidence={work}')
