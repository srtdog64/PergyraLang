/* Values that must hold storage of their own.
 *
 * Copying a value shares its storage, and the copy owner refuses the use of
 * one side after a change through the other. Some holders have no later use
 * in the routine that would refuse: the parts of one value, the elements of
 * one container, and the places a routine leaves to its caller. Where two of
 * them would share storage, one is copied when it is made. The arguments of
 * one call are read in order, so a value read before a later argument
 * changes its storage is copied too. */

#include "default_aggregate_move_owner_shared.h"
#include "../common/numeric_parse.h"
#include "function_param_flow/function_param_publication_internal.h"

static ASTNode *value_part(ASTNode *value, size_t i)
{
    return value->type == AST_ARRAY_LITERAL ? ast_array_literal_element(value, i)
        : value->type == AST_TUPLE_LITERAL ? ast_tuple_literal_element(value, i) : ast_call_argument(value, i);
}

/* A part that is no literal or name may run a call, and so change what an
 * earlier part read. */
static bool part_only_reads(const ASTNode *part)
{
    while (part != NULL && part->type == AST_MEMBER_ACCESS) part = ast_member_object(part);
    return part == NULL || part->type == AST_IDENTIFIER || part->type == AST_NUMBER || part->type == AST_STRING ||
        part->type == AST_BOOLEAN;
}

static size_t part_count(const ASTNode *value)
{
    return value->type == AST_ARRAY_LITERAL ? ast_array_literal_count(value)
        : value->type == AST_TUPLE_LITERAL ? ast_tuple_literal_count(value) : ast_call_arg_count(value);
}

/* Whether the call or literal `value` takes part `index` by value: a
 * literal's element, a constructor's argument or a default formal's. */
static bool part_by_value(MoveWalk *walk, ASTNode *value, size_t index)
{
    if (value->type != AST_CALL) return true;
    size_t formal = 0;
    bool depends = false, retains = false;
    ASTNode *callee = semantic_param_publication_callee(walk->ctx, value, index);
    if (callee == NULL)
        return !publication_array_permutation(publication_result_current(walk->ctx, value)) &&
            semantic_param_publication_checked_result_relation(walk->ctx, value, index, &depends, &retains) && depends;
    return semantic_param_publication_formal_for_actual(walk->ctx, value, index, &formal) &&
        formal < ast_func_param_count(callee) && ast_func_param(callee, formal) != NULL &&
        ast_func_param(callee, formal)->mode == PARAM_MODE_DEFAULT;
}

/* A built-in or constructed value holds its arguments, and so may what a
 * routine that keeps, changes or returns them makes. */
static bool part_held(MoveWalk *walk, ASTNode *value, size_t index)
{
    size_t formal = 0;
    bool settled = false;
    uint32_t named = 0;
    char path[512];
    ASTNode *argument = value_part(value, index);
    ASTNode *callee = value->type == AST_CALL ? semantic_param_publication_callee(walk->ctx, value, index) : NULL;
    SemanticPublishedValue part = semantic_param_publication_value(walk->ctx, argument);
    if (!part.ok || !semantic_default_aggregate_value(walk->ctx, part.type) || !part_by_value(walk, value, index))
        return false;
    if (callee == NULL) return true;
    if (!semantic_param_publication_formal_for_actual(walk->ctx, value, index, &formal)) return false;
    /* Only the class of a named argument may be demanded here. */
    return move_walk_access_path(argument, &named, path, sizeof(path))
        ? semantic_default_aggregate_formal_moves(walk->ctx, callee, formal)
        : semantic_default_aggregate_formal_moves_settled(walk->ctx, callee, formal, &settled);
}

/* Whether the callee of `call` reads the part of `held`'s value that lies at
 * or below the place `fields` of the binding `held` was read from. A literal
 * or constructor holds all of it, and so may an argument that is no name. */
