/* Copies of an access path inside one routine.
 *
 * Copying a struct or collection value shares the storage it holds, though
 * each read of a value is an independent value
 * (docs/semantics/27_ownership_clean.md section 2.1). The move owner
 * records each copy of a path into a binding (a local, an assigned place,
 * the receiver of an Array push or set, or a value built from the path) as
 * a copy row, in execution order. When storage a copy row shares changes in
 * place through either side, the other side, and every copy that shares
 * the storage with them, is refused at its next use, and the next analysis
 * copies the path where it was copied. A side not used after the change
 * needs nothing. */

#include "default_aggregate_move_owner_shared.h"
#include "default_aggregate_move_rule.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../common/string_compat.h"

#include "diag_codes.h"
#include "function_param_flow/function_param_publication_internal.h"
#include "function_param_flow/function_param_publication_owner.h"
#include "loan_copy_landing_owner.h"
#include "slot_summary.h"
#include "type_checker/type_checker_call_constructor_internal.h"
#include "type_checker/type_checker_internal.h"

static void copy_changed_at(MoveWalk *walk, MoveState *state, const ASTNode *path, uint32_t binding,
    const char *fields, bool copy_on_reuse, const SemanticContext *slots_changed);

void move_walk_copy_end(MoveCopyTraversal *traversal)
{
    free(traversal->queue);
    free(traversal->seen);
    *traversal = (MoveCopyTraversal){0};
}

bool move_walk_copy_begin(MoveWalk *walk, const MoveState *state,
    uint32_t binding, const char *fields, MoveCopyTraversal *traversal)
{
    *traversal = (MoveCopyTraversal){0};
    if (state->count == SIZE_MAX || state->count + 1 > SIZE_MAX / sizeof(*traversal->queue)) {
        walk->failed = true;
        return false;
    }
    traversal->queue = malloc((state->count + 1) * sizeof(*traversal->queue));
    traversal->seen = calloc(state->count + 1, sizeof(*traversal->seen));
    if (traversal->queue == NULL || traversal->seen == NULL) {
        move_walk_copy_end(traversal);
        walk->failed = true;
        return false;
    }
    traversal->state = state;
    traversal->row_count = state->count;
    traversal->queue[0] = (MoveCopyReach){binding, fields, SIZE_MAX, false, NULL, NULL, false};
    traversal->count = 1;
    traversal->root_pending = true;
    return true;
}

/* `copy` holds an element that a MapGet or ListGet of `container` returned. */
static bool copy_of_element(const SemanticContext *ctx, const MovedPath *copy, const MoveCopyReach *container)
{
    const ASTNode *read = copy->lending_call;
    char fields[512];
    uint32_t binding = 0;
    return read != NULL && read->type == AST_CALL && copy->binding == container->binding &&
        strcmp(copy->fields, container->fields) == 0 &&
        publication_container_read(publication_result_current(ctx, read)) &&
        move_walk_access_path(ast_call_argument(read, 0), &binding, fields, sizeof(fields)) &&
        binding == container->binding && strcmp(fields, container->fields) == 0;
}

/* A loop or a match case binds the part `made_at`, rather than reading it. */
static bool copy_binds_part(const ASTNode *made_at)
{
    return made_at != NULL && (made_at->type == AST_FOR_LOOP || (made_at->type == AST_IDENTIFIER &&
        ast_node_stable_id(made_at) != 0 && ast_identifier_binding_syntax_id(made_at) == ast_node_stable_id(made_at)));
}

