/*
 * Standalone unit test for the semantic region escape fact owner
 * (WO-REG-1 REG-1c, docs/197).
 *
 * The owner is verified against hand-built nodes with no driver link. Checks
 * the sound v1 rule: a string concat that is a DIRECT Print argument is
 * certified region-safe (with
 * its nested left-spine concats); anything else stays HEAP. Also checks
 * per-function scope-id allocation.
 *
 * Built + run by the `region-escape-unit-test-smoke` Make target.
 */
#include <stdio.h>
#include <stdlib.h>
#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#include "parser/ast.h"
#include "parser/ast_api.h"
#include "lexer/lexer.h"
#include "semantic/region_escape_fact.h"
#include "semantic/region_retention_summary.h"
#include "semantic/builtin_kind.h"

static int failures = 0;
static uint32_t next_test_stable_id = 1;
#define CHECK(cond, msg) do { \
    if (!(cond)) { fprintf(stderr, "FAIL: %s\n", (msg)); failures++; } \
} while (0)

static size_t collect_sites(const ASTNode *root, PgyRegionEscapeFact **sites)
{
    size_t count = 0;
    CHECK(semantic_region_escape_collect(
              root, NULL, NULL, sites, &count),
          "semantic region escape fact collection succeeds");
    return count;
}

static void test_retention_summary_owner(void)
{
    PgyRegionRetentionKind kind = PGY_REGION_RETENTION_UNKNOWN;

    CHECK(semantic_region_retention_summary_for_builtin(
              (uint32_t)BUILTIN_ALLOCATOR_DESTROY, 0, &kind)
          && kind == PGY_REGION_RETENTION_BORROWED_FOR_CALL,
          "AllocatorDestroy retains no descriptor address after retiring it");
    CHECK(!semantic_region_retention_summary_for_builtin(
              (uint32_t)BUILTIN_ALLOCATOR_DESTROY, 1, &kind)
          && kind == PGY_REGION_RETENTION_UNKNOWN,
          "AllocatorDestroy retention does not extend beyond its receiver");

    CHECK(semantic_region_retention_summary_for_builtin(
              (uint32_t)BUILTIN_PRINT, 0, &kind),
          "Print argument retention summary is present");
    CHECK(kind == PGY_REGION_RETENTION_BORROWED_FOR_CALL,
          "Print argument retention summary is borrowed");
    CHECK(!semantic_region_retention_summary_for_builtin(
              (uint32_t)BUILTIN_PRINT, 1, &kind)
          && kind == PGY_REGION_RETENTION_UNKNOWN,
          "non-borrowed Print argument fails closed");
    CHECK(semantic_region_retention_summary_for_builtin(
              (uint32_t)BUILTIN_WRITE, 0, &kind)
          && kind == PGY_REGION_RETENTION_BORROWED_FOR_CALL,
          "Write borrows its receiver, not its stored payload");
    CHECK(!semantic_region_retention_summary_for_builtin(
              (uint32_t)BUILTIN_WRITE, 1, &kind)
          && kind == PGY_REGION_RETENTION_UNKNOWN,
          "Write payload retention is not a receiver permission");
    CHECK(!semantic_region_retention_summary_for_builtin(
              (uint32_t)BUILTIN_NOT_BUILTIN, 0, &kind)
          && kind == PGY_REGION_RETENTION_UNKNOWN,
          "unknown builtin retention fails closed");
    CHECK(semantic_region_retention_summary_for_builtin(
              (uint32_t)BUILTIN_LOG, 1, &kind)
          && kind == PGY_REGION_RETENTION_BORROWED_FOR_CALL,
          "Log retains no argument beyond the synchronous call");
    CHECK(semantic_region_retention_summary_for_builtin(
              (uint32_t)BUILTIN_LOG_RAW, 0, &kind)
          && kind == PGY_REGION_RETENTION_BORROWED_FOR_CALL,
          "LogRaw argument retention summary is borrowed");
    CHECK(semantic_region_retention_summary_for_builtin(
              (uint32_t)BUILTIN_LOG_BANNER, 0, &kind)
          && kind == PGY_REGION_RETENTION_BORROWED_FOR_CALL,
          "LogBanner argument retention summary is borrowed");
    CHECK(semantic_region_retention_summary_for_builtin(
              (uint32_t)BUILTIN_LOG_BLOCK, 0, &kind)
          && kind == PGY_REGION_RETENTION_BORROWED_FOR_CALL,
          "LogBlock argument retention summary is borrowed");
    CHECK(semantic_region_retention_summary_for_builtin(
              (uint32_t)BUILTIN_COMPILER_ARTIFACT_WRITE, 1, &kind)
          && kind == PGY_REGION_RETENTION_BORROWED_FOR_CALL,
          "CompilerArtifactWrite payload is borrowed only for the call");
    CHECK(!semantic_region_retention_summary_for_builtin(
              (uint32_t)BUILTIN_COMPILER_ARTIFACT_WRITE, 0, &kind)
          && kind == PGY_REGION_RETENTION_UNKNOWN,
          "CompilerArtifactWrite handle is not a borrowed String payload");
    CHECK(semantic_region_retention_summary_for_builtin(
              (uint32_t)BUILTIN_STRING_LENGTH, 0, &kind)
          && kind == PGY_REGION_RETENTION_BORROWED_FOR_CALL,
          "StringLength borrows its String only for the call");
    CHECK(!semantic_region_retention_summary_for_builtin(
              (uint32_t)BUILTIN_STRING_LENGTH, 1, &kind)
          && kind == PGY_REGION_RETENTION_UNKNOWN,
          "StringLength has no borrowed argument beyond ordinal zero");
    CHECK(semantic_region_retention_summary_for_builtin(
              (uint32_t)BUILTIN_CHAR_CODE, 0, &kind)
          && kind == PGY_REGION_RETENTION_BORROWED_FOR_CALL,
          "CharCode borrows its String only for the call");
    CHECK(!semantic_region_retention_summary_for_builtin(
              (uint32_t)BUILTIN_CHAR_CODE, 1, &kind)
          && kind == PGY_REGION_RETENTION_UNKNOWN,
          "CharCode scalar ordinals do not gain a borrowed String receipt");
    CHECK(semantic_region_retention_summary_for_builtin(
              (uint32_t)BUILTIN_CONCAT, 0, &kind)
          && kind == PGY_REGION_RETENTION_BORROWED_FOR_CALL,
          "Concat borrows its first String only for the call");
    CHECK(semantic_region_retention_summary_for_builtin(
              (uint32_t)BUILTIN_CONCAT, 7, &kind)
          && kind == PGY_REGION_RETENTION_BORROWED_FOR_CALL,
          "Concat variadic String arguments share the borrowed-call policy");
    CHECK(semantic_region_retention_summary_for_builtin(
              (uint32_t)BUILTIN_TEXT_BUILDER_APPEND, 1, &kind)
          && kind == PGY_REGION_RETENTION_BORROWED_FOR_CALL,
          "TextBuilderAppend copies its String during the call");
    CHECK(semantic_region_retention_summary_for_builtin(
              (uint32_t)BUILTIN_TEXT_BUILDER_APPEND, 0, &kind)
          && kind == PGY_REGION_RETENTION_BORROWED_FOR_CALL,
          "TextBuilderAppend keeps no receiver address after its call");
    CHECK(!semantic_region_retention_summary_for_builtin(
              (uint32_t)BUILTIN_TEXT_BUILDER_APPEND, 2, &kind)
          && kind == PGY_REGION_RETENTION_UNKNOWN,
          "TextBuilderAppend grants no retention fact for an absent argument");
}

