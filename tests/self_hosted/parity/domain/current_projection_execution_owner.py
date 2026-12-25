"""Strict production source-only C/LLVM projection execution gate. Native-invalid inputs never execute."""
from pathlib import Path as P
import sys,subprocess,json,hashlib,re,copy,os
native,candidate,baseline,manifest,out=map(P,sys.argv[1:6])
assert len(sys.argv)==7 and hashlib.sha256(candidate.read_bytes()).hexdigest()==sys.argv[6]
assert all(p.is_absolute() for p in (native,candidate,baseline))
assert not manifest.is_absolute() and not out.is_absolute()
assert hashlib.sha256(baseline.read_bytes()).hexdigest()=='12eeaca640f5092c0e188c7c621ca098b5a61be145ddb642a4ba2a004a86cab1'
assert hashlib.sha256(native.read_bytes()).hexdigest()=='c8f3e816518b153e59ff414e358dd810256dcab527ede229a2c3a636b73a793e'
out.mkdir(parents=True,exist_ok=False)
fixture=P('tests/self_hosted/parity/fixture/current_projection_boundary')
positive={'original':P('tests/cases/abi_pipeline/projection_chain_abi/main.pgy'),'reverse':fixture/'reverse.pgy','renamed':fixture/'renamed.pgy','reordered_slots':P('tests/self_hosted/parity/fixture/current_projection_execution/reordered_slots.pgy')}
outside=[x for x in sorted(fixture.glob('*.pgy')) if x not in positive.values()]
fixture_pins={'tests/cases/abi_pipeline/projection_chain_abi/main.pgy': '21e7e8f5d219a8bc1b5562e14e79c466b1038ead1cec0f517397f99b9ebba96f', 'tests/self_hosted/parity/fixture/current_projection_boundary/alias_zone.pgy': '5b41f59e5b1d4b80e2d62ba498610a56be2e877002662367f853eeaf81490ed8', 'tests/self_hosted/parity/fixture/current_projection_boundary/bare_return.pgy': '6a65a24c88bff8a5d0a200d1f27259c56e068561eb09cd4dfac6b3883d04fdc2', 'tests/self_hosted/parity/fixture/current_projection_boundary/escape_zone.pgy': 'e8d09a42305c0fe00556fe9a7a861f2a52115c9a59dd92653b517c0f20b77897', 'tests/self_hosted/parity/fixture/current_projection_boundary/if_wrapped_call.pgy': '6d5502e5cca17bafe8e73631fecd0b11f9ef5e5f8ad27bba43d5ab5abccc1333', 'tests/self_hosted/parity/fixture/current_projection_boundary/if_wrapped_method.pgy': '2678e35b10bc5aa7a8d24ff9790e15d9dc751c6055d816218d0a199b07d440ee', 'tests/self_hosted/parity/fixture/current_projection_boundary/initial_and_twice.pgy': '16673bfee788ee8307901ecc21f3426842cde6f620d929de7721eded045e260c', 'tests/self_hosted/parity/fixture/current_projection_boundary/one_edge.pgy': '0ba1cf829155cbeb6576f933a3f8504c7866c9c4224e23be44da68314848df6e', 'tests/self_hosted/parity/fixture/current_projection_boundary/read_middle.pgy': 'c6003cd655621f2836ade39babe2b0d04662ebdb59b841f8d6dfe5a1c29601ff', 'tests/self_hosted/parity/fixture/current_projection_boundary/renamed.pgy': 'dceb0c56ffa5592aeb523aeba8988ab204e01b0491d27b6012485b0eded9be3e', 'tests/self_hosted/parity/fixture/current_projection_boundary/reverse.pgy': '8598c9cda2e6ec5692a4f08c49b65f9d7d32db8b9beba9a66f84abbe8d0d3a6a', 'tests/self_hosted/parity/fixture/current_projection_boundary/subtract.pgy': 'ea3cee306a25c1e39fbecd265db655dd960247425f3f198436459c0470711745', 'tests/self_hosted/parity/fixture/current_projection_boundary/two_independent_zones.pgy': 'dd649567d7d1201a747f502d5bf54827fc194f91eb410214bf7878c17a1e11b5', 'tests/self_hosted/parity/fixture/current_projection_boundary/wrong_field_type.pgy': '541f76321ea3859615650f3d5d401256605afe6f61aaebe46bd75432e8789e64'}
fixture_pins['tests/self_hosted/parity/fixture/current_projection_execution/reordered_slots.pgy']='7f578078ec5ed002873aa9916e5afea797fd923641dcd36984c70aa8b4f3bba7'
assert set(map(str,list(positive.values())+outside))==set(fixture_pins)
for path, digest in fixture_pins.items():assert hashlib.sha256(P(path).read_bytes()).hexdigest()==digest
assert hashlib.sha256(manifest.read_bytes()).hexdigest()=="44872a80153f54b29a207a5b96abd746ef289b0ebbfdc4220bdfd28c8789b4f2"
rows={}
def sha(b):return hashlib.sha256(b).hexdigest()
def run(label,cmd,artifact=None):
    argv=list(map(str,cmd)); (out/(label+'.command.json')).write_text(json.dumps(argv)+'\n')
    if artifact:assert not artifact.exists()
    r=subprocess.run(argv,capture_output=True,timeout=180)
    for suff,data in [('stdout',r.stdout),('stderr',r.stderr),('exit',str(r.returncode).encode()+b'\n')]:
        (out/(label+'.'+suff)).write_bytes(data)
    data=artifact.read_bytes() if artifact and artifact.is_file() else None
    return r.returncode,r.stdout,r.stderr,data