bool move_walk_copy_next(MoveCopyTraversal *traversal, MoveCopyReach *reach)
{
    if (traversal->root_pending) {
        traversal->root_pending = false;
        *reach = traversal->queue[0];
        return true;
    }
    while (traversal->parent < traversal->count) {
        MoveCopyReach path = traversal->queue[traversal->parent];
        while (traversal->row < traversal->row_count) {
            size_t i = traversal->row++;
            /* Resolve the row again: the previous consumer may have grown
             * state->rows. Field strings themselves belong to the state. */
            const MovedPath *copy = &traversal->state->rows[i];
            if (traversal->seen[i] || copy->carrier == 0) continue;
            bool source = copy->binding == path.binding &&
                (move_walk_path_contains(copy->fields, path.fields) ||
                 move_walk_path_contains(path.fields, copy->fields));
            bool carrier = copy->carrier == path.binding &&
                (move_walk_path_contains(copy->carrier_fields, path.fields) ||
                 move_walk_path_contains(path.fields, copy->carrier_fields));
            if (source && traversal->slots_changed != NULL && traversal->parent == 0 &&
                copy_of_element(traversal->slots_changed, copy, &path)) source = false;
            if (!source && !carrier) continue;
            traversal->seen[i] = true;
            /* A loop binds its part on every pass, used or not. The copy
             * nearest the change parts everything past the part as well. */
            ASTNode *first = path.first != NULL ? path.first : copy->lending_call;
            bool past_part = path.past_part || (path.first != NULL && copy_binds_part(copy->lending_call));
            ASTNode *landing = past_part ? first : copy->lending_call;
            *reach = source ? (MoveCopyReach){copy->carrier, copy->carrier_fields, i, true, landing, first, past_part}
                : (MoveCopyReach){copy->binding, copy->fields, i, false, landing, first, past_part};
            traversal->queue[traversal->count++] = *reach;
            return true;
        }
        traversal->parent++;
        traversal->row = 0;
    }
    return false;
}

bool move_walk_copy_inside_next(MoveWalk *walk, MoveState *state, uint32_t binding, const char *fields,
    size_t *row, char *other, size_t size)
{
    size_t whole = strlen(fields);
    for (; *row < state->count && !walk->failed; (*row)++) {
        MovedPath stored = state->rows[*row];
        if (stored.carrier != binding || stored.lending_call == NULL || strlen(stored.carrier_fields) <= whole ||
            !move_walk_path_contains(fields, stored.carrier_fields)) continue;
        MoveCopyTraversal traversal;
        MoveCopyReach reach;
        bool found = false;
        state->rows[*row].carrier = 0;
        if (!move_walk_copy_begin(walk, state, stored.binding, stored.fields, &traversal)) return false;
        while (!found && move_walk_copy_next(&traversal, &reach))
            found = reach.binding == binding && move_walk_path_contains(fields, reach.fields) &&
                !move_walk_path_contains(reach.fields, stored.carrier_fields) &&
                !move_walk_path_contains(stored.carrier_fields, reach.fields);
        if (found && (size_t)snprintf(other, size, "%s", reach.fields) >= size) walk->failed = true;
        move_walk_copy_end(&traversal);
        state->rows[*row].carrier = stored.carrier;
        if (found) return !walk->failed;
    }
    return false;
}

/* What reading a member or element of a value no binding names reads: a
 * constructor's argument for the member, else the value it is read from. */
static ASTNode *unnamed_value_read(MoveWalk *walk, ASTNode *read)
{
    ASTNode *from = read->type == AST_MEMBER_ACCESS ? ast_member_object(read) : ast_array_access_array(read);
    if (from != NULL && (from->type == AST_MEMBER_ACCESS || from->type == AST_ARRAY_ACCESS))
        from = unnamed_value_read(walk, from);
    PublishedNode *made = from != NULL && from->type == AST_CALL ? publication_result_current(walk->ctx, from) : NULL;
    const SemanticNominalResultSnapshot *fields = made != NULL ? made->nominal_result : NULL;
    for (size_t p = 0; read->type == AST_MEMBER_ACCESS && fields != NULL && p < fields->field_count &&
             fields->field_count == ast_call_arg_count(from); p++)
        if (fields->fields[p].field_name != NULL && strcmp(fields->fields[p].field_name, ast_member_name(read)) == 0)
            return ast_call_argument(from, p);
    return from;
}

typedef struct {
    MoveWalk *walk;
    MoveState *state;
    uint32_t binding;
    uint32_t carrier;
    ASTNode *cloned;
    char fields[512];
    char carrier_fields[512];
} CloneRow;

static bool clone_part_record(void *data, const char *path)
{
    CloneRow *row = data;
    char fields[512], carrier_fields[512];
    if ((size_t)snprintf(fields, sizeof(fields), "%s%s", row->fields, path) >= sizeof(fields) ||
        (size_t)snprintf(carrier_fields, sizeof(carrier_fields), "%s%s", row->carrier_fields, path) >=
            sizeof(carrier_fields)) return false;
    return move_walk_state_add(row->walk, row->state, row->binding, fields, NULL, NULL, NULL,
        row->cloned, row->carrier, carrier_fields, NULL, false, false);
}

