"""Compile-only falsifiers; never execute their generated programs."""
from copy import deepcopy
from pathlib import Path
import hashlib
import json
import sys

def routine(doc,name):
    found=[r for r in doc['routines'] if r['name']==name]
    assert len(found)==1
    return found[0]

def row(doc,name,kind,arg0=None):
    found=[o for b in routine(doc,name)['blocks'] for o in b['instructions']
           if o['kind']==kind and (arg0 is None or o['arg0']==arg0)]
    assert len(found)==1,(name,kind,arg0,len(found))
    return found[0]

def write(out,name,doc):
    p=out/(name+'.json')
    assert not p.exists()
    p.write_text(json.dumps(doc,separators=(',',':'))+'\n',encoding='utf-8')
    print(name,hashlib.sha256(p.read_bytes()).hexdigest())

originalp,probep,out=map(Path,sys.argv[1:])
original=json.loads(originalp.read_text())
assert routine(original,'WidenedReturn')['return']=='Double'
r=row(original,'WidenedReturn','return')
assert r['abi_type_name']=='Float' and r['expr0']=='FloatValue()'
d=row(original,'Main','def','widened')
assert d['abi_type_name']=='Double' and d['expr0']=='FloatValue()'
out.mkdir(exist_ok=False)
write(out,'original-unchanged',original)
changed=deepcopy(original)
row(changed,'WidenedReturn','return')['abi_type_name']='Double'
write(out,'return-wide-abi-false',changed)
changed=deepcopy(original)
row(changed,'WidenedReturn','return')['abi_type_name']='Int'
write(out,'return-incompatible-abi',changed)
changed=deepcopy(original)
row(changed,'Main','def','widened')['abi_type_name']='Float'
write(out,'definition-narrow-abi-conflict',changed)
# Identically typed graph from the producer, rather than editing graph text.
# The signature remains Double, but its forged narrow ABI must not make an
# already-Double call eligible for a Float -> Double conversion.
assert probep.is_file()
probe=json.loads(probep.read_text())
assert row(probe,'WidenLocal','return')['abi_type_name']=='Float'
assert row(probe,'Main','def','direct')['abi_type_name']=='Double'
r=row(probe,'ForwardDouble','return')
assert r['abi_type_name']=='Double' and r['expr0']=='ExistingDouble()'
write(out,'probes-unchanged',probe)
changed=deepcopy(probe)
row(changed,'ForwardDouble','return')['abi_type_name']='Float'
write(out,'return-false-narrow-abi',changed)
