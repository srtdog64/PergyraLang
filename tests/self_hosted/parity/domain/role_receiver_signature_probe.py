"""Check receiver ABI by checked MIR method identities, not emitted name style.

The bounded fixtures have no generics and one concrete receiver declaration.
The direct routine inventory places Main first, then the admitted input
routine rows in order; names/ordinals only project the joined source IDs.
"""
import argparse
import json
import re
from pathlib import Path


def require(condition, message):
    if not condition:
        raise ValueError(message)


def unique(rows, predicate, label):
    matches = [row for row in rows if predicate(row)]
    require(len(matches) == 1, f"{label}: expected one row, got {len(matches)}")
    return matches[0]


def positive_id(row, label):
    value = row.get("source_syntax_id")
    require(type(value) is int and value > 0, f"{label}: missing positive source ID")
    return value


def simple_identifier(value):
    require(isinstance(value, str) and re.fullmatch(r"[A-Za-z_]\w*", value),
            f"fixture identifier is not a simple C symbol: {value!r}")
    return value


def main_calls(routine):
    for block in routine["blocks"]:
        for instruction in block["instructions"]:
            for lane in ("expr0_graph", "expr1_graph"):
                for node in (instruction.get(lane) or {}).get("nodes", []):
                    if node.get("call_target_kind") == "member":
                        yield node


def receiver_contracts(document, case):
    routines = document["routines"]
    declarations = document["decls"]
    ids = [positive_id(row, "routine") for row in routines]
    require(len(ids) == len(set(ids)), "duplicate routine source identity")
    decl_ids = [positive_id(row, "declaration") for row in declarations]
    require(len(decl_ids) == len(set(decl_ids)), "duplicate declaration source identity")
    require(all(row.get("generics") == [] for row in routines),
            "receiver fixture unexpectedly contains generic instances")
    main = unique(routines, lambda r: r.get("kind") == "function"
                  and r.get("name") == "Main" and not r.get("owner"), "entrypoint")
    require(main.get("params") == [], "entrypoint gained a formal")
    # Exact non-generic order of DirectMirRoutineInstanceInventoryFromOwners.
    ordered = [main] + [row for row in routines if row is not main]
    ordinals = {positive_id(row, "routine"): i for i, row in enumerate(ordered)}
    methods = [row for row in routines if row.get("kind") == "method"]
    expected_count = 2 if case == "role" else 1
    require(len(methods) == expected_count, "receiver method inventory drift")
    result = []
    for routine in methods:
        owner = unique(declarations, lambda d: d.get("name") == routine.get("owner"),
                       "method owner")
        ident = positive_id(routine, "method routine")
        method = unique(owner["methods"], lambda m: m.get("source_syntax_id") == ident,
                        "declaration-owned method ID")
        require(method.get("name") == routine.get("name"),
                "declaration method name disagrees with checked ID")
        owner_name = simple_identifier(owner["name"])
        member_name = simple_identifier(method["name"])
        erased = owner.get("nominal_kind") == "role"
        receiver = unique(declarations, lambda d: d.get("name") == owner.get("for_type"),
                          "role target") if erased else owner
        target = simple_identifier(receiver["name"])
        receiver_kind = receiver.get("nominal_kind")
        require(receiver_kind in ("subject", "class"), "unexpected receiver kind")
        carriage = "mutable-identity" if receiver_kind == "subject" or erased else "value"
        require(routine.get("receiver_carriage") == carriage, "receiver carriage drift")
        physical = "pgy_identity_cell_0" if receiver_kind == "subject" else "pgy_scalar_logical_record_value_0"
        # These fixtures have one concrete receiver type. The sole admitted
        # identity cell or logical record has row 0; a second type is not
        # silently sorted or guessed.
        require(len([d for d in declarations if d.get("nominal_kind") in ("subject", "class", "struct",
                                                                          "zone", "world", "party", "vessel",
                                                                          "object", "tobject")]) == 1,
                "fixture no longer identifies a unique concrete receiver type")
        params = routine["params"]
        self_positions = [i for i, p in enumerate(params) if p.get("name") == "self"]
        require(self_positions in ([], [0]), "receiver is duplicated or misplaced")
        if case == "explicit-self":
            require(self_positions == [0], "explicit source self was lost")
        nonself = params[1:] if self_positions else params
        if case == "implicit-inout":
            require(len(nonself) == 1 and nonself[0].get("type") == "Int"
                    and nonself[0].get("carriage") == "value-result",
                    "the source inout formal was lost")
        else:
            require(not nonself, "unexpected additional source formal")
        if case == "implicit-value":
            require(receiver_kind == "class" and carriage == "value",
                    "value receiver was changed to identity")
        else:
            require(receiver_kind == "subject", "subject receiver changed kind")
        result.append(dict(id=ident, named=f"{owner_name}_{member_name}",
                           canonical=f"pgy_scalar_routine_{ordinals[ident]}",
                           target=target, physical=physical, carriage=carriage,
                           erased=erased, inout=bool(nonself)))
    require(sum(r["erased"] for r in result) == (1 if case == "role" else 0),
            "erased role receiver coverage drift")
    ordinary = unique(result, lambda r: not r["erased"], "ordinary member")
    call = unique(list(main_calls(main)), lambda n: n.get("call_target_syntax_id") == ordinary["id"],
                  "ordinary member call target identity")
    require(call.get("call_target_name") == ordinary["named"],
            "ordinary member call spelling disagrees with checked identity")
    require(not any(n.get("call_target_syntax_id") in
                    {r["id"] for r in result if r["erased"]} for n in main_calls(main)),
            "ordinary call was rebound to the role")
    return result