static ASTNode mk_string(const char *v)
{
    ASTNode n; memset(&n, 0, sizeof(n));
    n.type = AST_STRING; n.stable_id = next_test_stable_id++;
    n.data.string.value = (char *)v; return n;
}
static ASTNode mk_ident(const char *name)
{
    ASTNode n; memset(&n, 0, sizeof(n));
    n.type = AST_IDENTIFIER; n.stable_id = next_test_stable_id++;
    n.data.identifier.name = (char *)name; return n;
}
static ASTNode mk_concat(ASTNode *l, ASTNode *r)
{
    ASTNode n; memset(&n, 0, sizeof(n));
    n.type = AST_BINARY; n.stable_id = next_test_stable_id++;
    n.data.binary.left = l; n.data.binary.right = r;
    n.data.binary.op.type = TOKEN_PLUS; return n;
}
static ASTNode mk_call(ASTNode *callee, ASTNode **args, size_t argc)
{
    ASTNode n; memset(&n, 0, sizeof(n));
    n.type = AST_CALL; n.stable_id = next_test_stable_id++;
    n.data.call.callee = callee;
    n.data.call.arguments = args; n.data.call.arg_count = argc; return n;
}

static void test_runtime_abi_occurrence_reselection(void)
{
    ASTNode callee = mk_ident("IntentCurrentHandle");
    ASTNode call = mk_call(&callee, NULL, 0);
    uint32_t receipt = 99;
    CHECK(!ast_call_semantic_runtime_call_abi_id(&call, &receipt) && receipt == 0,
          "unselected call has no runtime ABI receipt");
    CHECK(ast_call_set_semantic_callee_builtin_kind(&call, BUILTIN_INTENT_OBSERVABILITY) &&
          ast_call_set_semantic_runtime_call_abi_id(&call, 24) &&
          ast_call_semantic_runtime_call_abi_id(&call, &receipt) && receipt == 24,
          "selected call can record the producer receipt");
    CHECK(ast_call_set_semantic_callee_builtin_kind(&call, BUILTIN_INTENT_OBSERVABILITY) &&
          !ast_call_semantic_runtime_call_abi_id(&call, &receipt) && receipt == 0,
          "same-kind reselection invalidates previous occurrence receipt");
    CHECK(ast_call_set_semantic_runtime_call_abi_id(&call, 24) &&
          ast_call_set_semantic_callee_builtin_kind(&call, BUILTIN_NOT_BUILTIN) &&
          !ast_call_semantic_runtime_call_abi_id(&call, &receipt) && receipt == 0,
          "different selected declaration invalidates previous occurrence receipt");
}

