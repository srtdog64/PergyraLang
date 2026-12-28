#include "collection_ownership_fact_shared.h"
#include <stdio.h>

bool
semantic_collection_uniformity_debug_enabled(void)
{
    const char *value = getenv("PGY_DEBUG_COLLECTION_UNIFORMITY");
    return value != NULL && strcmp(value, "1") == 0;
}

bool
collection_array_string_type(const Type *type)
{
    Type *inner;
    if (!type_is_constructed_named(type, "Array"))
        return false;
    inner = type_get_constructed_arg(type, 0);
    return inner != NULL && type_equals(inner, TYPE_STRING);
}

uint32_t
current_function_syntax_id(const SemanticContext *ctx)
{
    return ctx != NULL && ctx->current_function_decl != NULL
        ? ast_node_stable_id(ctx->current_function_decl) : 0;
}

static bool
array_literal_is_empty(const ASTNode *expr)
{
    return expr != NULL && expr->type == AST_ARRAY_LITERAL
        && ast_array_literal_count(expr) == 0;
}

static bool
array_literal_is_entirely_borrowed_string_values(const ASTNode *expr)
{
    size_t count;
    if (expr == NULL || expr->type != AST_ARRAY_LITERAL)
        return false;
    count = ast_array_literal_count(expr);
    if (count == 0)
        return false;
    for (size_t i = 0; i < count; i++) {
        ASTNode *element = ast_array_literal_element(expr, i);
        /* String literals have permanent backing. An indexed String is a
         * shallow descriptor borrowed from its source Array. Neither gives
         * this new Array deep-release authority. Calls and identifiers remain
         * UNKNOWN because they may carry an owned result or mixed lineage. */
        if (element == NULL || (element->type != AST_STRING
                && element->type != AST_ARRAY_ACCESS))
            return false;
    }
    return true;
}

static bool
array_literal_is_entirely_owned_string_values(const ASTNode *expr,
                                               SemanticContext *ctx)
{
    size_t count;
    if (expr == NULL || expr->type != AST_ARRAY_LITERAL || ctx == NULL)
        return false;
    count = ast_array_literal_count(expr);
    if (count == 0)
        return false;
    for (size_t i = 0; i < count; i++) {
        ASTNode *element = ast_array_literal_element(expr, i);
        /* A literal String has permanent borrowed backing.  Only a typed
         * independently allocated String result can issue owned-literal
         * element authority for the whole Array. */
        if (element == NULL || element->type == AST_STRING
            || !semantic_indexed_string_independent_result(element, ctx))
            return false;
    }
    return true;
}

static bool
collection_ownership_fact_reserve(SemanticContext *ctx, size_t needed)
{
    size_t capacity;
    PgyCollectionOwnershipFact *grown;

    if (ctx == NULL)
        return false;
    if (needed <= ctx->collection_ownership_fact_capacity)
        return true;
    capacity = ctx->collection_ownership_fact_capacity == 0
        ? 8 : ctx->collection_ownership_fact_capacity;
    while (capacity < needed) {
        if (capacity > SIZE_MAX / 2)
            return false;
        capacity *= 2;
    }
    if (capacity > SIZE_MAX / sizeof(*grown))
        return false;
    grown = realloc(ctx->collection_ownership_facts,
                    capacity * sizeof(*grown));
    if (grown == NULL)
        return false;
    ctx->collection_ownership_facts = grown;
    ctx->collection_ownership_fact_capacity = capacity;
    return true;
}

const PgyCollectionOwnershipFact *
semantic_collection_ownership_fact_find(const SemanticContext *ctx,
                                        uint32_t function_syntax_id,
                                        uint32_t binding_syntax_id)
{
    if (ctx == NULL || function_syntax_id == 0 || binding_syntax_id == 0)
        return NULL;
    for (size_t i = 0; i < ctx->collection_ownership_fact_count; i++) {
        const PgyCollectionOwnershipFact *fact =
            &ctx->collection_ownership_facts[i];
        if (fact->function_syntax_id == function_syntax_id
            && fact->binding_syntax_id == binding_syntax_id)
            return fact;
    }
    return NULL;
}

