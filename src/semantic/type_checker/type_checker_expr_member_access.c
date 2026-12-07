#include "type_checker_expr_member_shared.h"

bool
semantic_param_publication_member_projection_field_current(
    const SemanticContext *ctx, const ASTNode *value, ASTNode **caller_out,
    ASTNode **receiver_out, ASTNode **root_out,
    SemanticPublishedSelectedField *field_out)
{
    if (caller_out != NULL) *caller_out = NULL;
    if (receiver_out != NULL) *receiver_out = NULL;
    if (root_out != NULL) *root_out = NULL;
    if (field_out != NULL) memset(field_out, 0, sizeof(*field_out));
    if (field_out == NULL || value == NULL || value->type != AST_MEMBER_ACCESS)
        return false;
    ASTNode *caller = NULL, *root = NULL;
    if (!semantic_param_publication_projection_root_current(ctx, value,
            &caller, &root)) return false;
    const ASTNode *receiver = ast_member_object(value);
    PublishedNode *row = publication_current_value(ctx, value);
    if (receiver == NULL || row == NULL || row->id == 0
        || row->id != ast_node_stable_id(value)
        || !row->projection.present)
        return false;
    const PublishedProjection *p = &row->projection;
    if (p->member != value || p->member_id != row->id
        || p->receiver != receiver
        || p->receiver_id == 0
        || p->receiver_id != ast_node_stable_id(receiver)
        || p->root != root || p->caller != caller
        || p->declaration == NULL
        || p->declaration->type != AST_CLASS_DECL
        || p->field_type_node == NULL
        || p->field_type == NULL || p->field_type == TYPE_UNKNOWN
        || p->receiver_type == NULL || p->receiver_type == TYPE_UNKNOWN
        || p->field_id == 0 || p->field_ordinal >= p->field_count)
        return false;
    *field_out = (SemanticPublishedSelectedField){.member = value,
        .member_id = row->id, .declaration = p->declaration,
        .declaration_id = p->declaration_id, .field_id = p->field_id,
        .field_type_node = p->field_type_node, .field_type_id = p->field_type_id,
        .field_ordinal = p->field_ordinal, .field_count = p->field_count,
        .nominal_type = p->receiver_type, .field_type = p->field_type};
    if (caller_out != NULL) *caller_out = caller;
    if (receiver_out != NULL) *receiver_out = (ASTNode *)receiver;
    if (root_out != NULL) *root_out = root;
    return true;
}

bool semantic_param_publication_selected_member_field_current(const SemanticContext *ctx,
    const ASTNode *value, ASTNode **caller_out, ASTNode **root_out,
    SemanticPublishedSelectedField *field_out)
{
    if (caller_out != NULL) *caller_out = NULL;
    if (root_out != NULL) *root_out = NULL;
    if (field_out != NULL) memset(field_out, 0, sizeof(*field_out));
    ASTNode *caller = NULL, *receiver = NULL, *root = NULL;
    SemanticPublishedSelectedField field = {0};
    if (!semantic_param_publication_member_projection_field_current(ctx,
            value, &caller, &receiver, &root, &field)) return false;
    if (receiver == NULL || receiver->type != AST_IDENTIFIER || receiver != root)
        return false;
    PublishedNode *row = publication_current_value(ctx, value);
    if (row == NULL) return false;
    const PublishedProjection *p = &row->projection;
    if (p->field_type == TYPE_STRING &&
        !semantic_param_publication_member_projection_syntax_current(value,
            caller, p)) return false;
    *field_out = field;
    if (caller_out != NULL) *caller_out = caller;
    if (root_out != NULL) *root_out = root;
    return true;
}

