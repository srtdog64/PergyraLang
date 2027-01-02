#include "mir_value_release.h"
#include "mir_branch_source_facts_shared.h"

const MIRMatchBindingTypeFact *
mir_routine_match_binding_type_fact(const MIRRoutine *routine,
                                    uint32_t match_case_syntax_id,
                                    size_t binding_index)
{
    if (routine == NULL || match_case_syntax_id == 0)
        return NULL;
    for (size_t i = 0; i < routine->match_binding_type_fact_count; i++) {
        const MIRMatchBindingTypeFact *fact =
            &routine->match_binding_type_facts[i];
        if (fact->match_case_syntax_id == match_case_syntax_id
            && fact->binding_index == binding_index)
            return fact;
    }
    return NULL;
}

const MIRMatchBindingTypeFact *
mir_routine_match_binding_type_fact_by_binding_syntax_id(
    const MIRRoutine *routine,
    uint32_t binding_syntax_id)
{
    if (routine == NULL || binding_syntax_id == 0)
        return NULL;
    for (size_t i = 0; i < routine->match_binding_type_fact_count; i++) {
        const MIRMatchBindingTypeFact *fact =
            &routine->match_binding_type_facts[i];
        if (fact->binding_syntax_id == binding_syntax_id)
            return fact;
    }
    return NULL;
}

bool
mir_copy_match_binding_type_facts(MIRRoutine *routine,
                                  const HIRRoutine *hir_routine,
                                  char **error_message)
{
    size_t count;

    if (routine == NULL || hir_routine == NULL)
        return false;
    count = hir_routine->match_binding_type_fact_count;
    if (count == 0)
        return true;
    if (routine->source_syntax_id == 0
        || hir_routine->source_syntax_id != routine->source_syntax_id
        || hir_routine->match_binding_type_facts == NULL) {
        if (error_message != NULL)
            *error_message = pergyra_strdup(
                "MIR match binding type facts have incomplete routine identity or storage");
        return false;
    }
    routine->match_binding_type_facts = calloc(
        count, sizeof(*routine->match_binding_type_facts));
    if (routine->match_binding_type_facts == NULL) {
        if (error_message != NULL)
            *error_message = pergyra_strdup("out of memory");
        return false;
    }
    routine->match_binding_type_fact_capacity = count;
    for (size_t i = 0; i < count; i++) {
        const HIRMatchBindingTypeFact *source =
            &hir_routine->match_binding_type_facts[i];
        MIRMatchBindingTypeFact *target =
            &routine->match_binding_type_facts[i];
        if (source->function_syntax_id != routine->source_syntax_id
            || source->match_case_syntax_id == 0
            || source->binding_syntax_id == 0
            || source->binding_count == 0
            || source->binding_index >= source->binding_count
            || source->binding_type_name == NULL
            || source->binding_type_name[0] == '\0'
            || mir_routine_match_binding_type_fact(
                routine, source->match_case_syntax_id,
                source->binding_index) != NULL
            || mir_routine_match_binding_type_fact_by_binding_syntax_id(
                routine, source->binding_syntax_id) != NULL) {
            if (error_message != NULL)
                *error_message = pergyra_strdup(
                    "MIR match binding type facts have invalid or duplicate identity");
            goto fail;
        }
        *target = *source;
        target->binding_type_name = pergyra_strdup(source->binding_type_name);
        if (target->binding_type_name == NULL) {
            if (error_message != NULL)
                *error_message = pergyra_strdup("out of memory");
            goto fail;
        }
        routine->match_binding_type_fact_count++;
    }
    return true;

fail:
    mir_free_match_binding_type_facts(routine);
    return false;
}

void
mir_free_match_binding_type_facts(MIRRoutine *routine)
{
    if (routine == NULL)
        return;
    for (size_t i = 0; i < routine->match_binding_type_fact_count; i++)
        free(routine->match_binding_type_facts[i].binding_type_name);
    free(routine->match_binding_type_facts);
    routine->match_binding_type_facts = NULL;
    routine->match_binding_type_fact_count = 0;
    routine->match_binding_type_fact_capacity = 0;
}

const MIRCollectionOwnershipFact *
mir_routine_collection_ownership_fact(const MIRRoutine *routine,
                                      uint32_t binding_syntax_id)
{
    if (routine == NULL || binding_syntax_id == 0)
        return NULL;
    for (size_t i = 0; i < routine->collection_ownership_fact_count; i++) {
        const MIRCollectionOwnershipFact *fact =
            &routine->collection_ownership_facts[i];
        if (fact->binding_syntax_id == binding_syntax_id)
            return fact;
    }
    return NULL;
}