static bool part_place_read(MoveWalk *walk, ASTNode *call, const MovedPath *held, const char *fields)
{
    size_t digits = strcspn(held->carrier_fields + 1, ".") + 1;
    size_t index;
    char position[24];
    if (digits > sizeof(position)) return true;
    memcpy(position, held->carrier_fields + 1, digits - 1);
    position[digits - 1] = '\0';
    if (!pgy_parse_size_strict_allow_zero(position, &index)) return true;
    if (call->type != AST_CALL || semantic_param_publication_callee(walk->ctx, call, index) == NULL) return true;
    const ASTNode *named = value_part(call, index);
    while (named != NULL && named->type == AST_MEMBER_ACCESS) named = ast_member_object(named);
    bool below = named != NULL && named->type == AST_IDENTIFIER && held->carrier_fields[digits] == '\0' &&
        move_walk_path_contains(held->fields, fields);
    return !function_param_read_paths_miss(walk->ctx, call, index,
        below ? fields + strlen(held->fields) : held->carrier_fields + digits);
}

/* The part of `value` other than `taken` that shares storage with the place
 * `fields` of `taken`'s binding: the node that made it, or NULL. */
static ASTNode *part_sharing(MoveWalk *walk, MoveState *state, ASTNode *value, const MovedPath *taken,
    const char *fields)
{
    size_t part = strcspn(taken->carrier_fields + 1, ".") + 1;
    MoveCopyTraversal traversal;
    MoveCopyReach reach;
    ASTNode *other = NULL;
    if (!move_walk_copy_begin(walk, state, taken->binding, fields, &traversal)) return NULL;
    while (other == NULL && move_walk_copy_next(&traversal, &reach))
        for (size_t i = 0; other == NULL && i < state->count; i++) {
            const MovedPath *held = &state->rows[i];
            if (held->carrier == MOVE_NEW_VALUE_HOLDER && held->binding == reach.binding &&
                (strncmp(held->carrier_fields, taken->carrier_fields, part) != 0 ||
                    (held->carrier_fields[part] != '\0' && held->carrier_fields[part] != '.')) &&
                (move_walk_path_contains(held->fields, reach.fields) ||
                    move_walk_path_contains(reach.fields, held->fields)) &&
                part_place_read(walk, value, held, reach.fields))
                other = held->lending_call;
        }
    move_walk_copy_end(&traversal);
    return other;
}

/* A callee tells two arguments apart only by storage it reads through both:
 * a field it never reads may share what another argument holds. */
static ASTNode *part_conflict(MoveWalk *walk, MoveState *state, ASTNode *value, const MovedPath *taken)
{
    ASTNode *other = part_sharing(walk, state, value, taken, taken->fields);
    if (other == NULL || value->type != AST_CALL || semantic_param_publication_callee(walk->ctx, value, 0) == NULL)
        return other;
    for (size_t i = 0; i < state->count && !walk->failed; i++)
        for (int side = 0; side < 2 && state->rows[i].carrier != 0; side++) {
            uint32_t binding = side == 0 ? state->rows[i].binding : state->rows[i].carrier;
            const char *fields = side == 0 ? state->rows[i].fields : state->rows[i].carrier_fields;
            if (binding != taken->binding || (!move_walk_path_contains(taken->fields, fields) &&
                    !move_walk_path_contains(fields, taken->fields)) ||
                !part_place_read(walk, value, taken, fields)) continue;
            other = part_sharing(walk, state, value, taken,
                move_walk_path_contains(taken->fields, fields) ? fields : taken->fields);
            if (other != NULL) return other;
        }
    return NULL;
}

/* Two parts of one value, a constructor's or an Array or tuple literal's,
 * that hold the same storage, directly, through a copy or inside a value of
 * their own, would leave the value's parts sharing storage that no holder of
 * the value sees. Each part that shares storage with a later one is refused,
 * and copied where the value takes it when Clone copies it whole
 * (2026-10-23_one_storage_in_two_parts_of_a_value_is_copied). */
