#!/usr/bin/env bash
set -euo pipefail
# Source-issued current backing remains distinct from raw MIR wire claims.
root="$(cd "$(dirname "${BASH_SOURCE[0]}")/../../../.." && pwd)"
source "$root/tests/pgy_binary_path_helpers.sh"
pgy_prepend_windows_runtime_paths
driver="$(pgy_select_optional_exe_binary "${PGY_SELF_DRIVER_BIN:-$root/bin/pgy-self-driver}")"
native="$(pgy_select_optional_exe_binary "${PGY_BIN:-$root/bin/pgy}")"
pgy_require_runnable_binary_here current-backing-authority "$driver"
pgy_require_runnable_binary_here current-backing-authority "$native"
cc="${PGY_SELFHOST_CC:-gcc}"; clang="${PGY_SELFHOST_CLANG:-clang}"
mkdir -p "$root/.tmp/self_hosted"
w=$(mktemp -d "$root/.tmp/self_hosted/current-backing-authority.XXXXXX")
old="$root/tests/self_hosted/parity/fixture/current_backing_authority"
for c in fresh-string fresh-bool rebind-bool rebind-string foreign-string mixed;do cp "$old/$c.pgy" "$w/$c.pgy";done
cd "$root";rel=${w#"$root/"}
"$cc" -DPGY_LLVM_ENABLED -Isrc -Isrc/runtime -c src/runtime/pgy_runtime_lib.c -o "$w/runtime.o"
for case in fresh-string fresh-bool rebind-bool mixed;do
 timeout 30s "$native" "$rel/$case.pgy" --native-pipeline --backend=c -o "$rel/$case.native.exe" > "$w/$case.native.compile.log" 2>&1
 timeout 10s "$w/$case.native.exe" > "$w/$case.native.stdout" 2> "$w/$case.native.stderr";test ! -s "$w/$case.native.stderr"
 timeout 60s "$driver" --emit-mir-json-verified "$rel/$case.pgy" -o "$rel/$case.mir.json" > "$w/$case.mir.stdout" 2> "$w/$case.mir.stderr"
 timeout 60s "$driver" --emit-mir-json-verified "$rel/$case.pgy" > "$w/$case.memory" 2> "$w/$case.memory.stderr";test ! -s "$w/$case.memory.stderr"
 python3 - "$w/$case.mir.json" "$w/$case.memory" "$case" <<'PY'
import json,sys,pathlib
a,b=map(pathlib.Path,sys.argv[1:3]);raw=a.read_bytes();memory=b.read_bytes();assert memory==raw or memory==raw+b'\n'
j=json.loads(raw);assert 'required_map_backing_facets' not in j
actual={}
for r in j['routines']:
 count='function_param_flow_summary_count';rows='function_param_flow_summaries'
 assert (count in r)==(rows in r)
 if count in r:
  assert r[count]==1 and r[rows]==[{'parameter_index':0,'mask':0,'array_preserved':3}]
  actual[r['name']]=r[rows]
expected=['Lookup','Render'] if sys.argv[3] in ('fresh-string','mixed') else []
assert sorted(actual)==expected,(sys.argv[3],actual)
PY
 timeout 60s "$driver" --emit-c-artifact-verified "$rel/$case.pgy" "$rel/$case.c" > "$w/$case.c.emit.log" 2>&1
 timeout 60s "$driver" --emit-source-llvm-ir-verified "$rel/$case.pgy" -o "$rel/$case.llvm" > "$w/$case.llvm.emit.log" 2>&1
 "$cc" -x c -std=c11 -O0 -D_POSIX_C_SOURCE=200809L -Isrc -Isrc/runtime -pthread "$w/$case.c" -o "$w/$case.c.exe" -lm > "$w/$case.c.compile.log" 2>&1
 "$clang" -x ir -c "$w/$case.llvm" -o "$w/$case.llvm.o" > "$w/$case.llvm.compile.log" 2>&1
 "$cc" "$w/$case.llvm.o" "$w/runtime.o" -pthread -lm -o "$w/$case.llvm.exe" >> "$w/$case.llvm.compile.log" 2>&1
 for leg in c llvm;do timeout 10s "$w/$case.$leg.exe" > "$w/$case.$leg.stdout" 2> "$w/$case.$leg.stderr";cmp "$w/$case.native.stdout" "$w/$case.$leg.stdout";test ! -s "$w/$case.$leg.stderr";done
done
for case in rebind-string foreign-string;do
 rc=0;timeout 30s "$native" --native-pipeline --mir-json --error-format=json "$rel/$case.pgy" > "$w/$case.native.compile.log" 2>&1 || rc=$?;test "$rc" = 1
 for leg in mir c llvm;do
  rc=0
  case "$leg" in
   mir) timeout 60s "$driver" --emit-mir-json-verified "$rel/$case.pgy" -o "$rel/$case.$leg" > "$w/$case.$leg.log" 2>&1 || rc=$?;;
   c) timeout 60s "$driver" --emit-c-artifact-verified "$rel/$case.pgy" "$rel/$case.$leg" > "$w/$case.$leg.log" 2>&1 || rc=$?;;
   llvm) timeout 60s "$driver" --emit-source-llvm-ir-verified "$rel/$case.pgy" -o "$rel/$case.$leg" > "$w/$case.$leg.log" 2>&1 || rc=$?;;
  esac
  echo "$rc" > "$w/$case.$leg.exit";[[ "$rc" = 1 || "$rc" = 2 ]];test ! -e "$w/$case.$leg";grep -aF 'first incomplete backing frame' "$w/$case.$leg.log"
 done
