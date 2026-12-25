"""Exact baseline/current source and raw-route ratchet; compile-only fixture inputs."""
import pathlib,subprocess,sys,hashlib,json
probe,candidate,baseline,manifest,out=sys.argv[1:]
out=pathlib.Path(out)
assert not out.is_absolute() and not pathlib.Path(manifest).is_absolute()
assert pathlib.Path(candidate).is_absolute() and pathlib.Path(baseline).is_absolute()
out.mkdir(parents=True,exist_ok=True)
fixtures=pathlib.Path('tests/self_hosted/parity/fixture/current_projection_boundary')
positives=('original','reverse','renamed')
outside=('initial_and_twice','one_edge','read_middle','subtract','alias_zone','escape_zone','two_independent_zones','wrong_field_type','if_wrapped_method','if_wrapped_call','bare_return')
def sha(b):return hashlib.sha256(b).hexdigest()
assert sha(pathlib.Path(baseline).read_bytes())=="0f1c964e34884b813ce5e914580bfb548ad852e160f424077f6bfa7b0d832526"
receipts={"artifact_identity":{"baseline_driver":sha(pathlib.Path(baseline).read_bytes()),"candidate_driver":sha(pathlib.Path(candidate).read_bytes()),"probe":sha(pathlib.Path(probe).read_bytes()),"manifest":sha(pathlib.Path(manifest).read_bytes())}}
def run(label,cmd,artifact=None):
    # Same input and output path for both builds: no path-dependent source or
    # diagnostic differences hidden by broad fuzzy matching.
    if artifact:assert not artifact.exists(),artifact
    try:r=subprocess.run(list(map(str,cmd)),capture_output=True,timeout=90)
    except subprocess.TimeoutExpired as e:
        (out/(label+'.timeout')).write_bytes((e.stdout or b'')+(e.stderr or b''))
        raise AssertionError((label,'timeout'))
    assert r.returncode in (0,1),(label,r.returncode)
    (out/(label+'.stdout')).write_bytes(r.stdout);(out/(label+'.stderr')).write_bytes(r.stderr)
    (out/(label+'.exit')).write_text(str(r.returncode)+'\n')
    data=None
    if artifact and artifact.exists():
        data=artifact.read_bytes();artifact.rename(out/(label+'.artifact'))
    return r.returncode,r.stdout,r.stderr,data
def normalize(b,driver):
    # Replace only literal executable path set by this harness, if printed.
    # All source paths, diagnostics, codes and remaining bytes must agree.
    return b.replace(str(pathlib.Path(driver).resolve()).encode(),b'<installed-driver>').replace(str(driver).encode(),b'<installed-driver>')
def compare(label,arguments,artifact=None):
    a=run(label+'.baseline',[baseline,*arguments],artifact)
    b=run(label+'.candidate',[candidate,*arguments],artifact)
    assert a[0]==b[0],(label,a[0],b[0])
    if a[0]==0: assert a[1]==b[1],(label,'successful stdout bytes')
    else: assert normalize(a[1],baseline)==normalize(b[1],candidate),(label,'diagnostic stdout')
    assert normalize(a[2],baseline)==normalize(b[2],candidate),(label,'stderr')
    assert a[3]==b[3],(label,'artifact')
    receipts[label]={'status':a[0],'normalized_stdout_sha256':sha(normalize(a[1],baseline)),'normalized_stderr_sha256':sha(normalize(a[2],baseline)),'artifact_sha256':None if a[3] is None else sha(a[3])}
    return b
for name in positives+outside:
    src=pathlib.Path('tests/cases/abi_pipeline/projection_chain_abi/main.pgy') if name=='original' else fixtures/(name+'.pgy')
    artifact=out/'route.artifact'
    mir=compare(name+'.source-mir',['--emit-mir-json-verified',src,'-o',artifact],artifact)
    compare(name+'.default-C',[src])
    compare(name+'.source-LLVM',['--emit-source-llvm-ir-verified',src,'-o',artifact],artifact)
    diag=(out/(name+'.probe.json'))
    rc,stdout,stderr,_=run(name+'.probe',[probe,src,manifest,'1' if name in positives else '0',diag])
    if name in positives:
        assert rc==0 and diag.is_file() and mir[0]==0 and mir[3]==diag.read_bytes()
        assert b'CURRENT_PROJECTION_RECEIPT ' in stdout and b'CURRENT_PROJECTION_RAW_EMPTY_WRONG_PAYLOAD_FIVE_COORDINATES_DUPLICATE_ATTACH_REFUSED' in stdout
        # Raw reconstructed AST canonical re-emission and old bridge must be
        # byte/status identical, whether the pre-existing route succeeds or
        # refuses. The new code cannot reissue a source proof on these paths.
        for flag in ('--canonicalize-mir-json','--canonicalize-oracle-mir-json','--mir-json'):
            compare(name+'.raw-'+flag[2:],[flag,diag,'--machine-manifest-json',manifest])
        for target in ('c','llvm'):
            compare(name+'.raw-direct-'+target,['--mir-json-backend='+target,diag,'-o',artifact],artifact)
    else:
        assert not diag.exists() and b'CURRENT_PROJECTION_RECEIPT ' not in stdout
        if mir[0]==0:assert rc==0 and b'CURRENT_PROJECTION_OUTSIDE' in stdout,(name,rc)
        else:assert rc==mir[0],(name,rc,mir[0])
    receipts[name+'.probe']={'status':rc,'source_mir_status':mir[0],'source_sha256':sha(src.read_bytes()),'present':name in positives}
(out/'route-comparison.receipt.json').write_text(json.dumps(receipts,indent=2)+'\n')
