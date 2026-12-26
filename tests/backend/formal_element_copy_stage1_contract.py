"""Pinned Stage1 contract; no executable path selection from user input."""
import hashlib
import re
from copy import deepcopy
from pathlib import Path

from semantic_borrow_diagnostic import matches_borrow_error

F=Path("tests/self_hosted/parity/fixture/formal_element_copy_stage1")
EXPLICIT = F / "explicit.pgy"
EXPLICIT_SHA = "53dc9f4f79463369df558c66e3aefad8c0b316ef11a46f5dc70ad6cea6c39f16"
B=Path("tests/cases/function_param_flow_summary")
O=Path("tests/cases/inout_formal_element_store/constructor_argument_then_set_copied_valid.pgy")

# mode, source, sha256, expected stdout, selected capture index
ROWS=(
 ("original","positive",O,"4deb8e0a8caa92fea7906bff874a13546b7fd80df09888da8f86cbf835527c8e",b"first\n77\n",0),
 ("explicit","explicit",EXPLICIT,EXPLICIT_SHA,b"first\n77\n",0),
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

def check_source(root, src, pin):
    source = root / src
    if (source.is_symlink() or source.parent.is_symlink() or not source.is_file()
            or sha(source.read_bytes()) != pin):
        raise ValueError("formal element copy fixture bytes drifted: " + str(src))


def inputs(root):
    result={}
    for name,mode,src,pin,expected,index in ROWS:
        check_source(root, src, pin)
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

def self_refused(name, src, result, artifact=None):
    status, stdout, stderr = result[:3]
    return (status == 1 and not stderr and (artifact is None or not artifact.exists())
            and matches_borrow_error(stdout.decode(errors="replace").splitlines(),
                                     src.name, SELF_FACTS[name]))


def require(condition, reason):
    if not condition:
        raise ValueError(reason)


def is_id(value, expected):
    # Python also treats False and 0.0 as equal to the integer ID 0.
    return type(value) is int and value == expected


def graph_node(graph, position):
    nodes = graph["nodes"]
    require(isinstance(nodes, list) and type(position) is int and 0 <= position < len(nodes),
            "invalid graph position")
    return nodes[position]


def check_formal(node, param):
    require(node["kind"] == "leaf" and node["binding_kind"] == "formal_parameter"
            and is_id(node["binding_syntax_id"], param["source_syntax_id"])
            and is_id(node["binding_ordinal"], 0),
            "wrong formal binding")


def check_direct_call(node, name, syntax_id):
    require(node["kind"] == "call" and node["call_target_name"] == name
            and node["call_target_kind"] == "direct" and is_id(node["call_target_syntax_id"], syntax_id)
            and is_id(node["runtime_call_abi_id"], 0), "wrong call target: " + name)


def check_replacement(ins, param, index):
    require(ins["kind"] == "stmt" and ins["source_type"] == "AST_CALL"
            and ins["arg0"] == "ArraySet" and ins["local_ref"] == "parameter:4:0",
            "wrong replacement operation")
    receipt = ins["collection_ownership_receipt"]
    require(receipt and receipt["kind"] == "owned-string-set"
            and is_id(receipt["receiver_binding_syntax_id"], param["source_syntax_id"])
            and is_id(receipt["source_binding_syntax_id"], 0), "wrong owned Set receipt")
    target = ins["collection_mutation_target_graph"]
    check_formal(graph_node(target, target["root"]), param)
    index_graph = ins["expr1_graph"]
    sub = graph_node(index_graph, index_graph["root"])
    require(sub["kind"] == "integer_literal" and sub["text"] == str(index),
            "replacement index differs from capture")
    # The replacement in these fixtures owns a fresh two-argument Concat.
    value = ins["expr0_graph"]
    require(value and not ins["expr0_local_refs"], "missing or borrowed replacement")
    node = graph_node(value, value["root"])
    for _ in range(2):
        require(node["kind"] == "call_argument", "missing Concat argument")
        arg = graph_node(value, node["right"])
        require(arg["kind"] == "string_literal", "wrong Concat operand")
        node = graph_node(value, node["left"])
    check_direct_call(node, "Concat", 0)


def check_landing(doc, src, index, *, inferred=True):
    """Check the pinned Stage 1 occurrence against both sides of its MIR handoff."""
    require(doc["schema"] == "pgy.mir.v1", "wrong MIR schema")
    routine, = [r for r in doc["routines"] if is_id(r["source_syntax_id"], 4)]
    param, = routine["params"]
    require(is_id(param["source_syntax_id"], 6) and param["type"] == "Array<String>"
            and param["carriage"] == "value-result", "wrong inout formal")
    decl, = [d for d in doc["decls"] if is_id(d["source_syntax_id"], 1)]
    field, = decl["fields"]
    require(decl["source_module_path"] == routine["source_module_path"] == src.as_posix(),
            "wrong fixture source")
    require(decl["kind"] == "struct" and is_id(field["source_syntax_id"], 3)
            and field["type"] == "String", "wrong constructor field")

    # The merged semantic probe pins source element 4. This is a source
    # occurrence, not an offset into the rewritten MIR expression graph.
    handoff = routine["call_handoff"]
    count = 1 if inferred else 0
    require(handoff["complete"] is True and is_id(handoff["clone_count"], count)
            and isinstance(handoff["clones"], list) and len(handoff["clones"]) == count,
            "wrong compiler copy count")
    site = None
    if inferred:
        site, = handoff["clones"]
        require(site["callee"] == decl["name"] and is_id(site["site"], 4)
                and is_id(site["binding_syntax_id"], 0) and is_id(site["argument_index"], 0),
                "wrong compiler copy site")

    block, = routine["blocks"]
    require(block["reachable"] is True, "unreachable copy")
    instructions = block["instructions"]
    captures, mutations = [], []
    for pos, ins in enumerate(instructions):
        if ins["arg0"] == "ArraySet" or ins["collection_ownership_receipt"] is not None:
            check_replacement(ins, param, index)
            mutations.append((block["id"], pos, ins["id"]))
            continue

        graph = ins.get("expr0_graph")
        if not graph:
            continue
        root = graph_node(graph, graph["root"])
        if root["kind"] != "call_argument":
            continue
        ctor = graph_node(graph, root["left"])
        if ctor["kind"] != "call" or not is_id(ctor["call_target_syntax_id"], decl["source_syntax_id"]):
            continue
        check_direct_call(ctor, decl["name"], decl["source_syntax_id"])
        require(ins["kind"] == "def" and ins["name"] == "ssa-def" and ins["source_type"] == "AST_LET_DECL"
                and ins["local_ref"] == "declaration:10:0" and ins["abi_type_name"] == decl["name"],
                "wrong constructor capture")
        clone = graph_node(graph, root["right"])
        require(clone["kind"] == "call_argument", "constructor argument missing Clone wrapper")
        check_direct_call(graph_node(graph, clone["left"]), "Clone", 0)
        element = graph_node(graph, clone["right"])
        require(element["kind"] == "index", "Clone operand is not an indexed formal")
        check_formal(graph_node(graph, element["left"]), param)
        ref, = ins["expr0_local_refs"]
        require(is_id(ref["node"], element["left"]) and ref["ref"] == "parameter:4:0",
                "wrong capture reference")
        sub = graph_node(graph, element["right"])
        require(sub["kind"] == "integer_literal" and sub["text"] == str(index),
                "wrong capture index")
        captures.append((block["id"], pos, ins["id"], graph["digest"]))

    require(len(captures) == len(mutations) == 1, "expected unique capture and owned Set")
    require(captures[0][1] + 1 == mutations[0][1], "copy must immediately precede replacement")
    return {"source_function_id": 4, "source_formal_id": 6, "source_constructor_id": 1,
            "capture": captures[0], "mutation": mutations[0], "index": index,
            "compiler_copy": site}


def check_copy_controls(doc, src, index, landing, *, inferred=True):
    """Change one fact at a time in memory. Only the judge sees these copies."""
    routine, = [r for r in doc["routines"] if r["source_syntax_id"] == landing["source_function_id"]]
    handoff = routine["call_handoff"]
    instructions = routine["blocks"][0]["instructions"]
    capture = instructions[landing["capture"][1]]
    store = instructions[landing["mutation"][1]]
    ref, = capture["expr0_local_refs"]
    formal = graph_node(capture["expr0_graph"], ref["node"])
    target = store["collection_mutation_target_graph"]
    sub = store["expr1_graph"]
    copies = (
        ("no compiler copy", handoff, dict(clone_count=0, clones=[])),
        ("wrong site", handoff["clones"][0], dict(site=5)),
    ) if inferred else (
        ("extra compiler copy", handoff, dict(clone_count=1, clones=[dict(site=4)])),
    )
    changes = copies + (
        ("negative root", capture["expr0_graph"], dict(root=-1)),
        ("wrong reference", ref, dict(ref="parameter:4:1")),
        ("boolean ordinal", formal, dict(binding_ordinal=False)),
        ("wrong binding", formal, dict(binding_kind="local")),
        ("wrong operation", store, dict(arg0="ArrayPush")),
        ("missing replacement", store, dict(expr0_graph=None)),
        ("missing receipt", store, dict(collection_ownership_receipt=None)),
        ("wrong receiver", graph_node(target, target["root"]), dict(binding_syntax_id=7)),
        ("wrong index", graph_node(sub, sub["root"]), dict(text=str(1 - index))),
    )
    rejected = []
    for label, node, change in changes:
        # Copy the pair together so the edited node belongs to this copy only.
        altered, selected = deepcopy((doc, node))
        selected.update(change)
        try:
            check_landing(altered, src, index, inferred=inferred)
        except ValueError:
            rejected.append(label)
        else:
            raise ValueError("accepted altered copy evidence: " + label)
    return rejected
