#include "collection_ownership_fact_result_shared.h"
#include <stdio.h>

/* An owned String among borrowed elements, or among elements of unknown
 * ownership moved out of a member, leaves no whole-array cleanup policy. */
static bool
owned_string_push_mixes(const PgyCollectionOwnershipFact *fact)
{
    return fact != NULL && (fact->element_ownership == PGY_STRING_ARRAY_BORROWED_ELEMENTS
        || (fact->element_ownership == PGY_STRING_ARRAY_OWNERSHIP_UNKNOWN
            && fact->origin == PGY_COLLECTION_ORIGIN_MEMBER_MOVE));
}

bool
semantic_collection_owned_string_push_admissible(ASTNode *receiver,
                                                 SemanticContext *ctx)
{
    Symbol *binding = NULL;
    PgyCollectionOwnershipFact *fact =
        receiver_collection_fact(receiver, ctx, &binding);
    bool provisional =
        semantic_collection_owned_element_member_push_provisional(
            receiver, ctx);
    return !(binding != NULL && binding->has_escaped_array_storage
            && !provisional)
        && (!owned_string_push_mixes(fact) || provisional);
}

static bool
owned_string_parameter_mutation_admit(
    ASTNode *call, ASTNode *receiver, SemanticContext *ctx,
    bool *parameter_receiver_out, OwnedStringParameterMutation mutation)
{
    ASTNode *routine = ctx != NULL ? ctx->current_function_decl : NULL;
    size_t formal_index = SIZE_MAX;
    ParamMode formal_mode = PARAM_MODE_DEFAULT;
    bool parameter_carrier = false;

    if (parameter_receiver_out != NULL)
        *parameter_receiver_out = false;
    if (receiver == NULL || receiver->type != AST_IDENTIFIER
        || routine == NULL || routine->type != AST_FUNC_DECL)
        return false;
    bool carrier_current =
        semantic_collection_owned_element_parameter_carrier_current(
            receiver, routine, ctx, &formal_index, &formal_mode,
            &parameter_carrier);
    if (parameter_receiver_out != NULL)
        *parameter_receiver_out = parameter_carrier;

    size_t expected_arity = mutation == OWNED_STRING_PARAMETER_POP ? 1u : 2u;
    bool expected_call = mutation == OWNED_STRING_PARAMETER_POP
        ? collection_call_is_unshadowed_builtin(call, "ArrayPop")
        : (collection_call_is_unshadowed_builtin(call, "ArrayPush")
            || collection_call_is_unshadowed_builtin(
                call, "ArrayPushOwnedString"));
    if (call == NULL || call->type != AST_CALL
        || ast_call_arg_count(call) != expected_arity
        || ast_call_argument(call, 0) != receiver
        || !expected_call
        || !carrier_current
        || (formal_mode != PARAM_MODE_OWN
            && formal_mode != PARAM_MODE_MUT_REF
            && formal_mode != PARAM_MODE_DEFAULT))
        return false;
    return formal_index != SIZE_MAX
        && semantic_collection_owned_element_requirement_record_parameter_mutation(
            call, receiver, routine, formal_index, ctx);
}

bool
semantic_collection_owned_string_parameter_push_admit(
    ASTNode *call, ASTNode *receiver, SemanticContext *ctx,
    bool *parameter_receiver_out)
{
    return owned_string_parameter_mutation_admit(call, receiver, ctx,
        parameter_receiver_out, OWNED_STRING_PARAMETER_PUSH);
}

bool
semantic_collection_owned_string_parameter_pop_admit(
    ASTNode *call, ASTNode *receiver, SemanticContext *ctx,
    bool *parameter_receiver_out)
{
    return owned_string_parameter_mutation_admit(call, receiver, ctx,
        parameter_receiver_out, OWNED_STRING_PARAMETER_POP);
}

/* Uniformity is the same rule for explicit owned pushes and ordinary
 * pushes of an exact fresh owned String result. */
