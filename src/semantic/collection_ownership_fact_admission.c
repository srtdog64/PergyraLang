#include "collection_ownership_fact_shared.h"

bool
semantic_collection_owned_member_constructor_source(
    const ASTNode *value,
    SemanticContext *ctx)
{
    if (value == NULL || value->type != AST_IDENTIFIER || ctx == NULL
        || ctx->current_function_decl == NULL)
        return true;
    Symbol *binding = scope_lookup(ctx->scope, ast_identifier_name(value));
    uint32_t binding_id = ast_identifier_binding_syntax_id(value);
    uint32_t function_id = ast_node_stable_id(ctx->current_function_decl);
    PgyCollectionOwnershipFact *fact = collection_ownership_fact_find_mutable(
        ctx, function_id, binding_id);
    if (fact == NULL || fact->origin != PGY_COLLECTION_ORIGIN_MEMBER_MOVE)
        return true;
    if (binding == NULL || binding_id == 0
        || binding->decl_syntax_id != binding_id
        || binding->is_parameter || binding->is_host_field
        || binding->is_consumed || !collection_array_string_type(binding->type)
        || fact->function_syntax_id != function_id
        || fact->binding_syntax_id != binding_id
        || fact->disposition != PGY_COLLECTION_DISPOSITION_LIVE
        || !fact->return_elements_owned
        || !collection_member_move_path_matches_fact(
            fact, fact->member_move_source, ctx, false))
        return false;
    return true;
}

static bool
reject_missing_collection_fact(ASTNode *receiver,
                               const Symbol *binding,
                               const char *operation,
                               SemanticContext *ctx)
{
    if (binding == NULL || !collection_array_string_type(binding->type))
        return false;
    /* Parameter provenance is owned by the separate interprocedural
     * carriage rung. Do not manufacture a local fact or fail an existing
     * inout mutation before that consumer is migrated. */
    if (binding->is_parameter)
        return false;
    semantic_error_with_hints(ctx,
        PGY_CODE_SEM_BORROW_ESCAPE,
        PGY_CAUSE_BORROW_ESCAPE,
        PGY_FIX_USE_MOVE_OR_RETAIN_BINDING,
        receiver,
        "%s cannot proceed without the stable collection ownership fact for '%s'",
        operation != NULL ? operation : "Collection operation",
        binding->name != NULL ? binding->name : "<array>");
    return true;
}

bool
semantic_collection_reject_unsafe_owned_string_mutation(
    ASTNode *receiver,
    const char *operation,
    SemanticContext *ctx)
{
    Symbol *binding = NULL;
    PgyCollectionOwnershipFact *fact =
        receiver_collection_fact(receiver, ctx, &binding);
    if (fact == NULL)
        return reject_missing_collection_fact(
            receiver, binding, operation, ctx);
    if (fact->element_ownership != PGY_STRING_ARRAY_MAP_KEYS_SNAPSHOT
        && fact->element_ownership != PGY_STRING_ARRAY_OWNED_ELEMENTS)
        return false;
    if (fact->rebound) {
        semantic_error_with_hints(ctx,
            PGY_CODE_SEM_BORROW_ESCAPE, PGY_CAUSE_BORROW_ESCAPE,
            PGY_FIX_USE_MOVE_OR_RETAIN_BINDING, receiver,
            "%s cannot mutate String elements of '%s' after a rebind.\n"
            "Reason:\n"
            "- its owned String-element premise describes the value of its birth\n"
            "- no fact describes the elements of the value assigned since\n"
            "Fix:\n"
            "- bind the new value to a new local",
            operation != NULL ? operation : "Array mutation",
            binding != NULL && binding->name != NULL
                ? binding->name : "<array>");
        return true;
    }
    semantic_error_with_hints(ctx,
        PGY_CODE_SEM_BORROW_ESCAPE,
        PGY_CAUSE_BORROW_ESCAPE,
        PGY_FIX_USE_MOVE_OR_RETAIN_BINDING,
        receiver,
        "%s cannot apply shallow String-element mutation to owned snapshot '%s'.\n"
        "Reason:\n"
        "- this Array<String> owns every stored string pointer\n"
        "- the ordinary mutation does not transfer or retire element ownership\n"
        "Fix:\n"
        "- use read-only operations such as ArraySort or ArrayReverse\n"
        "- or use an ownership-aware operation when one is available",
        operation != NULL ? operation : "Array mutation",
        binding != NULL && binding->name != NULL
            ? binding->name : "<array>");
    return true;
}

