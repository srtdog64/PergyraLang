#include "type_checker_program_shared.h"

bool
program_predeclare_type_alias(ASTNode *stmt, SemanticContext *ctx)
{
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
    return true;
}

bool
program_predeclare_ability(ASTNode *stmt, SemanticContext *ctx)
{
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
    return true;
}

static bool
program_predeclare_callable(ASTNode *stmt, const char *fname, SemanticContext *ctx)
{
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
    return true;
}

bool
program_predeclare_function(ASTNode *stmt, SemanticContext *ctx)
{
    const char *fname = ast_declaration_name(stmt);
    if (fname == NULL)
        return true;
    type_check_func_validate_builtin_name(stmt, ctx, fname);
    return program_predeclare_callable(stmt, fname, ctx);
}

bool
program_predeclare_class(ASTNode *stmt, SemanticContext *ctx)
{
    const char *cname = ast_class_name(stmt);
    if (cname != NULL && scope_lookup_current(ctx->scope, cname) == NULL) {
        Type *t = type_create_nominal(cname, TYPE_KIND_CLASS,
            nominal_flavor_from_decl(stmt));
        if (t == NULL)
            return program_report_resolution_oom(ctx, stmt,
                "class placeholder type");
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
    /* A call `value.Method(..)` of a method with `inout self` is a call of
     * Class_Method, and a body checked before the class may hold one. */
    size_t method_count = 0;
    ASTNode **methods = ast_class_methods(stmt, &method_count);
    for (size_t i = 0; cname != NULL && i < method_count; i++) {
        const char *method_name = ast_declaration_name(methods[i]);
        if (method_name == NULL || !ast_func_param_is_written_receiver(
                ast_func_param(methods[i], 0)))
            continue;
        char *mangled = tc_strdup_fmt("%s_%s", cname, method_name);
        if (mangled == NULL)
            return program_report_resolution_oom(ctx, stmt, "method name");
        bool declared = program_predeclare_callable(methods[i], mangled, ctx);
        free(mangled);
        if (!declared)
            return false;
    }
    return true;
}

bool
program_predeclare_event(ASTNode *stmt, SemanticContext *ctx)
{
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
    return true;
}

bool
program_predeclare_enum_type(ASTNode *stmt, SemanticContext *ctx)
{
    const char *ename = ast_enum_name(stmt);
    if (ename != NULL && scope_lookup_current(ctx->scope, ename) == NULL) {
        Type *t = type_create_nominal(ename, TYPE_KIND_ENUM, TYPE_NOMINAL_NONE);
        if (t == NULL)
            return program_report_resolution_oom(ctx, stmt,
                "enum placeholder type");
        Symbol *s = symbol_create_function(ename,
            t, stmt->line, stmt->column);
        if (s == NULL)
            return program_report_resolution_oom(ctx, stmt,
                "enum placeholder symbol");
        symbol_mark_declaration(s, ast_node_stable_id(stmt), true);
        s->kind = SYMBOL_CLASS;
        scope_declare(ctx->scope, s);
    }
    return true;
}

/* Runs after every nominal name is registered, so a payload that names a
 * nominal declared later (or in a later import) reads that nominal. */
bool
program_predeclare_enum_variants(ASTNode *stmt, SemanticContext *ctx)
{
    const char *ename = ast_enum_name(stmt);
    size_t variant_count = 0;
    char **variants = ast_enum_variants(stmt, &variant_count);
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
    return true;
}

bool
program_predeclare_extern_block(ASTNode *stmt, SemanticContext *ctx)
{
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
    return true;
}

bool
program_predeclare_intent(ASTNode *stmt, SemanticContext *ctx)
{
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
    return true;
}

bool
program_predeclare_domain(ASTNode *stmt, SemanticContext *ctx)
{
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
        Type *t = type_create_nominal(dname, TYPE_KIND_CLASS, TYPE_NOMINAL_CLASS);
        if (t == NULL)
            return program_report_resolution_oom(ctx, stmt,
                "domain placeholder type");
        Symbol *s = symbol_create_function(dname,
            t, stmt->line, stmt->column);
        if (s == NULL)
            return program_report_resolution_oom(ctx, stmt,
                "domain placeholder symbol");
        symbol_mark_declaration(s, ast_node_stable_id(stmt), true);
        s->kind = dkind;
        scope_declare(ctx->scope, s);
    }
    return true;
}
