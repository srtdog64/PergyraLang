#include "default_aggregate_call_move_owner_shared.h"
#include "array_storage_element_lifetime_owner.h"

bool
call_copied(const MoveWalk *walk, const ASTNode *call)
{
    for (size_t i = 0; i < walk->copied_count; i++)
        if (walk->copied[i] == call) return true;
    return false;
}

bool
move_walk_note_copied_argument(MoveWalk *walk, const ASTNode *call)
{
    const ASTNode *argument = semantic_loan_copy_landing_copied_call(
        walk->ctx, call);
    if (argument == NULL) return true;
    if (walk->copied_count == walk->copied_capacity) {
        size_t capacity = walk->copied_capacity == 0
            ? 8 : walk->copied_capacity * 2;
        const ASTNode **grown = realloc(
            walk->copied, capacity * sizeof(*grown));
        if (grown == NULL) { walk->failed = true; return false; }
        walk->copied = grown;
        walk->copied_capacity = capacity;
    }
    walk->copied[walk->copied_count++] = argument;
    return true;
}

static bool
assignment_loan_overlaps(const MoveAssignmentBackingLoan *loan,
                         uint32_t binding, const char *fields)
{
    return loan != NULL && loan->binding == binding
        && (move_walk_path_contains(loan->fields, fields)
            || move_walk_path_contains(fields, loan->fields));
}

MoveAssignmentBackingLoan *
move_walk_assignment_loan_for_path(MoveWalk *walk,
    const MoveState *state, const ASTNode *path,
    MoveAssignmentBackingLoan *loans)
{
    char fields[512];
    uint32_t binding = 0;
    if (loans == NULL
        || !move_walk_access_path(path, &binding, fields, sizeof(fields)))
        return NULL;
    MoveCopyTraversal traversal;
    MoveCopyReach reach;
    if (!move_walk_copy_begin(walk, state, binding, fields, &traversal)) return NULL;
    while (move_walk_copy_next(&traversal, &reach)) {
        for (MoveAssignmentBackingLoan *loan = loans;
             loan != NULL; loan = loan->previous) {
            if (assignment_loan_overlaps(
                    loan, reach.binding, reach.fields)) {
                move_walk_copy_end(&traversal);
                return loan;
            }
        }
    }
    move_walk_copy_end(&traversal);
    return NULL;
}

void
move_walk_refuse_assignment_loan_change(MoveWalk *walk,
    const MoveAssignmentBackingLoan *loan, ASTNode *site)
{
    if (loan == NULL || !move_walk_reported_once(walk, site)) return;
    const ASTNode *root = loan->receiver;
    while (root != NULL
        && (root->type == AST_MEMBER_ACCESS
            || root->type == AST_ARRAY_ACCESS))
        root = root->type == AST_MEMBER_ACCESS
            ? ast_member_object(root) : ast_array_access_array(root);
    char display[512];
    const char *name = root != NULL && root->type == AST_IDENTIFIER
        ? ast_identifier_name(root) : NULL;
    if (name != NULL
        && (size_t)snprintf(display, sizeof(display), "%s%s", name,
               loan->fields) < sizeof(display))
        name = display;
    semantic_error_with_hints(walk->ctx, PGY_CODE_SEM_BORROW_ESCAPE,
        PGY_CAUSE_BORROW_ESCAPE, PGY_FIX_RECLAIM_SOURCE_OR_DROP_VIEW, site,
        "Cannot change '%s' while an indexed assignment keeps its backing address.\n"
        "Reason:\n"
        "- the assignment evaluates its target before its value\n"
        "- this operation may write, grow, release or transfer the same backing before the store\n"
        "Fix:\n"
        "- finish the backing-changing operation before starting the indexed assignment\n"
        "- or compute the index and value first, then perform the indexed store",
        name != NULL ? name : "collection backing");
}

static bool
call_argument_changes_assignment_backing(MoveWalk *walk,
    ASTNode *call, size_t ordinal)
{
    if (!semantic_param_publication_checked_call(walk->ctx, call)
        || !semantic_param_publication_checked_argument(
            walk->ctx, call, ordinal))
        return true;
    if (semantic_stdlib_collection_argument_mutates_storage(call, ordinal))
        return true;
    SemanticPublishedValue argument = semantic_param_publication_value(
        walk->ctx, ast_call_argument(call, ordinal));
    if (!argument.ok || argument.meta) return true;
    if (type_equals(argument.type, TYPE_STRING)
        || semantic_classify_ownership_type(argument.type, walk->ctx)
            == OWNERSHIP_TYPE_COPY_ONLY)
        return false;
    /* A struct constructor reads its arguments into the value it makes. */
    if (semantic_param_publication_nominal_result_complete(walk->ctx, call)
        && semantic_classify_ownership_type(argument.type, walk->ctx)
            != OWNERSHIP_TYPE_MOVE_ONLY)
        return false;
    uint32_t kind = 0;
    if (ast_call_semantic_callee_builtin_kind(call, &kind)
        && kind == BUILTIN_CLONE)
        return false;
    ASTNode *callee = NULL;
    size_t formal = 0;
    bool body_call = false;
    if (!semantic_param_publication_body_actual_current(walk->ctx,
            walk->routine, call, ordinal, &body_call, &callee, &formal))
        return true;
    if (!body_call)
        return !semantic_param_publication_argument_borrowed_for_call(
            walk->ctx, call, ordinal);
    FuncParam *param = ast_func_param(callee, formal);
    if (param == NULL) return true;
    unsigned summary = function_param_flow_summary_for_call(
        &(SlotFunctionLookup){walk->ctx, walk->ctx->program_root},
        call, ordinal);
    unsigned changes = SLOT_PARAM_SUMMARY_WRITE | SLOT_PARAM_SUMMARY_RELEASE
        | SLOT_PARAM_SUMMARY_RETURN_ESCAPE | SLOT_PARAM_SUMMARY_CALL_ESCAPE
        | SLOT_PARAM_SUMMARY_CHANNEL_ESCAPE;
    if (param->mode == PARAM_MODE_MUT_REF || param->mode == PARAM_MODE_OWN
        || (summary & changes) != 0)
        return true;
    return type_is_constructed_named(argument.type, "Array")
        && !function_param_flow_preserves_array_storage(
            walk->ctx, callee, formal);
}