bool
semantic_collection_admit_owned_string_drop(
    ASTNode *receiver,
    SemanticContext *ctx)
{
    Symbol *binding = NULL;
    PgyCollectionOwnershipFact *fact =
        receiver_collection_fact(receiver, ctx, &binding);
    const char *name = binding != NULL && binding->name != NULL
        ? binding->name : "<array>";
    bool current_inout_member_move = fact != NULL
        && fact->disposition == PGY_COLLECTION_DISPOSITION_LIVE
        && binding != NULL && !binding->is_consumed
        && collection_member_move_from_current_inout_parameter(
            fact, binding, ctx)
        && collection_member_move_release_path_current(
            fact, binding, receiver, ctx);

    if (receiver == NULL)
        return false;
    if (!semantic_formal_release_record_drop(receiver, ctx))
        return false;
    if (receiver->type != AST_IDENTIFIER) {
        semantic_error_with_hints(ctx,
            PGY_CODE_SEM_BORROW_ESCAPE,
            PGY_CAUSE_BORROW_ESCAPE,
            PGY_FIX_USE_MOVE_OR_RETAIN_BINDING,
            receiver,
            "ArrayDropOwnedStrings requires a named Array<String> owner.\n"
            "Reason:\n"
            "- a field or temporary expression carries no stable element-lifetime fact\n"
            "Fix:\n"
            "- move the value into one named binding with proved provenance first");
        return false;
    }
    /* Element ownership alone cannot retire storage retained by a field or
     * container. Unknown storage production is a separate bootstrap boundary.
     * This storage refusal is checked before the rebind premise below: a
     * rebind to a stored field descriptor is first a release of storage the
     * record still holds, whatever its elements are. */
    if (binding != NULL && binding->has_escaped_array_storage
        && !current_inout_member_move) {
        semantic_error_with_hints(ctx, PGY_CODE_SEM_BORROW_ESCAPE,
            PGY_CAUSE_BORROW_ESCAPE, PGY_FIX_USE_MOVE_OR_RETAIN_BINDING,
            receiver, "ArrayDropOwnedStrings cannot release escaped array storage in '%s'",
            name);
        return false;
    }
    if (fact != NULL && fact->rebound) {
        semantic_error_with_hints(ctx,
            PGY_CODE_SEM_BORROW_ESCAPE, PGY_CAUSE_BORROW_ESCAPE,
            PGY_FIX_USE_MOVE_OR_RETAIN_BINDING, receiver,
            "ArrayDropOwnedStrings cannot release '%s': a rebind withdrew the owned String-element premise of its birth",
            name);
        return false;
    }
    if ((semantic_array_storage_has_pending(binding)
            || (fact != NULL && fact->return_elements_source != NULL)
            || (binding != NULL && semantic_array_storage_has_pending_elements(ctx,
                binding->decl_syntax_id))) &&
        (ast_identifier_binding_syntax_id(receiver) != binding->decl_syntax_id ||
         !semantic_array_storage_record_pending_drop(ctx, receiver, binding,
             ARRAY_STORAGE_RELEASE_DROP_OWNED_STRINGS))) {
        semantic_error_with_hints(ctx, PGY_CODE_SEM_BORROW_ESCAPE,
            PGY_CAUSE_BORROW_ESCAPE, PGY_FIX_USE_MOVE_OR_RETAIN_BINDING,
            receiver, "ArrayDropOwnedStrings requires current preserved array storage in '%s'",
            name);
        return false;
    }
    if (fact == NULL) {
        if (binding != NULL && binding->is_parameter
            && collection_array_string_type(binding->type)
            && binding->param_mode != PARAM_MODE_OWN) {
            semantic_error_with_hints(ctx,
                PGY_CODE_SEM_BORROW_ESCAPE,
                PGY_CAUSE_BORROW_ESCAPE,
                PGY_FIX_USE_MOVE_OR_RETAIN_BINDING,
                receiver,
                "ArrayDropOwnedStrings cannot release parameter '%s' without an own boundary.\n"
                "Reason:\n"
                "- default, ref, and inout parameters do not transfer string-element lifetime\n"
                "- a deep drop could free borrowed or caller-owned elements\n"
                "Fix:\n"
                "- spell the parameter as 'own %s: Array<String>' when the callee consumes it\n"
                "- or leave deep release with the caller's ownership fact",
                name, name);
            return false;
        }
        if (reject_missing_collection_fact(
                receiver, binding, "ArrayDropOwnedStrings", ctx))
            return false;
        return true;
    }
    if (fact->element_ownership ==
            PGY_STRING_ARRAY_BORROWED_ELEMENTS) {
        semantic_error_with_hints(ctx,
            PGY_CODE_SEM_BORROW_ESCAPE,
            PGY_CAUSE_BORROW_ESCAPE,
            PGY_FIX_USE_MOVE_OR_RETAIN_BINDING,
            receiver,
            "ArrayDropOwnedStrings cannot release borrowed string literals in '%s'.\n"
            "Reason:\n"
            "- the array descriptor owns only its backing storage\n"
            "- its string elements were not allocated for this binding\n"
            "Fix:\n"
            "- use an owned-string producer such as MapKeys<String>\n"
            "- or omit the deep drop for borrowed elements",
            name);
        return false;
    }
    if (fact->element_ownership == PGY_STRING_ARRAY_OWNERSHIP_UNKNOWN) {
        if (fact->origin == PGY_COLLECTION_ORIGIN_EMPTY_LITERAL
            && !fact->return_elements_owned) {
            if (binding != NULL
                && semantic_array_storage_has_pending_owned_string_result(
                    ctx, binding->decl_syntax_id))
                return true;
            if (!ctx->has_error)
                semantic_error_with_hints(ctx,
                    PGY_CODE_SEM_BORROW_ESCAPE, PGY_CAUSE_BORROW_ESCAPE,
                    PGY_FIX_USE_MOVE_OR_RETAIN_BINDING, receiver,
                    "ArrayDropOwnedStrings cannot release '%s': a shallow mutation or a rebind withdrew its owned String-element premise",
                    name);
            return false;
        }
        if (fact->origin == PGY_COLLECTION_ORIGIN_UNKNOWN
            && fact->return_elements_source != NULL
            && !fact->return_elements_owned) {
            semantic_error_with_hints(ctx,
                PGY_CODE_SEM_BORROW_ESCAPE,
                PGY_CAUSE_BORROW_ESCAPE,
                PGY_FIX_USE_MOVE_OR_RETAIN_BINDING,
                receiver,
                "ArrayDropOwnedStrings cannot release '%s': shallow mutation withdrew its owned String-element premise",
                name);
            return false;
        }
        if (fact->origin == PGY_COLLECTION_ORIGIN_MEMBER_MOVE) {
            /* UNKNOWN is not promoted to OWNED.  The native bootstrap may
             * execute only an exact current-inout member move whose direct
             * body path deep-drops the carrier and restores that same empty
             * descriptor.  The self-host aggregate analyzer still owns
             * element provenance and call-site admission. */
            if (current_inout_member_move) {
                fact->disposition =
                    PGY_COLLECTION_DISPOSITION_RELEASED_MEMBER_MOVE;
                return true;
            }
            semantic_error_with_hints(ctx,
                PGY_CODE_SEM_BORROW_ESCAPE,
                PGY_CAUSE_BORROW_ESCAPE,
                PGY_FIX_USE_MOVE_OR_RETAIN_BINDING,
                receiver,
                "ArrayDropOwnedStrings cannot deep-release moved aggregate field '%s' without element ownership proof.\n"
                "Reason:\n"
                "- field extraction transfers descriptor/storage ownership only\n"
                "- its String elements may still be borrowed\n"
                "Fix:\n"
                "- let ordinary storage cleanup retire the moved local\n"
                "- or Clone the field into an owned snapshot before deep release",
                name);
            return false;
        }
        if (fact->origin == PGY_COLLECTION_ORIGIN_BINDING) {
            if (fact->return_elements_owned && fact->return_elements_source != NULL
                && binding != NULL && fact->disposition == PGY_COLLECTION_DISPOSITION_LIVE)
                return true; /* The recorded deep-drop obligation checks the exact dependency. */
            semantic_error_with_hints(ctx,
                PGY_CODE_SEM_BORROW_ESCAPE,
                PGY_CAUSE_BORROW_ESCAPE,
                PGY_FIX_USE_MOVE_OR_RETAIN_BINDING,
                receiver,
                "ArrayDropOwnedStrings cannot deep-release shallow alias '%s' without element ownership proof.\n"
                "Reason:\n"
                "- the alias carries descriptor identity but no independent String-element lifetime\n"
                "- releasing through it could double-free or invalidate the source binding\n"
                "Fix:\n"
                "- keep deep release with the proved source owner\n"
                "- or Clone into an independent owned snapshot before release",
                name);
            return false;
        }
        /* This native bootstrap-oracle boundary still admits general UNKNOWN
         * provenance. Admission here is not owned-element proof and must not
         * be projected as an OWNED carrier row from type or spelling. An
         * Array<String> literal's elements are handed to the drop: each one
         * must be an owned allocation, and its storage is released. */
        return semantic_owned_string_drop_literal_elements(receiver, ctx);
    }
    if (fact->disposition == PGY_COLLECTION_DISPOSITION_RETIRED) {
        semantic_error_with_hints(ctx,
            PGY_CODE_SEM_BORROW_ESCAPE,
            PGY_CAUSE_BORROW_ESCAPE,
            PGY_FIX_USE_MOVE_OR_RETAIN_BINDING,
            receiver,
            "ArrayDropOwnedStrings cannot release retired binding '%s' twice",
            name);
        return false;
    }
    if (fact->element_ownership != PGY_STRING_ARRAY_MAP_KEYS_SNAPSHOT
        && fact->element_ownership != PGY_STRING_ARRAY_OWNED_ELEMENTS)
        return false;
    if (current_inout_member_move) {
        fact->disposition =
            PGY_COLLECTION_DISPOSITION_RELEASED_MEMBER_MOVE;
        return true;
    }
    fact->disposition = PGY_COLLECTION_DISPOSITION_RETIRED;
    return true;
}