static void test_stdlib_retention_selected_identity(void)
{
    const struct { const char *name; size_t arity; size_t last_borrowed; } cases[] = {
        { "Substring", 3, 0 },
        { "SubEqualsWithLen", 5, 4 },
        { "SubIndexOfWithLen", 5, 4 }
    };
    ASTNode value = mk_string("rows");
    ASTNode *args[5] = { &value, &value, &value, &value, &value };

    for (size_t row = 0; row < sizeof(cases) / sizeof(cases[0]); ++row) {
        ASTNode callee = mk_ident(cases[row].name);
        ASTNode call = mk_call(&callee, args, cases[row].arity);
        PgyRegionRetentionKind kind = PGY_REGION_RETENTION_BORROWED_FOR_CALL;
        CHECK(!semantic_region_retention_summary_for_stdlib(&call, 0, &kind)
                  && kind == PGY_REGION_RETENTION_UNKNOWN,
              "stdlib spelling alone grants no borrowed argument");
        CHECK(ast_call_set_semantic_callee_is_stdlib(&call, true), "selected stdlib target records");
        CHECK(!semantic_region_retention_summary_for_stdlib(&call, 0, &kind),
              "stdlib selection without the builtin-kind owner fact refuses");
        CHECK(ast_call_set_semantic_callee_builtin_kind(&call, (uint32_t)BUILTIN_NOT_BUILTIN),
              "selected stdlib builtin-kind fact records");
        CHECK(semantic_region_retention_summary_for_stdlib(&call, cases[row].last_borrowed, &kind)
                  && kind == PGY_REGION_RETENTION_BORROWED_FOR_CALL,
              "canonical selected stdlib argument is borrowed during the call");
        CHECK(!semantic_region_retention_summary_for_stdlib(&call, cases[row].arity, &kind)
                  && kind == PGY_REGION_RETENTION_UNKNOWN,
              "out-of-arity argument refuses and clears the previous grant");
        call.data.call.arg_count--;
        CHECK(!semantic_region_retention_summary_for_stdlib(&call, 0, &kind), "wrong physical arity refuses");
        call.data.call.arg_count++;
        CHECK(ast_call_set_semantic_callee_decl_id(&call, 19), "user declaration identity records");
        CHECK(!semantic_region_retention_summary_for_stdlib(&call, 0, &kind), "user declaration cannot borrow stdlib authority");
        CHECK(ast_call_set_semantic_callee_decl_id(&call, 0), "stdlib declaration identity restores");
        CHECK(ast_call_set_semantic_callee_value_binding_id(&call, 23), "shadowing value binding records");
        CHECK(!semantic_region_retention_summary_for_stdlib(&call, 0, &kind), "bound value cannot borrow stdlib authority");
        CHECK(ast_call_set_semantic_callee_value_binding_id(&call, 0), "stdlib value binding identity restores");
        CHECK(ast_call_set_semantic_callee_builtin_kind(&call, (uint32_t)BUILTIN_PRINT), "different builtin fact records");
        CHECK(!semantic_region_retention_summary_for_stdlib(&call, 0, &kind), "different builtin target refuses");
        CHECK(ast_call_set_semantic_callee_builtin_kind(&call, (uint32_t)BUILTIN_NOT_BUILTIN), "stdlib builtin fact restores");
        callee.data.identifier.name = "UnknownTextPrimitive";
        CHECK(!semantic_region_retention_summary_for_stdlib(&call, 0, &kind), "unregistered selected stdlib refuses");
    }
}