/* A Clone of `argument` shares only the parts that it copies by value: the
 * rows from `first` on that say the whole value do so for each such part. */
static void clone_record_parts(MoveWalk *walk, MoveState *state, ASTNode *argument, size_t first,
    uint32_t carrier, const char *carrier_fields)
{
    SemanticPublishedValue cloned = semantic_param_publication_value(walk->ctx, argument);
    size_t end = state->count;
    for (size_t i = first; cloned.ok && i < end && !walk->failed;) {
        const MovedPath *whole = &state->rows[i];
        CloneRow row = {.walk = walk, .state = state, .binding = whole->binding, .carrier = carrier, .cloned = argument};
        if (whole->carrier != carrier || whole->lending_call != argument ||
            strcmp(whole->carrier_fields, carrier_fields != NULL ? carrier_fields : "") != 0) { i++; continue; }
        if ((size_t)snprintf(row.fields, sizeof(row.fields), "%s", whole->fields) >= sizeof(row.fields) ||
            (size_t)snprintf(row.carrier_fields, sizeof(row.carrier_fields), "%s", whole->carrier_fields) >=
                sizeof(row.carrier_fields)) {
            walk->failed = true;
            return;
        }
        state_remove_at(state, i);
        end--;
        if (!semantic_param_publication_clone_shared_parts(walk->ctx, cloned.type, clone_part_record, &row))
            walk->failed = true;
    }
}

/* The receiver a method reads is the caller's own object: no call copies it. */
static bool copy_reads_receiver(const FuncParam *param)
{
    return param->mode == PARAM_MODE_DEFAULT && param->type == NULL && param->name != NULL &&
        strcmp(param->name, "self") == 0;
}

static bool copy_binding_is_receiver(const MoveWalk *walk, uint32_t binding)
{
    for (size_t p = 0; p < ast_func_param_count(walk->routine); p++) {
        const FuncParam *param = ast_func_param(walk->routine, p);
        if (param != NULL && ast_func_param_stable_id(param) == binding) return copy_reads_receiver(param);
    }
    return false;
}

/* `made_at` is the expression a copy landing would clone: the value itself,
 * or the call whose result shares the value's storage. */