def mask_c(source):
    return re.sub(r'"(?:\\.|[^"\\])*"|\'(?:\\.|[^\'\\])*\'|/\*.*?\*/|//[^\n]*',
                  lambda m: "".join("\n" if c == "\n" else " " for c in m[0]),
                  source, flags=re.DOTALL)


def definition(masked, symbol):
    # Exact function definition, never a prototype or a call token.
    pattern = re.compile(rf"(?m)^[ \t]*(?:[A-Za-z_]\w*[ \t*]+)*{re.escape(symbol)}"
                         r"[ \t]*\(([^()\n]*)\)[ \t\r\n]*\{")
    matches = list(pattern.finditer(masked))
    require(len(matches) <= 1, f"multiple definitions of {symbol}")
    if not matches:
        return None
    match = matches[0]
    depth = 1
    cursor = match.end()
    while depth and cursor < len(masked):
        depth += (masked[cursor] == "{") - (masked[cursor] == "}")
        cursor += 1
    require(depth == 0, f"unterminated definition of {symbol}")
    formals = [part.strip() for part in match[1].split(",")]
    return formals, masked[match.end():cursor - 1]


def parameter(formal):
    match = re.fullmatch(r"(.+?)([A-Za-z_]\w*)", formal)
    require(match is not None, f"cannot read formal {formal!r}")
    return re.sub(r"\s+", "", match[1]), match[2]


def check_artifact(document, source, case):
    contracts = receiver_contracts(document, case)
    masked = mask_c(source)
    routes = set()
    for contract in contracts:
        named = definition(masked, contract["named"])
        canonical = definition(masked, contract["canonical"])
        require((named is None) != (canonical is None),
                f"method {contract['id']} lacks one unambiguous definition")
        route = "named" if named is not None else "canonical"
        routes.add(route)
        formals, body = named if named is not None else canonical
        target = contract["target"] if route == "named" else contract["physical"]
        expected_arity = 2 if contract["inout"] else 1
        require(len(formals) == expected_arity,
                f"method {contract['id']} physical arity {len(formals)} != {expected_arity}")
        actual_type, actual_name = parameter(formals[0])
        expected = "void*" if contract["erased"] else target + (
            "*" if contract["carriage"] == "mutable-identity" else "")
        require(actual_type == expected,
                f"method {contract['id']} receiver {actual_type!r} != {expected!r}")
        if route == "canonical":
            require(actual_name == ("pgy_param_0_erased" if contract["erased"] else "pgy_param_0"),
                    "canonical receiver is not first formal")
        elif not contract["erased"]:
            require(actual_name == "self", "named receiver is not self")
        # The AST route declares `typedef struct { ... } Target;`.
        require(re.search(rf"\bstruct\s+{re.escape(target)}\s*\{{"
                          rf"|\btypedef\s+struct\s*\{{[^{{}}]*\}}\s*{re.escape(target)}\s*;",
                          masked) is not None,
                f"receiver's exact physical declaration is absent: {target}")
        if contract["erased"]:
            # Derive the erased parameter identifier from the actual signature;
            # native and self-host spelling may differ. Require the exact
            # concrete pointer rebind, not a record copy or unrelated cast.
            binding = re.compile(rf"\b{re.escape(target)}\s*\*\s*"
                                 rf"([A-Za-z_]\w*)\s*=\s*\(\s*{re.escape(target)}\s*\*\s*\)"
                                 rf"\s*{re.escape(actual_name)}\s*;")
            bindings = binding.findall(body)
            require(len(bindings) == 1 and bindings[0] != actual_name,
                    "erased receiver lost its concrete caller-cell pointer binding")
        if contract["inout"]:
            arg_type, arg_name = parameter(formals[1])
            require(arg_type == "int32_t*" and arg_name != actual_name,
                    "inout Int is no longer a distinct physical pointer")
    require(len(routes) == 1, "fixture has mixed receiver projection routes")
    return routes.pop()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("mir", type=Path)
    parser.add_argument("artifact", type=Path)
    parser.add_argument("--case", required=True,
                        choices=("role", "implicit-inout", "explicit-self", "implicit-value"))
    args = parser.parse_args()
    try:
        route = check_artifact(json.loads(args.mir.read_text(encoding="utf-8")),
                               args.artifact.read_text(encoding="utf-8"), args.case)
    except (ValueError, KeyError, TypeError) as error:
        raise SystemExit(f"receiver signature check failed: {error}") from error
    print(f"checked receiver signature ({route}, {args.case}): PASS")


if __name__ == "__main__":
    main()
