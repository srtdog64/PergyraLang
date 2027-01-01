#include "default_aggregate_call_move_owner_shared.h"
#include "array_storage_element_lifetime_owner.h"

/* An argument no binding names may still read storage a binding holds, as
 * MapGet(m, k) or Bag(1, xs) does. A callee that keeps, changes or releases
 * it does so to that binding's storage: the binding is refused at its next
 * use, and the next analysis copies the argument. */
static void
unnamed_argument_moves(MoveWalk *walk, MoveState *state, ASTNode *call,
                       size_t ordinal)
{
    ASTNode *callee = NULL;
    ASTNode *argument = ast_call_argument(call, ordinal);
    size_t formal = 0;
    bool body_call = false, settled = false;
    SemanticPublishedValue value = semantic_param_publication_value(
        walk->ctx, argument);
    if (walk->landing_only || !value.ok || value.meta
        || !semantic_default_aggregate_value(walk->ctx, value.type)
        || !semantic_param_publication_body_actual_current(walk->ctx,
            walk->routine, call, ordinal, &body_call, &callee, &formal)
        || !body_call
        || !semantic_default_aggregate_formal_moves_settled(walk->ctx,
            callee, formal, &settled))
        return;
    walk->changing_call = ast_func_param(callee, formal)->mode
        == PARAM_MODE_DEFAULT ? call : NULL;
    move_walk_copy_record(walk, state, argument, MOVE_NEW_VALUE_HOLDER, "");
    move_walk_copy_inside_distinct(walk, state, MOVE_NEW_VALUE_HOLDER, "",
        call);
    if (!settled
        || !semantic_default_aggregate_formal_lends(walk->ctx, callee, formal))
        move_walk_copy_changed_at(walk, state, argument,
            MOVE_NEW_VALUE_HOLDER, "", false);
    move_walk_copy_forget(state, MOVE_NEW_VALUE_HOLDER);
}

/* A callee that keeps the Array's descriptor where it is may still put the
 * text of an element in its result, as `Row(xs[0])` does. A set or pop frees
 * such a text, here or in a routine that takes the Array `inout`, and no
 * element ownership fact refuses the call for an `inout` formal or for a
 * local that another routine changes. The result is a loan of the Array: it
 * is admitted while the loan proof holds, and the next analysis copies it
 * otherwise. */
static void
inout_string_elements_lent(MoveWalk *walk, ASTNode *call, ASTNode *argument,
    const Type *type, uint32_t binding, const char *fields, ASTNode *callee, size_t formal)
{
    SemanticPublishedValue result = semantic_param_publication_value(walk->ctx, call);
    /* A callee copies the element it returns as a String. One it returns in
     * an Option is a copy only where the callee builds that Option itself,
     * and its element summary then has no failure. */
    if (!result.ok || type_equals(result.type, TYPE_STRING)
        /* Neither a result nor an output can hold the text. */
        || semantic_param_publication_routine_return_dependency_is_scalar(walk->ctx, callee)
        || !type_is_constructed_named(type, "Array")
        || !type_equals(type_get_constructed_arg(type, 0), TYPE_STRING)
        || (function_param_flow_array_preservation_failures(walk->ctx, callee, formal)
            & FUNCTION_PARAM_ARRAY_ELEMENTS_UNPROVED) == 0
        || call_copied(walk, call))
        return;
    const char *callee_name = ast_declaration_name(callee) != NULL
        ? ast_declaration_name(callee) : "callee";
    const FuncParam *param = ast_func_param(callee, formal);
    if (walk->landing_only) {
        move_walk_prepare_lent_argument(walk, binding, fields, callee_name,
            param->name != NULL ? param->name : "parameter", call, argument);
        return;
    }
    FunctionParamFlowLoanFailure failure = {0};
    if (!function_param_flow_lent_argument_admitted(walk->ctx, walk->routine, call,
            argument, binding, &failure) && move_walk_reported_once(walk, argument))
        semantic_error_with_hints(walk->ctx, PGY_CODE_SEM_BORROW_ESCAPE,
            PGY_CAUSE_BORROW_ESCAPE, PGY_FIX_USE_MOVE_OR_RETAIN_BINDING, argument,
            "The result of '%s' holds the text of an element that is released while the result is used",
            callee_name);
}