static void copy_record_made_at(MoveWalk *walk, MoveState *state, ASTNode *value, ASTNode *made_at,
    uint32_t carrier, const char *carrier_fields)
{
    if (value == NULL || carrier == 0 || walk->failed) return;
    SemanticPublishedValue copied = semantic_param_publication_value(walk->ctx, value);
    if (!copied.ok || !semantic_default_aggregate_value(walk->ctx, copied.type)) return;
    char fields[512];
    uint32_t binding = 0;
    if (move_walk_access_path(value, &binding, fields, sizeof(fields))) {
        MovedPath outward_cause = {0};
        bool has_outward_cause = false;
        for (size_t i = 0; i < state->count; i++) {
            const MovedPath *row = &state->rows[i];
            if (row->carrier == 0 && row->outward_borrow_escape
                && row->binding == binding
                && (move_walk_path_contains(row->fields, fields)
                    || move_walk_path_contains(fields, row->fields))) {
                outward_cause = *row;
                has_outward_cause = true;
                break;
            }
        }
        if (has_outward_cause
            && !move_walk_state_add(walk, state, carrier,
                carrier_fields != NULL ? carrier_fields : "",
                outward_cause.callee, outward_cause.callee_decl,
                outward_cause.param, made_at, 0, NULL,
                outward_cause.argument, false, true))
            return;
        /* Parts of the value that share storage share it in the copy too. */
        char other[512], left[512], right[512];
        for (size_t i = 0; !walk->landing_only && move_walk_copy_inside_next(walk, state, binding, fields, &i,
                 other, sizeof(other)); i++) {
            const MovedPath *row = &state->rows[i];
            const char *into = carrier_fields != NULL ? carrier_fields : "";
            if ((size_t)snprintf(left, sizeof(left), "%s%s", into, other + strlen(fields)) >= sizeof(left) ||
                (size_t)snprintf(right, sizeof(right), "%s%s", into, row->carrier_fields + strlen(fields)) >= sizeof(right)) {
                walk->failed = true;
                return;
            }
            if (!move_walk_state_add(walk, state, carrier, left, NULL, NULL, NULL, row->lending_call,
                    carrier, right, NULL, false, false)) return;
        }
        (void)move_walk_state_add(walk, state, binding, fields, NULL, NULL,
            NULL, made_at, carrier, carrier_fields, NULL, false, false);
        return;
    }
    if (value->type == AST_MEMBER_ACCESS || value->type == AST_ARRAY_ACCESS) {
        copy_record_made_at(walk, state, unnamed_value_read(walk, value), made_at, carrier, carrier_fields);
        return;
    }
    if (value->type == AST_ARRAY_LITERAL || value->type == AST_TUPLE_LITERAL) {
        bool array = value->type == AST_ARRAY_LITERAL;
        for (size_t i = 0; i < (array ? ast_array_literal_count(value) : ast_tuple_literal_count(value)); i++)
            move_walk_copy_record(walk, state, array ? ast_array_literal_element(value, i) : ast_tuple_literal_element(value, i),
                carrier, carrier_fields);
        return;
    }
    /* A checked nominal constructor maps each actual to one distinct result
     * field. Preserve that field identity in the copy graph: two fields may
     * receive the same descriptor, but a later change through one field must
     * select a copy for the other field rather than treating both as the
     * aggregate root. The current snapshot owns named-argument reordering and
     * rejects stale constructor metadata. */
    PublishedNode *published = value->type == AST_CALL ? publication_result_current(walk->ctx, value) : NULL;
    if (published != NULL && published->nominal_result != NULL) {
        const SemanticNominalResultSnapshot *snapshot = published->nominal_result;
        if (carrier_fields == NULL || snapshot->field_count != ast_call_arg_count(value)) {
            walk->failed = true;
            return;
        }
        for (size_t p = 0; p < snapshot->field_count && !walk->failed; p++) {
            const char *name = snapshot->fields[p].field_name;
            size_t base = strlen(carrier_fields);
            size_t length = name != NULL ? strlen(name) : 0;
            if (name == NULL || base > SIZE_MAX - length - 2) {
                walk->failed = true;
                return;
            }
            char *field_path = malloc(base + length + 2);
            if (field_path == NULL) {
                walk->failed = true;
                return;
            }
            memcpy(field_path, carrier_fields, base);
            field_path[base] = '.';
            memcpy(field_path + base + 1, name, length + 1);
            move_walk_copy_record(walk, state, ast_call_argument(value, p), carrier, field_path);
            free(field_path);
        }
        return;
    }
    /* An element read shares the container's storage and `a ?? b` that of
     * the side it takes. A copy landing clones the read value. */
    if (publication_container_read(published)) {
        copy_record_made_at(walk, state, ast_call_argument(value, 0), made_at, carrier, carrier_fields);
        return;
    }
    if (value->type == AST_BINARY && ast_binary_operator(value).type == TOKEN_COALESCE) {
        copy_record_made_at(walk, state, ast_binary_left(value), made_at, carrier, carrier_fields);
        copy_record_made_at(walk, state, ast_binary_right(value), made_at, carrier, carrier_fields);
        return;
    }
    /* A constructor, an Option wrap or a Clone that copies only by value
     * returns its argument's storage. An Array sort or reverse returns the
     * storage of its receiver place, which it rewrote in place and the
     * caller keeps: that copy is made by the call, so a copy landing clones
     * the call's result and leaves the place as the call changed it. */
    bool permutation = publication_array_permutation(published);
    for (size_t p = 0; value->type == AST_CALL && p < ast_call_arg_count(value); p++) {
        bool depends = false, retains = false;
        ASTNode *argument = ast_call_argument(value, p);
        if (publication_payload_read(published, p)) {
            copy_record_made_at(walk, state, argument, made_at, carrier, carrier_fields);
            continue;
        }
        /* A call that lends an argument no binding names returns the
         * storage it reads; the move owner tracks a named one's loan, which
         * a part of a value being made shares as any other part does. A
         * receiver is used again once the method ends, so a later change
         * through the result has to reach its part. */
        ASTNode *callee = semantic_param_publication_callee(walk->ctx, value, p);
        char path[512];
        uint32_t named = 0;
        size_t formal = 0;
        bool settled = false;
        SemanticPublishedValue read = semantic_param_publication_value(walk->ctx, argument);
        if (callee != NULL && !walk->landing_only && read.ok &&
            semantic_default_aggregate_value(walk->ctx, read.type) &&
            (walk->recording_parts || !move_walk_access_path(argument, &named, path, sizeof(path)) ||
                copy_binding_is_receiver(walk, named)) &&
            semantic_param_publication_formal_for_actual(walk->ctx, value, p, &formal) &&
            semantic_default_aggregate_formal_moves_settled(walk->ctx, callee, formal, &settled) && settled &&
            semantic_default_aggregate_formal_lends(walk->ctx, callee, formal)) {
            copy_record_made_at(walk, state, argument, argument, carrier, carrier_fields);
            continue;
        }
        if (callee == NULL &&
            semantic_param_publication_checked_result_relation(walk->ctx, value, p, &depends, &retains) && depends) {
            size_t first = state->count;
            copy_record_made_at(walk, state, argument, permutation && p == 0 ? value : argument,
                carrier, carrier_fields);
            if (publication_clone(published))
                clone_record_parts(walk, state, argument, first, carrier, carrier_fields);
        }
    }
}