PgyCollectionOwnershipFact *
collection_ownership_fact_find_mutable(SemanticContext *ctx,
                                       uint32_t function_syntax_id,
                                       uint32_t binding_syntax_id)
{
    return (PgyCollectionOwnershipFact *)
        semantic_collection_ownership_fact_find(
            ctx, function_syntax_id, binding_syntax_id);
}

static Symbol *
receiver_symbol(ASTNode *receiver, SemanticContext *ctx)
{
    if (receiver == NULL || ctx == NULL || receiver->type != AST_IDENTIFIER)
        return NULL;
    return scope_lookup(ctx->scope, ast_identifier_name(receiver));
}

uint32_t
receiver_binding_syntax_id(ASTNode *receiver, const Symbol *binding)
{
    uint32_t annotated_id = ast_identifier_binding_syntax_id(receiver);
    return annotated_id != 0 ? annotated_id
                             : (binding != NULL ? binding->decl_syntax_id : 0);
}

PgyCollectionOwnershipFact *
receiver_collection_fact(ASTNode *receiver, SemanticContext *ctx,
                         Symbol **binding_out)
{
    Symbol *binding = receiver_symbol(receiver, ctx);
    uint32_t binding_id = receiver_binding_syntax_id(receiver, binding);
    if (binding_out != NULL)
        *binding_out = binding;
    return collection_ownership_fact_find_mutable(
        ctx, current_function_syntax_id(ctx), binding_id);
}

