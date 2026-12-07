#include "mir_source_local_types_shared.h"

void
mir_routine_source_local_type_names_clear(MIRRoutine *routine)
{
    if (routine == NULL)
        return;
    if (routine->source_local_types != NULL) {
        for (size_t i = 0; i < routine->source_local_type_count; i++) {
            free(routine->source_local_types[i].name);
            free(routine->source_local_types[i].type_name);
            free(routine->source_local_types[i].initializer_call_value_type_name);
            free(routine->source_local_types[i].callable_return_type_name);
            if (routine->source_local_types[i].callable_param_type_names != NULL) {
                for (size_t j = 0;
                     j < routine->source_local_types[i].callable_param_count;
                     j++) {
                    free(routine->source_local_types[i]
                        .callable_param_type_names[j]);
                }
                free(routine->source_local_types[i]
                    .callable_param_type_names);
            }
        }
    }
    free(routine->source_local_types);
    routine->source_local_types = NULL;
    routine->source_local_type_count = 0;
    routine->source_local_type_capacity = 0;
}

bool
mir_source_local_type_append_name(const MIRProgram *program,
                                  MIRRoutine *routine,
                                  const char *name,
                                  const char *type_name,
                                  uint32_t binding_syntax_id)
{
    const char *effective_type_name = type_name;

    if (routine == NULL || name == NULL || type_name == NULL
        || type_name[0] == '\0') {
        return true;
    }
    if (binding_syntax_id == 0)
        return false;
    if (program != NULL) {
        const char *alias_target =
            mir_decl_header_resolve_type_alias_target_type_name(
                program, type_name);
        if (alias_target != NULL)
            effective_type_name = alias_target;
    }
    for (size_t i = 0; i < routine->source_local_type_count; i++) {
        const MIRSourceLocalType *prior = &routine->source_local_types[i];
        if (prior->binding_syntax_id == binding_syntax_id) {
            return prior->name != NULL && prior->type_name != NULL
                && strcmp(prior->name, name) == 0
                && strcmp(prior->type_name, effective_type_name) == 0;
        }
    }
    if (routine->source_local_type_count
        == routine->source_local_type_capacity) {
        size_t next = routine->source_local_type_capacity == 0
            ? 8
            : routine->source_local_type_capacity * 2;
        if (next < routine->source_local_type_capacity
            || next > SIZE_MAX / sizeof(MIRSourceLocalType)) {
            return false;
        }
        MIRSourceLocalType *grown = realloc(routine->source_local_types,
            next * sizeof(MIRSourceLocalType));
        if (grown == NULL)
            return false;
        routine->source_local_types = grown;
        routine->source_local_type_capacity = next;
    }

    char *type_name_copy = mir_capture_type_name(NULL, effective_type_name);
    if (type_name_copy == NULL)
        return false;
    char *name_copy = pergyra_strdup(name);
    if (name_copy == NULL) {
        free(type_name_copy);
        return false;
    }
    routine->source_local_types[routine->source_local_type_count].name =
        name_copy;
    routine->source_local_types[routine->source_local_type_count].type_name =
        type_name_copy;
    routine->source_local_types[routine->source_local_type_count].binding_syntax_id =
        binding_syntax_id;
    routine->source_local_types[routine->source_local_type_count].is_callable =
        false;
    routine->source_local_types[routine->source_local_type_count].initializer_call_syntax_id = 0;
    routine->source_local_types[routine->source_local_type_count].initializer_collection_producer = 0;
    routine->source_local_types[routine->source_local_type_count].initializer_call_value_type_name = NULL;
    routine->source_local_types[routine->source_local_type_count]
        .is_closure_local = false;
    routine->source_local_types[routine->source_local_type_count]
        .callable_return_type_name = NULL;
    routine->source_local_types[routine->source_local_type_count]
        .callable_param_type_names = NULL;
    routine->source_local_types[routine->source_local_type_count]
        .callable_param_count = 0;
    routine->source_local_type_count++;
    return true;
}

