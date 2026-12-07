#include "../array_storage_deferred_preservation_owner.h"
#include <stdlib.h>
#include "../function_param_flow/function_param_publication_owner.h"
#include "../indexed_string_borrow_owner.h"
#include <string.h>
#include <stdio.h>
#include <time.h>

#include "../../common/string_compat.h"
#include "type_checker_internal.h"
#include "../capability_analyze.h"
#include "../callable_capability_inference.h"
#include "../collection_owned_element_requirement_owner.h"
#include "../collection_ownership_fact.h"
#include "../owned_string_transfer_owner.h"
#include "../call_argument_move_order_owner.h"
#include "../default_aggregate_move_owner.h"
#include "../allocator_lane_loan_owner.h"
#include "../string_window_extent.h"
#include "../indexed_string_named_call_owner.h"
#include "../diag_codes.h"

/* PGY_DEBUG_SEMANTIC_TIMING sub-slots for type_check_program: which of the
 * prepass/worklist/full-check regions holds the semantic wallclock. */
void type_check_expr_debug_visit_report(void);
void type_check_stmt_debug_visit_report(void);

static double
program_timing_now(void)
{
    return (double)clock() / (double)CLOCKS_PER_SEC;
}

static Type *
program_lookup_dag_type_ref_or_unknown(ASTNode *type_node,
                                       SemanticContext *ctx)
{
    Type *resolved;

    /* Top-level placeholders must consume precollected DAG metadata only. */
    resolved = semantic_type_resolution_lookup_metadata_type_ref(ctx,
                                                                type_node);
    return resolved != NULL ? resolved : TYPE_UNKNOWN;
}

static Type *
program_lookup_dag_func_return_type_or_void(ASTNode *func_decl,
                                            SemanticContext *ctx)
{
    if (func_decl == NULL || func_decl->type != AST_FUNC_DECL
        || ast_func_return_type(func_decl) == NULL) {
        return TYPE_VOID;
    }
    return program_lookup_dag_type_ref_or_unknown(
        ast_func_return_type(func_decl), ctx);
}

static Type *
program_lookup_dag_intent_binding_type_or_unknown(ASTNode *binding,
                                                  SemanticContext *ctx)
{
    if (binding == NULL)
        return TYPE_UNKNOWN;
    if (binding->type == AST_INTENT_INVOLVES)
        return program_lookup_dag_type_ref_or_unknown(
            ast_intent_involves_subject_type(binding), ctx);
    if (binding->type == AST_INTENT_VALUE)
        return program_lookup_dag_type_ref_or_unknown(
            ast_intent_value_type(binding), ctx);
    return TYPE_UNKNOWN;
}

static bool
program_report_resolution_oom(SemanticContext *ctx,
                              ASTNode *site,
                              const char *what)
{
    semantic_error_with_hints(ctx,
        PGY_CODE_SEM_UNKNOWN_TYPE,
        PGY_CAUSE_RESOLUTION_OOM,
        PGY_FIX_REDUCE_SCOPE_OR_RETRY,
        site,
        "Type-resolution prepass could not allocate metadata for %s.\n"
        "Reason:\n"
        "- graph-backed declaration prepass ran out of memory while building stable placeholder types\n"
        "Fix:\n"
        "- reduce this compilation unit size and retry\n"
        "- or report the input if this happens on a small program",
        what != NULL ? what : "a declaration");
    return false;
}

/* The entrypoint's result is the process exit status
 * (docs/truth/decisions/2026-11-15_main_int_result_is_exit_status.md), so
 * it returns Void, Never or Int. The entrypoint is the top-level Main, or
 * the top-level main when there is no Main, as MIR selects it. */
static void
program_check_entrypoint_result(ASTNode *program, SemanticContext *ctx)
{
    ASTNode *upper = NULL;
    ASTNode *lower = NULL;
    for (size_t i = 0; i < ast_program_statement_count(program); i++) {
        ASTNode *stmt = ast_program_statement(program, i);
        const char *name = stmt != NULL && stmt->type == AST_FUNC_DECL
            ? ast_declaration_name(stmt) : NULL;
        if (name != NULL && strcmp(name, "Main") == 0 && upper == NULL)
            upper = stmt;
        else if (name != NULL && strcmp(name, "main") == 0 && lower == NULL)
            lower = stmt;
    }
    ASTNode *entry = upper != NULL ? upper : lower;
    if (entry == NULL)
        return;
    Type *result = program_lookup_dag_func_return_type_or_void(entry, ctx);
    if (result == TYPE_UNKNOWN || type_equals(result, TYPE_VOID)
        || type_equals(result, TYPE_NEVER) || type_equals(result, TYPE_INT))
        return;
    semantic_error_with_hints(ctx,
        PGY_CODE_SEM_TYPE_MISMATCH,
        PGY_CAUSE_ENTRYPOINT_RESULT_TYPE,
        PGY_FIX_RETURN_INT_OR_VOID_FROM_MAIN,
        entry,
        "Entrypoint '%s' returns '%s', which is not a process exit status.\n"
        "Reason:\n"
        "- the value the entrypoint returns becomes the process exit status\n"
        "- only Void (status 0), Int (the status) and Never are admitted\n"
        "Fix:\n"
        "- return Int and use it as the exit status\n"
        "- or return Void and end the process with Exit(code) for another status",
        ast_declaration_name(entry),
        result->name != NULL ? result->name : "<unknown>");
}