def expect_zero(label,cmd,artifact=None):
    r=run(label,cmd,artifact);assert r[0]==0,(label,r[0]);assert artifact is None or r[3],label
    return r
def norm(b,driver):return b.replace(str(driver).encode(),b'<installed-driver>')
def compare(label,args,artifact=None):
    a=run(label+'.baseline',[baseline,*args],artifact)
    if artifact and artifact.exists():artifact.rename(out/(label+'.baseline.artifact'))
    b=run(label+'.candidate',[candidate,*args],artifact)
    if artifact and artifact.exists():artifact.rename(out/(label+'.candidate.artifact'))
    assert a[0] in (0,1) and a[0]==b[0] and norm(a[1],baseline)==norm(b[1],candidate) and norm(a[2],baseline)==norm(b[2],candidate) and a[3]==b[3],label
    rows[label]={'status':a[0],'artifact_sha':None if a[3] is None else sha(a[3]),'stderr_sha':sha(norm(a[2],baseline))}
    return b
def checkpoint():
    (out/'receipt.partial.json').write_text(json.dumps(rows,indent=2)+'\n')
gcc=os.environ.get('PGY_SELFHOST_CC','gcc');clang=os.environ.get('PGY_SELFHOST_CLANG','clang')
runtime=out/'llvm-runtime.o'
expect_zero('runtime-object',[clang,'-DPGY_LLVM_ENABLED','-Isrc','-Isrc/runtime','-c','src/runtime/pgy_runtime_lib.c','-o',runtime],runtime)
def build_and_run(label,artifact,kind):
    exe=out/(label+'.exe')
    if kind=='c':
        args=[gcc,'-x','c','-std=c11','-O0','-fwrapv','-fno-strict-aliasing','-DPGY_RUNTIME_MAX_FILE_BYTES=2147483647u','-Isrc','-Isrc/runtime','-pthread',artifact,'-o',exe,'-lm']
    else:args=[clang,'-x','ir',artifact,'-x','none',runtime,'-pthread','-lm','-o',exe]
    expect_zero(label+'.build',args,exe)
    r=expect_zero(label+'.run',[exe]);assert r[1]==b'12\n' and not r[2],(label,r[1],r[2])
    return sha(r[1])