void move_walk_copy_parts_distinct(MoveWalk *walk, MoveState *state, ASTNode *value)
{
    char fields[32];
    if (part_count(value) < 2 || walk->failed) return;
    for (size_t p = 0; p < part_count(value) && !walk->failed; p++) {
        if (!part_held(walk, value, p)) continue;
        snprintf(fields, sizeof(fields), ".%zu", p);
        move_walk_copy_record(walk, state, value_part(value, p), MOVE_NEW_VALUE_HOLDER, fields);
    }
    for (size_t i = 0; i < state->count && !walk->failed;) {
        MovedPath row = state->rows[i];
        if (row.carrier != MOVE_NEW_VALUE_HOLDER) { i++; continue; }
        /* This analysis is already unusable when a landing is selected. For
         * the next landed analysis, that exact part is an independent Clone
         * and owns no storage in common with another part. */
        if (semantic_loan_copy_landing_selected(walk->ctx, row.lending_call)) { state_remove_at(state, i); continue; }
        state->rows[i].carrier = 0;
        ASTNode *other = part_conflict(walk, state, value, &row);
        if (walk->failed) return;
        state->rows[i].carrier = row.carrier;
        if (other == NULL) { i++; continue; }
        if (!semantic_loan_copy_landing_select_carrier(walk->ctx, row.lending_call)) walk->failed = true;
        if (move_walk_reported_once(walk, other))
            semantic_error_with_hints(walk->ctx, PGY_CODE_SEM_MOVE_FROM_RELEASED, PGY_CAUSE_MOVE_FROM_RELEASED,
                PGY_FIX_RECLAIM_OR_TRACE_EARLIER_MOVE, other,
                "Two %s on line %u share one storage.\n"
                "Reason:\n"
                "- each part of a struct or collection value owns the storage it holds\n"
                "- a holder of the value that changes one part would change or free the other\n"
                "Fix:\n"
                "- pass a copy, as Clone(x), to one of them\n"
                "- or build each part from a fresh value",
                value->type == AST_CALL && semantic_param_publication_callee(walk->ctx, value, 0) != NULL
                    ? "arguments of the call" : "parts of the value made", value->line);
        state_remove_at(state, i);
    }
    move_walk_copy_forget(state, MOVE_NEW_VALUE_HOLDER);
}

void move_walk_copy_inside_distinct(MoveWalk *walk, MoveState *state, uint32_t binding, const char *fields,
    const ASTNode *site)
{
    char other[512];
    for (size_t i = 0; move_walk_copy_inside_next(walk, state, binding, fields, &i, other, sizeof(other));) {
        ASTNode *stored = state->rows[i].lending_call;
        if (!semantic_loan_copy_landing_select_carrier(walk->ctx, stored)) walk->failed = true;
        if (move_walk_reported_once(walk, stored))
            semantic_error_with_hints(walk->ctx, PGY_CODE_SEM_MOVE_FROM_RELEASED, PGY_CAUSE_MOVE_FROM_RELEASED,
                PGY_FIX_RECLAIM_OR_TRACE_EARLIER_MOVE, stored,
                "The value stored here shares its storage with another part of the value handed over on line %u.\n"
                "Reason:\n"
                "- whoever receives the whole value may change one part\n"
                "- the change may free the storage the other part holds\n"
                "Fix:\n"
                "- store a copy, as Clone(x)\n"
                "- or build each part from a fresh value",
                site->line);
        state_remove_at(state, i);
    }
}