bool
mir_source_local_type_append_callable(const MIRProgram *program,
                                      MIRRoutine *routine,
                                      const char *name,
                                      ASTNode *type_node,
                                      uint32_t binding_syntax_id)
{
    char **param_type_names = NULL;
    char *return_type_name = NULL;
    char *surface_type_name = NULL;
    size_t before_count;
    size_t param_count;

    if (routine == NULL || name == NULL || type_node == NULL
        || type_node->type != AST_EVENT_HANDLER_TYPE) {
        return true;
    }

    param_count = ast_event_handler_param_count(type_node);
    if (param_count > 0) {
        param_type_names = calloc(param_count, sizeof(char *));
        if (param_type_names == NULL)
            return false;
        for (size_t i = 0; i < param_count; i++) {
            char *rendered = mir_capture_type_name(
                ast_event_handler_param_type(type_node, i), NULL);
            const char *effective = rendered;
            if (rendered == NULL)
                goto fail;
            if (program != NULL) {
                const char *alias_target =
                    mir_decl_header_resolve_type_alias_target_type_name(
                        program, rendered);
                if (alias_target != NULL)
                    effective = alias_target;
            }
            param_type_names[i] = mir_capture_type_name(NULL, effective);
            free(rendered);
            if (param_type_names[i] == NULL)
                goto fail;
        }
    }

    {
        ASTNode *return_type = ast_event_handler_return_type(type_node);
        if (return_type != NULL) {
            char *rendered = mir_capture_type_name(return_type, NULL);
            const char *effective = rendered;
            if (rendered == NULL)
                goto fail;
            if (program != NULL) {
                const char *alias_target =
                    mir_decl_header_resolve_type_alias_target_type_name(
                        program, rendered);
                if (alias_target != NULL)
                    effective = alias_target;
            }
            return_type_name = mir_capture_type_name(NULL, effective);
            free(rendered);
            if (return_type_name == NULL)
                goto fail;
        } else {
            return_type_name = pergyra_strdup("Void");
            if (return_type_name == NULL)
                goto fail;
        }
    }

    {
        size_t size = 6; /* "func(" + NUL */
        size_t used;
        for (size_t i = 0; i < param_count; i++)
            size += strlen(param_type_names[i]) + (i > 0 ? 1 : 0);
        size += 3 + strlen(return_type_name);
        surface_type_name = malloc(size);
        if (surface_type_name == NULL)
            goto fail;
        used = pergyra_str_copy(surface_type_name, size, "func(");
        if (used != strlen("func("))
            goto fail;
        for (size_t i = 0; i < param_count; i++) {
            if (i > 0) {
                size_t next = pergyra_str_append(surface_type_name, size, ",");
                if (next != used + 1)
                    goto fail;
                used = next;
            }
            {
                size_t param_len = strlen(param_type_names[i]);
                size_t next = pergyra_str_append(
                    surface_type_name, size, param_type_names[i]);
                if (next != used + param_len)
                    goto fail;
                used = next;
            }
        }
        {
            size_t next = pergyra_str_append(surface_type_name, size, ")->");
            if (next != used + 3)
                goto fail;
            used = next;
        }
        {
            size_t return_len = strlen(return_type_name);
            size_t next = pergyra_str_append(
                surface_type_name, size, return_type_name);
            if (next != used + return_len)
                goto fail;
        }
    }

    before_count = routine->source_local_type_count;
    if (!mir_source_local_type_append_name(program, routine, name,
            surface_type_name, binding_syntax_id)) {
        goto fail;
    }
    if (routine->source_local_type_count == before_count) {
        free(surface_type_name);
        free(return_type_name);
        if (param_type_names != NULL) {
            for (size_t i = 0; i < param_count; i++)
                free(param_type_names[i]);
            free(param_type_names);
        }
        return true;
    }
    {
        MIRSourceLocalType *entry =
            &routine->source_local_types[routine->source_local_type_count - 1];
        entry->is_callable = true;
        entry->callable_return_type_name = return_type_name;
        entry->callable_param_type_names = param_type_names;
        entry->callable_param_count = param_count;
        return_type_name = NULL;
        param_type_names = NULL;
    }
    free(surface_type_name);
    return true;

fail:
    free(surface_type_name);
    free(return_type_name);
    if (param_type_names != NULL) {
        for (size_t i = 0; i < param_count; i++)
            free(param_type_names[i]);
        free(param_type_names);
    }
    return false;
}

bool
mir_source_local_type_append(const MIRProgram *program,
                             MIRRoutine *routine,
                             const char *name,
                             ASTNode *type_node,
                             uint32_t binding_syntax_id)
{
    char *rendered;
    bool ok;

    if (routine == NULL || name == NULL || type_node == NULL) {
        return true;
    }
    if (type_node->type == AST_EVENT_HANDLER_TYPE)
        return mir_source_local_type_append_callable(program, routine, name,
            type_node, binding_syntax_id);
    if (type_node->type != AST_TYPE)
        return true;

    rendered = mir_capture_type_name(type_node, NULL);
    if (rendered == NULL)
        return false;
    ok = mir_source_local_type_append_name(program, routine, name, rendered,
        binding_syntax_id);
    free(rendered);
    return ok;
}

ASTNode *
mir_source_local_top_level_callable_return_type(const MIRProgram *program,
                                                const char *callee_name)
{
    if (program == NULL || callee_name == NULL)
        return NULL;
    for (size_t i = 0; i < program->routine_count; i++) {
        const MIRRoutine *candidate = &program->routines[i];
        if (candidate->name == NULL
            || strcmp(candidate->name, callee_name) != 0
            || candidate->kind != MIR_SCOPE_FUNCTION
            || !candidate->has_signature
            || candidate->return_type == NULL
            || candidate->return_type->type != AST_EVENT_HANDLER_TYPE) {
            continue;
        }
        return candidate->return_type;
    }
    return NULL;
}