static bool
owned_string_push_uniform(ASTNode *receiver,
                          const PgyCollectionOwnershipFact *fact,
                          const char *name, bool provisional,
                          SemanticContext *ctx)
{
    if (semantic_collection_uniformity_debug_enabled())
        fprintf(stderr, "[collection uniformity] rule routine=%u receiver=%u binding=%u fact=%d origin=%d elements=%d disposition=%d provisional=%d\n",
            (unsigned)current_function_syntax_id(ctx),
            (unsigned)ast_node_stable_id(receiver),
            (unsigned)ast_identifier_binding_syntax_id(receiver),
            fact != NULL, fact != NULL ? (int)fact->origin : -1,
            fact != NULL ? (int)fact->element_ownership : -1,
            fact != NULL ? (int)fact->disposition : -1, (int)provisional);
    if (owned_string_push_mixes(fact) && !provisional) {
        semantic_error_with_hints(ctx,
            PGY_CODE_SEM_BORROW_ESCAPE,
            PGY_CAUSE_BORROW_ESCAPE,
            PGY_FIX_USE_MOVE_OR_RETAIN_BINDING,
            receiver,
            "ArrayPushOwnedString cannot mix an owned String into '%s' without uniform element ownership.\n"
            "Reason:\n"
            "- the existing elements are borrowed or have no deep-release proof\n"
            "- the resulting array would have no sound whole-array cleanup policy\n"
            "Fix:\n"
            "- Clone the collection into an owned snapshot before the owned push\n"
            "- or use ArrayPush for a borrowed String element",
            name);
        return false;
    }
    return true;
}

bool
semantic_collection_admit_owned_string_push(ASTNode *receiver,
                                             bool prior_exclusive_receipt,
                                             SemanticContext *ctx)
{
    Symbol *binding = NULL;
    PgyCollectionOwnershipFact *fact =
        receiver_collection_fact(receiver, ctx, &binding);
    const char *name = binding != NULL && binding->name != NULL
        ? binding->name : "<array>";
    bool provisional =
        semantic_collection_owned_element_member_push_provisional(
            receiver, ctx);

    if (binding != NULL && binding->has_escaped_array_storage
        && !provisional && !prior_exclusive_receipt) {
        if (getenv("PGY_DEBUG_FUNCTION_PARAM_FLOW") != NULL) {
            const char *routine = ctx->current_function_decl == NULL ? NULL
                : ast_declaration_name(ctx->current_function_decl);
            fprintf(stderr,
                "pgy: owned-string-push-storage-escaped routine=%s receiver=%s"
                " line=%u column=%u\n",
                routine != NULL ? routine : "<unknown>", name,
                receiver != NULL ? receiver->line : 0,
                receiver != NULL ? receiver->column : 0);
        }
        semantic_error_with_hints(ctx, PGY_CODE_SEM_BORROW_ESCAPE,
            PGY_CAUSE_BORROW_ESCAPE, PGY_FIX_USE_MOVE_OR_RETAIN_BINDING,
            receiver, "ArrayPushOwnedString cannot mutate escaped array storage in '%s'",
            name);
        return false;
    }
    if (!owned_string_push_uniform(receiver, fact, name, provisional, ctx))
        return false;
    if (semantic_array_storage_has_pending(binding)
        && !semantic_array_storage_record_pending_drop(ctx, receiver, binding,
            ARRAY_STORAGE_MUTATE_OWNED_STRINGS)) {
        semantic_error_with_hints(ctx, PGY_CODE_SEM_BORROW_ESCAPE,
            PGY_CAUSE_BORROW_ESCAPE, PGY_FIX_USE_MOVE_OR_RETAIN_BINDING,
            receiver, "ArrayPushOwnedString requires current preserved array storage in '%s'",
            name);
        return false;
    }
    return true;
}

static bool
owned_string_local_binding_current(const PgyCollectionOwnershipFact *fact,
                                   const Symbol *binding,
                                   const SemanticContext *ctx)
{
    if (fact == NULL || binding == NULL || ctx == NULL
        || fact->function_syntax_id != current_function_syntax_id(ctx))
        return false;
    return fact->binding_syntax_id != 0
        && fact->binding_syntax_id == binding->decl_syntax_id
        && fact->disposition == PGY_COLLECTION_DISPOSITION_LIVE
        && !binding->is_consumed
        && collection_array_string_type(binding->type);
}

