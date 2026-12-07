#include "formal_string_store_landing_owner_shared.h"

/* The formal a path is rooted at, by its scope binding: the value argument
 * is not checked yet, so its identifiers carry no binding identity. */
FuncParam *store_landing_root_formal(const ASTNode *node, SemanticContext *ctx)
{
    while (node != NULL && (node->type == AST_MEMBER_ACCESS || node->type == AST_ARRAY_ACCESS))
        node = node->type == AST_MEMBER_ACCESS ? ast_member_object(node) : ast_array_access_array(node);
    ASTNode *decl = ctx->current_function_decl;
    if (node == NULL || node->type != AST_IDENTIFIER || ast_identifier_name(node) == NULL ||
        decl == NULL || decl->type != AST_FUNC_DECL) return NULL;
    Symbol *symbol = scope_lookup(ctx->scope, ast_identifier_name(node));
    if (symbol == NULL || !symbol->is_parameter || symbol->decl_syntax_id == 0) return NULL;
    for (size_t p = 0; p < ast_func_param_count(decl); p++) {
        FuncParam *param = ast_func_param(decl, p);
        if (param != NULL && ast_func_param_stable_id(param) == symbol->decl_syntax_id) return param;
    }
    return NULL;
}

/* The declared type of a path of a formal: a field of a nominal value or an
 * Array element, each step from its declaration. NULL when any step is not
 * one of those. */
static const Type *store_landing_path_type(const ASTNode *node, SemanticContext *ctx)
{
    if (node == NULL) return NULL;
    if (node->type == AST_IDENTIFIER) {
        Symbol *symbol = ast_identifier_name(node) == NULL ? NULL : scope_lookup(ctx->scope, ast_identifier_name(node));
        return symbol == NULL ? NULL : symbol->type;
    }
    if (node->type == AST_ARRAY_ACCESS) {
        const Type *array = store_landing_path_type(ast_array_access_array(node), ctx);
        return type_is_constructed_named(array, "Array") ? type_get_constructed_arg(array, 0) : NULL;
    }
    if (node->type != AST_MEMBER_ACCESS || ast_member_name(node) == NULL) return NULL;
    const Type *object = store_landing_path_type(ast_member_object(node), ctx);
    ASTNode *decl = object == NULL || object->kind != TYPE_KIND_CLASS ? NULL
        : semantic_host_decl_for_type(ctx, object);
    if (decl == NULL || decl->type != AST_CLASS_DECL) return NULL;
    for (size_t i = 0;; i++) {
        const char *name = NULL;
        Type *field = constructor_decl_field_resolved_type_at(decl, i, &name, ctx);
        if (name == NULL) return NULL;
        if (strcmp(name, ast_member_name(node)) == 0) return field;
    }
}

/* What a landing copies, while the store call is checked: a String path of
 * a by-value or `ref` formal. */
bool store_landing_value_landable(const ASTNode *value, SemanticContext *ctx)
{
    FuncParam *source = store_landing_root_formal(value, ctx);
    return source != NULL && (source->mode == PARAM_MODE_DEFAULT || source->mode == PARAM_MODE_REF) &&
        type_equals(store_landing_path_type(value, ctx), TYPE_STRING);
}

uint32_t store_landing_value_formal_id(const ASTNode *value,
    SemanticContext *ctx)
{
    FuncParam *formal = store_landing_value_landable(value, ctx)
        ? store_landing_root_formal(value, ctx) : NULL;
    return formal != NULL ? ast_func_param_stable_id(formal) : 0;
}

/* A checked local path may carry a borrowed String through a projection
 * struct.  Its exact root binding and declared path type let the existing
 * owned-Array store clone that String without treating the projection as an
 * independent owner. */
bool store_landing_value_exact_local_string_path(
    const ASTNode *value, SemanticContext *ctx)
{
    const ASTNode *root = value;
    while (root != NULL && (root->type == AST_MEMBER_ACCESS ||
        root->type == AST_ARRAY_ACCESS)) {
        root = root->type == AST_MEMBER_ACCESS
            ? ast_member_object(root) : ast_array_access_array(root);
    }
    if (root == NULL || root->type != AST_IDENTIFIER ||
        ast_identifier_name(root) == NULL ||
        !type_equals(store_landing_path_type(value, ctx), TYPE_STRING)) {
        return false;
    }
    Symbol *binding = scope_lookup(ctx->scope, ast_identifier_name(root));
    return binding != NULL && !binding->is_parameter &&
        !binding->is_host_field && binding->decl_syntax_id != 0 &&
        binding->decl_syntax_id == ast_identifier_binding_syntax_id(root);
}

