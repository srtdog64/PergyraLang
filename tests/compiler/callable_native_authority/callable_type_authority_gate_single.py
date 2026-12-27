#!/usr/bin/env python3
"""Expected-red callable type authority gate. A fixed compiler must pass all
positive source cases. A diagnostic/refusal is not a pass for these programs."""
import argparse, hashlib, json, subprocess, sys
from pathlib import Path

CASES = {
    "ordered_factory": ("f35531962a670d4e37cc3df7493f790c79f2bc98c87ee049c54084320e2ba8e8", {"f": "func(Int)->Int"}, b"5\n"),
    "typed_local_shadow_control": ("ecb9b8d3f78e14b0df53bb45a64b13cd366303986668345f3e0e1c66ec00d80d", {"Pick": "func(Int)->Int", "n": "Int"}, b"8\n"),
    "local_callable_shadow": ("b597ef775e67a74becad6bac8906c05f9a5147c8c6f6d33ec528ce0b1942384e", {"Pick": "func(Int)->Int", "n": "Int"}, b"8\n"),
    "bare_factory_value": ("8dd84452f903193e569b614e58f96cb4e5e914321ad4d1a66ff9b1c8c6d105ef", {"factory": "func()->func(Int)->Int", "f": "func(Int)->Int"}, b"5\n"),
    "forward_factory_admitted": ("c3451ecbb827213c3b125f962ac9b9300cbf9980ead99b0247c8f7c3d6908c7b", {"f": "func(Int)->Int"}, b"5\n"),
}

def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--only", choices=("c","llvm"), required=True)
    ap.add_argument("--c-bin", type=Path, required=True)
    ap.add_argument("--llvm-bin", type=Path, required=True)
    ap.add_argument("--output-dir", type=Path, required=True)
    args=ap.parse_args()
    root=Path(__file__).resolve().parent
    output=args.output_dir.resolve()
    output.mkdir(parents=True, exist_ok=False)
    failures=[]
    for name,(sha,types,expected) in CASES.items():
        src=root/(name+".pgy")
        if hashlib.sha256(src.read_bytes()).hexdigest()!=sha:
            raise SystemExit(f"source pin mismatch: {src}")
        for backend,compiler in (("c",args.c_bin),("llvm",args.llvm_bin)):
            if backend!=args.only: continue
            d=output/(name+"-"+backend); d.mkdir()
            base=[str(compiler.resolve()),str(src),"--native-pipeline","--backend="+backend]
            def run(label,cmd):
                try:
                    r=subprocess.run(cmd,cwd=d,capture_output=True,timeout=20)
                except subprocess.TimeoutExpired as e:
                    (d/(label+".out")).write_bytes(e.stdout or b"")
                    (d/(label+".err")).write_bytes(e.stderr or b"")
                    failures.append((name,backend,label,"timeout"));return None
                (d/(label+".out")).write_bytes(r.stdout)
                (d/(label+".err")).write_bytes(r.stderr)
                return r
            result=run("mir",base+["--mir-json"])
            if result is None or result.returncode!=0:
                failures.append((name,backend,"MIR must admit",None if result is None else result.returncode))
            else:
                try:
                    j=json.loads(result.stdout)
                    mains=[r for r in j["routines"] if r["name"]=="Main"]
                    assert len(mains)==1
                    for target,want in types.items():
                        rows=[r for r in mains[0]["source_locals"] if r["name"]==target]
                        assert len(rows)==1 and rows[0]["binding_syntax_id"]>0
                        assert rows[0]["type"]==want,(target,rows[0]["type"],want)
                        defs=[i for b in mains[0]["blocks"] for i in b["instructions"] if i["kind"]=="def" and i["binding_syntax_id"]==rows[0]["binding_syntax_id"]]
                        assert len(defs)==1 and defs[0]["abi_type_name"] in (None,want), (target,"ABI type drift")
                except (AssertionError,KeyError,TypeError,ValueError) as exc:
                    failures.append((name,backend,"source local type oracle",str(exc)))
            exe=d/"program"
            r=run("compile",base+["-o",str(exe)])
            if r is None or r.returncode!=0 or not exe.is_file():
                failures.append((name,backend,"compile must succeed",None if r is None else r.returncode))
            else:
                r=run("runtime",[str(exe)])
                if r is None or r.returncode!=0 or r.stdout!=expected:
                    failures.append((name,backend,"exact runtime output",None if r is None else (r.returncode,r.stdout.decode(errors="replace"))))
    result={"cases":len(CASES),"backends":1,"failures":failures,"status":"FAIL" if failures else "PASS"}
    (output/"receipt.json").write_text(json.dumps(result,indent=2)+"\n")
    print(json.dumps(result,indent=2))
    return bool(failures)
if __name__=="__main__":
    sys.exit(main())