bool
semantic_collection_admit_owned_string_push_uniform(ASTNode *receiver,
                                                     SemanticContext *ctx)
{
    if (receiver == NULL || receiver->type != AST_IDENTIFIER || ctx == NULL)
        return true;
    uint32_t binding_id = ast_identifier_binding_syntax_id(receiver);
    if (binding_id == 0)
        return true;
    Symbol *binding = NULL;
    PgyCollectionOwnershipFact *fact =
        receiver_collection_fact(receiver, ctx, &binding);
    /* Only the exact current checked local enters this shared rule.
     * Missing, stale and nonlocal ownership stay with existing admission. */
    if (!owned_string_local_binding_current(fact, binding, ctx)
        || binding->decl_syntax_id != binding_id
        || binding->is_parameter || binding->is_host_field)
        return true;
    const char *name = binding->name != NULL ? binding->name : "<array>";
    return owned_string_push_uniform(receiver, fact, name,
        semantic_collection_owned_element_member_push_provisional(receiver, ctx),
        ctx);
}

static bool
owned_string_empty_local_origin_current(const PgyCollectionOwnershipFact *fact,
                                        const Symbol *binding,
                                        const SemanticContext *ctx)
{
    return owned_string_local_binding_current(fact, binding, ctx)
        && !binding->is_parameter && !binding->is_host_field
        && fact->origin == PGY_COLLECTION_ORIGIN_EMPTY_LITERAL
        && fact->origin_syntax_id != 0
        && fact->source_binding_syntax_id == 0;
}

static bool
owned_string_local_lifecycle_current(const PgyCollectionOwnershipFact *fact,
                                     const Symbol *binding,
                                     const SemanticContext *ctx)
{
    /* A rebound value is not the birth value the classification describes. */
    if (!owned_string_local_binding_current(fact, binding, ctx)
        || fact->rebound)
        return false;
    if (fact->element_ownership == PGY_STRING_ARRAY_OWNED_ELEMENTS
        || fact->element_ownership == PGY_STRING_ARRAY_MAP_KEYS_SNAPSHOT)
        return true;

    /* An empty local starts with a vacuous all-elements-owned premise.  Each
     * shallow transition revokes that premise, while an exact owned push/set
     * receipt preserves it.  This is the dynamic transition proof for a
     * locally grown Array<String>; it is deliberately narrower than treating
     * a general return-elements receipt as element-ownership permission. */
    return owned_string_empty_local_origin_current(fact, binding, ctx)
        && fact->element_ownership == PGY_STRING_ARRAY_OWNERSHIP_UNKNOWN
        && fact->return_elements_owned
        && fact->return_elements_source == NULL
        && fact->return_elements_source_id == 0;
}

static const ASTNode *
owned_string_empty_local_initializer_for_identity(const ASTNode *receiver,
    const ASTNode *routine, uint32_t binding_id, SemanticContext *ctx)
{
    uint32_t routine_id = routine != NULL && routine->type == AST_FUNC_DECL
        ? ast_node_stable_id(routine) : 0;
    PublishedNode *binding_row = ctx != NULL && binding_id != 0
        ? publication_node_by_id(ctx->function_param_publications, binding_id)
        : NULL;
    const ASTNode *declaration = binding_row != NULL
        ? binding_row->node : NULL;
    const ASTNode *initializer = declaration != NULL
        && declaration->type == AST_LET_DECL
        ? ast_let_initializer(declaration) : NULL;
    const PgyCollectionOwnershipFact *fact = ctx != NULL
        ? semantic_collection_ownership_fact_find(ctx, routine_id, binding_id)
        : NULL;

    /* Declaration rows own stable syntax and type identity, but do not carry a
     * caller.  The collection fact owns the binding-to-routine relation. */
    if (ctx == NULL || routine_id == 0 || binding_id == 0
        || receiver == NULL || receiver->type != AST_IDENTIFIER
        || ast_identifier_binding_syntax_id(receiver) != binding_id
        || binding_row == NULL || binding_row->id != binding_id
        || declaration == NULL || declaration->type != AST_LET_DECL
        || ast_node_stable_id(declaration) != binding_id
        || ast_let_is_alias(declaration)
        || initializer == NULL || initializer->type != AST_ARRAY_LITERAL
        || ast_node_stable_id(initializer) == 0
        || ast_array_literal_count(initializer) != 0
        || fact == NULL || fact->function_syntax_id != routine_id
        || fact->binding_syntax_id != binding_id
        || fact->disposition != PGY_COLLECTION_DISPOSITION_LIVE
        || fact->origin != PGY_COLLECTION_ORIGIN_EMPTY_LITERAL
        || fact->origin_syntax_id != ast_node_stable_id(initializer)
        || fact->source_binding_syntax_id != 0)
        return NULL;
    return initializer;
}