bool semantic_formal_string_store_landing_current_routine_seeded(
    const SemanticContext *ctx)
{
    uint32_t routine_id = ctx != NULL && ctx->current_function_decl != NULL
        && ctx->current_function_decl->type == AST_FUNC_DECL
        ? ast_node_stable_id(ctx->current_function_decl) : 0;
    if (routine_id == 0) return false;
    for (size_t i = 0; i < ctx->string_store_landing_selected_count; i++)
        if (ctx->string_store_landing_selected_routines[i] == routine_id)
            return true;
    return false;
}

/* The element type of a store receiver that is an Array path, from its
 * declarations: a planned push of a String the value does not name as a
 * formal path is still a String push, though the value is not checked yet. */
const Type *store_landing_receiver_element(const ASTNode *receiver, SemanticContext *ctx)
{
    const Type *array = store_landing_path_type(receiver, ctx);
    return type_is_constructed_named(array, "Array") ? type_get_constructed_arg(array, 0) : NULL;
}

bool store_landing_planned(const ASTNode *call, const SemanticContext *ctx)
{
    for (size_t i = 0; i < ctx->string_store_landing_plan_count; i++)
        if (ctx->string_store_landing_plan[i] == ast_node_stable_id(call)) return true;
    return false;
}

bool store_landing_planned_kind(const ASTNode *call,
    const SemanticContext *ctx, PgyStringStoreLandingKind kind)
{
    uint32_t id = call != NULL ? ast_node_stable_id(call) : 0;
    for (size_t i = 0; ctx != NULL && id != 0 &&
         i < ctx->string_store_landing_plan_count; i++) {
        if (ctx->string_store_landing_plan[i] != id)
            continue;
        /* Legacy direct phase units provide only VALUE_COPY identities.
         * Production fixed-point replay always carries the typed kind. */
        return ctx->string_store_landing_plan_kinds == NULL
            ? kind == PGY_STRING_STORE_LANDING_VALUE_COPY
            : ctx->string_store_landing_plan_kinds[i] == kind;
    }
    return false;
}

bool store_landing_selected_kind(const SemanticContext *ctx,
    const ASTNode *call, PgyStringStoreLandingKind kind)
{
    uint32_t id = call != NULL ? ast_node_stable_id(call) : 0;
    for (size_t i = 0; ctx != NULL && id != 0
         && i < ctx->string_store_landing_selected_count; i++)
        if (ctx->string_store_landing_selected[i] == id)
            return ctx->string_store_landing_selected_nodes[i] == call
                && ctx->string_store_landing_selected_kinds[i] == kind;
    return false;
}

