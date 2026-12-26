"""Pinned named-record Stage 2 ownership contract; no fixture discovery."""
import copy
import hashlib
import json
import re
import runpy
from pathlib import Path

F=Path("tests/self_hosted/parity/fixture/formal_element_copy_stage2")
O=Path("tests/cases/inout_formal_element_store/struct_literal_field_then_set_copied_valid.pgy")
ROWS=(
 ("named",O,"d4b52a45716f414451c6e6bbfd68e6c497c6f88fee38e2ca02c26accad8e2a23",b"first\n77\n",0,"synthetic"),
 ("named-renamed",F/"renamed.pgy","5869df08c399ba6280dfd9e1e430c8aae1bdd7644c3ab867a12058e5adeb8e19",b"first\n77\n",0,"synthetic"),
 ("named-index1",F/"index1.pgy","d18f995b011e5b9a98e547285ad625894dcf5a4a29de1a8d5527ee202f2809d5",b"second\n77\n",1,"synthetic"),
 ("explicit",F/"explicit.pgy","50112df5b4278da14e505821b5f6b4e8f38f2312f2701007379a6d194d406914",b"first\n77\n",0,"explicit"),
 ("explicit-renamed",F/"explicit-renamed.pgy","694aed83de14365af22e85c3b81b9fdd439d9ce46dc1a3d0316a6d1af0f8230e",b"first\n77\n",0,"explicit"),
 ("explicit-index1",F/"explicit-index1.pgy","fd3f8e7e524bab85329d1e23fc7d243cef54e1d96b8f9ca2ec372d91578410da",b"second\n77\n",1,"explicit"),
)

def sha(data):return hashlib.sha256(data).hexdigest()
def need(ok,msg):
    if not ok:raise ValueError(msg)

def inputs(root):
    result={}
    for name,src,pin,expected,index,kind in ROWS:
        source=root/src
        need(not source.is_symlink() and not source.parent.is_symlink() and source.is_file()
             and sha(source.read_bytes())==pin,"formal named fixture bytes drifted: "+str(src))
        result[name]=(src,expected,dict(source_sha256=pin,expected_stdout_sha256=sha(expected),
            formal_stage2_mode=kind,formal_stage2_index=index))
    return result

def check_landing(mir,index,kind):
    doc=json.loads(mir.read_bytes())
    ds=[d for d in doc["decls"] if d["source_syntax_id"]==1]
    need(len(ds)==1 and len(ds[0]["fields"])==1,"canonical declaration identity")
    decl=ds[0];field=decl["fields"][0]
    need(field["source_syntax_id"]==3 and field["type"]=="String","canonical field identity")
    rs=[r for r in doc["routines"] if r["source_syntax_id"]==4]
    need(len(rs)==1 and len(rs[0]["params"])==1 and rs[0]["params"][0]["source_syntax_id"]==6
         and rs[0]["params"][0]["type"]=="Array<String>","formal identity")
    routine=rs[0]
    if kind=="explicit":
        handoff=routine["call_handoff"]
        need(handoff["complete"] and handoff["clone_count"]==0 and handoff["clones"]==[]
             and routine["collection_ownership_fact_count"]==0 and routine["collection_ownership_facts"]==[],
             "explicit Clone must not acquire a synthetic copy ledger")
    elif kind!="synthetic":
        raise ValueError("unknown named copy kind")
    captures=[];mutations=[]
    for block in routine["blocks"]:
        for pos,ins in enumerate(block["instructions"]):
            receipt=ins.get("collection_ownership_receipt") or {}
            if receipt.get("kind")=="owned-string-set":
                need(receipt.get("receiver_binding_syntax_id")==6 and receipt.get("source_binding_syntax_id")==0,
                     "wrong Set receipt")
                ix=ins["expr1_graph"];target=ins["collection_mutation_target_graph"]
                need(ix["nodes"][ix["root"]]["text"]==str(index) and
                     target["nodes"][target["root"]]["binding_syntax_id"]==6,"Set index/target")
                mutations.append((block["id"],pos,ins["id"]))
            g=ins.get("expr0_graph")
            if not g or ins.get("source_type")!="AST_LET_DECL":continue
            ns=g["nodes"];r=ns[g["root"]]
            if r["kind"]!="struct_field":continue
            def ch(n,side):
                at=n.get(side)
                need(isinstance(at,int) and 0<=at<len(ns),"graph edge")
                return ns[at]
            literal=ch(r,"left");binding=ch(r,"right")
            need(literal["kind"]=="struct_literal" and ch(literal,"left")["text"]==decl["name"] and
                 binding["kind"]=="struct_field_binding" and ch(binding,"left")["text"]==field["name"],
                 "literal/field spine")
            clone=ch(binding,"right");call=ch(clone,"left");elem=ch(clone,"right")
            need(clone["kind"]=="call_argument" and call["kind"]=="call" and
                 call["call_target_name"]=="Clone" and call["call_target_kind"]=="direct" and
                 call["call_target_syntax_id"]==0 and call["runtime_call_abi_id"]==0 and elem["kind"]=="index",
                 "typed Clone->Index missing")
            leaf=ch(elem,"left");sub=ch(elem,"right")
            need(leaf["binding_syntax_id"]==6 and leaf["binding_ordinal"]==0 and
                 sub["kind"]=="integer_literal" and sub["text"]==str(index),"Clone wrong formal/index")
            captures.append((block["id"],pos,ins["id"],g["digest"]))
    need(len(captures)==len(mutations)==1 and captures[0][0]==mutations[0][0] and
         captures[0][1]<mutations[0][1],"unique named Clone before Set")
    return {"source_function_id":4,"source_formal_id":6,"source_constructor_id":1,
            "source_field_id":3,"capture":captures[0],"mutation":mutations[0],"index":index,"kind":kind}

