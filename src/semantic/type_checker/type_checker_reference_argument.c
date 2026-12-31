/* The rules of a ref or inout argument, for a call of a function and for a
 * call of a method. `formal` is the parameter that argument `index` fills:
 * it is one more than `index` when the method declares an untyped `self`. */
#include "type_checker_internal.h"
#include "type_checker_assignment.h"
#include "type_checker_reference_argument.h"
#include "../default_aggregate_move_rule.h"
#include "../diag_codes.h"
#include "../loan_copy_landing_owner.h"

/* A field or element place passed inout was a lost update on C
 * (`Both(s.a, s.a)` printed 11), invalid IR on LLVM, and a codegen
 * refusal on the self-host route. Only a variable is carried as an
 * inout reference on every route. */
void
semantic_check_inout_argument_place(ASTNode *call, ASTNode *callee,
                                    size_t index, size_t formal,
                                    SemanticContext *ctx)
{
    ASTNode *argument = ast_call_argument(call, index);
    FuncParam *param = callee == NULL ? NULL : ast_func_param(callee, formal);
    if (argument == NULL || argument->type == AST_IDENTIFIER
        || param == NULL || param->mode != PARAM_MODE_MUT_REF)
        return;
    semantic_error_with_hints(ctx,
        PGY_CODE_SEM_BORROW_ESCAPE,
        PGY_CAUSE_BORROW_ESCAPE,
        PGY_FIX_BIND_TO_NAMED_VARIABLE_BEFORE_MOVE,
        argument,
        "An inout argument must be a variable; copy the field or element into a local, pass the local, and assign it back");
}

static bool
caller_ref_parameter_named(const ASTNode *caller, uint32_t binding)
{
    if (binding == 0 || caller == NULL || caller->type != AST_FUNC_DECL)
        return false;
    for (size_t p = 0; p < ast_func_param_count(caller); p++) {
        FuncParam *source = ast_func_param(caller, p);
        if (source != NULL && ast_func_param_stable_id(source) == binding
            && source->mode == PARAM_MODE_REF)
            return true;
    }
    return false;
}

static void
check_reference_argument_overlap(ASTNode *call, ASTNode *callee, size_t index,
                                 size_t offset, ParamMode mode, uint32_t binding,
                                 SemanticContext *ctx)
{
    ASTNode *argument = ast_call_argument(call, index);
    for (size_t p = 0; p < index; p++) {
        ASTNode *prior = ast_call_argument(call, p);
        FuncParam *prior_param = ast_func_param(callee, p + offset);
        if (prior == NULL || prior->type != AST_IDENTIFIER || prior_param == NULL ||
            (prior_param->mode != PARAM_MODE_REF && prior_param->mode != PARAM_MODE_MUT_REF) ||
            (mode != PARAM_MODE_MUT_REF && prior_param->mode != PARAM_MODE_MUT_REF) ||
            ast_identifier_binding_syntax_id(prior) != binding) continue;
        semantic_error_with_hints(ctx, PGY_CODE_SEM_BORROW_ESCAPE, PGY_CAUSE_BORROW_ESCAPE,
            PGY_FIX_BIND_TO_NAMED_VARIABLE_BEFORE_MOVE, argument,
            mode == PARAM_MODE_MUT_REF && prior_param->mode == PARAM_MODE_MUT_REF
                ? "'%s' is passed to multiple inout parameters in the same call; each inout argument must be a distinct variable to avoid a lost update"
                : "'%s' is passed to overlapping inout/ref parameters in the same call; mutable and borrowed arguments must use distinct variables",
            ast_identifier_name(argument));
        return;
    }
}

/* A by-value aggregate shares its storage with the variable it names,
 * as a ref does: beside an inout argument naming the same variable,
 * the callee's change reaches it. The by-value argument is copied
 * where the call takes it when Clone copies it whole
 * (2026-10-23_by_value_argument_beside_its_inout_is_copied). */