void move_walk_copy_record(MoveWalk *walk, MoveState *state, ASTNode *value, uint32_t carrier,
    const char *carrier_fields)
{
    copy_record_made_at(walk, state, value, value, carrier, carrier_fields);
}

void move_walk_copy_record_at(MoveWalk *walk, MoveState *state, ASTNode *value, ASTNode *made_at, uint32_t carrier)
{
    copy_record_made_at(walk, state, value, made_at, carrier, "");
}

/* A change through a copy reaches the copied path's storage. A loan taken
 * from that path still holds the storage, and no later use of the path
 * need follow to refuse it: the loan's owner changed, so the change is
 * refused now and the next analysis copies the loan where it is made
 * (2026-10-22_copy_changed_under_a_loan_is_copied). The result of the call
 * that makes the change is no such loan: storage the callee reads through
 * two by-value arguments was copied for one of them. */
static void copy_changed_under_loan(MoveWalk *walk, const MoveState *state, const ASTNode *path,
    const MovedPath *copy, uint32_t binding, const char *fields)
{
    for (size_t l = 0; l < state->count; l++) {
        const MovedPath *loan = &state->rows[l];
        if (loan->carrier != 0 || loan->callee == NULL || loan->lending_call == NULL || loan->binding != binding ||
            loan->lending_call == walk->changing_call ||
            !(move_walk_path_contains(loan->fields, fields) || move_walk_path_contains(fields, loan->fields))) continue;
        if (!semantic_loan_copy_landing_select(walk->ctx, loan->lending_call)) walk->failed = true;
        const ASTNode *root = path;
        while (root != NULL && (root->type == AST_MEMBER_ACCESS || root->type == AST_ARRAY_ACCESS))
            root = root->type == AST_MEMBER_ACCESS ? ast_member_object(root) : ast_array_access_array(root);
        const char *name = root != NULL && root->type == AST_IDENTIFIER ? ast_identifier_name(root) : NULL;
        if (move_walk_reported_once(walk, path))
            semantic_error_with_hints(walk->ctx, PGY_CODE_SEM_MOVE_FROM_RELEASED, PGY_CAUSE_MOVE_FROM_RELEASED,
                PGY_FIX_RECLAIM_OR_TRACE_EARLIER_MOVE, (ASTNode *)path,
                "'%s' changes storage that the result of '%s' on line %u still holds.\n"
                "Reason:\n"
                "- '%s' copies, on line %u, a value that call lent from\n"
                "- a copy shares the storage it holds, so the change may leave that result reading freed storage\n"
                "Fix:\n"
                "- change a fresh copy instead\n"
                "- or finish using that result before the change",
                name != NULL ? name : "value", loan->callee, loan->lending_call->line,
                name != NULL ? name : "value", copy->lending_call != NULL ? copy->lending_call->line : 0);
        return;
    }
}