static Type *
expr_resolve_type_ref(ASTNode *type_ref, SemanticContext *ctx)
{
    Type *resolved =
        semantic_type_resolution_lookup_metadata_type_ref(ctx, type_ref);
    return resolved != NULL ? resolved : TYPE_UNKNOWN;
}
static void
expr_report_unknown_member(SemanticContext *ctx, ASTNode *site,
                           const Type *object_type, const char *field_name)
{
    const char *type_name = type_name_or_unknown(object_type);
    const char *member_name = field_name != NULL ? field_name : "<member>";
    semantic_error_with_hints(ctx, PGY_CODE_SEM_UNDEFINED_SYMBOL,
        PGY_CAUSE_SYMBOL_UNDEFINED, PGY_FIX_IMPORT_OR_DECLARE_SYMBOL, site,
        "Unknown member '%s.%s'.\n"
        "Reason:\n"
        "- the receiver type is known, but no field or overlay member with this name is declared\n"
        "- method calls are resolved through the call path; value-position member access requires a field\n"
        "Fix:\n"
        "- declare field '%s' on '%s'\n"
        "- or call an existing method with parentheses if this was meant to be an action",
        type_name,
        member_name,
        member_name,
        type_name);
}
static Type *
type_check_member_access_path(ASTNode *expr, const ASTNode *leaf,
                              SemanticContext *ctx)
{
    ASTNode *member_object = ast_member_object(expr);
    const char *member_name = ast_member_name(expr);

    if (expr_member_is_static_access(expr)) {
        char *flat_name = flatten_static_member_access(expr, '_');
        char *display_name = flatten_static_member_access(expr, '.');
        Symbol *sym = flat_name != NULL ? scope_lookup(ctx->scope, flat_name) : NULL;
        if (sym == NULL && member_name != NULL)
            sym = scope_lookup(ctx->scope, member_name);
        if (sym != NULL) {
            sym->is_used = true;
            if (semantic_param_publication_pending(ctx) &&
                !semantic_param_publication_record_value(ctx, expr, sym->type, true))
                semantic_error(ctx, expr, "Checked static value publication failed");
            if (!ctx->has_error &&
                member_name != NULL &&
                sym->kind == SYMBOL_VARIABLE && sym->type != NULL &&
                sym->type->kind == TYPE_KIND_ENUM) {
                ASTNode *qualifier = ast_member_object(expr);
                const char *qualifier_name = qualifier != NULL &&
                    qualifier->type == AST_IDENTIFIER
                    ? ast_identifier_name(qualifier) : NULL;
                Symbol *owner = qualifier_name != NULL
                    ? scope_lookup(ctx->scope, qualifier_name) : NULL;
                ASTNode *decl = semantic_host_decl_for_type(ctx, sym->type);
                size_t variant_count = 0, ordinal = 0;
                char **variants = decl != NULL && decl->type == AST_ENUM_DECL
                    ? ast_enum_variants(decl, &variant_count) : NULL;
                while (ordinal < variant_count &&
                       (variants == NULL || variants[ordinal] == NULL ||
                        strcmp(variants[ordinal], member_name) != 0))
                    ordinal++;
                if (decl != NULL && owner != NULL && owner->kind == SYMBOL_CLASS &&
                    owner->type == sym->type &&
                    owner->decl_syntax_id != 0 &&
                    owner->decl_syntax_id == sym->decl_syntax_id &&
                    owner->decl_syntax_id == ast_node_stable_id(decl) &&
                    sym->name != NULL && strcmp(sym->name, member_name) == 0 &&
                    ast_enum_name(decl) != NULL &&
                    strcmp(ast_enum_name(decl), qualifier_name) == 0 &&
                    ordinal < variant_count &&
                    ast_enum_variant_param_count(decl, ordinal) == 0 &&
                    !semantic_param_publication_record_checked_unit_enum_selection(
                        ctx, expr, decl, sym->type, ordinal))
                    semantic_error(ctx, expr,
                        "Checked unit enum selection publication failed");
            }
            free(flat_name);
            free(display_name);
            return sym->type;
        }
        semantic_error_with_hints(ctx, PGY_CODE_SEM_UNDEFINED_SYMBOL, PGY_CAUSE_SYMBOL_UNDEFINED, PGY_FIX_IMPORT_OR_DECLARE_SYMBOL, expr,
            "Undefined symbol '%s' (check namespace spelling or export visibility)",
            display_name != NULL ? display_name : "<member>");
        free(flat_name);
        free(display_name);
        return TYPE_UNKNOWN;
    }

    /* Resolve a pure member chain as one value path. Checking each qualifier
     * as if it were independently read would reject `x.a.c` after `x.a.b`
     * moved: evaluating `x.a` there is path traversal, not a copy of `a`.
     * A direct use of `x.a` remains the leaf and is still rejected. */
    Type *object_type = NULL;
    if (member_object != NULL
        && member_object->type == AST_MEMBER_ACCESS
        && !expr_member_is_static_access(member_object)) {
        if (semantic_param_publication_pending(ctx)
            && !semantic_param_publication_begin_value(ctx, member_object)) {
            semantic_error(ctx, member_object,
                "Checked member-path entry publication failed");
            return TYPE_UNKNOWN;
        }
        object_type = type_check_member_access_path(member_object, leaf, ctx);
        if (semantic_param_publication_pending(ctx) && !ctx->has_error
            && object_type != NULL && object_type != TYPE_UNKNOWN
            && !semantic_param_publication_record_value(
                ctx, member_object, object_type, false)) {
            semantic_error(ctx, member_object,
                "Checked member-path value publication failed");
            return TYPE_UNKNOWN;
        }
    } else {
        object_type = type_check_expression(member_object, ctx);
    }

    if (expr == leaf
        && semantic_collection_reject_moved_member_use(expr, ctx))
        return TYPE_UNKNOWN;

    Type *projection_field = expr_ops_projection_member(expr, member_object,
        member_name, object_type, ctx);
    if (projection_field != NULL)
        return projection_field;

    if ((type_is_constructed_named(object_type, "Array")
         || type_is_constructed_named(object_type, "Slice"))
        && strcmp(member_name, "Length") == 0) {
        return TYPE_INT;
    }

    if (object_type != NULL && object_type->kind == TYPE_KIND_ENUM) {
        Type *variant_payload = expr_type_for_enum_variant_projection(ctx,
            expr, object_type, member_name);
        if (variant_payload != NULL)
            return variant_payload;
    }

    if (object_type != NULL && object_type->kind == TYPE_KIND_CLASS
        && object_type->name != NULL && strchr(object_type->name, '$') != NULL) {
        Type *payload_field = expr_type_for_enum_payload_field(ctx, expr,
            object_type, member_name);
        if (payload_field != NULL)
            return payload_field;
    }

    /* Resolve nominal/domain field types through the shared host-decl seam. */
    if (object_type != NULL
        && (object_type->kind == TYPE_KIND_CLASS
            || object_type->kind == TYPE_KIND_ENUM
            || object_type->kind == TYPE_KIND_CONSTRUCTED)
        && object_type->name != NULL) {
        const char *field_name = member_name;
        ASTNode *decl = semantic_host_decl_for_type(ctx, object_type);

        if (decl != NULL && decl->type == AST_CLASS_DECL) {
            size_t field_count = projection_source_field_count(decl);
            for (size_t fi = 0; fi < field_count; fi++) {
                PgyDeclField cf = projection_source_field_at(decl, fi);
                if (cf.name == NULL)
                    continue;
                if (strcmp(cf.name, field_name) == 0) {
                    if (!explicit_member_access_allowed(decl,
                            object_type,
                            cf.access,
                            cf.has_explicit_access,
                            ctx)) {
                        semantic_error_with_hints(ctx, PGY_CODE_SEM_VISIBILITY_BOUNDARY, PGY_CAUSE_VISIBILITY_BOUNDARY_CROSS, PGY_FIX_WIDEN_VISIBILITY_OR_MOVE_CALLER, expr,
                            "Member '%s.%s' is not accessible across the current visibility boundary",
                            object_type->name,
                            field_name);
                        return TYPE_UNKNOWN;
                    }
                    Type *field_type = expr_resolve_type_ref(cf.type_ast, ctx);
                    Type *result = expr_host_method_generic_substitute(
                        field_type, decl, object_type, NULL);
                    projection_record_member(ctx, expr, member_object,
                        object_type, decl, fi, field_count, cf, field_type, result);
                    return result;
                }
            }
        } else if (decl != NULL) {
            if (decl->type == AST_WORLD_DECL) {
                size_t roster_count = 0;
                ASTNode **rosters = ast_world_rosters(decl, &roster_count);
                for (size_t i = 0; i < roster_count; i++) {
                    ASTNode *slot = rosters[i];
                    const char *slot_name = ast_world_roster_slot_name(slot);
                    if (slot != NULL && slot_name != NULL
                        && strcmp(slot_name, field_name) == 0) {
                        return semantic_type_resolution_lookup_metadata_name_or_alias_or_unknown(
                            ctx, ast_world_roster_type_name(slot), slot);
                    }
                }
                size_t zone_count = 0;
                ASTNode **zones = ast_world_zones(decl, &zone_count);
                for (size_t i = 0; i < zone_count; i++) {
                    ASTNode *slot = zones[i];
                    const char *slot_name = ast_world_zone_slot_name(slot);
                    if (slot != NULL && slot_name != NULL
                        && strcmp(slot_name, field_name) == 0) {
                        return semantic_type_resolution_lookup_metadata_name_or_alias_or_unknown(
                            ctx, ast_world_zone_type_name(slot), slot);
                    }
                }
            }
            if (decl->type == AST_ZONE_DECL) {
                size_t layer_slot_count = 0;
                ASTNode **layer_slots = ast_zone_layer_slots(
                    decl, &layer_slot_count);
                for (size_t i = 0; i < layer_slot_count; i++) {
                    ASTNode *slot = layer_slots[i];
                    if (slot != NULL
                        && ast_zone_layer_slot_name(slot) != NULL
                        && strcmp(ast_zone_layer_slot_name(slot),
                                  field_name) == 0) {
                        return semantic_type_resolution_lookup_metadata_name_or_alias_or_unknown(
                            ctx, ast_zone_layer_slot_layer_type(slot), slot);
                    }
                }
            }

            if (decl->type == AST_PARTY_DECL) {
                size_t party_role_count = ast_party_role_count(decl);
                for (size_t i = 0; i < party_role_count; i++) {
                    ASTNode *slot = ast_party_role(decl, i);
                    const char *party_slot_name = ast_role_slot_name(slot);
                    if (party_slot_name == NULL
                        || strcmp(party_slot_name, field_name) != 0)
                        continue;
                    if (ast_role_slot_required_ability_count(slot) > 0) {
                        ASTNode *ability_ref =
                            ast_role_slot_required_ability(slot, 0);
                        const char *ability_name = ability_ref != NULL
                            ? ast_type_name(ability_ref)
                            : NULL;
                        if (ability_name != NULL)
                            return create_overlay_nominal_type(ability_name);
                    }
                    return TYPE_UNKNOWN;
                }
            }

            for (size_t fi = 0; fi < overlay_field_count(decl); fi++) {
                const char *overlay_field_name = NULL;
                ASTNode *field_type_node = overlay_field_decl_at(decl, fi,
                    &overlay_field_name);
                if (overlay_field_name != NULL
                    && strcmp(overlay_field_name, field_name) == 0) {
                    return expr_resolve_type_ref(field_type_node, ctx);
                }
            }
        }

        expr_report_unknown_member(ctx, expr, object_type, field_name);
        return TYPE_UNKNOWN;
    }

    if (object_type != NULL && object_type->kind == TYPE_KIND_GENERIC) {
        GenericBoundFieldSelection selection;
        if (!generic_bound_field_select(ctx, ctx->current_function_decl,
                object_type, member_name, &selection)) {
            semantic_error(ctx, expr,
                "Generic member '%s.%s' has no unambiguous nominal bound field",
                type_name_or_unknown(object_type),
                member_name != NULL ? member_name : "<member>");
            return TYPE_UNKNOWN;
        }
        if (selection.found) {
            if (!explicit_member_access_allowed(selection.declaration,
                    selection.bound_type, selection.field.access,
                    selection.field.has_explicit_access, ctx)) {
                semantic_error_with_hints(ctx,
                    PGY_CODE_SEM_VISIBILITY_BOUNDARY,
                    PGY_CAUSE_VISIBILITY_BOUNDARY_CROSS,
                    PGY_FIX_WIDEN_VISIBILITY_OR_MOVE_CALLER, expr,
                    "Member '%s.%s' is not accessible across the current visibility boundary",
                    selection.bound_type->name,
                    member_name);
                return TYPE_UNKNOWN;
            }
            projection_record_member(ctx, expr, member_object, object_type,
                selection.declaration, selection.field_ordinal,
                selection.field_count, selection.field,
                selection.field_type, selection.field_type);
            return selection.field_type;
        }
        /* Ability-only and unbound formals do not acquire nominal equality
         * from this path. Their structural member use remains deferred to an
         * actual generic-instance field witness. */
    }

    if (object_type != NULL
        && (object_type->kind == TYPE_KIND_CLASS
            || object_type->kind == TYPE_KIND_ENUM)) {
        expr_report_unknown_member(ctx, expr, object_type,
            member_name);
        return TYPE_UNKNOWN;
    }

    return TYPE_UNKNOWN;
}

Type *
type_check_member_access(ASTNode *expr, SemanticContext *ctx)
{
    return type_check_member_access_path(expr, expr, ctx);
}
