#include "mir_source_local_types_shared.h"
#include "mir_call_fact.h"
#include "../../semantic/semantic.h"

static ASTNode *
mir_source_local_callable_type_from_initializer(const MIRProgram *program,
                                                ASTNode *initializer)
{
    ASTNode *callee;

    if (initializer == NULL)
        return NULL;
    if (initializer->type == AST_IDENTIFIER) {
        return mir_source_local_top_level_callable_return_type(program,
            ast_identifier_name(initializer));
    }
    if (initializer->type != AST_CALL)
        return NULL;
    callee = ast_call_callee(initializer);
    if (callee == NULL || callee->type != AST_IDENTIFIER)
        return NULL;
    return mir_source_local_top_level_callable_return_type(program,
        ast_identifier_name(callee));
}

static bool
mir_source_local_initializer_call_capture(MIRRoutine *routine, ASTNode *declaration)
{
    ASTNode *call = ast_let_initializer(declaration);
    ASTNode *callee = call != NULL && call->type == AST_CALL ? ast_call_callee(call) : NULL;
    uint32_t producer = 0, builtin = 0;
    if (callee == NULL
        || (callee->type != AST_IDENTIFIER && callee->type != AST_MEMBER_ACCESS)
        || ast_call_semantic_callee_value_binding_id(call) != 0)
        return true;
    if (ast_call_semantic_callee_decl_id(call) != 0
        && ast_call_semantic_callee_declared_callable(call)
        && !ast_call_semantic_callee_is_stdlib(call))
        producer = 3;
    else if (callee->type != AST_IDENTIFIER)
        return true;
    else if (mir_checked_stdlib_call(call)
        && strcmp(ast_identifier_name(callee), "MapKeys") == 0)
        producer = 1;
    else if (ast_identifier_binding_syntax_id(callee) == 0
        && ast_call_semantic_callee_decl_id(call) == 0
        && !ast_call_semantic_callee_declared_callable(call)
        && ast_call_semantic_callee_is_stdlib(call)
        && ast_call_semantic_callee_builtin_kind(call, &builtin)
        && builtin == BUILTIN_CLONE)
        producer = 2;
    if (producer == 0) return true;
    uint32_t call_id = ast_node_stable_id(call);
    MIRSourceLocalType *target = NULL;
    for (size_t i = 0; i < routine->source_local_type_count; i++) {
        if (routine->source_local_types[i].binding_syntax_id == ast_node_stable_id(declaration)) {
            if (target != NULL) return false;
            target = &routine->source_local_types[i];
        }
    }
    if (target == NULL) return false;
    const char *actual = ast_call_semantic_value_type_name(call);
    if (producer == 3) {
        const PgyCollectionOwnershipFact *result_fact = NULL;
        for (size_t i = 0; i < routine->collection_ownership_fact_count; i++) {
            const PgyCollectionOwnershipFact *candidate =
                &routine->collection_ownership_facts[i];
            if (candidate->binding_syntax_id
                    != ast_node_stable_id(declaration))
                continue;
            if (result_fact != NULL)
                return false;
            result_fact = candidate;
        }
        if (result_fact == NULL
            || result_fact->origin != PGY_COLLECTION_ORIGIN_CALL_RESULT)
            return true;
        if (result_fact->element_ownership
                != PGY_STRING_ARRAY_OWNED_ELEMENTS
            || result_fact->source_binding_syntax_id != 0
            || result_fact->origin_syntax_id
                != ast_call_semantic_callee_decl_id(call)
            || target->type_name == NULL
            || strcmp(target->type_name, "Array<String>") != 0)
            return false;
        actual = target->type_name;
    }
    if (actual == NULL || actual[0] == '\0' || call_id == 0
        || (producer != 3 && ast_call_arg_count(call) != 1))
        return false;
    if (target->initializer_collection_producer != 0)
        return target->initializer_collection_producer == producer
            && target->initializer_call_syntax_id == call_id
            && target->initializer_call_value_type_name != NULL
            && strcmp(target->initializer_call_value_type_name, actual) == 0;
    if (target->initializer_call_syntax_id != 0
        || target->initializer_call_value_type_name != NULL)
        return false;
    char *copy = pergyra_strdup(actual);
    if (copy == NULL) return false;
    target->initializer_collection_producer = producer;
    target->initializer_call_syntax_id = call_id;
    target->initializer_call_value_type_name = copy;
    return true;
}

