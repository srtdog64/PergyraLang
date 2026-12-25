"""Pinned Stage1 contract; no executable path selection from user input."""
import hashlib,json,re
from pathlib import Path

F=Path("tests/self_hosted/parity/fixture/formal_element_copy_stage1")
B=Path("tests/cases/function_param_flow_summary")
O=Path("tests/cases/inout_formal_element_store/constructor_argument_then_set_copied_valid.pgy")

# mode, source, sha256, expected stdout, selected capture index
ROWS=(
 ("original","positive",O,"4deb8e0a8caa92fea7906bff874a13546b7fd80df09888da8f86cbf835527c8e",b"first\n77\n",0),
 ("renamed","positive",F/"renamed.pgy","e37577345c48068c361d39d3d4453ac9fe6ae99bbcdba118e7fc21cb93e60f4f",b"first\n77\n",0),
 ("index1","positive",F/"index1.pgy","b2d1cba941fb853540dc1dc48ba9710982c3ac8f934e90b9d729794131ff59f9",b"second\n77\n",1),
 ("indexexpr","outside",F/"indexexpr.pgy","75fd23c1d229eeca59c95c518f160ee971909dd3d2f092682a2d11174be34cd4",b"first\n77\n",None),
 ("multifield","outside",F/"multifield.pgy","99cda2fdc217dc976d7bd4dcf1ec4895b6f40ac7fe6ad0bc8e6273d3eadb3131",b"first\n77\n",None),
 ("option_some_invalid","native-refused",B/"array_result_owned_element_option_some_invalid.pgy","a17c1ade73b234f5a4709aa72c9056cb6999df5720b8fbce5b23902a6d2b3fbe",None,None),
 ("aggregate_escape_invalid","native-refused",B/"array_element_inout_escape_by_value_clone_invalid.pgy","eb96fd5d120073fd37c7a2088635ed322bc96aa81cc08f41153275c9378a48cd",None,None),
 ("defer_drop_invalid","native-refused",B/"array_result_owned_element_defer_after_drop_invalid.pgy","9c2e8dc74e13a8426e53e3ed2209f1dd905a8daf682642d2624e04b1a6159102",None,None),
)
NATIVE_ERRORS={
 "option_some_invalid":("A retained String element has no current permanent-literal source proof",),
 "aggregate_escape_invalid":(
     "Borrowed ref boundary value 'groups' cannot escape through assignment rebind into 'output' from 'groups[0]'.",
     "Borrowed ref boundary value 'groups' cannot escape through helper/function call to 'Capture' from '<target>'.",
     "Borrowed ref boundary value 'groups' cannot escape through helper/function call to 'Capture' from 'groups'."),
 "defer_drop_invalid":("Deferred String read requires its Array owner to remain live: a later cleanup still reads this source",),
}
SELF_FACTS={
 "indexexpr":("- boundary: unproved_formal_element_use_entry","- type: Array<String>"),
 "multifield":("- boundary: unproved_formal_element_use_entry","- type: Array<String>"),
 "option_some_invalid":("- boundary: owned_element_escape","- type: String"),
 "aggregate_escape_invalid":("- boundary: readonly_aggregate_capture","- type: nominal aggregate"),
 "defer_drop_invalid":("- boundary: indexed_string_read_after_deep_drop","- use: deferred body"),
}
def sha(data):return hashlib.sha256(data).hexdigest()
def inputs(root):
    result={}
    for name,mode,src,pin,expected,index in ROWS:
        source=root/src
        if source.is_symlink() or source.parent.is_symlink() or not source.is_file() or sha(source.read_bytes())!=pin:
            raise ValueError("formal element copy fixture bytes drifted: "+str(src))
        result[name]=(src, expected or b"",dict(source_sha256=pin,
            expected_stdout_sha256=sha(expected) if expected is not None else None,
            formal_stage1_mode=mode, formal_stage1_index=index))
    return result