def forged_payloads(root,mir):
    """Compile-only adversarial graphs, from a current native-admitted positive."""
    graph_digest=runpy.run_path(str(root/"tests/self_hosted/parity/direct_mir/direct_mir_general_emitter_builtin_rows_mutations.py"))["graph_digest"]
    original=json.loads(mir.read_bytes())
    for mode in ("wrong-field","clone-abi","index-formal"):
        doc=copy.deepcopy(original)
        rs=[r for r in doc["routines"] if r["source_syntax_id"]==4]
        need(len(rs)==1,"forge routine identity")
        rows=[i for b in rs[0]["blocks"] for i in b["instructions"]
              if i.get("source_type")=="AST_LET_DECL" and i.get("expr0_graph")
              and i["expr0_graph"]["nodes"][i["expr0_graph"]["root"]]["kind"]=="struct_field"]
        need(len(rows)==1,"forge unique named let")
        i=rows[0];g=i["expr0_graph"];n=g["nodes"]
        need(graph_digest(g)==g["digest"] and g["root"]==10 and len(n)==11,"forge graph extent/digest")
        need([(n[a]["kind"],n[a]["left"],n[a]["right"]) for a in (1,4,7,8,9,10)]==
             [("struct_literal",0,None),("call",3,None),("index",5,6),("call_argument",4,7),
              ("struct_field_binding",2,8),("struct_field",1,9)],"forge graph edges")
        name,binding,outer,call,formal=n[2],n[9],n[10],n[4],n[5]
        need(name["kind"]=="struct_field_name" and call["call_target_name"]=="Clone" and
             call["call_target_syntax_id"]==0 and call["runtime_call_abi_id"]==0 and
             formal["binding_syntax_id"]==6 and formal["binding_ordinal"]==0 and
             n[6]["kind"]=="integer_literal" and n[6]["text"]=="0","forge exact source graph")
        if mode=="wrong-field":
            old=name["text"];bad="missing_field";name["text"]=bad
            pattern=r"(?<![A-Za-z0-9_])"+re.escape(old)+r"(?=\s*:)"
            for node in (binding,outer):
                node["text"],count=re.subn(pattern,bad,node["text"],count=1)
                need(count==1,"field text identity")
            i["expr0"],count=re.subn(pattern,bad,i["expr0"],count=1)
            need(count==1,"field expr text identity")
        elif mode=="clone-abi":call["runtime_call_abi_id"]=1
        else:formal["binding_syntax_id"]=3
        digest=g["digest"];g["digest"]=graph_digest(g)
        need((g["digest"]==digest)==(mode=="index-formal"),"forge structural digest invariant")
        yield mode,(json.dumps(doc,separators=(",",":"))+"\n").encode()