static bool
mir_source_local_append_receipt(const MIRProgram *program, MIRRoutine *routine,
                                const ASTNode *decl, const Type *type)
{
    char *surface=semantic_callable_receipt_type_name(type);
    if (!surface) return false;
    size_t before=routine->source_local_type_count;
    bool ok=mir_source_local_type_append_name(program,routine,ast_let_name(decl),
                                               surface,ast_node_stable_id(decl));
    free(surface);
    if (!ok || type->kind!=TYPE_KIND_FUNCTION) return ok;
    /* The typed receipt is validated before this display/ABI projection. */
    if (routine->source_local_type_count!=before+1) return false;
    MIRSourceLocalType *entry=&routine->source_local_types[before];
    size_t n=type->data.function.param_count;
    char **params=n?calloc(n,sizeof(*params)):NULL;
    char *result=semantic_callable_receipt_type_name(type->data.function.return_type);
    if (!result || (n&&!params)) goto fail;
    for(size_t i=0;i<n;i++){
        params[i]=semantic_callable_receipt_type_name(type->data.function.param_types[i]);
        if(!params[i])goto fail;
    }
    entry->is_callable=true;
    entry->callable_param_count=n;
    entry->callable_param_type_names=params;
    entry->callable_return_type_name=result;
    return true;
fail:
    if(params)for(size_t i=0;i<n;i++)free(params[i]);
    free(params);free(result);return false;
}