const ASTNode *
semantic_collection_owned_string_empty_local_initializer_at_call_entry(
    const ASTNode *receiver, const Symbol *binding, const ASTNode *routine,
    SemanticContext *ctx)
{
    if (binding == NULL || binding->decl_syntax_id == 0
        || binding->is_parameter || binding->is_host_field
        || binding->is_consumed || !collection_array_string_type(binding->type))
        return NULL;
    return owned_string_empty_local_initializer_for_identity(receiver, routine,
        binding->decl_syntax_id, ctx);
}

bool
semantic_collection_owned_string_empty_local_origin_for_routine(
    const ASTNode *receiver, const ASTNode *routine, SemanticContext *ctx)
{
    uint32_t binding_id = receiver != NULL
        && receiver->type == AST_IDENTIFIER
        ? semantic_param_publication_binding(ctx, receiver) : 0;
    const ASTNode *initializer =
        owned_string_empty_local_initializer_for_identity(
            receiver, routine, binding_id, ctx);
    SemanticPublishedValue value = ctx != NULL && receiver != NULL
        ? semantic_param_publication_value(ctx, receiver)
        : (SemanticPublishedValue){0};
    return initializer != NULL
        && semantic_param_publication_inputs_ready(ctx)
        && value.ok && !value.meta
        && type_is_constructed_named(value.type, "Array")
        && type_equals(type_get_constructed_arg(value.type, 0), TYPE_STRING);
}

bool
semantic_collection_owned_string_set_required(ASTNode *receiver,
                                               SemanticContext *ctx)
{
    Symbol *binding = NULL;
    PgyCollectionOwnershipFact *fact =
        receiver_collection_fact(receiver, ctx, &binding);
    return owned_string_local_lifecycle_current(fact, binding, ctx);
}

bool
semantic_collection_admit_owned_string_set(ASTNode *receiver,
                                            SemanticContext *ctx)
{
    Symbol *binding = NULL;
    PgyCollectionOwnershipFact *fact =
        receiver_collection_fact(receiver, ctx, &binding);
    const char *name = binding != NULL && binding->name != NULL
        ? binding->name : "<array>";

    if (!owned_string_local_lifecycle_current(fact, binding, ctx)) {
        semantic_error_with_hints(ctx,
            PGY_CODE_SEM_BORROW_ESCAPE,
            PGY_CAUSE_BORROW_ESCAPE,
            PGY_FIX_USE_MOVE_OR_RETAIN_BINDING,
            receiver,
            fact != NULL && fact->rebound
                ? "Owned String replacement cannot free an element of '%s': a rebind withdrew the owned String-element premise of its birth"
                : "Owned String replacement requires one live Array<String> owner for '%s'",
            name);
        return false;
    }
    /* An escaped descriptor can have String element loans outside this
     * function. Those aliases cannot be invalidated when the old element is
     * retired, so replacement fails closed. */
    if (binding->has_escaped_array_storage) {
        semantic_error_with_hints(ctx,
            PGY_CODE_SEM_BORROW_ESCAPE,
            PGY_CAUSE_BORROW_ESCAPE,
            PGY_FIX_USE_MOVE_OR_RETAIN_BINDING,
            receiver,
            "Owned String replacement cannot retire an element of escaped array storage in '%s'",
            name);
        return false;
    }
    if (semantic_array_storage_has_pending(binding)
        && !semantic_array_storage_record_pending_drop(ctx, receiver, binding,
            ARRAY_STORAGE_MUTATE_OWNED_STRINGS)) {
        semantic_error_with_hints(ctx,
            PGY_CODE_SEM_BORROW_ESCAPE,
            PGY_CAUSE_BORROW_ESCAPE,
            PGY_FIX_USE_MOVE_OR_RETAIN_BINDING,
            receiver,
            "Owned String replacement requires current preserved array storage in '%s'",
            name);
        return false;
    }
    return true;
}