/* Print("a" + "b") -> the concat certified (1 site). */
static void test_print_concat_certified(void)
{
    ASTNode sa = mk_string("a"), sb = mk_string("b");
    ASTNode concat = mk_concat(&sa, &sb);
    ASTNode callee = mk_ident("Print");
    ASTNode *args[1] = { &concat };
    ASTNode call = mk_call(&callee, args, 1);
    CHECK(ast_call_set_semantic_callee_builtin_kind(
              &call, (uint32_t)BUILTIN_PRINT),
          "semantic Print builtin fact records");

    PgyRegionEscapeFact *sites = NULL;
    size_t n = collect_sites(&call, &sites);
    CHECK(n == 1, "Print(a+b) certifies 1 site");
    CHECK(n == 1 && sites[0].allocation_site_id == concat.stable_id,
          "certified site carries the concat stable id");
    semantic_region_escape_facts_free(sites);
}

static void test_log_family_concat_certified(void)
{
    const struct {
        BuiltinKind kind;
        const char *name;
    } cases[] = {
        { BUILTIN_LOG, "Log" },
        { BUILTIN_LOG_RAW, "LogRaw" },
        { BUILTIN_LOG_BANNER, "LogBanner" },
        { BUILTIN_LOG_BLOCK, "LogBlock" }
    };

    for (size_t i = 0; i < sizeof(cases) / sizeof(cases[0]); i++) {
        ASTNode sa = mk_string("a"), sb = mk_string("b");
        ASTNode concat = mk_concat(&sa, &sb);
        ASTNode callee = mk_ident(cases[i].name);
        ASTNode *args[1] = { &concat };
        ASTNode call = mk_call(&callee, args, 1);
        PgyRegionEscapeFact *sites = NULL;
        size_t n;

        CHECK(ast_call_set_semantic_callee_builtin_kind(
                  &call, (uint32_t)cases[i].kind),
              "semantic log-family builtin fact records");
        n = collect_sites(&call, &sites);
        CHECK(n == 1, "synchronous log-family concat certifies 1 site");
        semantic_region_escape_facts_free(sites);
    }
}

/* Print("a" + "b" + "c") -> outer ((a+b)+c) and inner (a+b) both certified. */
static void test_chained_concat_spine(void)
{
    ASTNode sa = mk_string("a"), sb = mk_string("b"), sc = mk_string("c");
    ASTNode inner = mk_concat(&sa, &sb);
    ASTNode outer = mk_concat(&inner, &sc);
    ASTNode callee = mk_ident("Print");
    ASTNode *args[1] = { &outer };
    ASTNode call = mk_call(&callee, args, 1);
    CHECK(ast_call_set_semantic_callee_builtin_kind(
              &call, (uint32_t)BUILTIN_PRINT),
          "semantic Print builtin fact records for chain");

    PgyRegionEscapeFact *sites = NULL;
    size_t n = collect_sites(&call, &sites);
    CHECK(n == 2, "Print(a+b+c) certifies 2 spine sites");
    semantic_region_escape_facts_free(sites);
}