bool
mir_copy_collection_ownership_facts(MIRRoutine *routine,
                                    const HIRRoutine *hir_routine,
                                    char **error_message)
{
    size_t count;

    if (routine == NULL || hir_routine == NULL)
        return false;
    count = hir_routine->collection_ownership_fact_count;
    if (count == 0)
        return hir_routine->collection_ownership_facts == NULL;
    if (routine->source_syntax_id == 0
        || hir_routine->source_syntax_id != routine->source_syntax_id
        || hir_routine->collection_ownership_facts == NULL) {
        if (error_message != NULL)
            *error_message = pergyra_strdup(
                "MIR collection ownership facts have incomplete routine identity or storage");
        return false;
    }
    routine->collection_ownership_facts = calloc(
        count, sizeof(*routine->collection_ownership_facts));
    if (routine->collection_ownership_facts == NULL) {
        if (error_message != NULL)
            *error_message = pergyra_strdup("out of memory");
        return false;
    }
    routine->collection_ownership_fact_capacity = count;
    for (size_t i = 0; i < count; i++) {
        const HIRCollectionOwnershipFact *source =
            &hir_routine->collection_ownership_facts[i];
        if (source->function_syntax_id != routine->source_syntax_id
            || source->binding_syntax_id == 0
            || (unsigned)source->element_ownership
                > (unsigned)PGY_STRING_ARRAY_MAP_KEYS_SNAPSHOT
            || (source->disposition != PGY_COLLECTION_DISPOSITION_LIVE
                && source->disposition
                    != PGY_COLLECTION_DISPOSITION_RETIRED
                && source->disposition
                    != PGY_COLLECTION_DISPOSITION_HANDED_OFF)
            || (unsigned)source->origin
                > (unsigned)PGY_COLLECTION_ORIGIN_OWNED_LITERAL
            || (source->origin == PGY_COLLECTION_ORIGIN_BINDING
                && source->source_binding_syntax_id == 0)
            || (source->origin != PGY_COLLECTION_ORIGIN_BINDING
                && source->origin != PGY_COLLECTION_ORIGIN_MEMBER_MOVE
                && source->source_binding_syntax_id != 0)
            || mir_routine_collection_ownership_fact(
                routine, source->binding_syntax_id) != NULL) {
            if (error_message != NULL)
                *error_message = pergyra_strdup(
                    "MIR collection ownership facts have invalid or duplicate identity");
            goto fail;
        }
        routine->collection_ownership_facts[
            routine->collection_ownership_fact_count++] = *source;
    }
    /* HIR already sealed the carried rows.  Exact binding-move evidence uses
     * MIR def/use identity and therefore cannot be checked until instruction
     * population and SSA rename finish.  mir_validate() owns that final
     * fail-closed check before any artifact is emitted. */
    return true;

fail:
    mir_free_collection_ownership_facts(routine);
    return false;
}

const char *
mir_collection_binding_type_name(const MIRRoutine *routine,
                                 uint32_t binding_syntax_id)
{
    const MIRSourceLocalType *local =
        mir_routine_source_local_type_fact_by_binding_syntax_id(
            routine, binding_syntax_id);
    const char *parameter_type = NULL;
    size_t parameter_matches = 0;

    if (routine == NULL || binding_syntax_id == 0)
        return NULL;
    for (size_t i = 0; i < mir_routine_param_count(routine); i++) {
        FuncParam *param = mir_routine_param(routine, i);
        if (param != NULL
            && ast_func_param_stable_id(param) == binding_syntax_id) {
            parameter_matches++;
            parameter_type = mir_routine_param_type_name(routine, i);
            /* A receiver is written without its type. */
            if (parameter_type == NULL && i == 0
                && routine->kind == MIR_SCOPE_METHOD && param->name != NULL
                && strcmp(param->name, "self") == 0)
                parameter_type = routine->owner_name;
        }
    }
    if (local != NULL)
        return parameter_matches == 0 ? local->type_name : NULL;
    return parameter_matches == 1 ? parameter_type : NULL;
}