void
move_walk_apply_call_moves(MoveWalk *walk, MoveState *state, ASTNode *call)
{
    for (size_t p = 0; p < ast_call_arg_count(call); p++) {
        ASTNode *arg = ast_call_argument(call, p);
        char fields[512];
        uint32_t binding = 0;
        if (!move_walk_access_path(arg, &binding, fields, sizeof(fields))) {
            unnamed_argument_moves(walk, state, call, p);
            continue;
        }
        SemanticPublishedValue value = semantic_param_publication_value(
            walk->ctx, arg);
        /* A value of a type parameter may hold storage at every instance,
         * so a call that moves it moves it here too (2026-11-16 user
         * decision on generic formals); a later use needs a whole Clone,
         * which an opaque type has not. */
        if (!value.ok || value.meta
            || (!semantic_default_aggregate_value(walk->ctx, value.type)
                && value.type->kind != TYPE_KIND_GENERIC))
            continue;
        ASTNode *callee = NULL;
        size_t formal = 0;
        bool body_call = false;
        if (!semantic_param_publication_body_actual_current(walk->ctx,
                walk->routine, call, p, &body_call, &callee, &formal)) {
            if (!walk->ctx->has_error) {
                const ASTNode *target = ast_call_callee(call);
                const char *name = target != NULL && target->type == AST_IDENTIFIER
                    ? ast_identifier_name(target)
                    : target != NULL && target->type == AST_MEMBER_ACCESS
                        ? ast_member_name(target) : NULL;
                semantic_error(walk->ctx, call,
                    "Default aggregate move check requires a current body-call argument fact for '%s'",
                    name != NULL ? name : "call");
                walk->failed = true;
            }
            return;
        }
        if (!body_call)
            continue;
        FuncParam *param = ast_func_param(callee, formal);
        if (param == NULL) continue;
        bool parameter = false;
        ParamMode mode = routine_param_mode(
            walk->routine, binding, &parameter);
        bool prepublication_ref_loan = parameter && mode == PARAM_MODE_REF;
        const ASTNode *local_ref_carrier =
            (param->mode == PARAM_MODE_OWN ||
                param->mode == PARAM_MODE_DEFAULT)
            ? local_ref_carrier_for_move_landing(walk, arg, parameter)
            : NULL;
        bool prepublication_inout_move = parameter
            && mode == PARAM_MODE_MUT_REF
            && fields[0] == '\0'
            && param->mode == PARAM_MODE_DEFAULT;
        /* Do not demand unrelated default-call summaries for borrowed
         * parameters in the early consumer. A named local is different: it
         * is the caller-owned value on which the ordinary moved-then-used
         * rule must select a Clone before downstream storage finalization. */
        if (walk->landing_only && param->mode != PARAM_MODE_OWN
            && param->mode == PARAM_MODE_DEFAULT && !prepublication_ref_loan)
            prepublication_ref_loan =
                function_param_flow_value_borrows_ref_formal_current(
                    walk->ctx, walk->routine, arg);
        if (walk->landing_only && param->mode != PARAM_MODE_OWN
            && !(param->mode == PARAM_MODE_DEFAULT
                && (prepublication_ref_loan
                    || prepublication_inout_move
                    || !parameter)))
            continue;
        walk->changing_call = param->mode == PARAM_MODE_DEFAULT ? call : NULL;
        /* The callee tells the parts of what it may change or keep apart. */
        if (!walk->landing_only
            && (param->mode == PARAM_MODE_MUT_REF
                ? function_param_flow_array_preservation_failures(
                    walk->ctx, callee, formal) != 0
                : semantic_default_aggregate_formal_moves(
                    walk->ctx, callee, formal)))
            move_walk_copy_inside_distinct(walk, state, binding, fields,
                call);
        /* An inout aggregate changes only the fields its summary says it
         * writes.  Preserve sibling fields instead of turning a field-local
         * mutation into a whole-value storage change. */
        if (!walk->landing_only && param->mode == PARAM_MODE_MUT_REF
            && function_param_flow_array_preservation_failures(
                walk->ctx, callee, formal) != 0)
            move_walk_copy_inout_changed(
                walk, state, arg, callee, formal);
        if (!semantic_default_aggregate_formal_moves(
                walk->ctx, callee, formal)) {
            if (prepublication_inout_move
                || (!parameter && fields[0] == '\0'
                    && param->mode == PARAM_MODE_DEFAULT))
                inout_string_elements_lent(walk, call, arg, value.type,
                    binding, fields, callee, formal);
            continue;
        }
        bool lends = semantic_default_aggregate_formal_lends(
            walk->ctx, callee, formal);
        SlotFunctionLookup flow_lookup = {
            walk->ctx, walk->ctx->program_root};
        FunctionParamFlowSummaryStore *flow_store =
            function_param_flow_store_get(&flow_lookup);
        bool exact_owned_restore = lends &&
            param->mode == PARAM_MODE_DEFAULT &&
            (!parameter || mode == PARAM_MODE_DEFAULT ||
                mode == PARAM_MODE_OWN) &&
            flow_store != NULL &&
            function_param_flow_call_result_restores_actual_current(
                flow_store, walk->routine, call, p);
        /* Copying the actual does not turn an opaque call/channel escape
         * into an owned transfer. Keep that fail-closed boundary for the
         * complete checker; only a bounded return/write/release move can be
         * repaired by the local moved-then-used landing. */
        unsigned outward_effects = SLOT_PARAM_SUMMARY_NONE;
        bool outward_current = flow_store != NULL
            && function_param_flow_formal_outward_effects_current(
                flow_store, callee, formal, &outward_effects);
        bool borrow_handoff = param->mode == PARAM_MODE_DEFAULT
            && semantic_default_aggregate_formal_borrow_handoff(
                walk->ctx, callee, formal);
        if ((walk->landing_only || walk->planning_only) && !parameter
            && param->mode == PARAM_MODE_DEFAULT
            && (!outward_current || borrow_handoff))
            continue;
        /* A local aggregate can be only a carrier of a ref formal's backing.
         * Its last use is not an ownership transfer: handing that carrier to
         * an own formal, or to a default formal that consumes rather than
         * returns it, would let the caller's storage escape.  The backing
         * frame owns that provenance, and the immutable local definition is
         * the only place a Clone can make the later named handoff independent.
         * A direct ref argument and a lending default formal are deliberately
         * excluded because neither is a new ownership boundary. */
        if (walk->landing_only &&
            (param->mode == PARAM_MODE_OWN ||
                (param->mode == PARAM_MODE_DEFAULT && !lends)) &&
            local_ref_carrier != NULL &&
            semantic_loan_copy_landing_carrier_copies(
                walk->ctx, local_ref_carrier)) {
            if (!semantic_loan_copy_landing_select_carrier(
                    walk->ctx, local_ref_carrier))
                walk->failed = true;
            continue;
        }
        if (walk->landing_only && param->mode == PARAM_MODE_OWN &&
            local_ref_carrier != NULL) {
            FunctionParamFlowLoanEscapes copies = {0};
            if (function_param_flow_local_ref_copy_cut_current(walk->ctx,
                    walk->routine, arg, &copies)) {
                for (size_t c = 0; c < copies.count; c++)
                    if (!semantic_loan_copy_landing_select_carrier(
                            walk->ctx, copies.at[c]))
                        walk->failed = true;
                continue;
            }
        }
        /* Automatic copy-on-reuse belongs only to the default aggregate
         * value contract. An explicit `own` formal is an authority transfer;
         * inserting Clone at that boundary would both change the contract
         * and violate the named-value boundary. A later use takes the call
         * hand-off rule's used-again action for the edge's outward class
         * (not current: Unproved; a call or channel escape alone: Keep
         * only; lending: Return only): a whole Clone, a loan with its copy
         * ladder, or a refusal (native divergence rows refuse Keep only and
         * Unproved). */
        PgyCallHandoffAction reuse = pgy_call_handoff_action_for_kind(
            !outward_current ? PGY_CALL_HANDOFF_KIND_UNPROVED
                : borrow_handoff ? PGY_CALL_HANDOFF_KIND_KEEP_ONLY
                : lends ? PGY_CALL_HANDOFF_KIND_RETURN_ONLY
                : PGY_CALL_HANDOFF_KIND_MOVING,
            !parameter ? PGY_CALL_HANDOFF_ORIGIN_LOCAL
                : mode == PARAM_MODE_DEFAULT || mode == PARAM_MODE_OWN
                    ? PGY_CALL_HANDOFF_ORIGIN_CALLER_FORMAL
                    : PGY_CALL_HANDOFF_ORIGIN_BORROWED,
            PGY_CALL_HANDOFF_LATER_USED_AGAIN, PGY_CALL_HANDOFF_CONTEXT_SYNC,
            PGY_CALL_HANDOFF_ELEMENTS_AS_GIVEN,
            PGY_CALL_HANDOFF_NATIVE_ROW_DIVERGENCES);
        bool copy_on_reuse = param->mode == PARAM_MODE_DEFAULT
            && (reuse == PGY_CALL_HANDOFF_ACTION_CLONE_ARGUMENT
                || reuse == PGY_CALL_HANDOFF_ACTION_LOAN_TO_RESULT);
        bool outward_borrow_escape = param->mode == PARAM_MODE_DEFAULT
            && reuse == PGY_CALL_HANDOFF_ACTION_REFUSE;
        const char *callee_name = ast_declaration_name(callee) != NULL
            ? ast_declaration_name(callee) : "callee";
        const char *param_name = param != NULL && param->name != NULL
            ? param->name : "parameter";
        /* A true call/channel escape is owned by the parameter-flow summary.
         * A borrowed caller carries that fact outward; treating it as a local
         * move here would either invent a copy or refuse the handoff before
         * the actual later mutation/drop that makes it unsafe. */
        if (parameter && mode != PARAM_MODE_DEFAULT &&
            mode != PARAM_MODE_OWN &&
            semantic_default_aggregate_formal_borrow_handoff(
                walk->ctx, callee, formal))
            continue;
        /* A whole inout place handed to a consuming default formal follows
         * the ordinary move rule: a later use selects an independent Clone,
         * but a last use transfers without one.  A lending formal is handled
         * below by the same sparse-loan proof as an inout member; recording
         * it as a move would make the exit checker invent a storage change. */
        if (prepublication_inout_move && !lends) {
            unsigned summary = function_param_flow_summary_for_param(
                walk->ctx, callee, formal);
            const unsigned escapes = SLOT_PARAM_SUMMARY_RETURN_ESCAPE
                | SLOT_PARAM_SUMMARY_CALL_ESCAPE
                | SLOT_PARAM_SUMMARY_CHANNEL_ESCAPE;
            if (walk->landing_only
                && (summary & escapes) == SLOT_PARAM_SUMMARY_RETURN_ESCAPE) {
                if (!semantic_loan_copy_landing_select_carrier(
                        walk->ctx, arg))
                    walk->failed = true;
                continue;
            }
            if (!move_walk_state_add(walk, state, binding, fields,
                    callee_name, callee, param_name, NULL, 0,
                    NULL, arg, copy_on_reuse, outward_borrow_escape))
                return;
            move_walk_copy_changed(walk, state, arg, copy_on_reuse);
            continue;
        }
        /* Before publication, ordinary default-mode moves still belong to
         * the complete move checker. Pull forward only explicit-own copy
         * repair and read-and-return loans; otherwise an opaque retaining
         * call could be rewritten into a copy and erase its required
         * escaped-storage refusal. */
        if (walk->landing_only && parameter
            && param->mode != PARAM_MODE_OWN && !lends
            && !prepublication_inout_move)
            continue;
        if (parameter && mode == PARAM_MODE_REF && lends
            && !exact_owned_restore) {
            /* A direct ref formal is borrowed authority, not a caller-owned
             * value on which automatic copy-on-reuse may establish a new
             * transfer when the callee changes its backing.  A true lending
             * call that preserves the backing may still use the existing
             * sparse-loan proof and copy its returned carrier independently.
             * An exact immutable local carrier of a ref formal remains
             * handled by the local-carrier copy-cut owner above. */
            /* Returning a scalar element may make element preservation
             * unproved without changing the aggregate's backing descriptor.
             * A direct ref may lend that scalar through the existing sparse
             * loan proof.  Structural growth remains refused: it withdraws
             * descriptor preservation, as AddBlock(ref_rows) does. */
            unsigned preservation_failures =
                function_param_flow_array_preservation_failures(
                    walk->ctx, callee, formal);
            bool preserves_backing =
                (preservation_failures &
                    FUNCTION_PARAM_ARRAY_DESCRIPTOR_UNPROVED) == 0;
            if (walk->landing_only && preserves_backing) {
                move_walk_prepare_lent_argument(walk, binding, fields,
                    callee_name, param_name, call, arg);
                continue;
            }
            if (walk->landing_only)
                continue;
            if (preserves_backing)
                continue;
        } else if (walk->landing_only && prepublication_ref_loan && lends
            && !exact_owned_restore) {
            move_walk_prepare_lent_argument(walk, binding, fields,
                callee_name, param_name, call, arg);
            continue;
        }
        /* An inout place may be handed through a read-and-return default
         * formal without a deep Clone when the sparse loan owner proves the
         * result is restored and no overlapping owner changes while it is
         * away.  This applies to both the whole formal and an exact member.
         * The landing pass still selects a copy when that proof needs one;
         * the final pass admits only the fully proved loan. */
        bool inout_loan = parameter && mode == PARAM_MODE_MUT_REF && lends;
        if (inout_loan) {
            if (walk->landing_only) {
                move_walk_prepare_lent_argument(walk, binding, fields,
                    callee_name, param_name, call, arg);
                continue;
            }
            FunctionParamFlowLoanFailure failure = {0};
            if (function_param_flow_lent_argument_admitted(walk->ctx,
                    walk->routine, call, arg, binding, &failure))
                continue;
        }
        if (parameter && mode != PARAM_MODE_DEFAULT
            && mode != PARAM_MODE_OWN) {
            /* A non-returning move of borrowed storage cannot be repaired by
             * copying: it would either transfer an opaque borrow or discard
             * an inout mutation. Only the read-and-return case above has a
             * restoration proof and may select an independent copy. */
            if (lends && !semantic_loan_copy_landing_select_carrier(
                    walk->ctx, arg))
                walk->failed = true;
            if (move_walk_reported_once(walk, arg))
                semantic_error_with_hints(walk->ctx,
                    PGY_CODE_SEM_BORROW_ESCAPE,
                    PGY_CAUSE_BORROW_ESCAPE,
                    PGY_FIX_CHANGE_REF_TO_OWN_OR_STOP_ESCAPE, arg,
                    "Borrowed parameter storage cannot be moved into '%s'.\n"
                    "Reason:\n"
                    "- parameter '%s' of '%s' changes or returns the storage it receives\n"
                    "- this function only borrows the argument from its own caller\n"
                    "Fix:\n"
                    "- take the parameter by value instead of ref or inout\n"
                    "- or pass a fresh value to the call",
                    callee_name, param_name, callee_name);
            continue;
        }
        if (lends && call_copied(walk, call)) continue;
        /* A local or by-value owner at its last use moves into a lending
         * call without a copy.  The landing pass must still retain that
         * move row: if the source is used later, this owner is the one that
         * selects the independent argument Clone before array-storage
         * finalization consumes the call summary.  An ordinary local's true
         * last use still adds no copy. */
        if (param->mode == PARAM_MODE_DEFAULT
            && record_default_struct_field_moves(
                walk, state, arg, callee, formal, callee_name,
                param_name, call, lends, copy_on_reuse,
                outward_borrow_escape))
            continue;
        if (!move_walk_state_add(walk, state, binding, fields,
                callee_name, callee, param_name, lends ? call : NULL, 0,
                NULL, arg, copy_on_reuse, outward_borrow_escape))
            return;
        if (!lends)
            move_walk_copy_changed(
                walk, state, arg, copy_on_reuse);
    }
}