PgyStringStoreLandingKind
store_landing_kind_for_call(const ASTNode *call, SemanticContext *ctx)
{
    if (call != NULL && ctx != NULL && ast_call_arg_count(call) == 3
        && collection_call_is_unshadowed_builtin(call, "ArraySet")) {
        const ASTNode *receiver = ast_call_argument(call, 0);
        const ASTNode *payload = ast_call_argument(call, 2);
        uint32_t binding = receiver != NULL
            && receiver->type == AST_IDENTIFIER
            ? semantic_param_publication_binding(ctx, receiver) : 0;
        PublishedNode *binding_row = binding != 0
            ? publication_node_by_id(
                ctx->function_param_publications, binding) : NULL;
        const ASTNode *declaration = binding_row != NULL
            ? binding_row->node : NULL;
        const ASTNode *initializer = declaration != NULL
            && declaration->type == AST_LET_DECL
            ? ast_let_initializer(declaration) : NULL;
        SemanticPublishedValue receiver_value =
            semantic_param_publication_value(ctx, receiver);
        SemanticPublishedValue payload_value =
            semantic_param_publication_value(ctx, payload);
        /* The selected Clone wraps this unchanged local's whole initializer
         * on replay.  That exact receipt makes the next receiver a uniformly
         * owned Array<String>, so the same fixed-point round can select the
         * owned replacement instead of first publishing a stale shallow
         * VALUE_COPY and refining it one analysis later. */
        if (declaration != NULL && declaration->type == AST_LET_DECL
            && !ast_let_is_alias(declaration)
            && store_landing_unassigned_definition_birth(ctx, receiver)
                == initializer
            && ast_node_stable_id(declaration) == binding
            && initializer != NULL
            && ast_let_initializer(declaration) == initializer
            && semantic_loan_copy_landing_selected(ctx, initializer)
            && receiver_value.ok && !receiver_value.meta
            && type_is_constructed_named(receiver_value.type, "Array")
            && type_equals(type_get_constructed_arg(
                receiver_value.type, 0), TYPE_STRING)
            && payload_value.ok && !payload_value.meta
            && type_equals(payload_value.type, TYPE_STRING))
            return PGY_STRING_STORE_LANDING_OWNED_SET;
    }
    if (call != NULL && ctx != NULL && ast_call_arg_count(call) == 2
        && collection_call_is_unshadowed_builtin(call, "ArrayPush")) {
        PublishedNode *row = publication_result_current(ctx, call);
        const ASTNode *routine = row != NULL ? row->caller : NULL;
        const ASTNode *receiver = ast_call_argument(call, 0);
        uint32_t receiver_id = receiver != NULL
            && receiver->type == AST_IDENTIFIER
            ? semantic_param_publication_binding(ctx, receiver) : 0;
        bool parameter_receiver = false;
        for (size_t i = 0; routine != NULL
             && routine->type == AST_FUNC_DECL
             && receiver_id != 0 && i < ast_func_param_count(routine); i++) {
            FuncParam *formal = ast_func_param(routine, i);
            const Type *formal_type = formal != NULL
                && formal->type != NULL
                ? semantic_type_resolution_lookup_resolved_type(
                    ctx, formal->type) : NULL;
            if (formal != NULL
                && ast_func_param_stable_id(formal) == receiver_id
                && (formal->mode == PARAM_MODE_DEFAULT
                    || formal->mode == PARAM_MODE_OWN
                    || formal->mode == PARAM_MODE_MUT_REF)
                && type_is_constructed_named(formal_type, "Array")
                && type_equals(type_get_constructed_arg(formal_type, 0),
                    TYPE_STRING)) {
                parameter_receiver = true;
                break;
            }
        }
        /* Only an exact empty local has the vacuous uniform-ownership
         * premise needed to combine value copying with the owned store in
         * one replay. A parameter carrier also selects the typed operation,
         * but replay still has to produce the caller-wide element-ownership
         * requirement before admission. A populated or otherwise unproved
         * local keeps the ordinary store and lands a value copy instead.
         * Later typed selectors may still refine that exact VALUE_COPY plan
         * when their receiver-lifecycle owner proves it. */
        if (parameter_receiver
            || semantic_collection_owned_string_empty_local_origin_for_routine(
                receiver, routine, ctx))
            return PGY_STRING_STORE_LANDING_OWNED_PUSH;
    }
    return PGY_STRING_STORE_LANDING_VALUE_COPY;
}