bool
semantic_collection_ownership_initialize_binding(
    Symbol *binding,
    const ASTNode *initializer,
    const Type *binding_type,
    SemanticContext *ctx)
{
    PgyCollectionOwnershipFact fact;
    PgyCollectionOwnershipFact *source_fact = NULL;
    Symbol *source = NULL;
    bool move_source_binding = false;

    if (binding == NULL || !collection_array_string_type(binding_type))
        return true;
    memset(&fact, 0, sizeof(fact));
    fact.function_syntax_id = current_function_syntax_id(ctx);
    fact.binding_syntax_id = binding->decl_syntax_id;
    fact.origin_syntax_id = initializer != NULL
        ? ast_node_stable_id(initializer) : 0;
    fact.element_ownership = PGY_STRING_ARRAY_OWNERSHIP_UNKNOWN;
    fact.disposition = PGY_COLLECTION_DISPOSITION_LIVE;
    fact.origin = PGY_COLLECTION_ORIGIN_UNKNOWN;

    /* Standalone semantic probes have no routine carrier.  They must not
     * manufacture a row that HIR cannot attach. */
    if (fact.function_syntax_id == 0) {
        if (semantic_collection_uniformity_debug_enabled())
            fprintf(stderr, "[collection uniformity] birth_no_routine binding=%u init=%u\n",
                (unsigned)fact.binding_syntax_id, (unsigned)fact.origin_syntax_id);
        return true;
    }
    if (fact.binding_syntax_id == 0)
        return false;

    if (array_literal_is_empty(initializer)) {
        /* The origin is exact, but the current element state remains UNKNOWN
         * until mutation/call-effect receipts own every later transition. */
        fact.origin = PGY_COLLECTION_ORIGIN_EMPTY_LITERAL;
    } else if (collection_call_is_unshadowed_builtin(initializer, "MapKeys")) {
        fact.element_ownership = PGY_STRING_ARRAY_MAP_KEYS_SNAPSHOT;
        fact.origin = PGY_COLLECTION_ORIGIN_MAP_KEYS;
    } else if (collection_call_is_unshadowed_builtin(initializer, "Clone")) {
        fact.element_ownership = PGY_STRING_ARRAY_OWNED_ELEMENTS;
        fact.origin = PGY_COLLECTION_ORIGIN_CLONE;
    } else if (array_literal_is_entirely_borrowed_string_values(
                   initializer)) {
        fact.element_ownership = PGY_STRING_ARRAY_BORROWED_ELEMENTS;
        fact.origin = PGY_COLLECTION_ORIGIN_BORROWED_LITERAL;
    } else if (array_literal_is_entirely_owned_string_values(
                   initializer, ctx)) {
        fact.element_ownership = PGY_STRING_ARRAY_OWNED_ELEMENTS;
        fact.origin = PGY_COLLECTION_ORIGIN_OWNED_LITERAL;
    } else if (initializer != NULL
               && initializer->type == AST_MEMBER_ACCESS) {
        PgyCollectionMemberPath path;
        /* Ordinary value extraction is a move, not a hidden borrow or copy.
         * The source field identity stays stable so a later access fails at
         * the source rather than forbidding valid mutation through the owner. */
        if (collection_member_move_path_identity(initializer, ctx, &path)) {
            Symbol *root = scope_lookup(ctx->scope,
                ast_identifier_name(path.root));
            fact.origin = PGY_COLLECTION_ORIGIN_MEMBER_MOVE;
            fact.source_binding_syntax_id = path.root_binding_id;
            fact.origin_syntax_id = path.field_ids[path.field_count - 1];
            fact.source_birth_serial = root != NULL ? root->birth_serial : 0;
            fact.member_move_source = initializer;
            fact.member_move_source_id = ast_node_stable_id(initializer);
            fact.member_move_elements_current = true;
        }
    } else if (initializer != NULL
               && initializer->type == AST_IDENTIFIER && ctx != NULL) {
        source = scope_lookup(ctx->scope, ast_identifier_name(initializer));
        fact.source_binding_syntax_id =
            ast_identifier_binding_syntax_id(initializer);
        if (fact.source_binding_syntax_id == 0 && source != NULL)
            fact.source_binding_syntax_id = source->decl_syntax_id;
        source_fact = collection_ownership_fact_find_mutable(
            ctx, fact.function_syntax_id, fact.source_binding_syntax_id);
        if (source_fact != NULL) {
            if (!semantic_array_storage_admit_move_before_defer_release(
                    (ASTNode *)initializer, ctx))
                return true;
            if (source_fact->disposition !=
                    PGY_COLLECTION_DISPOSITION_LIVE) {
                semantic_error_with_hints(ctx,
                    PGY_CODE_SEM_MOVE_FROM_RELEASED,
                    PGY_CAUSE_MOVE_FROM_RELEASED,
                    PGY_FIX_RECLAIM_OR_TRACE_EARLIER_MOVE,
                    initializer,
                    "Array<String> binding '%s' was already moved or released",
                    source != NULL && source->name != NULL
                        ? source->name : "<source>");
                return true;
            }
            if (source_fact->origin ==
                    PGY_COLLECTION_ORIGIN_EMPTY_LITERAL ||
                source_fact->origin == PGY_COLLECTION_ORIGIN_BINDING
                || source_fact->rebound) {
                semantic_error_with_hints(ctx,
                    PGY_CODE_SEM_BORROW_ESCAPE,
                    PGY_CAUSE_BORROW_ESCAPE,
                    PGY_FIX_USE_MOVE_OR_RETAIN_BINDING,
                    initializer,
                    "Array<String> binding '%s' cannot move until its current transition is carried to the destination",
                    source != NULL && source->name != NULL
                        ? source->name : "<source>");
                return true;
            }
            fact.element_ownership = source_fact->element_ownership;
            fact.origin = PGY_COLLECTION_ORIGIN_BINDING;
            move_source_binding = true;
        } else {
            /* Parameter/return carriage is a separate ownership rung.  Until
             * it owns a stable source row, an unresolved identifier is an
             * explicit unknown origin rather than a dangling source edge. */
            fact.source_binding_syntax_id = 0;
        }
    }

    /* Birth classification must be reproduced on every semantic replay.
     * The first pass and a loop recheck therefore ask the same element-path
     * owner for the literal/call result premise before comparing the live
     * birth.  Reusing the stored classification here would hide a stale
     * publication; skipping the producer made a previously admitted owned
     * literal become UNKNOWN only on replay. */
    bool owned_literal = semantic_array_storage_initialize_return_elements(
        &fact, binding, initializer, ctx);
    if (owned_literal) {
        fact.element_ownership = PGY_STRING_ARRAY_OWNED_ELEMENTS;
        fact.origin = PGY_COLLECTION_ORIGIN_OWNED_LITERAL;
    }

    source_fact = collection_ownership_fact_find_mutable(
        ctx, fact.function_syntax_id, fact.binding_syntax_id);
    if (semantic_collection_uniformity_debug_enabled())
        fprintf(stderr, "[collection uniformity] birth routine=%u binding=%u init=%u shape=%d origin=%d elements=%d return_owned=%d owned_literal=%d prior=%d\n",
            (unsigned)fact.function_syntax_id, (unsigned)fact.binding_syntax_id,
            (unsigned)fact.origin_syntax_id, initializer != NULL ? (int)initializer->type : -1,
            (int)fact.origin, (int)fact.element_ownership, (int)fact.return_elements_owned,
            (int)owned_literal, source_fact != NULL);
    if (source_fact != NULL) {
        /* A loop recheck may reuse a live birth, never revive a retired one. */
        if (source_fact->disposition != PGY_COLLECTION_DISPOSITION_LIVE
            || source_fact->origin_syntax_id != fact.origin_syntax_id
            || source_fact->source_binding_syntax_id != fact.source_binding_syntax_id
            || source_fact->element_ownership != fact.element_ownership
            || source_fact->origin != fact.origin
            || source_fact->member_move_source != fact.member_move_source
            || source_fact->member_move_source_id != fact.member_move_source_id)
            return false;
        /* The rechecked birth moved the field of the source's current
         * incarnation, and binds the birth value again. */
        source_fact->source_birth_serial = fact.source_birth_serial;
        source_fact->rebound = false;
        source_fact->member_move_elements_current =
            fact.member_move_elements_current;
    } else {
        if (!collection_ownership_fact_reserve(
                ctx, ctx->collection_ownership_fact_count + 1))
            return false;
        ctx->collection_ownership_facts[ctx->collection_ownership_fact_count++] = fact;
    }
    if (move_source_binding) {
        source_fact = collection_ownership_fact_find_mutable(
            ctx, fact.function_syntax_id, fact.source_binding_syntax_id);
        if (source_fact == NULL || source == NULL || initializer == NULL
            || initializer->type != AST_IDENTIFIER
            || source->decl_syntax_id != fact.source_binding_syntax_id)
            return false;
        if ((semantic_array_storage_has_pending(source)
                || source_fact->return_elements_source != NULL
                || semantic_array_storage_has_pending_elements(ctx, source->decl_syntax_id)) &&
            !semantic_array_storage_record_pending_drop(ctx, (ASTNode *)initializer,
                source, ARRAY_STORAGE_RELEASE_MOVE_OWNED_STRINGS)) {
            semantic_error_with_hints(ctx, PGY_CODE_SEM_BORROW_ESCAPE,
                PGY_CAUSE_BORROW_ESCAPE, PGY_FIX_USE_MOVE_OR_RETAIN_BINDING,
                (ASTNode *)initializer,
                "Array<String> move requires current preserved storage from '%s'",
                source->name != NULL ? source->name : "<array>");
            return false;
        }
        source_fact->disposition = PGY_COLLECTION_DISPOSITION_RETIRED;
        source->is_consumed = true;
    }
    return true;
}