done
python3 - "$w" <<'PY'
import pathlib,json,sys,copy
w=pathlib.Path(sys.argv[1]);raw=json.loads((w/'fresh-string.mir.json').read_text())
def target(x):return next(r for r in x['routines'] if r['name']=='Lookup')
def write(name,x):(w/(name+'.mir.json')).write_text(json.dumps(x,separators=(',',':')))
write('raw-unchanged',raw)
x=copy.deepcopy(raw);target(x)['function_param_flow_summaries'][0]['mask']=16;target(x)['function_param_flow_summaries'][0]['array_preserved']=0;write('raw-other-mask',x)
x=copy.deepcopy(raw);del target(x)['function_param_flow_summary_count'];write('missing-count',x)
x=copy.deepcopy(raw);del target(x)['function_param_flow_summaries'];write('missing-array',x)
x=copy.deepcopy(raw);target(x)['function_param_flow_summary_count']=2;write('count-mismatch',x)
x=copy.deepcopy(raw);target(x)['function_param_flow_summary_count']=1.0;write('noninteger-count',x)
x=copy.deepcopy(raw);target(x)['function_param_flow_summaries']=[0];write('nonobject-row',x)
x=copy.deepcopy(raw);target(x)['function_param_flow_summaries'][0]['other']=1;write('extra-row-field',x)
x=copy.deepcopy(raw);target(x)['function_param_flow_summaries'][0]['array_preserved']=2;write('bad-preservation',x)
s=json.dumps(raw,separators=(',',':'));key='"function_param_flow_summary_count":1';assert key in s;(w/'duplicate-count.mir.json').write_text(s.replace(key,key+','+key,1))
s=json.dumps(raw,separators=(',',':'));key='"mask":0';# restrict duplicate to exact packet rather than a different schema member
prefix='"function_param_flow_summaries":[{"parameter_index":0,'
assert prefix+key in s;(w/'duplicate-mask.mir.json').write_text(s.replace(prefix+key,prefix+key+','+key,1))
PY
for leg in c llvm;do
 timeout 60s "$driver" --mir-json-backend="$leg" "$rel/raw-unchanged.mir.json" -o "$rel/raw-unchanged.$leg" > "$w/raw-unchanged.$leg.log" 2>&1
 timeout 60s "$driver" --mir-json-backend="$leg" "$rel/raw-other-mask.mir.json" -o "$rel/raw-other-mask.$leg" > "$w/raw-other-mask.$leg.log" 2>&1
 # Legacy raw masks may change receipt digest but cannot issue a new current proof; no execution on altered data.
 for case in missing-count missing-array count-mismatch noninteger-count nonobject-row extra-row-field bad-preservation duplicate-count duplicate-mask;do
  rc=0;timeout 60s "$driver" --mir-json-backend="$leg" "$rel/$case.mir.json" -o "$rel/$case.$leg" > "$w/$case.$leg.log" 2>&1 || rc=$?
  echo "$rc" > "$w/$case.$leg.exit";[[ "$rc" = 1 || "$rc" = 2 ]];test ! -e "$w/$case.$leg"
  grep -Eiq 'error|refus|reject|invalid|function_param|code:' "$w/$case.$leg.log"
 done
done
echo "[current-backing-authority] four source runtime pairs, two source refusals, nine raw malformed claims: PASS; evidence=$rel"