void
move_walk_check_assignment_loan_call(MoveWalk *walk,
    const MoveState *state, ASTNode *call)
{
    if (walk->assignment_loan == NULL) return;
    for (size_t p = 0; p < ast_call_arg_count(call); p++) {
        ASTNode *argument = ast_call_argument(call, p);
        MoveAssignmentBackingLoan *loan = move_walk_assignment_loan_for_path(
            walk, state, argument, walk->assignment_loan);
        if (walk->failed) return;
        if (loan != NULL
            && call_argument_changes_assignment_backing(walk, call, p))
            move_walk_refuse_assignment_loan_change(walk, loan, argument);
    }
}

ParamMode
routine_param_mode(const ASTNode *routine, uint32_t binding, bool *found)
{
    *found = false;
    for (size_t p = 0;
         routine != NULL && p < ast_func_param_count(routine); p++) {
        FuncParam *param = ast_func_param(routine, p);
        if (param != NULL
            && ast_func_param_stable_id(param) == binding) {
            *found = true;
            return param->mode;
        }
    }
    return PARAM_MODE_DEFAULT;
}

/* Copy landing reads the publication-owned prepared flow generation. It never
 * opens a per-local demand: that would make program traversal order another
 * summary owner and can expand one recursive closure past its fixed budget.
 * Unknown or failed facts remain false and preserve the borrow refusal. */
const ASTNode *
local_ref_carrier_for_move_landing(MoveWalk *walk, const ASTNode *argument,
    bool parameter)
{
    /* Do not open the routine's parameter-flow demand merely because an own
     * call has an aggregate expression.  Only a named local can be the
     * immutable carrier whose initializer is eligible for this landing.  In
     * particular, probing constructor/call expressions here can poison an
     * otherwise independent fail-closed summary and suppress its later exact
     * borrow diagnostic. */
    if (walk == NULL || !walk->landing_only || parameter || argument == NULL ||
        argument->type != AST_IDENTIFIER)
        return NULL;
    return function_param_flow_local_ref_carrier_copy_source_current(
        walk->ctx, walk->routine, argument);
}

/* A default struct formal may move storage from only some top-level fields.
 * The parameter-flow field verdict is the existing authority for that split;
 * keeping one whole-value move here would discard it and falsely consume
 * preserved sibling fields.  Own formals remain whole-value transfers. */
bool
record_default_struct_field_moves(MoveWalk *walk, MoveState *state,
    ASTNode *argument, ASTNode *callee, size_t formal,
    const char *callee_name, const char *param_name, ASTNode *call,
    bool lends, bool copy_on_reuse, bool outward_borrow_escape)
{
    SemanticPublishedValue value = semantic_param_publication_value(
        walk->ctx, argument);
    ASTNode *decl = value.ok && !value.meta && value.type != NULL
        && value.type->kind == TYPE_KIND_CLASS
        ? semantic_host_decl_for_type(walk->ctx, value.type) : NULL;
    char root[512], path[512];
    uint32_t binding = 0;
    if (decl == NULL || decl->type != AST_CLASS_DECL
        || !move_walk_access_path(argument, &binding, root, sizeof(root)))
        return false;

    size_t moved_fields = 0;
    for (size_t i = 0; ; i++) {
        const char *name = NULL;
        Type *field_type = constructor_decl_field_resolved_type_at(
            decl, i, &name, walk->ctx);
        if (name == NULL) break;
        if (!semantic_default_aggregate_value(walk->ctx, field_type))
            continue;
        if (function_param_flow_field_preservation_failures(
                walk->ctx, callee, formal, name) == 0)
            continue;
        if ((size_t)snprintf(path, sizeof(path), "%s.%s", root, name)
            >= sizeof(path))
            return false;
        moved_fields++;
    }
    /* Zero moved fields is a complete answer for a value with no backing.
     * Falling back to a whole-value move would invent shared storage. */
    if (moved_fields == 0)
        return semantic_array_storage_plain_element(value.type, walk->ctx);

    for (size_t i = 0; !walk->failed; i++) {
        const char *name = NULL;
        Type *field_type = constructor_decl_field_resolved_type_at(
            decl, i, &name, walk->ctx);
        if (name == NULL) break;
        if (!semantic_default_aggregate_value(walk->ctx, field_type))
            continue;
        if (function_param_flow_field_preservation_failures(
                walk->ctx, callee, formal, name) == 0)
            continue;
        if ((size_t)snprintf(path, sizeof(path), "%s.%s", root, name)
            >= sizeof(path)) {
            walk->failed = true;
            break;
        }
        /* A callee that writes the field (a local copy of it grows and is
         * handed back) does not lend it: the call moves the field, and the
         * storage every other copy of it names changed. */
        bool field_lends = lends
            && !function_param_flow_field_written(walk->ctx, callee, formal, name);
        if (!move_walk_state_add(walk, state, binding, path,
                callee_name, callee, param_name, field_lends ? call : NULL, 0,
                NULL, argument, copy_on_reuse, outward_borrow_escape))
            break;
        if (!field_lends)
            move_walk_copy_changed_at(walk, state, argument, binding,
                path, copy_on_reuse);
    }
    return true;
}