void move_walk_copy_element(MoveWalk *walk, MoveState *state, const ASTNode *store, ASTNode *value,
    uint32_t carrier, const char *carrier_fields)
{
    move_walk_copy_record(walk, state, value, MOVE_NEW_VALUE_HOLDER, "");
    move_walk_put_back(walk, state, store, carrier);
    move_walk_copy_inside_distinct(walk, state, MOVE_NEW_VALUE_HOLDER, "", store);
    for (size_t i = 0; i < state->count && !walk->failed;) {
        MovedPath row = state->rows[i];
        MoveCopyTraversal traversal;
        MoveCopyReach reach;
        bool shared = false;
        bool taken = row.carrier == MOVE_NEW_VALUE_HOLDER;
        if (!taken && (row.binding != MOVE_NEW_VALUE_HOLDER || row.carrier == 0)) { i++; continue; }
        state->rows[i].carrier = 0;
        if (!move_walk_copy_begin(walk, state, taken ? row.binding : row.carrier,
                taken ? row.fields : row.carrier_fields, &traversal)) return;
        while (!shared && move_walk_copy_next(&traversal, &reach))
            shared = reach.binding == carrier && (move_walk_path_contains(reach.fields, carrier_fields) ||
                move_walk_path_contains(carrier_fields, reach.fields));
        move_walk_copy_end(&traversal);
        state->rows[i].carrier = row.carrier;
        if (!shared) { i++; continue; }
        if (!semantic_loan_copy_landing_select_carrier(walk->ctx, row.lending_call)) walk->failed = true;
        if (move_walk_reported_once(walk, row.lending_call))
            semantic_error_with_hints(walk->ctx, PGY_CODE_SEM_MOVE_FROM_RELEASED, PGY_CAUSE_MOVE_FROM_RELEASED,
                PGY_FIX_RECLAIM_OR_TRACE_EARLIER_MOVE, row.lending_call,
                "The element stored here shares its storage with one the container already holds.\n"
                "Reason:\n"
                "- each element owns the storage it holds\n"
                "- changing one element would change or free the other\n"
                "Fix:\n"
                "- store a copy, as Clone(x)\n"
                "- or build each element from a fresh value");
        state_remove_at(state, i);
    }
}

void move_walk_part_read(MoveWalk *walk, MoveState *state, ASTNode *value, size_t index)
{
    bool runs = false;
    for (size_t i = index + 1; !runs && i < part_count(value); i++) runs = !part_only_reads(value_part(value, i));
    if (!runs || walk->landing_only || !part_by_value(walk, value, index)) return;
    char fields[32];
    snprintf(fields, sizeof(fields), ".%zu", index);
    move_walk_copy_record(walk, state, value_part(value, index), MOVE_READ_PART_HOLDER - walk->part_depth, fields);
}

void move_walk_parts_read_end(MoveWalk *walk, MoveState *state)
{
    uint32_t holder = MOVE_READ_PART_HOLDER - walk->part_depth;
    for (size_t i = 0; i < state->count && !walk->failed;) {
        MovedPath row = state->rows[i];
        if (row.binding != holder && row.carrier != holder) { i++; continue; }
        if (row.binding == holder && row.carrier == 0 && row.lending_call != NULL) {
            if (!semantic_loan_copy_landing_select_carrier(walk->ctx, row.lending_call)) walk->failed = true;
            if (move_walk_reported_once(walk, row.lending_call))
                semantic_error_with_hints(walk->ctx, PGY_CODE_SEM_MOVE_FROM_RELEASED, PGY_CAUSE_MOVE_FROM_RELEASED,
                    PGY_FIX_RECLAIM_OR_TRACE_EARLIER_MOVE, row.lending_call,
                    "The value read here is changed by a later argument of the same call.\n"
                    "Reason:\n"
                    "- arguments are read in order, and this one shares the storage the later one changes\n"
                    "- the change may free what was read\n"
                    "Fix:\n"
                    "- pass a copy, as Clone(x)\n"
                    "- or make the change before the call");
        }
        state_remove_at(state, i);
    }
}

/* The holder id of the value a routine returns; no syntax node has it. */
#define MOVE_RESULT_HOLDER UINT32_MAX

static bool copy_outward_place(const MoveWalk *walk, uint32_t binding)
{
    if (binding == MOVE_RESULT_HOLDER) return true;
    for (size_t p = 0; binding != 0 && p < ast_func_param_count(walk->routine); p++) {
        const FuncParam *param = ast_func_param(walk->routine, p);
        if (param != NULL && param->mode == PARAM_MODE_MUT_REF && ast_func_param_stable_id(param) == binding)
            return true;
    }
    return false;
}

/* Whether storage at the place `fields` of `binding` also leaves in an
 * outward place other than `store`'s own; `refused` then tells whether the
 * node that made that place its holder was already refused. */