void
move_walk_apply_constructor_moves(MoveWalk *walk, MoveState *state,
                                  ASTNode *call)
{
    PublishedNode *published = publication_result_current(walk->ctx, call);
    const SemanticNominalResultSnapshot *snapshot = published != NULL
        ? published->nominal_result : NULL;
    if (snapshot == NULL
        || !semantic_nominal_result_snapshot_current(
            walk->ctx, call, snapshot)
        || snapshot->field_count != ast_call_arg_count(call))
        return;

    /* The first type-check pass can see a direct ref argument, but it cannot
     * yet know that an immutable local carries exactly one ref formal's
     * backing.  The sealed backing frames own that later fact.  When this
     * nominal result leaves only through the routine return, copy the local
     * at its definition so the returned owner is independent.  Results that
     * stay in the routine are left alone, and an unsupported Clone keeps the
     * ordinary fail-closed escape diagnostic in the final pass. */
    if (walk->landing_only) {
        bool has_local_ref_carrier = false;
        for (size_t p = 0; p < snapshot->field_count; p++) {
            ASTNode *argument = ast_call_argument(call, p);
            if (function_param_flow_local_ref_carrier_copy_source_current(
                    walk->ctx, walk->routine, argument) != NULL) {
                has_local_ref_carrier = true;
                break;
            }
        }
        /* The return-flow query can select the exact copy boundary for a
         * carrier.  Do not run that mutating query for an unrelated nominal
         * value: in particular, a copy-only constructor stored by ArraySet
         * owns no carrier and needs no landing. */
        if (has_local_ref_carrier
            && function_param_flow_call_result_returns_current(
                walk->ctx, walk->routine, call)) {
            for (size_t p = 0; p < snapshot->field_count; p++) {
                ASTNode *argument = ast_call_argument(call, p);
                const ASTNode *copy =
                    function_param_flow_local_ref_carrier_copy_source_current(
                        walk->ctx, walk->routine, argument);
                if (copy != NULL &&
                    !semantic_loan_copy_landing_select_carrier(
                        walk->ctx, copy)) {
                    walk->failed = true;
                    return;
                }
            }
        }
    }
    const char *constructor = snapshot->decl_name != NULL
        ? snapshot->decl_name : "constructor";
    for (size_t p = 0; p < snapshot->field_count; p++) {
        const SemanticNominalResultField *field = &snapshot->fields[p];
        ASTNode *argument = ast_call_argument(call, p);
        char path[512];
        uint32_t binding = 0;
        bool owned_elements = field->string_array_elements.owned
            || (walk->landing_only
                && move_walk_copy_restored_argument(walk, argument));
        if (!field->string_array_elements_present
            || !owned_elements
            || !semantic_collection_owned_member_constructor_source(
                argument, walk->ctx)
            || !move_walk_access_path(
                argument, &binding, path, sizeof(path)))
            continue;
        /* A copy selected earlier in this walk is the constructor's fresh
         * field storage in the next landed analysis.  Do not reintroduce a
         * move of the original path; later constructor sites can then be
         * judged in this same sealed generation. */
        if (walk->landing_only
            && semantic_loan_copy_landing_selected(
                walk->ctx, argument))
            continue;
        if (!move_walk_state_add(walk, state, binding, path,
                constructor, NULL,
                field->field_name != NULL ? field->field_name : "field",
                NULL, 0, NULL, argument, true, false))
            return;
    }
}

