/* An element or a map value read, changed and stored back at the same place.
 *
 *     var row: Row = rows[i];        xs = MapGet(m, key);
 *     ArrayPush(row.cells, 1);       ArrayPush(xs, 1);
 *     rows[i] = row;                 MapSet(m, key, xs);
 *
 * The change through the copy leaves the place holding storage that may be
 * freed, so the container cannot be used until the place is assigned; the
 * store assigns it and leaves the container whole. The container held the
 * storage read there in no other place, so after the store it shares none of
 * it. Both hold only while the store names the place the read named: the
 * same container path and the same key, whose names no statement in between
 * changed. */

#include "default_aggregate_move_owner_shared.h"
#include "function_param_flow/function_param_publication_internal.h"

/* A key whose value depends on its names alone. */
static bool same_key(const ASTNode *a, const ASTNode *b)
{
    if (a == NULL || b == NULL || a->type != b->type) return false;
    switch (a->type) {
    case AST_IDENTIFIER:
        return ast_identifier_binding_syntax_id(a) != 0 &&
            ast_identifier_binding_syntax_id(a) == ast_identifier_binding_syntax_id(b);
    case AST_NUMBER:
        return !ast_number_is_float(a) && !ast_number_is_float(b) && !ast_number_is_duration(a) &&
            !ast_number_is_duration(b) && ast_number_value(a) == ast_number_value(b);
    case AST_STRING:
        return ast_string_value(a) != NULL && ast_string_value(b) != NULL &&
            strcmp(ast_string_value(a), ast_string_value(b)) == 0;
    case AST_BINARY:
        return ast_binary_operator(a).type == ast_binary_operator(b).type &&
            same_key(ast_binary_left(a), ast_binary_left(b)) && same_key(ast_binary_right(a), ast_binary_right(b));
    default:
        return false;
    }
}

static bool same_place(const ASTNode *a, const ASTNode *b)
{
    if (a == NULL || b == NULL || a->type != b->type) return false;
    if (a->type == AST_IDENTIFIER) return same_key(a, b);
    if (a->type == AST_MEMBER_ACCESS)
        return ast_member_name(a) != NULL && ast_member_name(b) != NULL &&
            strcmp(ast_member_name(a), ast_member_name(b)) == 0 && same_place(ast_member_object(a), ast_member_object(b));
    return a->type == AST_ARRAY_ACCESS && same_key(ast_array_access_index(a), ast_array_access_index(b)) &&
        same_place(ast_array_access_array(a), ast_array_access_array(b));
}

/* The call that reads a map value or a list element, else NULL. */
static const ASTNode *container_read(const MoveWalk *walk, const ASTNode *read)
{
    return read->type == AST_CALL && publication_container_read(publication_result_current(walk->ctx, read)) ? read : NULL;
}

/* Whether `read` reads the place `store` assigns, or the part `suffix` of it. */
static bool reads_stored_place(const MoveWalk *walk, const ASTNode *store, const ASTNode *read, char *suffix, size_t size)
{
    size_t stored = 0;
    bool set = store->type == AST_CALL && ast_call_arg_count(store) == 3 &&
        (semantic_param_publication_checked_array_store(walk->ctx, store, &stored) ||
         semantic_param_publication_checked_collection_change(walk->ctx, store, &stored)) && stored == 2;
    if (!set && store->type != AST_ASSIGNMENT) return false;
    if (read != NULL && read->type == AST_BINARY && ast_binary_operator(read).type == TOKEN_COALESCE)
        read = ast_binary_left(read);
    suffix[0] = '\0';
    for (const ASTNode *at = read; at != NULL; at = ast_member_object(at)) {
        const ASTNode *call = container_read(walk, at);
        if (!set ? same_place(ast_assignment_target(store), at)
                : (call != NULL && same_place(ast_call_argument(store, 0), ast_call_argument(call, 0)) &&
                      same_key(ast_call_argument(store, 1), ast_call_argument(call, 1))) ||
                    (at->type == AST_ARRAY_ACCESS &&
                        same_place(ast_call_argument(store, 0), ast_array_access_array(at)) &&
                        same_key(ast_call_argument(store, 1), ast_array_access_index(at)))) return true;
        if (at->type != AST_MEMBER_ACCESS || ast_member_name(at) == NULL) return false;
        size_t name = strlen(ast_member_name(at)), used = strlen(suffix);
        if (name + used + 2 > size) return false;
        memmove(suffix + name + 1, suffix, used + 1);
        suffix[0] = '.';
        memcpy(suffix + 1, ast_member_name(at), name);
    }
    return false;
}

/* Whether an index or key of the element read `at` names `binding`, or any
 * binding when it is 0. */
