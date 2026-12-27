/*
 * Copyright (c) 2025 Pergyra Language Project
 * All rights reserved.
 *
 * Function type construction and signature fact access.
 */

#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "type_system.h"

Type *
type_create_function(Type **params, size_t param_count, Type *return_type)
{
    char *name = NULL;
    Type **param_types = NULL;
    ParamMode *param_modes = NULL;
    uint32_t *param_escape_summary_masks = NULL;
    Type *t;

    if (return_type == NULL || return_type->name == NULL
        || (param_count > 0 && params == NULL)
        || param_count > SIZE_MAX / sizeof(*param_types)
        || param_count > SIZE_MAX / sizeof(*param_modes)
        || param_count > SIZE_MAX / sizeof(*param_escape_summary_masks))
        return NULL;

    /* Name: "(P0, P1) -> R" */
    size_t name_len = 3;
    for (size_t i = 0; i < param_count; i++) {
        size_t param_len;
        if (params[i] == NULL || params[i]->name == NULL)
            return NULL;
        param_len = strlen(params[i]->name);
        if (param_len > SIZE_MAX - 2 || name_len > SIZE_MAX - param_len - 2)
            return NULL;
        name_len += param_len + 2;
    }
    {
        size_t ret_len = strlen(return_type->name);
        if (name_len > SIZE_MAX - ret_len
            || name_len + ret_len > SIZE_MAX - 5)
            return NULL;
        name_len += ret_len + 5;
    }

    /* Stage fallible owned allocations before type_alloc enrolls a Type in
     * the per-analysis registry. A failed constructor must not leave a freed
     * Type in that registry for its final destructor to visit. */
    name = malloc(name_len);
    if (name == NULL)
        goto fail;
    {
        size_t offset = 0;
        name[offset++] = '(';
        for (size_t i = 0; i < param_count; i++) {
            size_t param_len = strlen(params[i]->name);
            memcpy(name + offset, params[i]->name, param_len);
            offset += param_len;
            if (i + 1 < param_count) {
                name[offset++] = ',';
                name[offset++] = ' ';
            }
        }
        name[offset++] = ')';
        name[offset++] = ' ';
        name[offset++] = '-';
        name[offset++] = '>';
        name[offset++] = ' ';
        {
            size_t ret_len = strlen(return_type->name);
            memcpy(name + offset, return_type->name, ret_len);
            offset += ret_len;
        }
        name[offset] = '\0';
    }

    if (param_count > 0) {
        param_types = calloc(param_count, sizeof(*param_types));
        if (param_types == NULL)
            goto fail;
        param_modes = calloc(param_count, sizeof(*param_modes));
        if (param_modes == NULL)
            goto fail;
        param_escape_summary_masks =
            calloc(param_count, sizeof(*param_escape_summary_masks));
        if (param_escape_summary_masks == NULL)
            goto fail;
        memcpy(param_types, params, param_count * sizeof(*param_types));
    }

    t = type_alloc();
    if (t == NULL)
        goto fail;
    t->kind = TYPE_KIND_FUNCTION;
    t->name = name;
    t->data.function.return_type = return_type;
    t->data.function.param_count = param_count;
    t->data.function.effect_mask = EFFECT_NONE;
    t->data.function.body_summary_mask = BODY_SUMMARY_NONE;
    t->data.function.has_body_summary_facts = false;
    t->data.function.has_param_escape_summary_facts = false;
    t->data.function.param_types = param_types;
    t->data.function.param_modes = param_modes;
    t->data.function.param_escape_summary_masks = param_escape_summary_masks;
    return t;

fail:
    free(param_escape_summary_masks);
    free(param_modes);
    free(param_types);
    free(name);
    return NULL;
}

Type *
type_function_return_type(const Type *type)
{
    if (type == NULL || type->kind != TYPE_KIND_FUNCTION)
        return NULL;
    return type->data.function.return_type;
}

void
type_function_set_return_type(Type *type, Type *return_type)
{
    if (type == NULL || type->kind != TYPE_KIND_FUNCTION)
        return;
    type->data.function.return_type = return_type;
}

size_t
type_function_param_count(const Type *type)
{
    if (type == NULL || type->kind != TYPE_KIND_FUNCTION)
        return 0;
    return type->data.function.param_count;
}

Type *
type_function_param_type(const Type *type, size_t index)
{
    if (type == NULL || type->kind != TYPE_KIND_FUNCTION)
        return NULL;
    if (index >= type->data.function.param_count)
        return NULL;
    return type->data.function.param_types[index];
}

Type **
type_function_param_types(const Type *type)
{
    if (type == NULL || type->kind != TYPE_KIND_FUNCTION)
        return NULL;
    return type->data.function.param_types;
}

ParamMode
type_function_param_mode(const Type *type, size_t index)
{
    if (type == NULL || type->kind != TYPE_KIND_FUNCTION)
        return PARAM_MODE_DEFAULT;
    if (index >= type->data.function.param_count)
        return PARAM_MODE_DEFAULT;
    if (type->data.function.param_modes == NULL)
        return PARAM_MODE_DEFAULT;
    return type->data.function.param_modes[index];
}

void
type_function_set_param_mode(Type *type, size_t index, ParamMode mode)
{
    if (type == NULL || type->kind != TYPE_KIND_FUNCTION)
        return;
    if (index >= type->data.function.param_count)
        return;
    if (type->data.function.param_modes == NULL)
        return;
    type->data.function.param_modes[index] = mode;
}

uint32_t
type_function_param_escape_summary(const Type *type, size_t index)
{
    if (type == NULL || type->kind != TYPE_KIND_FUNCTION)
        return 0;
    if (index >= type->data.function.param_count)
        return 0;
    if (type->data.function.param_escape_summary_masks == NULL)
        return 0;
    return type->data.function.param_escape_summary_masks[index];
}

bool
type_function_has_param_escape_summary(const Type *type, size_t index)
{
    return type != NULL
        && type->kind == TYPE_KIND_FUNCTION
        && type->data.function.has_param_escape_summary_facts
        && index < type->data.function.param_count
        && type->data.function.param_escape_summary_masks != NULL;
}

void
type_function_set_param_escape_summary(Type *type, size_t index,
                                       uint32_t summary)
{
    if (type == NULL || type->kind != TYPE_KIND_FUNCTION)
        return;
    if (index >= type->data.function.param_count)
        return;
    if (type->data.function.param_escape_summary_masks == NULL)
        return;
    type->data.function.param_escape_summary_masks[index] = summary;
}

void
type_function_finish_param_escape_summaries(Type *type)
{
    if (type == NULL || type->kind != TYPE_KIND_FUNCTION)
        return;
    if (type->data.function.param_count > 0
        && type->data.function.param_escape_summary_masks == NULL)
        return;
    type->data.function.has_param_escape_summary_facts = true;
}

void
type_function_set_effects(Type *type, uint32_t effect_mask)
{
    if (type == NULL || type->kind != TYPE_KIND_FUNCTION)
        return;
    type->data.function.effect_mask = effect_mask;
}

void
type_function_set_capabilities(Type *type, uint32_t capability_mask)
{
    if (type == NULL || type->kind != TYPE_KIND_FUNCTION)
        return;
    type->data.function.capability_mask = capability_mask;
}

void
type_function_set_body_summary(Type *type, uint32_t body_summary_mask)
{
    if (type == NULL || type->kind != TYPE_KIND_FUNCTION)
        return;
    type->data.function.body_summary_mask = body_summary_mask;
    type->data.function.has_body_summary_facts = true;
}