void move_walk_copy_changed(MoveWalk *walk, MoveState *state,
    const ASTNode *path, bool copy_on_reuse)
{
    char fields[512];
    uint32_t binding = 0;
    if (walk->failed || !move_walk_access_path(path, &binding, fields, sizeof(fields))) return;
    move_walk_copy_changed_at(walk, state, path, binding, fields,
        copy_on_reuse);
}

void move_walk_copy_slots_changed(MoveWalk *walk, MoveState *state, const ASTNode *path)
{
    char fields[512];
    uint32_t binding = 0;
    if (walk->failed || !move_walk_access_path(path, &binding, fields, sizeof(fields))) return;
    copy_changed_at(walk, state, path, binding, fields, false, walk->ctx);
}

/* An inout callee changes a struct argument only in the fields whose paths
 * its formal does not preserve; any other argument changes whole. */
void move_walk_copy_inout_changed(MoveWalk *walk, MoveState *state, const ASTNode *arg, ASTNode *callee,
    size_t formal)
{
    char fields[512], path[512];
    uint32_t binding = 0;
    SemanticPublishedValue value = semantic_param_publication_value(walk->ctx, arg);
    ASTNode *decl = value.ok && !value.meta && value.type != NULL && value.type->kind == TYPE_KIND_CLASS ?
        semantic_host_decl_for_type(walk->ctx, value.type) : NULL;
    if (walk->failed || decl == NULL || decl->type != AST_CLASS_DECL ||
        !move_walk_access_path(arg, &binding, fields, sizeof(fields))) {
        move_walk_copy_changed(walk, state, arg, false);
        return;
    }
    for (size_t i = 0; !walk->failed; i++) {
        const char *name = NULL;
        (void)constructor_decl_field_resolved_type_at(decl, i, &name, walk->ctx);
        if (name == NULL) return;
        if (function_param_flow_field_preservation_failures(walk->ctx, callee, formal, name) == 0) continue;
        if ((size_t)snprintf(path, sizeof(path), "%s.%s", fields, name) >= sizeof(path)) {
            move_walk_copy_changed(walk, state, arg, false);
            return;
        }
        move_walk_copy_changed_at(walk, state, arg, binding, path, false);
    }
}

void move_walk_copy_changed_at(MoveWalk *walk, MoveState *state,
    const ASTNode *path, uint32_t binding, const char *fields,
    bool copy_on_reuse)
{
    copy_changed_at(walk, state, path, binding, fields, copy_on_reuse, NULL);
}

static void copy_changed_at(MoveWalk *walk, MoveState *state, const ASTNode *path, uint32_t binding,
    const char *fields, bool copy_on_reuse, const SemanticContext *slots_changed)
{
    MoveCopyTraversal traversal;
    MoveCopyReach reach;
    MovedPath outward_cause = {0};
    bool has_outward_cause = false;
    /* The call-move owner records an opaque outward escape before it marks
     * the connected shallow copies changed. Preserve that exact cause on
     * every reached copy; otherwise a prior alias is mistaken for an
     * ordinary independently repairable copy and receives an implicit
     * Clone that invents cleanup authority. */
    for (size_t i = 0; i < state->count; i++) {
        const MovedPath *row = &state->rows[i];
        if (row->carrier == 0 && row->outward_borrow_escape
            && row->binding == binding
            && (move_walk_path_contains(row->fields, fields)
                || move_walk_path_contains(fields, row->fields))) {
            outward_cause = *row;
            has_outward_cause = true;
            break;
        }
    }
    if (!move_walk_copy_begin(walk, state, binding, fields, &traversal)) return;
    traversal.slots_changed = slots_changed;
    while (!walk->failed && move_walk_copy_next(&traversal, &reach)) {
        if (reach.copy_row == SIZE_MAX) continue;
        MovedPath copy = state->rows[reach.copy_row];
        if (!walk->landing_only && !reach.from_source)
            copy_changed_under_loan(walk, state, path, &copy, reach.binding, reach.fields);
        if (!move_walk_state_add(walk, state, reach.binding, reach.fields,
                has_outward_cause ? outward_cause.callee : NULL,
                has_outward_cause ? outward_cause.callee_decl : NULL,
                has_outward_cause ? outward_cause.param : NULL,
                reach.landing, 0, NULL, NULL,
                copy_on_reuse, has_outward_cause)) break;
    }
    move_walk_copy_end(&traversal);
}