bool
semantic_collection_reject_unsafe_string_array_assignment(
    ASTNode *target,
    ASTNode *value,
    const Type *target_type,
    const Type *value_type,
    SemanticContext *ctx)
{
    Symbol *target_binding;
    Symbol *source_binding;
    const PgyCollectionOwnershipFact *source_fact;
    uint32_t target_id;
    uint32_t source_id;

    if (target == NULL || value == NULL || ctx == NULL
        || target->type != AST_IDENTIFIER || value->type != AST_IDENTIFIER
        || !collection_array_string_type(target_type) || !collection_array_string_type(value_type)) {
        return false;
    }
    target_binding = scope_lookup(ctx->scope, ast_identifier_name(target));
    source_binding = scope_lookup(ctx->scope, ast_identifier_name(value));
    target_id = receiver_binding_syntax_id(target, target_binding);
    source_id = receiver_binding_syntax_id(value, source_binding);
    if (target_id == 0 || source_id == 0 || target_id == source_id)
        return false;
    source_fact = semantic_collection_ownership_fact_find(
        ctx, current_function_syntax_id(ctx), source_id);
    if (source_fact == NULL) {
        return false;
    }
    semantic_error_with_hints(ctx,
        PGY_CODE_SEM_BORROW_ESCAPE,
        PGY_CAUSE_BORROW_ESCAPE,
        PGY_FIX_USE_MOVE_OR_RETAIN_BINDING,
        value,
        "Tracked Array<String> binding '%s' cannot be shallow-assigned into '%s'.\n"
        "Reason:\n"
        "- both descriptors would share one element-storage lifetime\n"
        "- a later ownership-producing mutation or release could leave an alias dangling\n"
        "Fix:\n"
        "- keep one binding as the owner\n"
        "- or materialize a separately owned snapshot",
        source_binding != NULL && source_binding->name != NULL
            ? source_binding->name : "<source>",
        target_binding != NULL && target_binding->name != NULL
            ? target_binding->name : "<target>");
    return true;
}

void
pgy_collection_ownership_facts_destroy(PgyCollectionOwnershipFact *facts,
                                       size_t count)
{
    (void)count;
    free(facts);
}