const ASTNode *
store_landing_unassigned_definition_birth(SemanticContext *ctx,
    const ASTNode *value)
{
    if (ctx == NULL || value == NULL || value->type != AST_IDENTIFIER)
        return NULL;
    uint32_t binding = semantic_param_publication_binding(ctx, value);
    if (binding == 0 && value->type == AST_IDENTIFIER)
        binding = ast_identifier_binding_syntax_id(value);
    PublishedNode *binding_row = binding == 0 ? NULL
        : publication_node_by_id(ctx->function_param_publications, binding);
    const ASTNode *declaration = binding_row != NULL
        ? binding_row->node : NULL;
    const ASTNode *initializer = declaration != NULL
        && declaration->type == AST_LET_DECL
        ? ast_let_initializer(declaration) : NULL;
    const IndexedStringDefinitionRecipe *recipe = binding_row != NULL
        ? binding_row->indexed_string_definition : NULL;
    if (binding == 0 || declaration == NULL
        || ast_node_stable_id(declaration) != binding
        || initializer == NULL || ast_node_stable_id(initializer) == 0)
        return NULL;
    /* An immutable non-alias local cannot acquire a later definition. Its
     * declaration already owns the exact birth even before the String
     * definition recipe is sealed at the end of the routine. */
    if (!ast_let_is_alias(declaration)
        && !ast_let_is_mutable(declaration))
        return initializer;
    /* Array storage identity joins every descriptor replacement. An unchanged
     * birth can therefore be selected for copying even when `var` permits
     * element writes. This only chooses a copy site: owned-set replay still
     * requires the collection owner's current element-ownership proof. */
    PublishedNode *value_row = publication_node(
        ctx->function_param_publications, value, false);
    PublishedNode *birth_row = publication_node(
        ctx->function_param_publications, initializer, false);
    if (!ast_let_is_alias(declaration)
        && value_row != NULL && value_row->node == value
        && value_row->id == ast_node_stable_id(value)
        && value_row->value_present && !value_row->meta
        && value_row->value_shape == AST_IDENTIFIER
        && type_is_constructed_named(value_row->value_type, "Array")
        && value_row->binding_id == binding
        && birth_row != NULL && birth_row->node == initializer
        && birth_row->id == ast_node_stable_id(initializer)
        && birth_row->value_present && !birth_row->meta
        && value_row->caller != NULL
        && value_row->caller_id == ast_node_stable_id(value_row->caller)
        && value_row->caller == birth_row->caller
        && value_row->caller_id == birth_row->caller_id
        && value_row->indexed_array_source_present
        && value_row->indexed_array_source_id != 0
        && value_row->indexed_array_source_id != UINT32_MAX) {
        uint32_t birth_source = binding;
        if (initializer->type == AST_IDENTIFIER) {
            if (!birth_row->indexed_array_source_present)
                return NULL;
            birth_source = birth_row->indexed_array_source_id;
        }
        if (value_row->indexed_array_source_id == birth_source)
            return initializer;
        return NULL;
    }
    if (recipe == NULL || recipe->binding_id != binding
        || recipe->declaration != declaration
        || recipe->declaration_id != binding
        || recipe->birth.value != initializer
        || recipe->birth.value_id != ast_node_stable_id(initializer)
        || recipe->assignment_count != 0
        || recipe->sealed_assignments != 0)
        return NULL;
    return initializer;
}

bool
store_landing_definition_birth_independent(SemanticContext *ctx,
    const ASTNode *value)
{
    const ASTNode *initializer =
        store_landing_unassigned_definition_birth(ctx, value);
    const ASTNode *callee = initializer != NULL
        ? ast_call_callee(initializer) : NULL;
    bool landed_clone = initializer != NULL
        && initializer->type == AST_CALL
        && ast_call_compiler_builtin(initializer)
        && ast_call_arg_count(initializer) == 1
        && callee != NULL && callee->type == AST_IDENTIFIER
        && ast_identifier_name(callee) != NULL
        && strcmp(ast_identifier_name(callee), "Clone") == 0;
    return landed_clone
        || (initializer != NULL
            && semantic_loan_copy_landing_satisfied(ctx, initializer));
}

bool semantic_formal_string_store_landing_owned_push(ASTNode *call, SemanticContext *ctx)
{
    return call != NULL && ctx != NULL && ast_call_arg_count(call) == 2 &&
        store_landing_planned_kind(call, ctx,
            PGY_STRING_STORE_LANDING_OWNED_PUSH) &&
        (store_landing_value_landable(ast_call_argument(call, 1), ctx) ||
         type_equals(store_landing_receiver_element(ast_call_argument(call, 0), ctx), TYPE_STRING));
}

bool semantic_formal_string_store_landing_selected_owned_push(
    const SemanticContext *ctx, const ASTNode *call)
{
    return store_landing_selected_kind(ctx, call,
        PGY_STRING_STORE_LANDING_OWNED_PUSH);
}

bool semantic_formal_string_store_landing_value_copy(const ASTNode *call,
    SemanticContext *ctx)
{
    return call != NULL && ctx != NULL && ast_call_arg_count(call) == 2
        && (store_landing_planned_kind(call, ctx,
                PGY_STRING_STORE_LANDING_VALUE_COPY)
            || store_landing_planned_kind(call, ctx,
                PGY_STRING_STORE_LANDING_MEMBER_VALUE_COPY));
}

bool semantic_formal_string_store_landing_owned_array_plan_current(
    SemanticContext *ctx, const ASTNode *call)
{
    return store_landing_owned_array_plan_current(ctx, call);
}