/* The premise of an empty-literal birth, and of the receipts after it,
 * describes the value the rebind abandons. An exact `[]` is again a fresh
 * empty array whose vacuous all-elements-owned premise holds. Any other
 * value revokes the premise, so owned replacement, owned pop, deep drop and
 * an inout owned-element requirement on the new value need their own proof.
 * A premise that depends on the assigned call or literal is not kept:
 * every consumer of an empty-literal fact reads the premise as having no
 * dependency, and the MIR transition owner refuses those effects after the
 * same rebind (mir_collection_rebind_apply). Path-state capture and joins
 * carry the result like any other premise change.
 *
 * The element ownership of any other birth (an owned literal, Clone,
 * MapKeys, a call result, a moved binding, a field) describes the birth
 * value only: after `names = ["q"]` an owned ArraySet, ArrayPop or
 * ArrayDropOwnedStrings freed the literal. Such a binding is marked rebound
 * on the current path; its owned operations stay refused until the birth
 * runs again, and the MIR owned-local transition owner reads the same
 * statement as a rebind. The one exception is a fresh builtin Clone over a
 * value that is live on this path: Clone copies every element into the new
 * array, so the owned premise of the birth holds for it, and the binding is
 * no longer rebound. A Clone over a dropped or moved value stays rebound,
 * as the transition owner reads it (pgy_collection_owned_local_transitions_
 * validate). The abandoned value is not released either way. */