/* A source-shaped Print call without its semantic builtin fact is not
 * certifiable. The region producer must not recover authority from spelling. */
static void test_missing_builtin_fact_not_certified(void)
{
    ASTNode sa = mk_string("a"), sb = mk_string("b");
    ASTNode concat = mk_concat(&sa, &sb);
    ASTNode callee = mk_ident("Print");
    ASTNode *args[1] = { &concat };
    ASTNode call = mk_call(&callee, args, 1);

    PgyRegionEscapeFact *sites = NULL;
    size_t n = collect_sites(&call, &sites);
    CHECK(n == 0, "missing semantic Print fact stays HEAP");
    semantic_region_escape_facts_free(sites);
}

/* Store("a" + "b") -> nothing certified (only semantic Print is borrow-safe). */
static void test_non_print_not_certified(void)
{
    ASTNode sa = mk_string("a"), sb = mk_string("b");
    ASTNode concat = mk_concat(&sa, &sb);
    ASTNode callee = mk_ident("Store");
    ASTNode *args[1] = { &concat };
    ASTNode call = mk_call(&callee, args, 1);

    PgyRegionEscapeFact *sites = NULL;
    size_t n = collect_sites(&call, &sites);
    CHECK(n == 0, "Store(a+b) certifies nothing");
    semantic_region_escape_facts_free(sites);
}

/* A bare concat with no enclosing Print -> HEAP (not certified). */
static void test_bare_concat_not_certified(void)
{
    ASTNode sa = mk_string("a"), sb = mk_string("b");
    ASTNode concat = mk_concat(&sa, &sb);
    PgyRegionEscapeFact *sites = NULL;
    size_t n = collect_sites(&concat, &sites);
    CHECK(n == 0, "bare concat certifies nothing");
    semantic_region_escape_facts_free(sites);
}

/* Two functions, each with a Print concat -> distinct scope ids. */
static void test_per_function_scope(void)
{
    ASTNode sa = mk_string("a"), sb = mk_string("b");
    ASTNode c1 = mk_concat(&sa, &sb);
    ASTNode callee1 = mk_ident("Print");
    ASTNode *a1[1] = { &c1 };
    ASTNode call1 = mk_call(&callee1, a1, 1);
    CHECK(ast_call_set_semantic_callee_builtin_kind(
              &call1, (uint32_t)BUILTIN_PRINT),
          "semantic Print builtin fact records for first function");
    ASTNode *b1stmts[1] = { &call1 };
    ASTNode blk1; memset(&blk1, 0, sizeof(blk1));
    blk1.type = AST_BLOCK; blk1.stable_id = next_test_stable_id++;
    blk1.data.block.statements = b1stmts; blk1.data.block.count = 1;
    ASTNode fn1; memset(&fn1, 0, sizeof(fn1));
    fn1.type = AST_FUNC_DECL; fn1.stable_id = next_test_stable_id++;
    fn1.data.func_decl.body = &blk1;

    ASTNode sc = mk_string("c"), sd = mk_string("d");
    ASTNode c2 = mk_concat(&sc, &sd);
    ASTNode callee2 = mk_ident("Print");
    ASTNode *a2[1] = { &c2 };
    ASTNode call2 = mk_call(&callee2, a2, 1);
    CHECK(ast_call_set_semantic_callee_builtin_kind(
              &call2, (uint32_t)BUILTIN_PRINT),
          "semantic Print builtin fact records for second function");
    ASTNode *b2stmts[1] = { &call2 };
    ASTNode blk2; memset(&blk2, 0, sizeof(blk2));
    blk2.type = AST_BLOCK; blk2.stable_id = next_test_stable_id++;
    blk2.data.block.statements = b2stmts; blk2.data.block.count = 1;
    ASTNode fn2; memset(&fn2, 0, sizeof(fn2));
    fn2.type = AST_FUNC_DECL; fn2.stable_id = next_test_stable_id++;
    fn2.data.func_decl.body = &blk2;

    ASTNode *progstmts[2] = { &fn1, &fn2 };
    ASTNode prog; memset(&prog, 0, sizeof(prog));
    prog.type = AST_PROGRAM; prog.stable_id = next_test_stable_id++;
    prog.data.program.statements = progstmts; prog.data.program.count = 2;

    PgyRegionEscapeFact *sites = NULL;
    size_t n = collect_sites(&prog, &sites);
    CHECK(n == 2, "two functions certify two sites");
    if (n == 2) {
        uint32_t s0 = sites[0].scope_id, s1 = sites[1].scope_id;
        CHECK(s0 != s1, "distinct functions get distinct scope ids");
        CHECK(s0 != 0 && s1 != 0, "function scopes are nonzero");
    }
    semantic_region_escape_facts_free(sites);
}