bool semantic_formal_string_store_landing_owned_set(ASTNode *call,
    SemanticContext *ctx)
{
    if (call == NULL || ctx == NULL || ast_call_arg_count(call) != 3
        || !store_landing_planned_kind(call, ctx,
            PGY_STRING_STORE_LANDING_OWNED_SET)
        || !type_equals(store_landing_receiver_element(
            ast_call_argument(call, 0), ctx), TYPE_STRING))
        return false;
    ASTNode *receiver = ast_call_argument(call, 0);
    if (semantic_collection_owned_string_set_required(receiver, ctx))
        return true;
    /* The owned-set plan may have been issued while a provisional Clone made
     * a local field projection independent. If the outer fixed point later
     * retires that Clone, reselect only the exact definition birth on which
     * this store depends. Keeping every earlier carrier copy would preserve
     * safety but deep-copy long functional-update chains. */
    const ASTNode *birth = store_landing_unassigned_definition_birth(
        ctx, receiver);
    const Type *receiver_type = store_landing_path_type(receiver, ctx);
    if (birth != NULL && receiver_type != NULL)
        (void)semantic_loan_copy_landing_select_typed_carrier(
            ctx, birth, receiver_type);
    return false;
}

static bool
store_landing_inout_receiver_formal(const ASTNode *receiver,
    ASTNode *routine, size_t *formal_index_out)
{
    uint32_t binding_id = receiver != NULL
        && receiver->type == AST_IDENTIFIER
        ? ast_identifier_binding_syntax_id(receiver) : 0;
    if (routine == NULL || routine->type != AST_FUNC_DECL
        || binding_id == 0 || formal_index_out == NULL)
        return false;
    for (size_t i = 0; i < ast_func_param_count(routine); i++) {
        FuncParam *formal = ast_func_param(routine, i);
        if (formal != NULL && formal->mode == PARAM_MODE_MUT_REF
            && ast_func_param_stable_id(formal) == binding_id) {
            *formal_index_out = i;
            return true;
        }
    }
    return false;
}

bool
semantic_formal_string_store_landing_inout_set_receiver_current(
    const ASTNode *call, SemanticContext *ctx)
{
    const ASTNode *receiver = call != NULL && ast_call_arg_count(call) == 3
        ? ast_call_argument(call, 0) : NULL;
    size_t formal_index = 0;
    return ctx != NULL
        && store_landing_inout_receiver_formal(receiver,
            ctx->current_function_decl, &formal_index);
}

bool
semantic_formal_string_store_landing_inout_owned_set_for_formal(
    ASTNode *call, SemanticContext *ctx, ASTNode *routine,
    size_t formal_index)
{
    ASTNode *receiver = call != NULL && ast_call_arg_count(call) == 3
        ? ast_call_argument(call, 0) : NULL;
    bool source_set = collection_call_is_unshadowed_builtin(call, "ArraySet");
    bool lowered_set = call != NULL && ast_call_compiler_builtin(call)
        && collection_call_is_unshadowed_builtin(call, "ArraySetOwnedString");
    FuncParam *formal = routine != NULL && routine->type == AST_FUNC_DECL
        && formal_index < ast_func_param_count(routine)
        ? ast_func_param(routine, formal_index) : NULL;
    uint32_t receiver_id = receiver != NULL
        && receiver->type == AST_IDENTIFIER
        ? ast_identifier_binding_syntax_id(receiver) : 0;
    uint32_t formal_id = formal != NULL
        ? ast_func_param_stable_id(formal) : 0;
    uint32_t effect_kind = 0, effect_receiver = 0, effect_source = 0;
    bool planned = call != NULL && ctx != NULL
        && store_landing_planned_kind(call, ctx,
            PGY_STRING_STORE_LANDING_OWNED_SET);
    SemanticPublishedValue published_receiver =
        semantic_param_publication_value(ctx, receiver);
    const Type *formal_type = formal != NULL && formal->type != NULL
        ? semantic_type_resolution_lookup_resolved_type(ctx, formal->type)
        : NULL;
    bool formal_string_array = type_is_constructed_named(formal_type,
            "Array")
        && type_equals(type_get_constructed_arg(formal_type, 0),
            TYPE_STRING);
    bool element_string = (published_receiver.ok && !published_receiver.meta
            && type_is_constructed_named(published_receiver.type, "Array")
            && type_equals(type_get_constructed_arg(
                published_receiver.type, 0), TYPE_STRING))
        || (planned && formal_string_array);
    bool effect_ok = call != NULL && ctx != NULL
        && ast_call_semantic_collection_effect(call, &effect_kind,
            &effect_receiver, &effect_source);
    if (call == NULL || ctx == NULL || !planned
        || (!source_set && !lowered_set)
        || !element_string
        || formal == NULL || formal->mode != PARAM_MODE_MUT_REF
        || formal_id == 0 || receiver_id != formal_id)
        return false;
    /* On reload the typed landing plan is available before this call's
     * collection effect is republished. The previous sealed generation
     * issued OWNED_SET only from the exact shallow effect below; replay may
     * therefore validate the source identity first and publish the owned
     * effect later in the same type-check. Every non-replay visit still
     * requires the current effect. */
    if (effect_ok) {
        if (effect_receiver != formal_id || effect_source != 0
            || (source_set
                && effect_kind != PGY_COLLECTION_EFFECT_SHALLOW_MUTATION)
            || (lowered_set
                && effect_kind != PGY_COLLECTION_EFFECT_OWNED_STRING_SET))
            return false;
    } else if (!source_set || !planned) {
        return false;
    }
    return semantic_collection_owned_element_requirement_record_parameter_mutation(
        call, receiver, routine, formal_index, ctx);
}

