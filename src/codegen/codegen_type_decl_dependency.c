/*
 * Copyright (c) 2026 Pergyra Language Project
 * Type declaration dependencies shared by the C and LLVM backends.
 */

#include "codegen_type_decl_dependency.h"

#include <stdlib.h>
#include <string.h>

#include "../compiler/mir/mir_decl_headers.h"
#include "codegen_type_mapping.h"

typedef struct {
    const CodegenTypeDeclIndex *index;
    size_t host_index;
    CodegenTypeDeclDepKind kind;
    CodegenTypeDeclDepVisit visit;
    void *state;
} TypeDeclDepWalk;

bool
codegen_type_decl_is_value_type(const MIRDeclHeader *header)
{
    ASTNodeType type;

    if (header == NULL)
        return false;
    type = mir_decl_header_ast_type_or(header, AST_PROGRAM);
    return type == AST_CLASS_DECL || type == AST_ENUM_DECL;
}

static int
index_row_cmp(const void *a, const void *b)
{
    const CodegenTypeDeclIndexRow *ra = a;
    const CodegenTypeDeclIndexRow *rb = b;
    int c = strcmp(ra->name, rb->name);

    if (c != 0)
        return c;
    return ra->header_index < rb->header_index ? -1
        : ra->header_index > rb->header_index ? 1 : 0;
}

bool
codegen_type_decl_index_init(CodegenTypeDeclIndex *index,
                             const MIRDeclHeaderInventory *inventory)
{
    if (index == NULL || inventory == NULL)
        return false;
    index->inventory = inventory;
    index->count = 0;
    index->rows = calloc(inventory->count > 0 ? inventory->count : 1,
                         sizeof(*index->rows));
    if (index->rows == NULL)
        return false;
    for (size_t i = 0; i < inventory->count; i++) {
        const MIRDeclHeader *header = mir_decl_header_inventory_get(inventory, i);
        const char *name = mir_decl_header_name(header);

        if (!codegen_type_decl_is_value_type(header) || name == NULL)
            continue;
        index->rows[index->count].name = name;
        index->rows[index->count].header_index = i;
        index->count++;
    }
    qsort(index->rows, index->count, sizeof(*index->rows), index_row_cmp);
    return true;
}

void
codegen_type_decl_index_free(CodegenTypeDeclIndex *index)
{
    if (index == NULL)
        return;
    free(index->rows);
    index->rows = NULL;
    index->count = 0;
}

bool
codegen_type_decl_index_find(const CodegenTypeDeclIndex *index,
                             const char *name,
                             size_t *header_index_out)
{
    size_t lo = 0;
    size_t hi;

    if (index == NULL || name == NULL)
        return false;
    hi = index->count;
    while (lo < hi) {
        size_t mid = lo + (hi - lo) / 2;
        if (strcmp(index->rows[mid].name, name) < 0)
            lo = mid + 1;
        else
            hi = mid;
    }
    if (lo >= index->count || strcmp(index->rows[lo].name, name) != 0)
        return false;
    if (header_index_out != NULL)
        *header_index_out = index->rows[lo].header_index;
    return true;
}

static CodegenTypeDeclDepsStatus
walk_type_name(TypeDeclDepWalk *walk, const char *type_name)
{
    char first_arg[512];
    char second_arg[512];
    size_t dependency;
    CodegenTypeDeclDepsStatus status;

    if (type_name == NULL || type_name[0] == '\0')
        return CODEGEN_TYPE_DECL_DEPS_MISSING_FACT;
    if (transpiler_type_name_is_option(type_name)) {
        copy_constructed_arg_name_at(
            type_name, 0, first_arg, sizeof(first_arg));
        if (strcmp(first_arg, "Unknown") == 0)
            return CODEGEN_TYPE_DECL_DEPS_MISSING_FACT;
        return walk_type_name(walk, first_arg);
    }
    if (transpiler_type_name_is_result(type_name)) {
        copy_constructed_arg_name_at(
            type_name, 0, first_arg, sizeof(first_arg));
        copy_constructed_arg_name_at(
            type_name, 1, second_arg, sizeof(second_arg));
        if (strcmp(first_arg, "Unknown") == 0)
            return CODEGEN_TYPE_DECL_DEPS_MISSING_FACT;
        /* The one-argument bootstrap Result<T> owns a fixed runtime row.
         * Only explicit Result<T, E> materializations are declarations. */
        if (strcmp(second_arg, "Unknown") == 0)
            return CODEGEN_TYPE_DECL_DEPS_COMPLETE;
        status = walk_type_name(walk, first_arg);
        if (status != CODEGEN_TYPE_DECL_DEPS_COMPLETE)
            return status;
        return walk_type_name(walk, second_arg);
    }
    if (!codegen_type_decl_index_find(walk->index, type_name, &dependency))
        return CODEGEN_TYPE_DECL_DEPS_COMPLETE;
    if (walk->kind == CODEGEN_TYPE_DECL_DEP_SIGNATURE
        && dependency == walk->host_index) {
        return CODEGEN_TYPE_DECL_DEPS_COMPLETE;
    }
    return walk->visit(walk->state, dependency, walk->kind)
        ? CODEGEN_TYPE_DECL_DEPS_COMPLETE
        : CODEGEN_TYPE_DECL_DEPS_STOPPED;
}