def native_refused(name, result, artifact=None):
    status,stdout,stderr=result[:3]
    expected=NATIVE_ERRORS[name]
    lines=stderr.decode(errors="replace").splitlines()
    errors=[line for line in lines if line.startswith("[ERROR]")]
    return (status==1 and not stdout and (artifact is None or not artifact.exists())
        and len(errors)==len(expected)
        and all(re.fullmatch(r"\[ERROR\] [0-9]+:[0-9]+ - "+re.escape(want), actual)
                for want,actual in zip(expected,errors))
        and f"pgy: {len(expected)} error(s); aborting" in lines)

def self_refused(name,result,artifact=None):
    status,stdout,stderr=result[:3]
    lines=stdout.decode(errors="replace").splitlines()
    required=["Diagnostic: pgy.selfhost.semantic.v1","Status: error","Stage: semantic",
              "Severity: error","Code: borrow_boundary_escape","Facts:",*SELF_FACTS[name]]
    if not(status==1 and not stderr and lines and lines[0]==required[0] and
           all(lines.count(x)==1 for x in required) and (artifact is None or not artifact.exists())):
        return False
    at=lines.index("Facts:")
    return (all(x in required or x.startswith(("Reason: ","Fix: ","Span: ")) for x in lines[:at]) and
            tuple(lines[at+1:])==SELF_FACTS[name])

def check_landing(mir,index):
    def need(ok,msg):
        if not ok:raise ValueError(msg)
    doc=json.loads(mir.read_bytes())
    rs=[r for r in doc["routines"] if r["source_syntax_id"]==4]
    need(len(rs)==1,"missing exact routine 4")
    routine=rs[0]
    need(len(routine["params"])==1 and routine["params"][0]["source_syntax_id"]==6
         and routine["params"][0]["type"]=="Array<String>","formal identity mismatch")
    captures=[];mutations=[]
    for block in routine["blocks"]:
        for pos,ins in enumerate(block["instructions"]):
            rc=ins.get("collection_ownership_receipt") or {}
            if rc.get("kind")=="owned-string-set" and rc.get("receiver_binding_syntax_id")==6 and rc.get("source_binding_syntax_id")==0:
                mutations.append((block["id"],pos,ins["id"]))
            g=ins.get("expr0_graph")
            if not g:continue
            ns=g["nodes"];r=ns[g["root"]]
            def child(n,side):
                at=n.get(side)
                need(isinstance(at,int) and 0<=at<len(ns),"malformed graph edge")
                return ns[at]
            if r.get("kind")!="call_argument":continue
            ctor=child(r,"left")
            if ctor.get("kind")!="call" or ctor.get("call_target_syntax_id")!=1:continue
            clone=child(r,"right")
            need(clone["kind"]=="call_argument","constructor argument missing Clone wrapper")
            cc=child(clone,"left")
            need(cc["kind"]=="call" and cc["call_target_name"]=="Clone" and cc["call_target_kind"]=="direct","not actual Clone call")
            ix=child(clone,"right");need(ix["kind"]=="index","Clone operand not indexed formal")
            leaf,sub=child(ix,"left"),child(ix,"right")
            need(leaf["binding_syntax_id"]==6 and leaf["binding_ordinal"]==0 and
                 sub["kind"]=="integer_literal" and sub["text"]==str(index),"exact Clone/index/formal mismatch")
            need(ins.get("source_type")=="AST_LET_DECL","Clone not on let declaration lane")
            captures.append((block["id"],pos,ins["id"],g["digest"]))
    need(len(captures)==1 and len(mutations)==1,"expected unique capture and owned Set")
    need(captures[0][0]==mutations[0][0] and captures[0][1]<mutations[0][1],"Clone not before release in same block")
    return {"source_function_id":4,"source_formal_id":6,"source_constructor_id":1,
            "capture":captures[0],"mutation":mutations[0],"index":index}