bool
semantic_formal_string_store_landing_inout_owned_set_current(
    ASTNode *call, SemanticContext *ctx)
{
    ASTNode *receiver = call != NULL && ast_call_arg_count(call) == 3
        ? ast_call_argument(call, 0) : NULL;
    ASTNode *routine = ctx != NULL ? ctx->current_function_decl : NULL;
    size_t formal_index = 0;
    return store_landing_inout_receiver_formal(
            receiver, routine, &formal_index)
        && semantic_formal_string_store_landing_inout_owned_set_for_formal(
            call, ctx, routine, formal_index);
}

bool
semantic_formal_string_store_landing_select_inout_owned_set(
    SemanticContext *ctx, const ASTNode *call, ASTNode *routine,
    size_t formal_index)
{
    const ASTNode *receiver = call != NULL && ast_call_arg_count(call) == 3
        ? ast_call_argument(call, 0) : NULL;
    const ASTNode *value = call != NULL && ast_call_arg_count(call) == 3
        ? ast_call_argument(call, 2) : NULL;
    FuncParam *formal = routine != NULL && routine->type == AST_FUNC_DECL
        && formal_index < ast_func_param_count(routine)
        ? ast_func_param(routine, formal_index) : NULL;
    SemanticPublishedValue receiver_value =
        semantic_param_publication_value(ctx, receiver);
    SemanticPublishedValue stored_value =
        semantic_param_publication_value(ctx, value);
    uint32_t effect_kind = 0, effect_receiver = 0, effect_source = 0;
    size_t stored_ordinal = SIZE_MAX;
    uint32_t formal_id = formal != NULL
        ? ast_func_param_stable_id(formal) : 0;

    if (ctx == NULL || call == NULL || call->type != AST_CALL
        || ast_node_stable_id(call) == 0 || receiver == NULL
        || formal == NULL || formal->mode != PARAM_MODE_MUT_REF
        || formal_id == 0 || receiver->type != AST_IDENTIFIER
        || ast_identifier_binding_syntax_id(receiver) != formal_id
        || !collection_call_is_unshadowed_builtin(call, "ArraySet")
        || !semantic_param_publication_checked_array_store(
            ctx, call, &stored_ordinal) || stored_ordinal != 2
        || !receiver_value.ok || receiver_value.meta
        || !type_is_constructed_named(receiver_value.type, "Array")
        || !type_equals(type_get_constructed_arg(
            receiver_value.type, 0), TYPE_STRING)
        || !stored_value.ok || stored_value.meta
        || !type_equals(stored_value.type, TYPE_STRING)
        || !ast_call_semantic_collection_effect(call, &effect_kind,
            &effect_receiver, &effect_source)
        || effect_kind != PGY_COLLECTION_EFFECT_SHALLOW_MUTATION
        || effect_receiver != formal_id || effect_source != 0)
        return false;
    if (!semantic_collection_owned_element_requirement_record_parameter_mutation(
            (ASTNode *)call, (ASTNode *)receiver, routine,
            formal_index, ctx))
        return false;
    /* This is an exact receiver-lifecycle rewrite, not a value-formal copy
     * batch.  Keep routine/formal expansion out of the generic String-store
     * batch and publish only this call identity for replay. */
    return store_landing_record_for_routine_kind(ctx, call, NULL, 0,
        PGY_STRING_STORE_LANDING_OWNED_SET);
}
