"""Exact compile-only source refusal/unchanged raw/control gate; never executes fixture programs."""
from pathlib import Path as P
import subprocess,sys,hashlib,json,shutil
root,native,baseline,candidate,e=map(P,sys.argv[1:])
root=root.resolve()
assert native.is_absolute() and baseline.is_absolute() and candidate.is_absolute()
assert not e.is_absolute()
w=root/e;w.mkdir(parents=True,exist_ok=False)
sha=lambda b:hashlib.sha256(b).hexdigest()
case_root=P('tests/cases/function_param_flow_summary')
targets=('array_local_owned_push_use_after_drop_invalid','array_result_owned_use_after_drop_invalid')
positive=('array_release_factory_reader_deepdrop_valid','array_result_owned_factory_deepdrop_valid','array_result_owned_clone_deepdrop_valid','array_result_owned_mapkeys_deepdrop_valid','string_element_clone_after_drop_valid','returned_owned_array_independent_push_landed_valid')
refused=('array_local_owned_push_double_drop_invalid','array_result_owned_double_drop_invalid','array_result_owned_element_defer_after_drop_invalid','array_result_owned_element_defer_lifo_drop_then_read_invalid')
target_diag=b'ArrayDropOwnedStrings: binding was moved or released'
native_diag=b"Array<String> 'rows' was moved or released and cannot be used again."
assert sha(baseline.read_bytes())=='2212a2b1c029f870729e9402f439b4a2e43ee9f9887178da5e3db0336ddd6b25'
assert sha(native.read_bytes())=='c8f3e816518b153e59ff414e358dd810256dcab527ede229a2c3a636b73a793e'
rows=[]
def run(label,args,artifact=None):
 if artifact: assert not (root/artifact).exists(),artifact
 r=subprocess.run(list(map(str,args)),cwd=root,capture_output=True,timeout=120)
 (w/(label+'.stdout')).write_bytes(r.stdout);(w/(label+'.stderr')).write_bytes(r.stderr);(w/(label+'.exit')).write_text(str(r.returncode)+'\n')
 out=None
 if artifact and (root/artifact).exists():
  out=(root/artifact).read_bytes();(root/artifact).rename(w/(label+'.artifact'))
 assert r.returncode in (0,1,2),(label,r.returncode)
 return (r.returncode,r.stdout,r.stderr,out)
def source(mode,driver,src,artifact):
 if mode=='mir':return [driver,'--emit-mir-json-verified',src,'-o',artifact],artifact
 if mode=='explicit-c':return [driver,'--emit-c-artifact-verified',src,artifact],artifact
 if mode=='llvm':return [driver,'--emit-source-llvm-ir-verified',src,'-o',artifact],artifact
 return [driver,src],None
def same(a,b,lab):
 def norm(data,driver):return data.replace(str(driver).encode(),b'<installed-driver>')
 assert a[0]==b[0] and norm(a[1],baseline)==norm(b[1],candidate) and norm(a[2],baseline)==norm(b[2],candidate) and a[3]==b[3],lab
def line_present(x,msg):
 return any(msg in line for line in (x[1]+b'\n'+x[2]).splitlines())
def record(name,mode,old,new):
 rows.append({'case':name,'mode':mode,'prior':old[0],'current':new[0],
              'prior_artifact_sha':None if old[3] is None else sha(old[3]),'current_artifact_sha':None if new[3] is None else sha(new[3])})
 (w/'receipt.partial.json').write_text(json.dumps(rows,indent=2)+'\n')
def check(name,src,kind):
 artifact=e/'shared.artifact'
 for backend in ('c','llvm'):
  emit='--emit-c' if backend=='c' else '--emit-llvm'
  q=run(name+'.native.'+backend,[native,src,'--native-pipeline','--backend='+backend,emit,'-o',artifact],artifact)
  if kind=='target':assert q[0]==1 and q[3] is None and line_present(q,native_diag),(name,backend,q[:3])
  if kind=='positive':assert q[0]==0 and q[3],(name,backend,q[:3])
 for mode in ('mir','default-c','explicit-c','llvm'):
  args,output=source(mode,baseline,src,artifact);old=run(name+'.base.'+mode,args,output)
  args,output=source(mode,candidate,src,artifact);new=run(name+'.new.'+mode,args,output)
  if kind=='target':
   assert old[0]==0 and (old[3] if output else old[1]),(name,mode,'prior did not falsely publish')
   assert new[0]==1 and new[3] is None and line_present(new,target_diag),(name,mode,new[:3])
  else:
   if kind=='positive' and mode=='mir':assert old[0]==0,(name,mode,old[:3])
   same(old,new,(name,mode))
  record(name,mode,old,new)
 if kind=='target':
  # Existing raw MIR has no new source-only authority; raw behavior unchanged.
  raw=(w/(name+'.base.mir.artifact')).relative_to(root)
  for backend in ('c','llvm'):
   old=run(name+'.raw.base.'+backend,[baseline,'--mir-json-backend='+backend,raw,'-o',artifact],artifact)
   new=run(name+'.raw.new.'+backend,[candidate,'--mir-json-backend='+backend,raw,'-o',artifact],artifact)
   same(old,new,(name,'raw',backend));record(name,'raw-'+backend,old,new)
for name in targets:check(name,case_root/(name+'.pgy'),'target')
for name in positive:check(name,case_root/(name+'.pgy'),'positive')
for name in refused:check(name,case_root/(name+'.pgy'),'baseline')
# Causal controls generated only in isolated evidence, no tracked fixture/corpus expansion.
body=(root/case_root/(targets[0]+'.pgy')).read_text()
assert body.count('    ArrayDropOwnedStrings(rows);\n    Log(ArrayLength(rows));')==1
controls={
 'read-before-drop':body.replace('    ArrayDropOwnedStrings(rows);\n    Log(ArrayLength(rows));','    Log(ArrayLength(rows));\n    ArrayDropOwnedStrings(rows);'),
 'different-binding':body.replace('    ArrayDropOwnedStrings(rows);','    let other: Array<String> = ["safe"];\n    ArrayDropOwnedStrings(rows);').replace('Log(ArrayLength(rows))','Log(ArrayLength(other))'),
 'shadowed-binding':body.replace('    Log(ArrayLength(rows));','    if true { let rows: Array<String> = ["safe"]; Log(ArrayLength(rows)); }'),
 'rebind-before-read':body.replace('    Log(ArrayLength(rows));','    rows = [];\n    Log(ArrayLength(rows));'),
 'deferred-read-before-drop':body.replace('    ArrayDropOwnedStrings(rows);\n    Log(ArrayLength(rows));','    defer { ArrayDropOwnedStrings(rows); };\n    defer { Log(ArrayLength(rows)); };')
}
for name,text in controls.items():
 src=e/(name+'.pgy');(root/src).write_text(text);check(name,src,'baseline')
(w/'receipt.json').write_text(json.dumps({'scope':'compile-only, two exact current-source refusals, raw/control unchanged','native_sha':sha(native.read_bytes()),'baseline_sha':sha(baseline.read_bytes()),'candidate_sha':sha(candidate.read_bytes()),'rows':rows},indent=2)+'\n')
print('OWNED_STRING_DROP_READ_SOURCE_TWO_REFUSALS_RAW_AND_CONTROLS_UNCHANGED')