/* Every argument is evaluated before the callee runs. A nested call in
 * argument `later` that moves (not lends) storage an earlier argument names
 * - a callee that grows a copy of that field and hands it back - frees the
 * storage the earlier argument hands the callee. */
bool
move_walk_reject_argument_moved_by_later(MoveWalk *walk, const MoveState *state,
    ASTNode *call, size_t later, size_t moves_before)
{
    for (size_t r = moves_before; r < state->count; r++) {
        const MovedPath *row = &state->rows[r];
        if (row->lending_call != NULL)
            continue;
        for (size_t earlier = 0; earlier < later; earlier++) {
            ASTNode *argument = ast_call_argument(call, earlier);
            uint32_t binding = 0;
            char fields[512];
            if (!move_walk_access_path(argument, &binding, fields, sizeof(fields))
                || binding != row->binding
                || (!move_walk_path_contains(fields, row->fields)
                    && !move_walk_path_contains(row->fields, fields)))
                continue;
            /* The changed path lies below the argument: a callee formal that
             * never touches that top-level field is not reached by it. */
            size_t length = strlen(fields);
            if (strncmp(row->fields, fields, length) == 0 && row->fields[length] == '.') {
                char field[256];
                const char *start = row->fields + length + 1;
                size_t n = strcspn(start, ".");
                ASTNode *callee = NULL;
                size_t formal = 0;
                bool body_call = false;
                if (n < sizeof(field)
                    && semantic_param_publication_body_actual_current(walk->ctx,
                        walk->routine, call, earlier, &body_call, &callee, &formal)
                    && body_call && callee != NULL) {
                    memcpy(field, start, n);
                    field[n] = '\0';
                    if (!function_param_flow_field_touched(walk->ctx, callee, formal, field))
                        continue;
                }
            }
            if (move_walk_reported_once(walk, argument))
                semantic_error_with_hints(walk->ctx,
                    PGY_CODE_SEM_BORROW_ESCAPE, PGY_CAUSE_BORROW_ESCAPE,
                    PGY_FIX_USE_MOVE_OR_RETAIN_BINDING, argument,
                    "Argument %zu is passed to this call and changed by argument %zu of the same call.\n"
                    "Reason:\n"
                    "- every argument is evaluated before the callee runs\n"
                    "- the later argument's call grows or takes the storage this argument hands the callee\n"
                    "Fix:\n"
                    "- evaluate the changing call in a statement before this call\n"
                    "- or pass an independent Clone",
                    earlier + 1, later + 1);
            walk->failed = true;
            return false;
        }
    }
    return true;
}