# Physical observer is only a test binary. Original emitted artifacts preserved.
# Independent C declarations deliberately use same expected private ABI shape;
# normal C and LLVM artifacts already compiled and executed before this observer.
observer_body=r"""
static int check(zone_cell *z, int64_t n, uint32_t e, uint32_t generation) {
    return z->pgy_generation==generation && z->PGY_MIDDLE.field_0==n && z->PGY_FINAL.field_0==n &&
        z->pgy_projection_state_4 && !z->pgy_projection_state_5 &&
        z->pgy_projection_state_6==e && z->pgy_projection_state_7==1 &&
        z->pgy_projection_state_8 && !z->pgy_projection_state_9 &&
        z->pgy_projection_state_10==e && z->pgy_projection_state_11==1;
}
int main(void) {
    subject_cell s={0}, t={0}; zone_cell a={0}, b={0};
    a.PGY_SUBJECT=&s; b.PGY_SUBJECT=&t; a.pgy_generation=123; b.pgy_generation=456;
    pgy_projection_init(&a); pgy_projection_init(&b);
    if(a.pgy_generation!=123 || b.pgy_generation!=456) return 70;
    if(a.pgy_generation!=123 || b.pgy_generation!=456 || a.pgy_projection_state_4 || !a.pgy_projection_state_5 || a.pgy_projection_state_6 || a.pgy_projection_state_7 ||
       a.pgy_projection_state_8 || !a.pgy_projection_state_9 || a.pgy_projection_state_10 || a.pgy_projection_state_11) return 71;
    s.field_0=12; pgy_projection_invalidate(&a); pgy_projection_sync(&a);
    if(!check(&a,12,1,123)) return 72;
    pgy_projection_sync(&a); if(!check(&a,12,1,123)) return 73;
    s.field_0=20; pgy_projection_invalidate(&a);
    if(a.pgy_generation!=123 || b.pgy_generation!=456 || a.pgy_projection_state_4 || !a.pgy_projection_state_5 || !a.pgy_projection_state_8 || a.pgy_projection_state_9 ||
       a.pgy_projection_state_6!=1 || a.pgy_projection_state_10!=1 || a.PGY_FINAL.field_0!=12) return 74;
    pgy_projection_sync(&a); if(!check(&a,20,2,123)) return 75;
    t.field_0=33; pgy_projection_invalidate(&b); pgy_projection_sync(&b);
    if(!check(&b,33,1,456) || !check(&a,20,2,123)) return 76;
    a.pgy_projection_state_6=UINT32_MAX; a.pgy_projection_state_10=UINT32_MAX;
    s.field_0=40; pgy_projection_invalidate(&a); pgy_projection_sync(&a);
    if(!check(&a,40,0,123) || !check(&b,33,1,456)) return 77;
    if(a.pgy_generation!=123 || b.pgy_generation!=456) return 78;
    return 0;
}
"""
def projection_ordinals(canonical):
    # Independent test oracle: join canonical source syntax IDs, not helper
    # text, slot spelling, directive order, or assumed field positions.
    doc=json.loads(canonical.read_text())
    edges=doc['domain_runtime_assignments']['projection_members']
    assert len(edges)==2 and all(e['operation']=='refresh' and not e['explicit_map'] for e in edges)
    targets={e['projection_slot_syntax_id'] for e in edges}
    first=[e for e in edges if e['source_slot_syntax_id'] not in targets]
    assert len(first)==1
    first=first[0]; second=[e for e in edges if e['source_slot_syntax_id']==first['projection_slot_syntax_id']]
    assert len(second)==1 and second[0]['owner_syntax_id']==first['owner_syntax_id']
    owner=[d for d in doc['decls'] if d['source_syntax_id']==first['owner_syntax_id']]
    assert len(owner)==1 and len(owner[0]['fields'])==3
    indices=[]
    for identity in (first['source_slot_syntax_id'],first['projection_slot_syntax_id'],second[0]['projection_slot_syntax_id']):
        exact=[i for i,field in enumerate(owner[0]['fields']) if field['source_syntax_id']==identity]
        assert len(exact)==1
        indices.append(exact[0])
    assert sorted(indices)==[0,1,2]
    return indices