bool
semantic_collection_owned_string_pop_required(ASTNode *receiver,
                                               SemanticContext *ctx)
{
    Symbol *binding = NULL;
    PgyCollectionOwnershipFact *fact =
        receiver_collection_fact(receiver, ctx, &binding);
    return owned_string_local_lifecycle_current(fact, binding, ctx);
}

bool
semantic_collection_admit_owned_string_pop(ASTNode *receiver,
                                            SemanticContext *ctx)
{
    Symbol *binding = NULL;
    PgyCollectionOwnershipFact *fact =
        receiver_collection_fact(receiver, ctx, &binding);
    const char *name = binding != NULL && binding->name != NULL
        ? binding->name : "<array>";

    if (!owned_string_local_lifecycle_current(fact, binding, ctx)) {
        semantic_error_with_hints(ctx,
            PGY_CODE_SEM_BORROW_ESCAPE,
            PGY_CAUSE_BORROW_ESCAPE,
            PGY_FIX_USE_MOVE_OR_RETAIN_BINDING,
            receiver,
            fact != NULL && fact->rebound
                ? "Owned String pop cannot free an element of '%s': a rebind withdrew the owned String-element premise of its birth"
                : "Owned String pop requires one live Array<String> owner for '%s'",
            name);
        return false;
    }
    if (binding->has_escaped_array_storage) {
        semantic_error_with_hints(ctx,
            PGY_CODE_SEM_BORROW_ESCAPE,
            PGY_CAUSE_BORROW_ESCAPE,
            PGY_FIX_USE_MOVE_OR_RETAIN_BINDING,
            receiver,
            "Owned String pop cannot retire an element of escaped array storage in '%s'",
            name);
        return false;
    }
    if (semantic_array_storage_has_pending(binding)
        && !semantic_array_storage_record_pending_drop(ctx, receiver, binding,
            ARRAY_STORAGE_MUTATE_OWNED_STRINGS)) {
        semantic_error_with_hints(ctx,
            PGY_CODE_SEM_BORROW_ESCAPE,
            PGY_CAUSE_BORROW_ESCAPE,
            PGY_FIX_USE_MOVE_OR_RETAIN_BINDING,
            receiver,
            "Owned String pop requires current preserved array storage in '%s'",
            name);
        return false;
    }
    return true;
}

bool
collection_call_is_unshadowed_builtin(const ASTNode *expr,
                                      const char *expected_name)
{
    ASTNode *callee;
    const char *name;

    if (expr == NULL || expr->type != AST_CALL || expected_name == NULL)
        return false;
    callee = ast_call_callee(expr);
    if (callee == NULL || callee->type != AST_IDENTIFIER)
        return false;
    name = ast_identifier_name(callee);
    return name != NULL && strcmp(name, expected_name) == 0
        && ast_identifier_binding_syntax_id(callee) == 0;
}

bool
semantic_collection_record_call_effect(ASTNode *call, ASTNode *receiver,
    PgyCollectionOwnershipEffectKind kind, SemanticContext *ctx)
{
    return semantic_collection_record_call_effect_from(call, receiver, kind, 0, ctx);
}

bool
collection_effect_publish(ASTNode *call,
    PgyCollectionOwnershipEffectKind kind, uint32_t receiver_binding_id,
    uint32_t source_binding_id, SemanticContext *ctx)
{
    uint32_t issued_kind = 0, issued_receiver = 0, issued_source = 0;
    bool current = ast_call_set_semantic_collection_effect(call,
            (uint32_t)kind, receiver_binding_id, source_binding_id)
        || (ast_call_semantic_collection_effect(call, &issued_kind,
                &issued_receiver, &issued_source)
            && issued_kind == (uint32_t)kind
            && issued_receiver == receiver_binding_id
            && issued_source == source_binding_id);
    return current && function_param_flow_collection_effect_projection_publish(
        ctx, call, (uint32_t)kind, receiver_binding_id, source_binding_id);
}