static bool
mir_collection_member_path_leaf_matches(const MIRRoutine *routine,
                                        const ASTNode *source,
                                        uint32_t source_binding_syntax_id,
                                        uint32_t field_syntax_id)
{
    const char *source_type = mir_collection_binding_type_name(
        routine, source_binding_syntax_id);
    const ASTNode *members[64];
    const MIRDeclHeader *header = NULL;
    size_t member_count = 0;
    size_t base_length;

    if (routine == NULL || routine->program == NULL || source_type == NULL
        || source_type[0] == '\0' || source == NULL
        || source_binding_syntax_id == 0 || field_syntax_id == 0) {
        return false;
    }
    const ASTNode *root = source;
    while (root != NULL && root->type == AST_MEMBER_ACCESS) {
        if (member_count == sizeof(members) / sizeof(members[0]))
            return false;
        members[member_count++] = root;
        root = ast_member_object(root);
    }
    if (root == NULL || root->type != AST_IDENTIFIER || member_count == 0
        || ast_identifier_binding_syntax_id(root)
            != source_binding_syntax_id)
        return false;

    base_length = strcspn(source_type, "<");
    for (size_t i = 0; i < routine->program->decl_header_count; i++) {
        const MIRDeclHeader *candidate = &routine->program->decl_headers[i];
        const char *name = mir_decl_header_name(candidate);
        if (name != NULL && strlen(name) == base_length
            && strncmp(name, source_type, base_length) == 0) {
            if (header != NULL)
                return false;
            header = candidate;
        }
    }
    if (header == NULL)
        return false;
    for (size_t depth = member_count; depth > 0; depth--) {
        const char *member_name = ast_member_name(members[depth - 1]);
        const MIRDeclField *selected = NULL;
        if (member_name == NULL)
            return false;
        for (size_t i = 0; i < mir_decl_header_field_count(header); i++) {
            const MIRDeclField *candidate = mir_decl_header_field(header, i);
            const char *name = mir_decl_field_name(candidate);
            if (name == NULL || strcmp(name, member_name) != 0)
                continue;
            if (selected != NULL)
                return false;
            selected = candidate;
        }
        if (selected == NULL)
            return false;
        const char *field_type = mir_decl_field_type_name(selected);
        if (depth == 1)
            return mir_decl_field_source_syntax_id(selected) == field_syntax_id
                && field_type != NULL
                && strcmp(field_type, "Array<String>") == 0;
        if (field_type == NULL || field_type[0] == '\0')
            return false;
        size_t child_length = strcspn(field_type, "<");
        const MIRDeclHeader *child = NULL;
        for (size_t d = 0; d < routine->program->decl_header_count; d++) {
            const MIRDeclHeader *candidate = &routine->program->decl_headers[d];
            const char *name = mir_decl_header_name(candidate);
            if (name == NULL || strlen(name) != child_length
                || strncmp(name, field_type, child_length) != 0)
                continue;
            if (child != NULL)
                return false;
            child = candidate;
        }
        if (child == NULL)
            return false;
        header = child;
    }
    return false;
}

bool
mir_collection_member_receiver_path_matches(
    const MIRRoutine *routine, const ASTNode *receiver,
    uint32_t leaf_field_syntax_id, uint32_t *root_binding_syntax_id_out)
{
    const ASTNode *root = receiver;
    uint32_t root_binding_syntax_id;

    if (root_binding_syntax_id_out != NULL)
        *root_binding_syntax_id_out = 0;
    while (root != NULL && root->type == AST_MEMBER_ACCESS)
        root = ast_member_object(root);
    if (root == NULL || root->type != AST_IDENTIFIER)
        return false;
    root_binding_syntax_id = ast_identifier_binding_syntax_id(root);
    if (root_binding_syntax_id == 0
        || !mir_collection_member_path_leaf_matches(
            routine, receiver, root_binding_syntax_id,
            leaf_field_syntax_id))
        return false;
    if (root_binding_syntax_id_out != NULL)
        *root_binding_syntax_id_out = root_binding_syntax_id;
    return true;
}

bool
mir_collection_member_source_matches(const MIRRoutine *routine,
                                     uint32_t destination_binding_syntax_id,
                                     uint32_t source_binding_syntax_id,
                                     uint32_t field_syntax_id)
{
    const ASTNode *source = NULL;
    size_t definitions = 0;

    if (routine == NULL || destination_binding_syntax_id == 0
        || source_binding_syntax_id == 0 || field_syntax_id == 0)
        return false;
    for (size_t b = 0; b < routine->block_count; b++) {
        const MIRBasicBlock *block = &routine->blocks[b];
        for (size_t i = 0; i < block->instruction_count; i++) {
            const MIRInstruction *instruction = &block->instructions[i];
            if (instruction->binding_syntax_id
                    != destination_binding_syntax_id
                || mir_value_release_planned(instruction))
                continue;
            if (instruction->kind != MIR_INST_DEF
                || instruction->source_stable_id
                    != destination_binding_syntax_id
                || instruction->expr0 == NULL
                || instruction->expr0->type != AST_MEMBER_ACCESS)
                return false;
            source = instruction->expr0;
            definitions++;
        }
    }
    return definitions == 1
        && mir_collection_member_path_leaf_matches(
            routine, source, source_binding_syntax_id, field_syntax_id);
}