def physical(name,c,ll,canonical):
    ctext=c.read_text();lltext=ll.read_text()
    subj,mid,final=projection_ordinals(canonical)
    assert (subj,mid,final)==((0,2,1) if name=='reordered_slots' else (0,1,2))
    body=observer_body.replace('PGY_SUBJECT',f'field_{subj}').replace('PGY_MIDDLE',f'field_{mid}').replace('PGY_FINAL',f'field_{final}')
    (out/(name+'.physical-ordinals.json')).write_text(json.dumps({'subject':subj,'middle':mid,'final':final})+'\n')
    # Exact emitted declaration/field anchor; neither observer runs if shape is not the reached ABI.
    z=re.findall(r'static inline void pgy_projection_init\((pgy_identity_cell_\d+) \*cell\)',ctext);assert len(z)==1
    zone=z[0]
    zp=re.findall(r'struct '+zone+r' \{ ([^}]+)\};',ctext);assert len(zp)==1
    sp=re.match(r'(pgy_identity_cell_\d+) \* field_0; pgy_scalar_logical_record_value_\d+ field_1; pgy_scalar_logical_record_value_\d+ field_2; uint32_t pgy_generation; ',zp[0]);assert sp
    subject=sp.group(1)
    assert len(re.findall(r'struct '+subject+r' \{ int64_t field_0; \};',ctext))==1
    for member,typ in [(4,'bool'),(5,'bool'),(6,'uint32_t'),(7,'int32_t'),(8,'bool'),(9,'bool'),(10,'uint32_t'),(11,'int32_t')]:
        assert f'{typ} pgy_projection_state_{member};' in zp[0]
    obs=out/(name+'.physical.c');obs.write_text('#define main pgy_original_main\n#include "'+str(c.resolve())+'"\n#undef main\ntypedef '+zone+' zone_cell;\ntypedef '+subject+' subject_cell;\n'+body)
    exe=out/(name+'.physical-c.exe')
    expect_zero(name+'.physical-C-build',[gcc,'-std=c11','-O0','-Isrc','-Isrc/runtime','-pthread',obs,'-lm','-o',exe],exe)
    expect_zero(name+'.physical-C-run',[exe])
    zone_row=zone.rsplit('_',1)[1]; subj_row=subject.rsplit('_',1)[1]
    assert re.search(r'%pgy\.identity\.cell\.'+zone_row+r' = type \{ ptr, %pgy\.scalar\.logical\.record\.value\.\d+, %pgy\.scalar\.logical\.record\.value\.\d+, i32, i1, i1, i32, i32, i1, i1, i32, i32 \}',lltext)
    assert '%pgy.identity.cell.'+subj_row+' = type { i64 }' in lltext
    assert lltext.count('define i32 @main()')==1
    observed=lltext.replace('define i32 @main()','define internal i32 @pgy.original.main()')
    for helper in ('init','invalidate','sync'):
        anchor='define internal void @pgy.projection.'+helper+'(ptr %cell)'
        assert observed.count(anchor)==1
        observed=observed.replace(anchor,anchor.replace('internal ',''))
    llobs=out/(name+'.physical.ll');llobs.write_text(observed)
    # Alter only visibility/name in test copy; helper body and field GEPs untouched.
    assert observed.replace('define internal i32 @pgy.original.main()','define i32 @main()').replace('define void @pgy.projection.','define internal void @pgy.projection.')==lltext
    lobs=out/(name+'.physical-llvm.c');lobs.write_text('''#include <stdbool.h>
#include <stdint.h>
typedef struct { int64_t field_0; } subject_cell;
typedef struct { int64_t field_0; } record_cell;
typedef struct {
    subject_cell *field_0; record_cell field_1,field_2; uint32_t pgy_generation;
    bool pgy_projection_state_4,pgy_projection_state_5; uint32_t pgy_projection_state_6; int32_t pgy_projection_state_7;
    bool pgy_projection_state_8,pgy_projection_state_9; uint32_t pgy_projection_state_10; int32_t pgy_projection_state_11;
} zone_cell;
extern void pgy_projection_init(zone_cell*) __asm__("pgy.projection.init");
extern void pgy_projection_invalidate(zone_cell*) __asm__("pgy.projection.invalidate");
extern void pgy_projection_sync(zone_cell*) __asm__("pgy.projection.sync");
'''+body)
    exe=out/(name+'.physical-llvm.exe')
    expect_zero(name+'.physical-LLVM-build',[clang,'-x','ir',llobs,'-x','c',lobs,'-x','none',runtime,'-pthread','-lm','-o',exe],exe)
    expect_zero(name+'.physical-LLVM-run',[exe])