/* An inout formal or a receiver is the caller's own place, which the caller
 * reads after the call returns. Where a copy of one of its paths changed since, and the
 * path was not assigned since, that place may hold storage the change
 * freed: the exit is refused, and the next analysis copies the path where
 * it was copied when Clone copies it whole. A by-value formal changed
 * through a copy moves the caller's argument instead (its summary), and an
 * own one is not read again. */
void move_walk_copy_inout_at_exit(MoveWalk *walk, const MoveState *state, ASTNode *exit)
{
    for (size_t p = 0; p < ast_func_param_count(walk->routine); p++) {
        const FuncParam *param = ast_func_param(walk->routine, p);
        if (param == NULL || (param->mode != PARAM_MODE_MUT_REF && !copy_reads_receiver(param))) continue;
        for (size_t i = 0; i < state->count; i++) {
            const MovedPath *row = &state->rows[i];
            /* An inout formal is never moved or lent: either is refused
             * where it is made. Its only other rows are copies changed. A
             * receiver's part that moved is used again by the caller. */
            if (row->binding != ast_func_param_stable_id(param) || row->carrier != 0) continue;
            if (row->callee != NULL && copy_reads_receiver(param)) {
                if (row->lending_call == NULL && !row->outward_borrow_escape)
                    (void)refuse_use(walk, row->argument != NULL ? row->argument : exit, row);
                continue;
            }
            if (row->lending_call == NULL) continue;
            if (!semantic_loan_copy_landing_select_carrier(
                    walk->ctx, row->lending_call))
                walk->failed = true;
            if (!move_walk_reported_once(walk, exit)) continue;
            semantic_error_with_hints(walk->ctx, PGY_CODE_SEM_MOVE_FROM_RELEASED, PGY_CAUSE_MOVE_FROM_RELEASED,
                PGY_FIX_RECLAIM_OR_TRACE_EARLIER_MOVE, exit,
                "'%s%s' shares its storage with the copy made on line %u, which changed it, when this function returns.\n"
                "Reason:\n"
                "- %s '%s' is the caller's own place, which the caller reads after the call\n"
                "- the change may have freed the storage that place still holds\n"
                "Fix:\n"
                "- assign the changed copy back to '%s%s' before returning\n"
                "- or change a fresh value instead",
                param->name, row->fields, row->lending_call->line,
                copy_reads_receiver(param) ? "receiver" : "inout parameter", param->name, param->name, row->fields);
        }
    }
}

/* One side of a copy row, `at` a path of the value being replaced, and the
 * other side. */
typedef struct { const char *at, *far; uint32_t far_binding; bool source; } CopySide;
/* Which sides of `row` reach into `fields` of `binding`; how many. */
static size_t copy_sides(const MovedPath *row, uint32_t binding, const char *fields, CopySide sides[2])
{
    size_t count = 0;
    if (row->carrier == 0) return 0;
    if (row->binding == binding && (move_walk_path_contains(fields, row->fields) ||
        move_walk_path_contains(row->fields, fields)))
        sides[count++] = (CopySide){row->fields, row->carrier_fields, row->carrier, true};
    if (row->carrier == binding && (move_walk_path_contains(fields, row->carrier_fields) ||
        move_walk_path_contains(row->carrier_fields, fields)))
        sides[count++] = (CopySide){row->carrier_fields, row->fields, row->binding, false};
    return count;
}

/* Rows `i` and `k`, `i` the older, meet in the replaced value at `a` and `b`:
 * their other sides share storage through it. */
static void copy_join(MoveWalk *walk, MoveState *state, size_t i, size_t k, CopySide a, CopySide b)
{
    /* Two values it was copied from, as in two branches, do not share. */
    if (!a.source && !b.source) return;
    bool below = move_walk_path_contains(a.at, b.at);
    if (!below && !move_walk_path_contains(b.at, a.at)) return;
    char left[512], right[512];
    if ((size_t)snprintf(left, sizeof(left), "%s%s", a.far, below ? b.at + strlen(a.at) : "") >= sizeof(left) ||
        (size_t)snprintf(right, sizeof(right), "%s%s", b.far, below ? "" : a.at + strlen(b.at)) >= sizeof(right)) {
        walk->failed = true;
        return;
    }
    if (a.far_binding == b.far_binding && strcmp(left, right) == 0) return;
    /* The later copy is where one stands: the copy out of the value, or the
     * second of two. A part is bound on every pass, so the other is better. */
    bool first = a.source && !b.source;
    ASTNode *made_at = state->rows[first ? i : k].lending_call;
    if (copy_binds_part(made_at)) made_at = state->rows[first ? k : i].lending_call;
    (void)move_walk_state_add(walk, state, a.far_binding, left, NULL, NULL, NULL, made_at,
        b.far_binding, right, NULL, false, false);
}