void
semantic_collection_ownership_rebind_binding(const Symbol *binding,
                                             const ASTNode *value,
                                             bool replaces_live_value,
                                             SemanticContext *ctx)
{
    PgyCollectionOwnershipFact *fact;

    if (binding == NULL || value == NULL || ctx == NULL
        || binding->decl_syntax_id == 0
        || !collection_array_string_type(binding->type))
        return;
    fact = collection_ownership_fact_find_mutable(
        ctx, current_function_syntax_id(ctx), binding->decl_syntax_id);
    if (fact == NULL)
        return;
    if (fact->origin != PGY_COLLECTION_ORIGIN_EMPTY_LITERAL) {
        fact->rebound = !replaces_live_value
            || !collection_call_is_unshadowed_builtin(value, "Clone");
        return;
    }
    fact->return_elements_owned = array_literal_is_empty(value);
    fact->return_elements_source = NULL;
    fact->return_elements_source_id = 0;
}

bool
semantic_collection_ownership_finalize_call_result_births(
    SemanticContext *ctx)
{
    if (ctx == NULL)
        return false;
    for (size_t i = 0; i < ctx->collection_ownership_fact_count; i++) {
        PgyCollectionOwnershipFact *fact =
            &ctx->collection_ownership_facts[i];
        if (fact->origin != PGY_COLLECTION_ORIGIN_UNKNOWN
            || fact->element_ownership
                != PGY_STRING_ARRAY_OWNERSHIP_UNKNOWN
            || !fact->return_elements_owned)
            continue;

        const ASTNode *call = fact->return_elements_source;
        if (call == NULL || call->type != AST_CALL
            || !ast_call_semantic_callee_declared_callable(call)
            || ast_call_semantic_callee_value_binding_id(call) != 0
            || ast_call_semantic_callee_decl_id(call) == 0)
            continue;
        uint32_t call_id = call != NULL ? ast_node_stable_id(call) : 0;
        uint32_t callee_id = call != NULL
            ? ast_call_semantic_callee_decl_id(call) : 0;
        if ((fact->disposition != PGY_COLLECTION_DISPOSITION_LIVE
                && fact->disposition
                    != PGY_COLLECTION_DISPOSITION_RETIRED)
            || fact->source_binding_syntax_id != 0 || call_id == 0
            || fact->origin_syntax_id != call_id
            || fact->return_elements_source_id != call_id)
            return false;

        const Type *result_type = NULL;
        ASTNode *callee = semantic_param_publication_declared_result(
            ctx, call, &result_type);
        if (callee == NULL || !collection_array_string_type(result_type)
            || !semantic_array_storage_fresh_owned_string_result_current(
                ctx, call)) {
            if (fact->call_result_effect_pending) {
                semantic_error_with_hints(ctx,
                    PGY_CODE_SEM_BORROW_ESCAPE,
                    PGY_CAUSE_BORROW_ESCAPE,
                    PGY_FIX_USE_MOVE_OR_RETAIN_BINDING,
                    call,
                    "Array<String> call result cannot be released without a grounded owned-element result summary");
            }
            continue;
        }
        if (ast_node_stable_id(callee) != callee_id)
            return false;

        fact->origin = PGY_COLLECTION_ORIGIN_CALL_RESULT;
        fact->element_ownership = PGY_STRING_ARRAY_OWNED_ELEMENTS;
        fact->origin_syntax_id = callee_id;
    }
    return true;
}