for name,src in positive.items():
    # Fresh native both emit/build/run before any candidate fixture execution.
    nc=out/(name+'.native.c');nl=out/(name+'.native.ll')
    expect_zero(name+'.native-C',[native,'--native-pipeline',src,'--emit-c','-o',nc],nc)
    expect_zero(name+'.native-LLVM',[native,'--native-pipeline',src,'--emit-llvm','-o',nl],nl)
    a=build_and_run(name+'.native-C',nc,'c');b=build_and_run(name+'.native-LLVM',nl,'llvm')
    tmp=out/'same-route.artifact';mir=compare(name+'.source-mir',['--emit-mir-json-verified',src,'-o',tmp],tmp)
    assert mir[0]==0 and mir[3]
    canonical=out/(name+'.source-mir.candidate.artifact')
    cc=out/(name+'.candidate.c');cl=out/(name+'.candidate.ll')
    expect_zero(name+'.source-C',[candidate,'--emit-c-artifact-verified',src,cc],cc)
    expect_zero(name+'.source-LLVM',[candidate,'--emit-source-llvm-ir-verified',src,'-o',cl],cl)
    default=expect_zero(name+'.default-C',[candidate,src]);assert b'pgy_projection_sync' in default[1]
    d=build_and_run(name+'.candidate-C',cc,'c');e=build_and_run(name+'.candidate-LLVM',cl,'llvm')
    # Default C must be the exact same emitted artifact as verified source C.
    # Preserve bytes before assertion; no alternative legacy route accepted.
    default_artifact=out/(name+'.default.c');default_artifact.write_bytes(default[1])
    default_sha=sha(default[1]); exact_default=default[1]==cc.read_bytes()
    assert exact_default and a==b==d==e
    physical(name,cc,cl,canonical)
    for flag in ('--canonicalize-mir-json','--canonicalize-oracle-mir-json','--mir-json'):
        compare(name+'.raw-'+flag[2:],[flag,canonical,'--machine-manifest-json',manifest])
    for target in ('c','llvm'):
        r=compare(name+'.raw-direct-'+target,['--mir-json-backend='+target,canonical,'-o',tmp],tmp)
        assert r[0]==1 and r[3] is None
    rows[name]={'native_C_LLVM_and_candidate_C_LLVM_exact':True,'physical_observers':True,'default_c_byte_equal':exact_default,'default_c_sha':default_sha,'stdout_sha':a,'canonical_sha':sha(mir[3])}
    checkpoint()
# Out-of-scope source controls compile/emit only; never execute.
for src in outside:
    name=src.stem
    compare(name+'.source-mir',['--emit-mir-json-verified',src,'-o',out/'same-route.artifact'],out/'same-route.artifact')
    compare(name+'.default-C',[src])
    compare(name+'.source-LLVM',['--emit-source-llvm-ir-verified',src,'-o',out/'same-route.artifact'],out/'same-route.artifact')
    checkpoint()
canonical=out/'original.source-mir.candidate.artifact'
raw=json.loads(canonical.read_text());mutations={}
a=copy.deepcopy(raw);a['domain_topology']['domain_graph_id']+=1;mutations['foreign-graph']=a
a=copy.deepcopy(raw);a['domain_topology']['rows'].append(copy.deepcopy(a['domain_topology']['rows'][0]));mutations['duplicate-topology']=a
a=copy.deepcopy(raw);a['domain_topology']['rows'][1]['source_syntax_id']=a['domain_topology']['rows'][0]['source_syntax_id'];mutations['duplicate-directive']=a
a=copy.deepcopy(raw);a['domain_runtime_assignments']['projection_members'].append(copy.deepcopy(a['domain_runtime_assignments']['projection_members'][0]));mutations['duplicate-assignment']=a
a=copy.deepcopy(raw);a['decls'][1]['source_syntax_id']=a['decls'][0]['source_syntax_id'];mutations['duplicate-declaration-source-id']=a
a=copy.deepcopy(raw);caller=[r for r in a['routines'] if r['source_syntax_id']==31];assert len(caller)==1;caller[0]['source_locals'].append(copy.deepcopy(caller[0]['source_locals'][0]));mutations['duplicate-source-local-binding']=a
a=copy.deepcopy(raw);caller=[r for r in a['routines'] if r['source_syntax_id']==31];assert len(caller)==1;ins=caller[0]['blocks'][0]['instructions'];ins[1]['result']=ins[0]['result'];mutations['duplicate-constructor-ssa-result']=a
for name,document in mutations.items():
    p=out/(name+'.mir.json');p.write_text(json.dumps(document,separators=(',',':')))
    for target in ('c','llvm'):
        r=compare(name+'.raw-'+target,['--mir-json-backend='+target,p,'-o',out/'same-route.artifact'],out/'same-route.artifact')
        assert r[0]==1 and r[3] is None
    checkpoint()
(out/'receipt.json').write_text(json.dumps({'pass':True,'driver_sha':sha(candidate.read_bytes()),'baseline_sha':sha(baseline.read_bytes()),'native_sha':sha(native.read_bytes()),'rows':rows},indent=2)+'\n')