bool
type_check_program(ASTNode *program, SemanticContext *ctx)
{
    size_t *topo_order = NULL;
    size_t topo_count = 0;
    size_t validated_node_count = 0;
    size_t validated_edge_count = 0;
    bool timing = getenv("PGY_DEBUG_SEMANTIC_TIMING") != NULL
        || getenv("PGY_DEBUG_SEMANTIC_PHASE_TIMING") != NULL;
    double t_mark = 0.0;
    double t_identity_host_index = 0.0;
    double t_precollect = 0.0;
    double t_pass1 = 0.0;
    double t_topo = 0.0;
    double t_worklist = 0.0;
    double t_pass2 = 0.0;

    if (program == NULL || program->type != AST_PROGRAM)
        return false;
    if (!capability_builtin_registry_ready()) {
        semantic_error(ctx, program,
            "Builtin capability policy registry is invalid");
        return false;
    }
    if (timing)
        t_mark = program_timing_now();

    /* Parsed/imported programs arrive finalized. Programmatic AST callers
     * enter through the same AST-owned identity assignment boundary here. */
    if (ast_node_stable_id(program) == 0
        && !ast_assign_stable_ids(program)) {
        semantic_error(ctx, program,
            "Syntax node identity space exhausted before semantic analysis");
        return false;
    }

    ctx->program_root = program;
    if (!semantic_collection_owned_element_requirements_begin(program, ctx))
        return false;
    if (!semantic_string_window_extent_begin(ctx))
        return program_report_resolution_oom(ctx, program,
            "string-window extent records");
    if (!semantic_indexed_string_named_call_begin(ctx))
        return program_report_resolution_oom(ctx, program,
            "String named-call receipts");
    callable_capability_program_begin(ctx, program);
    if (!semantic_build_host_decl_index(ctx, program))
        return program_report_resolution_oom(ctx, program,
            "host declaration index");
    if (timing) {
        t_identity_host_index = program_timing_now() - t_mark;
        t_mark = program_timing_now();
    }
    semantic_type_resolution_precollect_program(program, ctx);
    if (timing) {
        t_precollect = program_timing_now() - t_mark;
        t_mark = program_timing_now();
    }

    /*
     * Pass 1: collect all top-level function and class names
     * so that forward references within the same file work.
     */
    for (size_t i = 0; i < ast_program_statement_count(program); i++) {
        ASTNode *stmt = ast_program_statement(program, i);
        if (stmt->type == AST_TYPE_ALIAS) {
            const char *tname = ast_type_alias_name(stmt);
            if (tname != NULL && scope_lookup_current(ctx->scope, tname) == NULL) {
                Symbol *s = symbol_create_function(tname, TYPE_UNKNOWN,
                    stmt->line, stmt->column);
                if (s == NULL)
                    return program_report_resolution_oom(ctx, stmt,
                        "type-alias placeholder symbol");
                symbol_mark_declaration(s, ast_node_stable_id(stmt), true);
                if (s != NULL)
                    s->kind = SYMBOL_CLASS;
                scope_declare(ctx->scope, s);
            }
        } else if (stmt->type == AST_CLASS_DECL) {
            const char *cname = ast_class_name(stmt);
            if (cname != NULL && scope_lookup_current(ctx->scope, cname) == NULL) {
                Type *t = type_alloc();
                if (t == NULL)
                    return program_report_resolution_oom(ctx, stmt,
                        "class placeholder type");
                t->kind = TYPE_KIND_CLASS;
                t->nominal_flavor = nominal_flavor_from_decl(stmt);
                t->name = pergyra_strdup(cname);
                Symbol *s = symbol_create_function(cname,
                    t, stmt->line, stmt->column);
                if (s == NULL)
                    return program_report_resolution_oom(ctx, stmt,
                        "class placeholder symbol");
                symbol_mark_declaration(s, ast_node_stable_id(stmt), true);
                if (s != NULL)
                    s->kind = SYMBOL_CLASS;
                scope_declare(ctx->scope, s);
            }
        } else if (stmt->type == AST_ABILITY_DECL) {
            const char *aname = ast_ability_name(stmt);
            if (aname != NULL && scope_lookup_current(ctx->scope, aname) == NULL) {
                Symbol *s = symbol_create_function(aname, TYPE_VOID,
                                                    stmt->line, stmt->column);
                if (s == NULL)
                    return program_report_resolution_oom(ctx, stmt,
                        "ability placeholder symbol");
                symbol_mark_declaration(s, ast_node_stable_id(stmt), true);
                if (s != NULL)
                    s->kind = SYMBOL_ABILITY;
                scope_declare(ctx->scope, s);
            }
        } else if (stmt->type == AST_FUNC_DECL) {
            const char *fname = ast_declaration_name(stmt);
            if (fname == NULL)
                continue;
            type_check_func_validate_builtin_name(stmt, ctx, fname);
            if (scope_lookup_current(ctx->scope, fname) == NULL) {
                /* Forward-declare with correct param count so that
                 * call-site arity checks pass before Pass 2. */
                size_t fpc = ast_func_param_count(stmt);
                /* Exclude implicit 'self' param from count */
                size_t real_pc = 0;
                for (size_t j = 0; j < fpc; j++) {
                    FuncParam *p = ast_func_param(stmt, j);
                    if (p == NULL)
                        continue;
                    if (p->type == NULL && p->name != NULL
                        && strcmp(p->name, "self") == 0)
                        continue;
                    real_pc++;
                }
                Type **ptypes = calloc(real_pc > 0 ? real_pc : 1,
                                         sizeof(Type *));
                if (ptypes == NULL)
                    return program_report_resolution_oom(ctx, stmt,
                        "function parameters");
                for (size_t j = 0; j < real_pc; j++)
                    ptypes[j] = TYPE_UNKNOWN;
                Type *ret = program_lookup_dag_func_return_type_or_void(stmt, ctx);
                Type *placeholder = type_create_function(ptypes, real_pc, ret);
                if (placeholder == NULL) {
                    free(ptypes);
                    return program_report_resolution_oom(ctx, stmt,
                        "function placeholder type");
                }
                size_t mode_index = 0;
                for (size_t j = 0; j < fpc && mode_index < real_pc; j++) {
                    FuncParam *p = ast_func_param(stmt, j);
                    if (p == NULL)
                        continue;
                    if (p->type == NULL && p->name != NULL
                        && strcmp(p->name, "self") == 0)
                        continue;
                    type_function_set_param_mode(placeholder, mode_index,
                        p->mode);
                    mode_index++;
                }
                if (placeholder != NULL)
                    type_function_set_effects(placeholder,
                        declared_effects_from_function_node(stmt, ctx, NULL));
                type_function_set_capabilities(placeholder,
                    ast_func_declared_capabilities(stmt));
                free(ptypes);
                Symbol *s = symbol_create_function(fname, placeholder,
                                                    stmt->line, stmt->column);
                if (s == NULL)
                    return program_report_resolution_oom(ctx, stmt,
                        "function placeholder symbol");
                symbol_mark_declaration(s, ast_node_stable_id(stmt), true);
                scope_declare(ctx->scope, s);
            }
        } else if (stmt->type == AST_EVENT_DECL) {
            const char *ename = ast_event_name(stmt);
            if (scope_lookup_current(ctx->scope, ename) == NULL) {
                size_t epc = ast_event_param_count(stmt);
                Type **eptypes = calloc(epc > 0 ? epc : 1, sizeof(Type *));
                if (eptypes == NULL)
                    return program_report_resolution_oom(ctx, stmt,
                        "event parameters");
                for (size_t j = 0; j < epc; j++) {
                    ASTNode *p = ast_event_param(stmt, j);
                    if (p != NULL
                        && p->type == AST_LET_DECL
                        && ast_let_type(p) != NULL) {
                        eptypes[j] = program_lookup_dag_type_ref_or_unknown(
                            ast_let_type(p), ctx);
                    } else {
                        eptypes[j] = TYPE_UNKNOWN;
                    }
                }
                Type *evt_ft = type_create_function(eptypes, epc, TYPE_VOID);
                if (evt_ft == NULL) {
                    free(eptypes);
                    return program_report_resolution_oom(ctx, stmt,
                        "event placeholder type");
                }
                free(eptypes);
                Symbol *s = symbol_create_function(ename, evt_ft,
                                                    stmt->line, stmt->column);
                if (s == NULL)
                    return program_report_resolution_oom(ctx, stmt,
                        "event placeholder symbol");
                symbol_mark_declaration(s, ast_node_stable_id(stmt), true);
                scope_declare(ctx->scope, s);
            }
        } else if (stmt->type == AST_ENUM_DECL) {
            const char *ename = ast_enum_name(stmt);
            size_t variant_count = 0;
            char **variants = ast_enum_variants(stmt, &variant_count);
            if (ename != NULL && scope_lookup_current(ctx->scope, ename) == NULL) {
                Type *t = type_alloc();
                if (t == NULL)
                    return program_report_resolution_oom(ctx, stmt,
                        "enum placeholder type");
                t->kind = TYPE_KIND_ENUM;
                t->name = pergyra_strdup(ename);
                Symbol *s = symbol_create_function(ename,
                    t, stmt->line, stmt->column);
                if (s == NULL)
                    return program_report_resolution_oom(ctx, stmt,
                        "enum placeholder symbol");
                symbol_mark_declaration(s, ast_node_stable_id(stmt), true);
                s->kind = SYMBOL_CLASS;
                scope_declare(ctx->scope, s);
            }
            Symbol *enum_sym = scope_lookup_current(ctx->scope, ename);
            Type *etype = enum_sym != NULL ? enum_sym->type : TYPE_UNKNOWN;
            for (size_t j = 0; j < variant_count; j++) {
                const char *vname = variants != NULL ? variants[j] : NULL;
                Symbol *existing;
                if (vname == NULL)
                    continue;
                existing = scope_lookup_current(ctx->scope, vname);
                if (existing != NULL) {
                    /* Re-registering this enum's own variant is a no-op. Any
                     * other declaration of the name used to win silently
                     * (docs/205 L3a). */
                    if (existing->decl_syntax_id != ast_node_stable_id(stmt)) {
                        semantic_error_with_hints(ctx,
                            PGY_CODE_SEM_REDECLARATION,
                            PGY_CAUSE_SCOPE_DUPLICATE_SYMBOL,
                            PGY_FIX_RENAME_OR_REMOVE_DUPLICATE,
                            stmt,
                            "Enum variant '%s' of '%s' reuses a name already declared in this scope.\n"
                            "Reason:\n"
                            "- a bare variant name must resolve to one declaration; the earlier one used to win silently\n"
                            "Fix:\n"
                            "- rename the variant or the other declaration",
                            vname, ename != NULL ? ename : "<enum>");
                    }
                    continue;
                }
                size_t vpc = ast_enum_variant_param_count(stmt, j);
                if (vpc > 0) {
                    /* Tagged union variant constructor: register as function
                     * Circle(Int) -> Shape */
                    Type **ptypes = calloc(vpc, sizeof(Type *));
                    if (ptypes == NULL)
                        return program_report_resolution_oom(ctx, stmt,
                            "enum variant parameters");
                    for (size_t p = 0; p < vpc && ptypes != NULL; p++) {
                        ASTNode *pt = ast_enum_variant_param(stmt, j, p);
                        ptypes[p] =
                            program_lookup_dag_type_ref_or_unknown(pt, ctx);
                    }
                    Type *ft = type_create_function(ptypes, vpc, etype);
                    if (ft == NULL) {
                        free(ptypes);
                        return program_report_resolution_oom(ctx, stmt,
                            "enum variant constructor type");
                    }
                    free(ptypes);
                    Symbol *vs = symbol_create_function(vname, ft,
                        stmt->line, stmt->column);
                    if (vs == NULL)
                        return program_report_resolution_oom(ctx, stmt,
                            "enum variant constructor symbol");
                    vs->kind = SYMBOL_ENUM_CONSTRUCTOR;
                    symbol_mark_declaration(vs, ast_node_stable_id(stmt), false);
                    scope_declare(ctx->scope, vs);
                } else {
                    /* Simple variant: register as variable */
                    Symbol *vs = symbol_create_variable(vname, etype,
                        stmt->line, stmt->column);
                    if (vs == NULL)
                        return program_report_resolution_oom(ctx, stmt,
                            "enum variant symbol");
                    symbol_mark_declaration(vs, ast_node_stable_id(stmt), false);
                    scope_declare(ctx->scope, vs);
                }
            }
        } else if (stmt->type == AST_EXTERN_BLOCK) {
            size_t extern_count = 0;
            (void)ast_extern_block_declarations(stmt, &extern_count);
            for (size_t j = 0; j < extern_count; j++) {
                ASTNode *decl = ast_extern_block_declaration(stmt, j);
                if (decl == NULL || decl->type != AST_FUNC_DECL)
                    continue;
                const char *fname = ast_declaration_name(decl);
                if (fname == NULL)
                    continue;
                if (scope_lookup_current(ctx->scope, fname) == NULL) {
                    Type *placeholder = type_create_function(NULL, 0, TYPE_VOID);
                    if (placeholder != NULL)
                        type_function_set_effects(placeholder,
                            declared_effects_from_function_node(decl, ctx, NULL));
                    if (placeholder == NULL)
                        return program_report_resolution_oom(ctx, decl,
                            "extern placeholder type");
                    Symbol *s = symbol_create_function(fname, placeholder,
                                                        decl->line, decl->column);
                    if (s == NULL)
                        return program_report_resolution_oom(ctx, decl,
                            "extern placeholder symbol");
                    symbol_mark_declaration(s, ast_node_stable_id(decl), true);
                    scope_declare(ctx->scope, s);
                }
            }
        } else if (stmt->type == AST_INTENT_DECL) {
            const char *iname = ast_intent_decl_name(stmt);
            if (iname != NULL && scope_lookup_current(ctx->scope, iname) == NULL) {
                size_t binding_count = ast_intent_decl_binding_count(stmt);
                size_t involve_count = ast_intent_decl_involve_count(stmt);
                size_t value_count = ast_intent_decl_value_count(stmt);
                size_t ipc = binding_count > 0
                    ? binding_count
                    : (involve_count + value_count);
                ASTNode **bindings = ast_intent_decl_bindings(stmt, NULL);
                ASTNode **involves = ast_intent_decl_involves(stmt, NULL);
                ASTNode **values = ast_intent_decl_values(stmt, NULL);
                Type **ptypes = calloc(ipc > 0 ? ipc : 1, sizeof(Type *));
                if (ptypes == NULL)
                    return program_report_resolution_oom(ctx, stmt,
                        "intent bindings");
                for (size_t j = 0; j < ipc; j++) {
                    ASTNode *binding = binding_count > 0
                        ? bindings[j]
                        : (j < involve_count
                            ? involves[j]
                            : values[j - involve_count]);
                    if (binding != NULL && binding->type == AST_INTENT_INVOLVES
                        && ast_intent_involves_subject_type(binding) != NULL) {
                        ptypes[j] = program_lookup_dag_intent_binding_type_or_unknown(
                            binding, ctx);
                    } else if (binding != NULL && binding->type == AST_INTENT_VALUE
                        && ast_intent_value_type(binding) != NULL) {
                        ptypes[j] = program_lookup_dag_intent_binding_type_or_unknown(
                            binding, ctx);
                    } else {
                        ptypes[j] = TYPE_UNKNOWN;
                    }
                }
                Type *intent_result = ast_intent_decl_has_typed_result(stmt)
                    ? program_lookup_dag_type_ref_or_unknown(
                        ast_intent_decl_return_type(stmt), ctx)
                    : TYPE_BOOL;
                Type *ft = type_create_function(ptypes, ipc, intent_result);
                if (ft == NULL) {
                    free(ptypes);
                    return program_report_resolution_oom(ctx, stmt,
                        "intent placeholder type");
                }
                free(ptypes);
                Symbol *s = symbol_create_function(iname,
                    ft, stmt->line, stmt->column);
                if (s == NULL)
                    return program_report_resolution_oom(ctx, stmt,
                        "intent placeholder symbol");
                symbol_mark_declaration(s, ast_node_stable_id(stmt), true);
                s->kind = SYMBOL_INTENT;
                scope_declare(ctx->scope, s);
            }
        } else if (stmt->type == AST_PARTY_DECL
                   || stmt->type == AST_ROSTER_DECL
                   || stmt->type == AST_WORLD_DECL
                   || stmt->type == AST_RELATION_DECL
                   || stmt->type == AST_EFFECT_DECL
                   || stmt->type == AST_ZONE_DECL) {
            /* Register each domain declaration under its own symbol kind.
             * A body checked before the declaration (an action of a
             * `within Z` subject, above `zone Z`) must see Z as a zone:
             * as a class placeholder its constructor call found no class
             * declaration and skipped its arguments, which then reached
             * MIR without their binding identity (harness PP-056). */
            const char *dname = NULL;
            SymbolKind dkind = SYMBOL_ZONE;
            if (stmt->type == AST_PARTY_DECL) {
                dname = ast_party_name(stmt);
                dkind = SYMBOL_PARTY;
            } else if (stmt->type == AST_ROSTER_DECL) {
                dname = ast_roster_name(stmt);
                dkind = SYMBOL_ROSTER;
            } else if (stmt->type == AST_WORLD_DECL) {
                dname = ast_world_name(stmt);
                dkind = SYMBOL_WORLD;
            } else if (stmt->type == AST_RELATION_DECL) {
                dname = ast_relation_name(stmt);
                dkind = SYMBOL_RELATION;
            } else if (stmt->type == AST_EFFECT_DECL) {
                dname = ast_effect_name(stmt);
                dkind = SYMBOL_EFFECT;
            } else {
                dname = ast_zone_name(stmt);
            }
            if (dname != NULL && scope_lookup_current(ctx->scope, dname) == NULL) {
                Type *t = type_alloc();
                if (t == NULL)
                    return program_report_resolution_oom(ctx, stmt,
                        "domain placeholder type");
                t->kind = TYPE_KIND_CLASS;
                t->nominal_flavor = TYPE_NOMINAL_CLASS;
                t->name = pergyra_strdup(dname);
                Symbol *s = symbol_create_function(dname,
                    t, stmt->line, stmt->column);
                if (s == NULL)
                    return program_report_resolution_oom(ctx, stmt,
                        "domain placeholder symbol");
                symbol_mark_declaration(s, ast_node_stable_id(stmt), true);
                s->kind = dkind;
                scope_declare(ctx->scope, s);
            }
        }
    }

    /* Before the bodies, as the self-host entrypoint verdict precedes its
     * body checks: a program's first diagnostic is the same on both. */
    program_check_entrypoint_result(program, ctx);

    if (timing) {
        t_pass1 = program_timing_now() - t_mark;
        t_mark = program_timing_now();
    }

    if (!type_resolution_validate_graph(ctx))
        return false;
    validated_node_count = ctx->type_resolution_graph.node_count;
    validated_edge_count = ctx->type_resolution_graph.edge_count;
    if (!type_resolution_build_topo_order(&ctx->type_resolution_graph,
                                          &topo_order,
                                          &topo_count)) {
        free(topo_order);
        return program_report_resolution_oom(ctx, program,
            "type-resolution topological order");
    }
    if (timing) {
        t_topo = program_timing_now() - t_mark;
        t_mark = program_timing_now();
    }

    semantic_run_type_resolution_worklist(program, ctx, topo_order, topo_count);
    if (timing) {
        t_worklist = program_timing_now() - t_mark;
        t_mark = program_timing_now();
    }

    /* Participant roles are declaration facts, not a byproduct of Pass 2
     * source order.  Resolve them once after type metadata is materialized so
     * an earlier zone can consume an effect/relation declared later. */
    if (!semantic_collect_domain_participant_role_facts(program, ctx)
        && !ctx->has_error) {
        semantic_error(ctx, program,
            "Semantic domain participant role prepass failed closed");
    }

    /*
     * Pass 2: full type-check
     */
    if (!semantic_param_publication_begin(ctx) || !semantic_array_storage_deferral_begin(ctx))
        return program_report_resolution_oom(ctx, program,
            "inout preservation deferral");
    for (size_t i = 0; i < ast_program_statement_count(program); i++) {
        ASTNode *stmt = ast_program_statement(program, i);
        double t_stmt = timing ? program_timing_now() : 0.0;

        type_check_statement(stmt, ctx);
        if (timing) {
            t_stmt = program_timing_now() - t_stmt;
            if (t_stmt > 0.1 && stmt != NULL) {
                fprintf(stderr,
                        "[semantic timing]   stmt kind=%d line=%u name=%s"
                        " %.3fs\n",
                        (int)stmt->type, stmt->line,
                        ast_declaration_name(stmt) != NULL
                            ? ast_declaration_name(stmt)
                            : "(unnamed)",
                        t_stmt);
            }
        }
    }
    if (timing) {
        t_pass2 = program_timing_now() - t_mark;
        t_mark = program_timing_now();
        fprintf(stderr,
                "[semantic timing] type_check_program:"
                " identity_host_index=%.3f precollect=%.3f"
                " pass1_placeholders=%.3f topo=%.3f worklist=%.3f"
                " pass2_full_check=%.3f\n",
                t_identity_host_index, t_precollect, t_pass1, t_topo,
                t_worklist, t_pass2);
        type_check_expr_debug_visit_report();
        type_check_stmt_debug_visit_report();
    }

    if (!semantic_param_publication_seal_inputs(ctx)) {
        if (!ctx->has_error)
            semantic_error(ctx, program,
                "Typed parameter publication input sealing failed closed");
        goto refused;
    }
    if (timing) {
        fprintf(stderr, "[semantic phase] seal_inputs=%.3f\n",
            program_timing_now() - t_mark);
        t_mark = program_timing_now();
    }
    if (!semantic_param_publication_prepare_flow_summaries(ctx)) {
        if (!ctx->has_error)
            semantic_error(ctx, program,
                "Typed parameter flow preparation failed closed");
        goto refused;
    }
    if (timing) {
        fprintf(stderr, "[semantic phase] prepare_flow=%.3f\n",
            program_timing_now() - t_mark);
        t_mark = program_timing_now();
    }
    /* Copy landing consumes the sealed generation before escape diagnostics,
     * but owns no safety diagnostic. The complete move checker remains in
     * its original downstream position. */
    if (!semantic_default_aggregate_landing_prepare(ctx)) {
        if (!ctx->has_error)
            semantic_error(ctx, program,
                "Aggregate copy landing failed closed");
        goto refused;
    }
    if (timing) {
        fprintf(stderr, "[semantic phase] aggregate_landing=%.3f\n",
            program_timing_now() - t_mark);
        t_mark = program_timing_now();
    }
    if (!semantic_param_publication_finalize(ctx)) {
        if (!ctx->has_error)
            semantic_error(ctx, program,
                "Final typed parameter publication failed closed");
        goto refused;
    }
    if (!semantic_function_value_borrow_finalize(ctx)) {
        if (!ctx->has_error)
            semantic_error(ctx, program,
                "Function value borrow check failed closed");
        goto refused;
    }
    if (timing) {
        fprintf(stderr, "[semantic phase] publication_finalize=%.3f\n",
            program_timing_now() - t_mark);
        t_mark = program_timing_now();
    }
    size_t finalizer_copies_before = ctx->loan_copy_landing_selected_count;
    size_t finalizer_stores_before = ctx->string_store_landing_selected_count;
    bool owned_requirements_finalized =
        semantic_collection_owned_string_results_prepare(ctx)
        && semantic_array_storage_deferral_finalize(ctx)
        && semantic_owned_string_finalize(ctx)
        && semantic_collection_owned_element_requirements_finalize(ctx)
        && semantic_call_argument_sibling_finalize(ctx);
    if (!owned_requirements_finalized) {
        goto refused;
    }
    if (timing) {
        fprintf(stderr, "[semantic phase] owned_results=%.3f\n",
            program_timing_now() - t_mark);
        t_mark = program_timing_now();
    }
    if (timing) fprintf(stderr,
        "[semantic timing] final_phase=owned copies=%zu stores=%zu error=%d\n",
        ctx->loan_copy_landing_selected_count,
        ctx->string_store_landing_selected_count, ctx->has_error ? 1 : 0);
    bool deferred_discovery = false;
    if (!semantic_string_window_extent_finalize(ctx)) {
        if (!ctx->has_error || !ctx->loan_copy_landing_has_deferred_error
            || (ctx->loan_copy_landing_selected_count
                    == finalizer_copies_before
                && ctx->string_store_landing_selected_count
                    == finalizer_stores_before)) {
            goto refused;
        }
        ctx->has_error = false;
        if (!semantic_default_aggregate_landing_discover_finalized(ctx)) {
            goto refused;
        }
        /* Diagnostics from this planning walk describe the already rejected
         * generation.  They grant no fact and must not prevent downstream
         * owners from discovering their exact plans; the mandatory replay
         * emits any error that survives those plans. */
        ctx->has_error = false;
        deferred_discovery = true;
    }
    if (timing) {
        fprintf(stderr, "[semantic phase] window=%.3f\n",
            program_timing_now() - t_mark);
        t_mark = program_timing_now();
    }
    if (timing) fprintf(stderr,
        "[semantic timing] final_phase=window copies=%zu stores=%zu error=%d\n",
        ctx->loan_copy_landing_selected_count,
        ctx->string_store_landing_selected_count, ctx->has_error ? 1 : 0);
    if (!deferred_discovery
        && !semantic_default_aggregate_move_finalize(ctx)) {
        goto refused;
    }
    if (timing) {
        fprintf(stderr, "[semantic phase] aggregate_finalize=%.3f\n",
            program_timing_now() - t_mark);
        t_mark = program_timing_now();
    }
    if (timing) fprintf(stderr,
        "[semantic timing] final_phase=aggregate copies=%zu stores=%zu error=%d\n",
        ctx->loan_copy_landing_selected_count,
        ctx->string_store_landing_selected_count, ctx->has_error ? 1 : 0);
    if (!semantic_allocator_lane_loan_finalize(ctx)) {
        goto refused;
    }
    if (timing) {
        fprintf(stderr, "[semantic phase] allocator_finalize=%.3f\n",
            program_timing_now() - t_mark);
        t_mark = program_timing_now();
    }
    if (timing) fprintf(stderr,
        "[semantic timing] final_phase=allocator copies=%zu stores=%zu error=%d\n",
        ctx->loan_copy_landing_selected_count,
        ctx->string_store_landing_selected_count, ctx->has_error ? 1 : 0);
    if (!semantic_indexed_string_named_call_finalize(ctx)) {
        goto refused;
    }
    if (timing) {
        fprintf(stderr, "[semantic phase] named_call_finalize=%.3f\n",
            program_timing_now() - t_mark);
        t_mark = program_timing_now();
    }
    if (timing) fprintf(stderr,
        "[semantic timing] final_phase=named_call copies=%zu stores=%zu error=%d\n",
        ctx->loan_copy_landing_selected_count,
        ctx->string_store_landing_selected_count, ctx->has_error ? 1 : 0);

    /* Pass 2 normally consumes the precollected graph.  If a legacy checker
     * still adds a dependency, validate that new graph generation exactly
     * once instead of unconditionally revalidating an unchanged graph. */
    if (timing) fprintf(stderr,
        "[semantic timing] post_phase=pre_graph copies=%zu stores=%zu error=%d changed=%d\n",
        ctx->loan_copy_landing_selected_count,
        ctx->string_store_landing_selected_count, ctx->has_error ? 1 : 0,
        (ctx->type_resolution_graph.node_count != validated_node_count
            || ctx->type_resolution_graph.edge_count != validated_edge_count)
            ? 1 : 0);
    if ((ctx->type_resolution_graph.node_count != validated_node_count
         || ctx->type_resolution_graph.edge_count != validated_edge_count)
        && !type_resolution_validate_graph(ctx)) {
        free(topo_order);
        return false;
    }
    if (timing) fprintf(stderr,
        "[semantic timing] post_phase=graph copies=%zu stores=%zu error=%d\n",
        ctx->loan_copy_landing_selected_count,
        ctx->string_store_landing_selected_count, ctx->has_error ? 1 : 0);
    semantic_maybe_print_type_resolution_stats(ctx);

    semantic_future_require_scope_retired(
        ctx->scope, program, ctx, "program exit");
    if (timing) fprintf(stderr,
        "[semantic timing] post_phase=future copies=%zu stores=%zu error=%d\n",
        ctx->loan_copy_landing_selected_count,
        ctx->string_store_landing_selected_count, ctx->has_error ? 1 : 0);

    free(topo_order);
    bool capability_ok = callable_capability_seal(ctx);
    if (timing) fprintf(stderr,
        "[semantic timing] post_phase=capability copies=%zu stores=%zu error=%d ok=%d\n",
        ctx->loan_copy_landing_selected_count,
        ctx->string_store_landing_selected_count, ctx->has_error ? 1 : 0,
        capability_ok ? 1 : 0);
    if (!capability_ok || ctx->has_error) return false;
    size_t receipt_copies_before = ctx->loan_copy_landing_selected_count;
    size_t receipt_stores_before = ctx->string_store_landing_selected_count;
    if (timing) fprintf(stderr,
        "[semantic timing] post_phase=receipt_enter copies=%zu stores=%zu error=%d ready=%d\n",
        receipt_copies_before, receipt_stores_before, ctx->has_error ? 1 : 0,
        semantic_param_publication_ready(ctx) ? 1 : 0);
    bool receipt_prepare_ok = semantic_indexed_string_borrow_prepare(ctx);
    if (timing) {
        fprintf(stderr, "[semantic phase] post_and_receipts=%.3f\n",
            program_timing_now() - t_mark);
        t_mark = program_timing_now();
    }
    if (timing) fprintf(stderr,
        "[semantic timing] post_phase=receipt_exit copies=%zu stores=%zu error=%d ok=%d\n",
        ctx->loan_copy_landing_selected_count,
        ctx->string_store_landing_selected_count, ctx->has_error ? 1 : 0,
        receipt_prepare_ok ? 1 : 0);
    if (!receipt_prepare_ok) {
        return false;
    }
    if (deferred_discovery) return false;
    return semantic_indexed_string_borrow_finalize(ctx);

refused:
    /* A program a post-Pass-2 owner refuses still built and validated its
     * type-resolution graph; the stats observe that graph, not admission. */
    semantic_maybe_print_type_resolution_stats(ctx);
    free(topo_order);
    return false;
}