static bool
uses_pointer_carriage(const CodegenTypeDeclIndex *index, const char *type_name)
{
    size_t dependency;

    if (type_name == NULL || type_name[0] == '\0'
        || !codegen_type_decl_index_find(index, type_name, &dependency)) {
        return false;
    }
    return mir_decl_header_uses_pointer_self(
        mir_decl_header_inventory_get(index->inventory, dependency));
}

static CodegenTypeDeclDepsStatus
walk_layout(TypeDeclDepWalk *walk, const MIRDeclHeader *header)
{
    CodegenTypeDeclDepsStatus status;

    walk->kind = CODEGEN_TYPE_DECL_DEP_LAYOUT;
    if (mir_decl_header_ast_type_or(header, AST_PROGRAM) == AST_ENUM_DECL) {
        for (size_t i = 0; i < mir_decl_header_enum_variant_count(header); i++) {
            const MIRDeclEnumVariant *variant =
                mir_decl_header_enum_variant(header, i);
            for (size_t p = 0; p < mir_decl_enum_variant_param_count(variant); p++) {
                status = walk_type_name(walk,
                    mir_decl_enum_variant_param_type_name(variant, p));
                if (status != CODEGEN_TYPE_DECL_DEPS_COMPLETE)
                    return status;
            }
        }
        return CODEGEN_TYPE_DECL_DEPS_COMPLETE;
    }
    for (size_t i = 0; i < mir_decl_header_field_count(header); i++) {
        status = walk_type_name(walk,
            mir_decl_field_type_name(mir_decl_header_field(header, i)));
        if (status != CODEGEN_TYPE_DECL_DEPS_COMPLETE)
            return status;
    }
    return CODEGEN_TYPE_DECL_DEPS_COMPLETE;
}

static CodegenTypeDeclDepsStatus
walk_signatures(TypeDeclDepWalk *walk, const MIRDeclHeader *header)
{
    CodegenTypeDeclDepsStatus status;

    walk->kind = CODEGEN_TYPE_DECL_DEP_SIGNATURE;
    for (size_t m = 0; m < mir_decl_header_method_count(header); m++) {
        const MIRDeclMethod *method = mir_decl_header_method(header, m);

        status = walk_type_name(walk, mir_decl_method_return_type_name(method));
        if (status != CODEGEN_TYPE_DECL_DEPS_COMPLETE)
            return status;
        for (size_t i = 0; i < mir_decl_method_param_count(method); i++) {
            FuncParam *param = mir_decl_method_param(method, i);
            const char *type_name = mir_decl_method_param_type_name(method, i);

            if (param != NULL && param->name != NULL
                && strcmp(param->name, "self") == 0) {
                continue;
            }
            if (uses_pointer_carriage(walk->index, type_name))
                continue;
            status = walk_type_name(walk, type_name);
            if (status != CODEGEN_TYPE_DECL_DEPS_COMPLETE)
                return status;
        }
    }
    return CODEGEN_TYPE_DECL_DEPS_COMPLETE;
}

CodegenTypeDeclDepsStatus
codegen_type_decl_dependencies(const CodegenTypeDeclIndex *index,
                               size_t header_index,
                               unsigned kinds,
                               CodegenTypeDeclDepVisit visit,
                               void *state)
{
    const MIRDeclHeader *header;
    TypeDeclDepWalk walk;
    CodegenTypeDeclDepsStatus status;

    if (index == NULL || visit == NULL)
        return CODEGEN_TYPE_DECL_DEPS_MISSING_FACT;
    header = mir_decl_header_inventory_get(index->inventory, header_index);
    if (!codegen_type_decl_is_value_type(header))
        return CODEGEN_TYPE_DECL_DEPS_COMPLETE;
    walk.index = index;
    walk.host_index = header_index;
    walk.kind = CODEGEN_TYPE_DECL_DEP_LAYOUT;
    walk.visit = visit;
    walk.state = state;
    if ((kinds & CODEGEN_TYPE_DECL_DEP_LAYOUT) != 0) {
        status = walk_layout(&walk, header);
        if (status != CODEGEN_TYPE_DECL_DEPS_COMPLETE)
            return status;
    }
    if ((kinds & CODEGEN_TYPE_DECL_DEP_SIGNATURE) != 0)
        return walk_signatures(&walk, header);
    return CODEGEN_TYPE_DECL_DEPS_COMPLETE;
}