void move_walk_copy_join_rows(MoveWalk *walk, MoveState *state, size_t i, size_t k)
{
    CopySide a[2], b[2];
    uint32_t binding = state->rows[i].binding;
    const char *fields = state->rows[i].fields;
    for (size_t side = 0; side < copy_sides(&state->rows[k], binding, fields, b); side++) {
        (void)copy_sides(&state->rows[i], binding, fields, a);
        if (k < i) copy_join(walk, state, k, i, b[side], a[0]);
        else copy_join(walk, state, i, k, a[0], b[side]);
    }
}

void move_walk_copy_join_past(MoveWalk *walk, MoveState *state, uint32_t binding, const char *fields)
{
    CopySide a[2], b[2];
    size_t rows = state->count;
    /* A row between two parts of the value passes on what meets either; each
     * is taken once, since a part can hold the whole. */
    for (size_t i = 0; i < rows; i++) {
        if (copy_sides(&state->rows[i], binding, fields, a) != 2) continue;
        for (size_t k = 0, known = state->count; k < known && !walk->failed; k++) {
            if (copy_sides(&state->rows[k], binding, fields, b) != 1) continue;
            for (size_t side = 0; side < 2; side++) {
                (void)copy_sides(&state->rows[i], binding, fields, a);
                (void)copy_sides(&state->rows[k], binding, fields, b);
                if (k < i) copy_join(walk, state, k, i, b[0], a[side]);
                else copy_join(walk, state, i, k, a[side], b[0]);
            }
        }
    }
    rows = state->count;
    for (size_t i = 0; i < rows; i++) {
        if (copy_sides(&state->rows[i], binding, fields, a) != 1) continue;
        for (size_t k = i + 1; k < rows && !walk->failed; k++) {
            if (copy_sides(&state->rows[i], binding, fields, a) != 1 ||
                copy_sides(&state->rows[k], binding, fields, b) != 1) continue;
            copy_join(walk, state, i, k, a[0], b[0]);
        }
    }
}

void move_walk_copy_hold(MoveWalk *walk, MoveState *state, uint32_t holder, const char *fields)
{
    for (size_t i = 0; i < state->count && !walk->failed;) {
        MovedPath row = state->rows[i];
        bool to = row.carrier == MOVE_NEW_VALUE_HOLDER;
        if (!to && row.binding != MOVE_NEW_VALUE_HOLDER) {
            i++;
            continue;
        }
        char held[512];
        if ((size_t)snprintf(held, sizeof(held), "%s%s", fields, to ? row.carrier_fields : row.fields) >= sizeof(held)) {
            walk->failed = true;
            return;
        }
        if (!move_walk_state_add(walk, state, to ? row.binding : holder, to ? row.fields : held,
            row.callee, row.callee_decl, row.param, row.lending_call, to ? holder : row.carrier,
            to ? held : row.carrier_fields, row.argument, row.copy_on_reuse, row.outward_borrow_escape)) return;
        state_remove_at(state, i);
    }
}

void move_walk_copy_forget(MoveState *state, uint32_t binding)
{
    size_t kept = 0;
    for (size_t i = 0; i < state->count; i++) {
        MovedPath *row = &state->rows[i];
        if (row->binding == binding || row->carrier == binding) {
            if (!state->arena_paths) {
                free(row->fields);
                free(row->carrier_fields);
            }
            continue;
        }
        state->rows[kept++] = *row;
    }
    state->count = kept;
}

void move_walk_copy_rebound(MoveWalk *walk, MoveState *state, uint32_t binding)
{
    move_walk_copy_join_past(walk, state, binding, "");
    move_walk_copy_forget(state, binding);
}