bool
move_walk_reject_overlapping_moving_arguments(MoveWalk *walk,
                                              ASTNode *call)
{
    for (size_t moving = 0; moving < ast_call_arg_count(call); moving++) {
        ASTNode *moving_argument = ast_call_argument(call, moving);
        SemanticPublishedValue moving_value =
            semantic_param_publication_value(walk->ctx, moving_argument);
        uint32_t moving_binding = 0;
        char moving_fields[512];
        if (!moving_value.ok || moving_value.meta
            || !semantic_default_aggregate_value(walk->ctx, moving_value.type)
            || !move_walk_access_path(moving_argument, &moving_binding,
                moving_fields, sizeof(moving_fields)))
            continue;
        ASTNode *callee = NULL;
        size_t formal = 0;
        bool body_call = false;
        if (!semantic_param_publication_body_actual_current(walk->ctx,
                walk->routine, call, moving, &body_call, &callee, &formal)) {
            if (!walk->ctx->has_error) {
                const ASTNode *target = ast_call_callee(call);
                const char *name = target != NULL && target->type == AST_IDENTIFIER
                    ? ast_identifier_name(target)
                    : target != NULL && target->type == AST_MEMBER_ACCESS
                        ? ast_member_name(target) : NULL;
                semantic_error(walk->ctx, call,
                    "Default aggregate overlap check requires a current body-call argument fact for '%s'",
                    name != NULL ? name : "call");
                walk->failed = true;
            }
            return false;
        }
        if (!body_call || !semantic_default_aggregate_formal_moves(
                walk->ctx, callee, formal))
            continue;
        FuncParam *moving_param = ast_func_param(callee, formal);
        if (moving_param != NULL && moving_param->mode == PARAM_MODE_DEFAULT
            && semantic_array_storage_plain_element(moving_value.type, walk->ctx))
            continue;
        for (size_t other = 0;
             other < ast_call_arg_count(call); other++) {
            if (other == moving) continue;
            ASTNode *other_argument = ast_call_argument(call, other);
            SemanticPublishedValue other_value =
                semantic_param_publication_value(walk->ctx, other_argument);
            uint32_t other_binding = 0;
            char other_fields[512];
            if (!other_value.ok || other_value.meta
                || !semantic_default_aggregate_value(
                    walk->ctx, other_value.type)
                || !move_walk_access_path(other_argument, &other_binding,
                    other_fields, sizeof(other_fields))
                || moving_binding != other_binding
                || (!move_walk_path_contains(moving_fields, other_fields)
                    && !move_walk_path_contains(
                        other_fields, moving_fields)))
                continue;
            /* Both arguments are values of their own: the next analysis
             * hands the callee a whole Clone of the one it moves. */
            if (moving_param != NULL && moving_param->mode == PARAM_MODE_DEFAULT
                && !semantic_loan_copy_landing_select_carrier(
                    walk->ctx, moving_argument))
                walk->failed = true;
            if (move_walk_reported_once(walk, other_argument)) {
                semantic_error_with_hints(walk->ctx,
                    PGY_CODE_SEM_BORROW_ESCAPE,
                    PGY_CAUSE_BORROW_ESCAPE,
                    PGY_FIX_USE_MOVE_OR_RETAIN_BINDING, other_argument,
                    "A call cannot pass overlapping aggregate storage to moving parameter %zu and argument %zu.\n"
                    "Reason:\n"
                    "- the moving parameter may grow, release, return or retain that storage\n"
                    "- the overlapping argument would then observe the same storage through another path\n"
                    "Fix:\n"
                    "- pass distinct aggregate owners\n"
                    "- or materialize one independent Clone before the call",
                    moving + 1, other + 1);
            }
            return false;
        }
    }
    return true;
}
