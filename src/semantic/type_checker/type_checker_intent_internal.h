/*
 * Copyright (c) 2026 Pergyra Language Project
 * Intent declaration checking shared by the type_checker_intent_* owners:
 * step where-zone provenance, involves/value lookup, binding types, typed
 * topology, branch payloads and terminal results.
 */

#ifndef PERGYRA_SEMANTIC_TYPE_CHECKER_INTENT_INTERNAL_H
#define PERGYRA_SEMANTIC_TYPE_CHECKER_INTENT_INTERNAL_H

#include "type_checker_internal.h"

typedef enum IntentStepWhereProvenance {
    INTENT_STEP_WHERE_PROVENANCE_INHERITED_ACTION,
    INTENT_STEP_WHERE_PROVENANCE_DERIVED_USING,
    INTENT_STEP_WHERE_PROVENANCE_DERIVED_TRANSFER
} IntentStepWhereProvenance;

const char *intent_step_single_who_alias(const ASTNode *step);
bool intent_step_set_where_type_name(ASTNode *step,
                                     const char *zone_name,
                                     IntentStepWhereProvenance provenance);
ASTNode *find_intent_involves_local(ASTNode *intent, const char *alias);
ASTNode *find_intent_value_local(ASTNode *intent, const char *alias);
ASTNode *intent_step_resolve_transfer_target_involves(
    ASTNode *intent_decl,
    ASTNode *step,
    const char **resolved_alias_out);
bool type_check_intent_update_existing_signature(ASTNode *intent,
                                                 Symbol *existing,
                                                 SemanticContext *ctx);
void type_check_intent_resolve_binding_types(ASTNode *intent,
                                             SemanticContext *ctx);
Type *intent_binding_context_resolve_binding_type(ASTNode *intent,
                                                  const char *alias,
                                                  SemanticContext *ctx);
void type_check_intent_declare_binding_symbols(ASTNode *intent,
                                               SemanticContext *ctx);
Type *intent_resolve_type_ref(ASTNode *type_ref, SemanticContext *ctx);
bool intent_typed_validate_topology(ASTNode *intent, SemanticContext *ctx);
bool intent_typed_resolve_step_branches(ASTNode *step,
                                        Type *outcome_type,
                                        SemanticContext *ctx,
                                        Type **success_payload_out,
                                        Type **failure_payload_out);
bool intent_typed_resolve_terminal_result(ASTNode *intent,
                                          bool success_terminal,
                                          size_t failure_index,
                                          ASTNode *source_step,
                                          Type *return_type,
                                          Type *source_payload_type,
                                          SemanticContext *ctx);
bool intent_typed_declare_payload_binding(ASTNode *step,
                                          bool success_branch,
                                          Type *payload_type,
                                          SemanticContext *ctx);
ASTNode *intent_typed_step_for_failure_terminal(ASTNode *intent, size_t index);
Type *intent_normalize_type(Type *type);
Type *intent_resolve_involves_type(ASTNode *involves, SemanticContext *ctx);
Type *intent_resolve_value_type(ASTNode *value, SemanticContext *ctx);
Type *intent_resolve_step_where_type(ASTNode *step, SemanticContext *ctx);
ASTNode *intent_find_zone_decl_for_type(Type *type, SemanticContext *ctx);
ASTNode *intent_resolve_step_where_zone_decl(ASTNode *step,
                                             SemanticContext *ctx,
                                             Type **type_out);
ASTNode *intent_find_effect_decl_by_name(const char *effect_name,
                                         SemanticContext *ctx);
const char *intent_step_where_source_label(const ASTNode *step);
const char *intent_involves_type_name(ASTNode *involves);

#endif
