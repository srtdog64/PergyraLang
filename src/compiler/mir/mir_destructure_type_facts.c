#include "mir_destructure_type_facts.h"

#include "../../common/string_compat.h"

#include <stdlib.h>
#include <string.h>

const MIRDestructureTypeFact *
mir_routine_destructure_type_fact(const MIRRoutine *routine,
                                  uint32_t destructure_syntax_id,
                                  size_t binding_index)
{
    if (routine == NULL || destructure_syntax_id == 0
        || routine->destructure_type_facts == NULL
        || routine->destructure_type_fact_count > routine->destructure_type_fact_capacity)
        return NULL;
    for (size_t i = 0; i < routine->destructure_type_fact_count; i++) {
        const MIRDestructureTypeFact *fact =
            &routine->destructure_type_facts[i];
        if (fact->destructure_syntax_id == destructure_syntax_id
            && fact->binding_index == binding_index)
            return fact;
    }
    return NULL;
}

static bool
mir_destructure_output_matches(const MIRBasicBlock *block, uint32_t id,
                               const char *name, const char *result)
{
    bool found = false;
    for (size_t row = 0; row < block->source_local_def_count; ++row) {
        const MIRLocalBinding *def = &block->source_local_defs[row];
        if (def->binding_syntax_id != id)
            continue;
        if (found || def->name == NULL || strcmp(def->name, name) != 0
            || block->renamed_locals[row] == NULL
            || strcmp(block->renamed_locals[row], result) != 0)
            return false;
        found = true;
    }
    return found;
}

/* Each semantic position selects exactly one declaration and SSA output.
 * Order of storage is not the order of tuple fields. Single-slot claims
 * also use this contract. Tuple arity is checked by the tuple consumer. */
bool
mir_destructure_bindings_ready(const MIRRoutine *routine,
                               const MIRBasicBlock *block,
                               const MIRInstruction *inst)
{
    const size_t count = mir_instruction_destructure_binding_count(inst);
    size_t matched = 0;

    if (routine == NULL || routine->source_syntax_id == 0 || block == NULL
        || count == 0 || inst->source_stable_id == 0
        || (inst->has_source_statement_stable_id
            && inst->source_statement_stable_id != inst->source_stable_id)
        || inst->destructure_binding_names == NULL
        || inst->destructure_binding_ids == NULL
        || inst->destructure_result_names == NULL
        || routine->destructure_type_facts == NULL
        || routine->destructure_type_fact_count > routine->destructure_type_fact_capacity
        || count > routine->destructure_type_fact_count
        || block->source_local_defs == NULL || block->renamed_locals == NULL
        || block->renamed_local_count != block->source_local_def_count
        || block->renamed_local_count > block->renamed_local_capacity
        || count > block->source_local_def_count)
        return false;

    for (size_t i = 0; i < routine->destructure_type_fact_count; ++i) {
        const MIRDestructureTypeFact *fact = &routine->destructure_type_facts[i];
        if (fact->destructure_syntax_id != inst->source_stable_id)
            continue;
        if (fact->function_syntax_id != routine->source_syntax_id
            || fact->binding_count != count || fact->binding_index >= count)
            return false;
        ++matched;
    }
    if (matched != count)
        return false;

    /* Exact cardinality plus coverage rejects duplicates and holes. */
    for (size_t i = 0; i < count; ++i) {
        const MIRDestructureTypeFact *fact =
            mir_routine_destructure_type_fact(routine, inst->source_stable_id, i);
        const uint32_t id = inst->destructure_binding_ids[i];
        const MIRSourceLocalType *local =
            mir_routine_source_local_type_fact_by_binding_syntax_id(routine, id);
        const char *name = mir_instruction_destructure_binding_name_at(inst, i);
        const char *result = inst->destructure_result_names[i];

        if (fact == NULL || id == 0 || fact->binding_syntax_id != id
            || fact->binding_type_name == NULL
            || (i == 0 && inst->destructure_element_type_name != NULL
                && strcmp(inst->destructure_element_type_name, fact->binding_type_name) != 0)
            || local == NULL || name == NULL || strcmp(local->name, name) != 0
            || strcmp(local->type_name, fact->binding_type_name) != 0
            || strcmp(local->type_name, "Unknown") == 0
            || strcmp(local->type_name, "<unknown>") == 0
            || result == NULL || result[0] == '\0')
            return false;
        for (size_t j = 0; j < i; ++j) {
            if (inst->destructure_binding_ids[j] == id
                || strcmp(inst->destructure_result_names[j], result) == 0)
                return false;
        }
        if (!mir_destructure_output_matches(block, id, name, result))
            return false;
    }
    return true;
}

bool
mir_copy_destructure_type_facts(MIRRoutine *routine,
                                const HIRRoutine *hir_routine,
                                char **error_message)
{
    size_t count;

    if (routine == NULL || hir_routine == NULL)
        return false;
    count = hir_routine->destructure_type_fact_count;
    if (count == 0)
        return true;
    if (routine->source_syntax_id == 0
        || hir_routine->source_syntax_id != routine->source_syntax_id
        || count > hir_routine->destructure_type_fact_capacity
        || hir_routine->destructure_type_facts == NULL) {
        if (error_message != NULL)
            *error_message = pergyra_strdup(
                "MIR destructure type facts have incomplete routine identity or storage");
        return false;
    }
    routine->destructure_type_facts = calloc(
        count, sizeof(*routine->destructure_type_facts));
    if (routine->destructure_type_facts == NULL) {
        if (error_message != NULL)
            *error_message = pergyra_strdup("out of memory");
        return false;
    }
    routine->destructure_type_fact_capacity = count;
    for (size_t i = 0; i < count; i++) {
        const HIRDestructureTypeFact *source =
            &hir_routine->destructure_type_facts[i];
        MIRDestructureTypeFact *target = &routine->destructure_type_facts[i];
        if (source->function_syntax_id != routine->source_syntax_id
            || source->destructure_syntax_id == 0 || source->binding_syntax_id == 0
            || source->binding_count == 0
            || source->binding_index >= source->binding_count
            || source->binding_type_name == NULL
            || source->binding_type_name[0] == '\0'
            || mir_routine_destructure_type_fact(routine,
                source->destructure_syntax_id, source->binding_index) != NULL) {
            if (error_message != NULL)
                *error_message = pergyra_strdup(
                    "MIR destructure type facts have invalid or duplicate identity");
            goto fail;
        }
        *target = *source;
        target->binding_type_name = pergyra_strdup(source->binding_type_name);
        if (target->binding_type_name == NULL) {
            if (error_message != NULL)
                *error_message = pergyra_strdup("out of memory");
            goto fail;
        }
        routine->destructure_type_fact_count++;
    }
    return true;

fail:
    mir_free_destructure_type_facts(routine);
    return false;
}

void
mir_free_destructure_type_facts(MIRRoutine *routine)
{
    if (routine == NULL)
        return;
    for (size_t i = 0; i < routine->destructure_type_fact_count; i++)
        free(routine->destructure_type_facts[i].binding_type_name);
    free(routine->destructure_type_facts);
    routine->destructure_type_facts = NULL;
    routine->destructure_type_fact_count = 0;
    routine->destructure_type_fact_capacity = 0;
}