static void
check_value_argument_beside_its_inout(ASTNode *call, ASTNode *callee, size_t index,
                                      size_t offset, ParamMode mode, Type *type,
                                      SemanticContext *ctx)
{
    ASTNode *argument = ast_call_argument(call, index);
    for (size_t p = 0; p < index; p++) {
        ASTNode *prior = ast_call_argument(call, p);
        FuncParam *prior_param = ast_func_param(callee, p + offset);
        if (prior == NULL || prior->type != AST_IDENTIFIER || prior_param == NULL ||
            ast_identifier_binding_syntax_id(prior) != ast_identifier_binding_syntax_id(argument) ||
            (prior_param->mode != PARAM_MODE_DEFAULT && prior_param->mode != PARAM_MODE_MUT_REF) ||
            (prior_param->mode == PARAM_MODE_MUT_REF) == (mode == PARAM_MODE_MUT_REF)) continue;
        ASTNode *by_value = mode == PARAM_MODE_DEFAULT ? argument : prior;
        if (!semantic_loan_copy_landing_select_typed(ctx, by_value, type))
            semantic_error(ctx, by_value, "By-value argument copy landing selection failed");
        semantic_error_with_hints(ctx, PGY_CODE_SEM_BORROW_ESCAPE, PGY_CAUSE_BORROW_ESCAPE,
            PGY_FIX_BIND_TO_NAMED_VARIABLE_BEFORE_MOVE, by_value,
            "'%s' is passed to an inout parameter and to a by-value parameter in the same call; the by-value argument shares the storage the callee changes",
            ast_identifier_name(argument));
        return;
    }
}

/* Resolve identities only after the original argument's type issuer;
 * spelling is diagnostic text, never overlap or source-mode authority. */
void
semantic_check_reference_argument(ASTNode *call, ASTNode *callee, size_t index,
                                  size_t formal, Type *type, SemanticContext *ctx)
{
    ASTNode *argument = ast_call_argument(call, index);
    FuncParam *param = callee == NULL ? NULL : ast_func_param(callee, formal);
    if (param == NULL || argument == NULL)
        return;
    ParamMode mode = param->mode;
    bool named = argument->type == AST_IDENTIFIER;
    uint32_t binding = named ? ast_identifier_binding_syntax_id(argument) : 0;
    /* A caller's read-only ref parameter passed inout is refused once,
     * below, as a borrow escape; it is not also a replaced binding. */
    bool readonly_ref_to_inout = mode == PARAM_MODE_MUT_REF
        && caller_ref_parameter_named(ctx->current_function_decl, binding);
    if (mode == PARAM_MODE_MUT_REF && !readonly_ref_to_inout)
        (void)semantic_admit_value_mutation(argument, ctx);
    if (named && (mode == PARAM_MODE_REF || mode == PARAM_MODE_MUT_REF)) {
        if (binding == 0 || ast_node_stable_id(argument) == 0) {
            semantic_error_with_hints(ctx, PGY_CODE_SEM_BORROW_ESCAPE, PGY_CAUSE_BORROW_ESCAPE,
                PGY_FIX_BIND_TO_NAMED_VARIABLE_BEFORE_MOVE, argument,
                "A borrowed or inout argument requires an admitted stable binding identity");
        } else {
            if (readonly_ref_to_inout)
                semantic_error_with_hints(ctx, PGY_CODE_SEM_BORROW_ESCAPE, PGY_CAUSE_BORROW_ESCAPE,
                    PGY_FIX_BIND_TO_NAMED_VARIABLE_BEFORE_MOVE, argument,
                    "Read-only ref parameter '%s' cannot be passed to an inout parameter",
                    ast_identifier_name(argument));
            check_reference_argument_overlap(call, callee, index, formal - index,
                mode, binding, ctx);
        }
    }
    if (binding != 0 && (mode == PARAM_MODE_DEFAULT || mode == PARAM_MODE_MUT_REF)
        && semantic_default_aggregate_value(ctx, type))
        check_value_argument_beside_its_inout(call, callee, index, formal - index,
            mode, type, ctx);
}
