import json
import sys


def main():
    if len(sys.argv) != 4:
        raise SystemExit("usage: mutations.py INPUT KIND OUTPUT")
    source, kind, output = sys.argv[1:]
    with open(source, encoding="utf-8") as stream:
        document = json.load(stream)
    routines = {routine["name"]: routine for routine in document.get("routines", [])}
    instructions = [instruction for block in routines["SelectCollections"].get("blocks", [])
            for instruction in block.get("instructions", [])]
    phis = [instruction for instruction in instructions
            if instruction.get("kind") == "phi" and
            instruction.get("name") in ("names", "numbers")]
    update_instructions = [instruction
            for block in routines["UpdateNames"].get("blocks", [])
            for instruction in block.get("instructions", [])]
    value_result_phis = [instruction for instruction in update_instructions
                         if instruction.get("kind") == "phi" and
                         instruction.get("name") == "names"]
    if len(phis) != 2 or len(value_result_phis) != 1:
        raise SystemExit("fixture has no exact local and value-result collection phis")
    if kind == "incoming-local":
        phis[0]["uses"][0] = phis[1]["uses"][0]
    elif kind == "result-type":
        definition = next(instruction for instruction in instructions
                          if instruction.get("result") == phis[0]["uses"][0])
        definition["abi_type_name"] = "Array<Int>"
    elif kind == "missing-incoming":
        phis[0]["uses"].pop()
    elif kind == "value-result-incoming":
        incoming = next(instruction["result"] for instruction in update_instructions
                        if instruction.get("result", "").startswith("index."))
        value_result_phis[0]["uses"][1] = incoming
    elif kind == "owned-entry-parameter":
        routine = routines["AdvanceOwnedSeed"]
        owner = f"parameter:{routine['source_syntax_id']}"
        phi = next(instruction for block in routine["blocks"] for instruction in block["instructions"]
                   if instruction["kind"] == "phi" and "seed.0" in instruction["uses"])
        first, peer = routine["params"][:2]
        if (phi.get("local_ref") != f"{owner}:0" or first["type"] != peer["type"]
                or first["carriage"] != "owner-handle"):
            raise SystemExit("fixture has no owned entry phi and distinct same-type formal")
        phi["local_ref"] = f"{owner}:1"
    else:
        raise SystemExit(f"unknown mutation: {kind}")
    with open(output, "w", encoding="utf-8", newline="\n") as stream:
        print(json.dumps(document, separators=(",", ":")), file=stream)


if __name__ == "__main__":
    main()