static void check_site_count(const ASTNode *root, size_t expected, const char *message)
{
    PgyRegionEscapeFact *sites = NULL;
    CHECK(collect_sites(root, &sites) == expected, message);
    semantic_region_escape_facts_free(sites);
}

static void test_checked_string_clone(void)
{
    ASTNode text = mk_string("copy");
    ASTNode name = mk_ident("Clone");
    ASTNode *copy_args[] = { &text };
    ASTNode copy = mk_call(&name, copy_args, 1);
    ASTNode print_name = mk_ident("Print");
    ASTNode *print_args[] = { &copy };
    ASTNode print = mk_call(&print_name, print_args, 1);
    ast_call_set_semantic_callee_builtin_kind(&print, (uint32_t)BUILTIN_PRINT);
    check_site_count(&print, 0, "Clone spelling alone grants no region");
    ast_call_set_semantic_callee_builtin_kind(&copy, (uint32_t)BUILTIN_CLONE);
    ast_call_set_semantic_callee_is_stdlib(&copy, true);
    check_site_count(&print, 0, "Clone without its checked result type grants no region");
    CHECK(ast_call_set_semantic_value_type_name_copy(&copy, "String"), "String result records");
    check_site_count(&print, 1, "checked String copy consumed synchronously is region-owned");
    check_site_count(&copy, 0, "a bare copy is not granted a lifetime by its own identity");
    name.data.identifier.name = "renamed_in_syntax";
    check_site_count(&print, 1, "resolved builtin identity, not spelling, owns the grant");
    ast_call_set_semantic_callee_decl_id(&copy, 41);
    check_site_count(&print, 0, "user declaration cannot impersonate String Clone");
    ast_call_set_semantic_callee_decl_id(&copy, 0);
    ast_call_set_semantic_callee_value_binding_id(&copy, 43);
    check_site_count(&print, 0, "bound callable cannot impersonate String Clone");
    ast_call_set_semantic_callee_value_binding_id(&copy, 0);
    ast_call_set_semantic_callee_is_stdlib(&copy, false);
    check_site_count(&print, 0, "unselected builtin cannot acquire a copy receipt");
    ast_call_set_semantic_callee_is_stdlib(&copy, true);
    copy.data.call.arg_count = 0;
    check_site_count(&print, 0, "wrong-arity Clone grants no region");
    copy.data.call.arg_count = 1;
    ast_call_set_semantic_callee_builtin_kind(&copy, (uint32_t)BUILTIN_STRING_LENGTH);
    check_site_count(&print, 0, "another builtin is not a copying allocation");
    ast_call_set_semantic_callee_builtin_kind(&copy, (uint32_t)BUILTIN_CLONE);
    CHECK(ast_call_set_semantic_value_type_name_copy(&copy, "Array<String>"), "aggregate result records");
    check_site_count(&print, 0, "aggregate Clone cannot inherit the String lifetime rule");
    CHECK(ast_call_set_semantic_value_type_name_copy(&copy, "String"), "String result restores");
    ast_call_set_semantic_callee_builtin_kind(&print, (uint32_t)BUILTIN_NOT_BUILTIN);
    check_site_count(&print, 0, "unknown retaining consumer grants no region");
    ast_call_set_semantic_callee_builtin_kind(&print, (uint32_t)BUILTIN_PRINT);

    ASTNode *outer_args[] = { &copy };
    ASTNode outer = mk_call(&name, outer_args, 1);
    ast_call_set_semantic_callee_builtin_kind(&outer, (uint32_t)BUILTIN_CLONE);
    ast_call_set_semantic_callee_is_stdlib(&outer, true);
    CHECK(ast_call_set_semantic_value_type_name_copy(&outer, "String"), "nested String result records");
    print_args[0] = &outer;
    check_site_count(&print, 2, "nested checked String copies each acquire their own site receipt");
    CHECK(ast_call_set_semantic_value_type_name_copy(&outer, "Unknown"), "unknown result records");
    check_site_count(&print, 0, "unknown Clone neither borrows its input nor certifies its result");
    ast_call_clear_semantic_value_type_name(&copy);
    ast_call_clear_semantic_value_type_name(&outer);
}