static bool key_names(const ASTNode *at, uint32_t binding, bool key)
{
    if (at == NULL) return false;
    switch (at->type) {
    case AST_IDENTIFIER:
        return key && (binding == 0 || ast_identifier_binding_syntax_id(at) == binding);
    case AST_MEMBER_ACCESS:
        return key_names(ast_member_object(at), binding, key);
    case AST_ARRAY_ACCESS:
        return key_names(ast_array_access_array(at), binding, key) || key_names(ast_array_access_index(at), binding, true);
    case AST_BINARY:
        return key_names(ast_binary_left(at), binding, key) || key_names(ast_binary_right(at), binding, key);
    case AST_CALL:
        for (size_t p = 0; p < ast_call_arg_count(at); p++)
            if (key_names(ast_call_argument(at, p), binding, key || p > 0)) return true;
        return false;
    default:
        return false;
    }
}

void move_walk_key_changed(MoveState *state, uint32_t binding)
{
    for (size_t i = 0; i < state->count; i++) {
        MovedPath *row = &state->rows[i];
        if (!row->key_changed && row->lending_call != NULL && key_names(row->lending_call, binding, false))
            row->key_changed = true;
    }
}

/* A name bound inside a loop has another value in its next pass, so a read
 * made in this one names another place there. */
void move_walk_keys_end_with_pass(MoveState *state, const MoveState *entry)
{
    for (size_t i = 0; i < state->count; i++) {
        MovedPath *row = &state->rows[i];
        bool before = false;
        if (row->key_changed || row->lending_call == NULL || !key_names(row->lending_call, 0, false)) continue;
        for (size_t k = 0; !before && k < entry->count; k++)
            before = entry->rows[k].lending_call == row->lending_call;
        if (!before) row->key_changed = true;
    }
}

/* An inout formal may assign the name it is given. */
void move_walk_call_changes_keys(MoveWalk *walk, MoveState *state, const ASTNode *call)
{
    for (size_t p = 0; p < ast_call_arg_count(call); p++) {
        const ASTNode *argument = ast_call_argument(call, p);
        if (argument == NULL || argument->type != AST_IDENTIFIER) continue;
        ASTNode *callee = semantic_param_publication_callee(walk->ctx, (ASTNode *)call, p);
        size_t formal = 0;
        if (callee == NULL && publication_result_current(walk->ctx, call) != NULL) continue;
        if (callee != NULL && semantic_param_publication_formal_for_actual(walk->ctx, (ASTNode *)call, p, &formal) &&
            formal < ast_func_param_count(callee) && ast_func_param(callee, formal) != NULL &&
            ast_func_param(callee, formal)->mode != PARAM_MODE_MUT_REF) continue;
        move_walk_key_changed(state, ast_identifier_binding_syntax_id(argument));
    }
}

bool move_walk_put_back_ends(const MoveWalk *walk, const ASTNode *store, const MovedPath *mark)
{
    char suffix[512];
    return store != NULL && mark->carrier == 0 && mark->callee == NULL && !mark->outward_borrow_escape &&
        !mark->key_changed && mark->lending_call != NULL &&
        reads_stored_place(walk, store, mark->lending_call, suffix, sizeof(suffix));
}

/* Whether `read` reads an element of the container `store` changes at a
 * written key that is not the stored one. */
static bool reads_another_element(const ASTNode *store, const ASTNode *read)
{
    const ASTNode *into = store->type == AST_ASSIGNMENT ? ast_assignment_target(store) : NULL;
    while (read != NULL && read->type == AST_MEMBER_ACCESS) read = ast_member_object(read);
    while (into != NULL && into->type == AST_MEMBER_ACCESS) into = ast_member_object(into);
    if (read == NULL || read->type != AST_ARRAY_ACCESS || (into != NULL && into->type != AST_ARRAY_ACCESS)) return false;
    const ASTNode *place = into != NULL ? ast_array_access_array(into) : ast_call_argument(store, 0);
    const ASTNode *key = into != NULL ? ast_array_access_index(into) : ast_call_argument(store, 1);
    const ASTNode *other = ast_array_access_index(read);
    return key != NULL && other != NULL && key->type == AST_NUMBER && other->type == AST_NUMBER &&
        !same_key(key, other) && same_place(place, ast_array_access_array(read));
}

void move_walk_put_back(MoveWalk *walk, MoveState *state, const ASTNode *store, uint32_t binding)
{
    char suffix[512];
    for (size_t i = 0; i < state->count && !walk->failed;) {
        const MovedPath *row = &state->rows[i];
        if (row->binding != binding ||
            (row->carrier == 0 ? !move_walk_put_back_ends(walk, store, row)
                : row->carrier == binding || row->key_changed || row->lending_call == NULL ||
                    !reads_stored_place(walk, store, row->lending_call, suffix, sizeof(suffix)))) {
            i++;
            continue;
        }
        /* What was read from the place is not in the container once the
         * place holds another value; it still shares storage with what else
         * was read from the place or stored there. */
        for (size_t k = 0, known = state->count; row->carrier != 0 && k < known && !walk->failed; k++) {
            if (k != i && !reads_another_element(store, state->rows[k].lending_call))
                move_walk_copy_join_rows(walk, state, i, k);
            row = &state->rows[i];
        }
        state_remove_at(state, i);
    }
}
