#include "type_checker_internal.h"
#include "../diag_codes.h"

/* The innermost named part of a payload type that resolves to nothing. */
static const char *
enum_payload_unresolved_name(ASTNode *type_ref, SemanticContext *ctx,
                             unsigned depth)
{
    GenericParams *args;

    if (type_ref == NULL || type_ref->type != AST_TYPE || depth > 32)
        return NULL;
    for (size_t i = 0; i < ast_type_tuple_element_count(type_ref); i++) {
        ASTNode *element = ast_type_tuple_element(type_ref, i);
        if (semantic_type_resolution_lookup_metadata_type_ref(ctx, element)
            == NULL)
            return enum_payload_unresolved_name(element, ctx, depth + 1);
    }
    args = ast_type_generic_args(type_ref);
    for (size_t i = 0; i < ast_generic_param_count(args); i++) {
        ASTNode *arg = ast_generic_param_constraint(
            ast_generic_param_at(args, i));
        if (arg != NULL
            && semantic_type_resolution_lookup_metadata_type_ref(ctx, arg)
                == NULL)
            return enum_payload_unresolved_name(arg, ctx, depth + 1);
    }
    return ast_type_name(type_ref);
}

/* The enum is checked after every name is registered and the type-resolution
 * worklist has run, so a payload that still has no type names nothing the
 * program or its imports declare. It is refused here, at the enum, instead
 * of reaching each constructor call and match binding as Unknown. */
static void
enum_decl_report_unresolved_payload(SemanticContext *ctx, ASTNode *enum_decl,
                                    const char *variant, ASTNode *payload)
{
    const char *name = enum_payload_unresolved_name(payload, ctx, 0);

    semantic_error_with_hints(ctx,
        PGY_CODE_SEM_UNKNOWN_TYPE,
        PGY_CAUSE_TYPE_UNKNOWN,
        PGY_FIX_IMPORT_OR_DECLARE_TYPE,
        payload != NULL ? payload : enum_decl,
        "Enum '%s' variant '%s' has a payload of unknown type '%s'.\n"
        "Reason:\n"
        "- no declaration in the program or its imports provides that type\n"
        "- an Unknown payload would leave the variant's constructor calls and match bindings unchecked\n"
        "Fix:\n"
        "- declare or import the type, or correct its spelling",
        ast_enum_name(enum_decl) != NULL ? ast_enum_name(enum_decl) : "<enum>",
        variant != NULL ? variant : "<variant>",
        name != NULL ? name : "<payload>");
}

bool
type_check_enum_decl(ASTNode *node, SemanticContext *ctx)
{
    const char *name;
    ASTNode *saved_nominal;
    size_t method_count = 0;
    ASTNode **methods;
    Symbol *existing;

    if (node == NULL || node->type != AST_ENUM_DECL || ctx == NULL)
        return true;

    name = ast_enum_name(node);
    existing = scope_lookup_current(ctx->scope, name);
    if (existing != NULL
        && !symbol_is_forward_declaration_for(existing,
            SYMBOL_CLASS, ast_node_stable_id(node))) {
        semantic_error_with_hints(ctx,
            PGY_CODE_SEM_REDECLARATION,
            PGY_CAUSE_SCOPE_DUPLICATE_SYMBOL,
            PGY_FIX_RENAME_OR_REMOVE_DUPLICATE,
            node, "Redeclaration of enum '%s'", name);
        return false;
    }
    symbol_complete_forward_declaration(existing);

    saved_nominal = ctx->current_nominal_decl;
    methods = ast_enum_methods(node, &method_count);

    scope_enter(&ctx->scope, SCOPE_CLASS);
    ctx->current_nominal_decl = node;

    {
        size_t variant_count = 0;
        char **variants = ast_enum_variants(node, &variant_count);
        for (size_t variant = 0; variant < variant_count; variant++) {
            size_t payload_count =
                ast_enum_variant_param_count(node, variant);
            for (size_t payload = 0; payload < payload_count; payload++) {
                ASTNode *payload_type =
                    ast_enum_variant_param(node, variant, payload);
                Type *resolved = semantic_host_resolve_type_ref(
                    payload_type, ctx);
                if (resolved == TYPE_UNKNOWN) {
                    enum_decl_report_unresolved_payload(ctx, node,
                        variants != NULL ? variants[variant] : NULL,
                        payload_type);
                    continue;
                }
                semantic_reject_affine_aggregate_storage(
                    payload_type, resolved, ctx, "enum payload");
            }
        }
    }

    for (size_t i = 0; i < method_count; i++)
        type_check_func_decl(methods != NULL ? methods[i] : NULL, ctx);

    for (size_t i = 0; i < method_count; i++) {
        ASTNode *method = methods != NULL ? methods[i] : NULL;
        const char *method_name = ast_declaration_name(method);
        Symbol *msym;
        char *mangled;
        Symbol *mangled_sym;
        Scope *enum_scope;

        if (method == NULL || method->type != AST_FUNC_DECL
            || method_name == NULL || name == NULL)
            continue;
        msym = scope_lookup_current(ctx->scope, method_name);
        if (msym == NULL || msym->kind != SYMBOL_FUNCTION)
            continue;
        /* symbol_create_function duplicates this scratch string. */
        mangled = pgy_arena_fmt(&ctx->scratch_arena,
                                "%s_%s", name, method_name);
        if (mangled == NULL)
            continue;
        mangled_sym = symbol_create_function(
            mangled, msym->type, method->line, method->column);
        symbol_mark_declaration(mangled_sym, ast_node_stable_id(method), false);
        enum_scope = ctx->scope;
        ctx->scope = enum_scope->parent;
        if (!scope_declare(ctx->scope, mangled_sym))
            symbol_destroy(mangled_sym);
        ctx->scope = enum_scope;
    }

    scope_exit(&ctx->scope);
    ctx->current_nominal_decl = saved_nominal;
    return !ctx->has_error;
}