static bool
mir_source_local_type_capture_node(const MIRProgram *program,
                                   MIRRoutine *routine,
                                   ASTNode *node,
                                   const SemanticResult *semantic)
{
    if (routine == NULL || node == NULL)
        return true;
    switch (node->type) {
    case AST_LET_DECL: {
        ASTNode *type_node = ast_let_type(node);
        ASTNode *callable_type = NULL;
        ASTNode *closure_init = ast_let_initializer(node);
        MIRSourceLocalTypeScratch scratch = { 0 };
        /* A captured-lambda local is a closure value, not a function-pointer
         * source local. Record a fact flagged as a closure local so the C
         * SSA-locals pass skips pre-declaring it; the binding site declares it
         * with the closure struct type and the call dispatches structurally
         * (docs/135 Stage A). The type_name carries the closure struct type
         * (keyed off the lambda stable_id) for any consumer that needs it. */
        if (closure_init != NULL
            && closure_init->type == AST_LAMBDA_EXPR
            && ast_lambda_capture_count(closure_init) > 0) {
            char clo_type[64];
            char *closure_type_name;
            size_t before = routine->source_local_type_count;
            snprintf(clo_type, sizeof(clo_type), "pgy_lambda_clo_%u",
                (unsigned) closure_init->stable_id);
            if (type_node != NULL
                && type_node->type == AST_EVENT_HANDLER_TYPE) {
                if (!mir_source_local_type_append_callable(program, routine,
                        ast_let_name(node), type_node, ast_node_stable_id(node))) {
                    return false;
                }
            } else if (!mir_source_local_type_append_name(program, routine,
                    ast_let_name(node), clo_type, ast_node_stable_id(node))) {
                return false;
            }
            if (routine->source_local_type_count > before) {
                MIRSourceLocalType *entry = &routine->source_local_types[
                    routine->source_local_type_count - 1];
                closure_type_name = pergyra_strdup(clo_type);
                if (closure_type_name == NULL)
                    return false;
                free(entry->type_name);
                entry->type_name = closure_type_name;
                entry->is_closure_local = true;
            }
            return true;
        }
        if (type_node != NULL)
            return mir_source_local_type_append(program, routine,
                ast_let_name(node), type_node, ast_node_stable_id(node))
                && mir_source_local_initializer_call_capture(routine, node);
        bool legacy_callable=semantic==NULL;
        ASTNode *initializer=ast_let_initializer(node);
        if (semantic && initializer &&
            (initializer->type==AST_IDENTIFIER || initializer->type==AST_CALL)) {
            const Type *type=NULL;
            PgyCallableReceiptStatus status=semantic_callable_occurrence_query(
                semantic,routine->ast,initializer,&type);
            if(status==PGY_CALLABLE_RECEIPT_INVALID)return false;
            if(status==PGY_CALLABLE_RECEIPT_CURRENT)
                return mir_source_local_append_receipt(program,routine,node,type)
                    && mir_source_local_initializer_call_capture(routine,node);
            legacy_callable=status==PGY_CALLABLE_RECEIPT_UNSUPPORTED;
        }
        if(legacy_callable){
            callable_type=mir_source_local_callable_type_from_initializer(program,initializer);
            if(callable_type)
                return mir_source_local_type_append_callable(program,routine,
                    ast_let_name(node),callable_type,ast_node_stable_id(node));
        }
        return mir_source_local_type_append_name(program, routine,
            ast_let_name(node),
            mir_source_local_expr_type_name(program, routine, &scratch,
                ast_let_initializer(node)), ast_node_stable_id(node))
            && mir_source_local_initializer_call_capture(routine, node);
    }
    case AST_LET_DESTRUCTURE: {
        size_t name_count = ast_let_destructure_name_count(node);
        uint32_t destructure_id = ast_node_stable_id(node);

        if (destructure_id == 0 || name_count == 0)
            return false;
        for (size_t i = 0; i < name_count; i++) {
            const MIRDestructureTypeFact *fact =
                mir_routine_destructure_type_fact(routine, destructure_id, i);
            if (fact == NULL || fact->binding_count != name_count
                || fact->binding_syntax_id == 0
                || fact->binding_syntax_id != ast_let_destructure_binding_stable_id(node, i)
                || fact->binding_type_name == NULL)
                return false;
            if (!mir_source_local_type_append_name(
                    program, routine,
                    ast_let_destructure_name(node, i),
                    fact->binding_type_name, fact->binding_syntax_id)) {
                return false;
            }
        }
        return true;
    }
    case AST_BLOCK: {
        size_t n = ast_block_statement_count(node);
        for (size_t i = 0; i < n; i++) {
            if (!mir_source_local_type_capture_node(program, routine,
                    ast_block_statement(node, i),semantic)) {
                return false;
            }
        }
        return true;
    }
    case AST_UNSAFE_BLOCK:
        return mir_source_local_type_capture_node(program, routine,
            ast_unsafe_block_body(node),semantic);
    case AST_IF_STMT:
        return mir_source_local_type_capture_node(program, routine,
                   ast_if_then_branch(node),semantic)
            && mir_source_local_type_capture_node(program, routine,
                   ast_if_else_branch(node),semantic);
    case AST_WHILE_LOOP:
        return mir_source_local_type_capture_node(program, routine,
            ast_while_body(node),semantic);
    case AST_FOR_LOOP: {
        const MIRIterationTypeFact *fact =
            mir_routine_iteration_type_fact(
                routine, ast_node_stable_id(node));
        if (fact == NULL || fact->binding_type_name == NULL
            || fact->binding_type_name[0] == '\0')
            return false;
        return mir_source_local_type_append_name(program, routine,
                    ast_for_variable(node), fact->binding_type_name, ast_node_stable_id(node))
            && mir_source_local_type_capture_node(program, routine,
                    ast_for_body(node),semantic);
    }
    case AST_WITH_STMT: {
        const char *alias = ast_with_alias(node);
        char *claim_type = mir_claim_abi_type_name_from_ast(node);
        bool ok = true;
        if (alias != NULL && claim_type != NULL)
            ok = mir_source_local_type_append_name(program, routine, alias,
                claim_type, ast_node_stable_id(node));
        free(claim_type);
        return ok && mir_source_local_type_capture_node(program, routine,
            ast_with_body(node),semantic);
    }
    case AST_SELECT_STMT: {
        bool ok = true;
        for (size_t i = 0; i < ast_select_case_count(node); i++) {
            ASTNode *case_block = ast_select_case(node, i);
            if (case_block != NULL
                && case_block->type == AST_BLOCK
                && ast_block_statement_count(case_block) > 0) {
                ASTNode *first = ast_block_statement(case_block, 0);
                if (first != NULL
                    && first->type == AST_ASSIGNMENT
                    && ast_assignment_target(first) != NULL
                    && ast_assignment_target(first)->type == AST_IDENTIFIER
                    && ast_assignment_value(first) != NULL
                    && ast_assignment_value(first)->type == AST_CHANNEL_RECV) {
                    MIRSourceLocalTypeScratch scratch = { 0 };
                    ok = mir_source_local_type_append_name(program, routine,
                        ast_identifier_name(ast_assignment_target(first)),
                        mir_source_local_expr_type_name(program, routine,
                            &scratch, ast_assignment_value(first)),
                        ast_identifier_binding_syntax_id(ast_assignment_target(first)));
                    if (!ok)
                        return false;
                }
            }
            if (!mir_source_local_type_capture_node(program, routine,
                    case_block,semantic)) {
                return false;
            }
        }
        return mir_source_local_type_capture_node(program, routine,
            ast_select_default_case(node),semantic);
    }
    case AST_MATCH_STMT: {
        size_t n = ast_match_case_count(node);
        for (size_t i = 0; i < n; i++) {
            ASTNode *c = ast_match_case_at(node, i);
            if (c != NULL && c->type == AST_MATCH_CASE
                && !mir_source_local_type_capture_node(program, routine,
                    ast_match_case_body(c),semantic)) {
                return false;
            }
        }
        return true;
    }
    default:
        return true;
    }
}

bool
mir_routine_source_local_type_names_capture(const MIRProgram *program,
                                            MIRRoutine *routine)
{
    if (routine == NULL || routine->ast == NULL
        || routine->ast->type != AST_FUNC_DECL) {
        return true;
    }
    return mir_source_local_type_capture_node(program, routine,
        ast_func_body(routine->ast),NULL);
}

bool mir_routine_source_local_type_names_capture_with_receipts(
    const MIRProgram *program, MIRRoutine *routine, const SemanticResult *semantic)
{
    if(!semantic)return false;
    if(!routine || !routine->ast || routine->ast->type!=AST_FUNC_DECL)return true;
    return mir_source_local_type_capture_node(program,routine,ast_func_body(routine->ast),semantic);
}