static void test_checked_concat_call_lifetime(void)
{
    ASTNode left = mk_string("a"), right = mk_string("b");
    ASTNode name = mk_ident("Concat");
    ASTNode *arguments[] = { &left, &right };
    ASTNode concat = mk_call(&name, arguments, 2);
    ASTNode sink_name = mk_ident("StringLength");
    ASTNode *sink_arguments[] = { &concat };
    ASTNode sink = mk_call(&sink_name, sink_arguments, 1);
    ASTNode returned = { .type = AST_RETURN };
    returned.data.return_stmt.value = &sink;
    ast_call_set_semantic_callee_builtin_kind(&sink, BUILTIN_STRING_LENGTH);
    check_site_count(&returned, 0, "Concat spelling grants no region lifetime");
    ast_call_set_semantic_callee_builtin_kind(&concat, BUILTIN_CONCAT);
    ast_call_set_semantic_callee_is_stdlib(&concat, true);
    check_site_count(&returned, 1, "borrowed Concat inside a return carries its allocation receipt");
    returned.data.return_stmt.value = &concat;
    check_site_count(&returned, 0, "returned Concat storage cannot be retired by the callee");
    returned.data.return_stmt.value = &sink;
    ast_call_set_semantic_callee_decl_id(&concat, 71);
    check_site_count(&returned, 0, "a declaration cannot borrow Concat allocation authority");
    ast_call_set_semantic_callee_decl_id(&concat, 0);
    ast_call_set_semantic_callee_value_binding_id(&concat, 73);
    check_site_count(&returned, 0, "a callable binding cannot borrow Concat allocation authority");
    ast_call_set_semantic_callee_value_binding_id(&concat, 0);
    ast_call_set_semantic_callee_is_stdlib(&concat, false);
    check_site_count(&returned, 0, "missing selected target cannot grant allocation authority");
    ast_call_set_semantic_callee_is_stdlib(&concat, true);
    concat.data.call.arg_count = 1;
    check_site_count(&returned, 0, "wrong-arity Concat stays unproved");
    concat.data.call.arg_count = 2;
    name.data.identifier.name = "StringConcat";
    ast_call_set_semantic_callee_builtin_kind(&concat, BUILTIN_NOT_BUILTIN);
    check_site_count(&returned, 1, "selected stdlib StringConcat has the same fresh storage lifetime");
    name.data.identifier.name = "UserConcat";
    check_site_count(&returned, 0, "an unknown selected stdlib target stays unproved");
    name.data.identifier.name = "Concat";
    ast_call_set_semantic_callee_builtin_kind(&concat, BUILTIN_CONCAT);
    ast_call_set_semantic_callee_builtin_kind(&sink, BUILTIN_NOT_BUILTIN);
    check_site_count(&returned, 0, "an unproved retaining consumer keeps Concat on the heap");
}

int main(void)
{
    test_retention_summary_owner();
    test_runtime_abi_occurrence_reselection();
    test_stdlib_retention_selected_identity();
    test_print_concat_certified();
    test_log_family_concat_certified();
    test_chained_concat_spine();
    test_missing_builtin_fact_not_certified();
    test_non_print_not_certified();
    test_bare_concat_not_certified();
    test_per_function_scope();
    test_checked_string_clone();
    test_checked_concat_call_lifetime();
    if (failures) {
        fprintf(stderr, "%d region-escape checks failed\n", failures);
        return 1;
    }
    printf("region-escape-logic ok\n");
    return 0;
}