static bool place_leaves_twice(MoveWalk *walk, MoveState *state, const MovedPath *store, uint32_t binding,
    const char *fields, bool *refused)
{
    MoveCopyTraversal traversal;
    MoveCopyReach reach;
    bool shared = false;
    if (!move_walk_copy_begin(walk, state, binding, fields, &traversal)) return false;
    while (!shared && move_walk_copy_next(&traversal, &reach))
        shared = copy_outward_place(walk, reach.binding) &&
            (reach.binding != store->carrier || !(move_walk_path_contains(reach.fields, store->carrier_fields) ||
                move_walk_path_contains(store->carrier_fields, reach.fields)));
    if (shared && reach.copy_row != SIZE_MAX)
        *refused = move_walk_reported(walk, state->rows[reach.copy_row].lending_call);
    move_walk_copy_end(&traversal);
    return shared;
}

/* A value that shares only what was stored in one of its members is copied
 * at that member's store: the row, or `store`'s own for the whole value. */
static size_t place_shared_member(MoveWalk *walk, MoveState *state, size_t store)
{
    MovedPath whole = state->rows[store];
    bool refused = false;
    for (size_t i = 0; i < state->count && !walk->failed; i++) {
        MovedPath member = state->rows[i];
        if (i == store || member.carrier != whole.binding || member.lending_call == NULL ||
            strlen(member.carrier_fields) <= strlen(whole.fields) ||
            !move_walk_path_contains(whole.fields, member.carrier_fields) ||
            !semantic_loan_copy_landing_carrier_copies(walk->ctx, member.lending_call)) continue;
        state->rows[i].carrier = 0;
        bool shared = place_leaves_twice(walk, state, &whole, member.binding, member.fields, &refused);
        state->rows[i].carrier = member.carrier;
        if (shared) return i;
    }
    return store;
}

/* What a routine returns and what it leaves in an inout place are values of
 * their own, which the caller may change one at a time. A store into an
 * inout place whose value also reaches the result, another inout place or
 * another path of the same one would leave them one storage, and so would a
 * result that holds what an inout place still does: the store or the return
 * is refused, and copies its value in the next analysis. A cleared row
 * stands for that copy, so one place of each connected pair is copied; the
 * result's rows come last. */
void move_walk_copy_places_distinct_at_exit(MoveWalk *walk, MoveState *state, ASTNode *exit,
    ASTNode *result)
{
    if (result != NULL) move_walk_copy_record(walk, state, result, MOVE_RESULT_HOLDER, "");
    for (size_t i = 0; i < state->count && !walk->failed; i++) {
        MovedPath store = state->rows[i];
        if (store.carrier == 0 || store.lending_call == NULL || !copy_outward_place(walk, store.carrier)) continue;
        state->rows[i].carrier = 0;
        /* Two parts of one returned value were refused where it was made. */
        bool refused = false;
        bool shared = place_leaves_twice(walk, state, &store, store.binding, store.fields, &refused);
        size_t copied = shared ? place_shared_member(walk, state, i) : i;
        if (!shared || copied != i) state->rows[i].carrier = store.carrier;
        if (!shared) continue;
        bool returned = copied == i && store.carrier == MOVE_RESULT_HOLDER;
        if (copied != i) {
            /* The value may hold more members that leave twice. */
            store.lending_call = state->rows[copied].lending_call;
            state->rows[copied].carrier = 0;
            i--;
        }
        if (!semantic_loan_copy_landing_select_carrier(walk->ctx, store.lending_call)) walk->failed = true;
        if (!refused && move_walk_reported_once(walk, store.lending_call))
            semantic_error_with_hints(walk->ctx, PGY_CODE_SEM_MOVE_FROM_RELEASED, PGY_CAUSE_MOVE_FROM_RELEASED,
                PGY_FIX_RECLAIM_OR_TRACE_EARLIER_MOVE, store.lending_call,
                "The value %s here shares its storage with another value that leaves this function on line %u.\n"
                "Reason:\n"
                "- the caller receives both, and changing one may free the storage the other holds\n"
                "Fix:\n"
                "- %s a copy, as Clone(x)\n"
                "- or build each from a fresh value",
                returned ? "returned" : "stored", exit->line, returned ? "return" : "store");
    }
}
