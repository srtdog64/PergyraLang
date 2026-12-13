#include "transpiler_type_decl_schedule.h"

#include <stdlib.h>
#include <string.h>

#include "../../compiler/mir/mir_decl_headers.h"
#include "../codegen_type_decl_dependency.h"
#include "transpiler_class_decl_emit.h"
#include "transpiler_context.h"
#include "transpiler_decl_lookup.h"
#include "transpiler_enum_decl_emit.h"
#include "transpiler_inventory_view.h"

typedef enum {
    TYPE_DECL_READY,
    TYPE_DECL_WAITING,
    TYPE_DECL_INVALID
} TypeDeclReadiness;

static bool
dependency_emitted(void *state, size_t dependency_index,
                   CodegenTypeDeclDepKind kind)
{
    const bool *emitted = state;

    (void)kind;
    return emitted[dependency_index];
}

/* C declares a type once every layout and signature dependency is
 * declared; pointer-carried parameters may stay forward declared. */
static TypeDeclReadiness
type_decl_readiness(const CodegenTypeDeclIndex *index,
                    bool *emitted,
                    size_t header_index)
{
    switch (codegen_type_decl_dependencies(index, header_index,
                CODEGEN_TYPE_DECL_DEP_ALL, dependency_emitted, emitted)) {
    case CODEGEN_TYPE_DECL_DEPS_COMPLETE:
        return TYPE_DECL_READY;
    case CODEGEN_TYPE_DECL_DEPS_STOPPED:
        return TYPE_DECL_WAITING;
    case CODEGEN_TYPE_DECL_DEPS_MISSING_FACT:
        break;
    }
    return TYPE_DECL_INVALID;
}

static ASTNode *
find_enum_node(ASTNode **types, size_t type_count, const char *name)
{
    for (size_t i = 0; i < type_count; i++) {
        ASTNode *node = types != NULL ? types[i] : NULL;
        const char *candidate;

        if (node == NULL || node->type != AST_ENUM_DECL)
            continue;
        candidate = transpiler_decl_name_local(node);
        if (candidate != NULL && name != NULL
            && strcmp(candidate, name) == 0) {
            return node;
        }
    }
    return NULL;
}

static bool
emit_ready_kind(TranspilerCtx *ctx,
                ASTNode **types,
                size_t type_count,
                const CodegenTypeDeclIndex *index,
                bool *emitted,
                ASTNodeType requested_type,
                size_t *remaining,
                bool *made_progress)
{
    for (size_t i = 0; i < index->inventory->count; i++) {
        const MIRDeclHeader *header =
            mir_decl_header_inventory_get(index->inventory, i);
        ASTNodeType type;
        TypeDeclReadiness readiness;
        const char *name;

        if (header == NULL || emitted[i])
            continue;
        type = mir_decl_header_ast_type_or(header, AST_PROGRAM);
        if (type != requested_type)
            continue;
        readiness = type_decl_readiness(index, emitted, i);
        name = mir_decl_header_name(header);
        if (readiness == TYPE_DECL_INVALID) {
            transpiler_set_mir_inventory_missing(ctx,
                "MIR type declaration '%s' has a missing dependency type fact",
                name != NULL ? name : "(anonymous-type)");
            return false;
        }
        if (readiness == TYPE_DECL_WAITING)
            continue;
        if (type == AST_ENUM_DECL) {
            ASTNode *node = find_enum_node(types, type_count, name);
            if (node == NULL) {
                transpiler_set_mir_inventory_missing(ctx,
                    "MIR enum declaration '%s' has no source identity carrier",
                    name != NULL ? name : "(anonymous-enum)");
                return false;
            }
            emit_enum_decl_stmt(node, ctx);
        } else {
            emit_class_decl_from_mir_header(header, ctx);
        }
        if (ctx->backend_error != NULL)
            return false;
        emitted[i] = true;
        *remaining -= 1;
        *made_progress = true;
    }
    return true;
}

bool
transpiler_emit_mir_type_declarations(TranspilerCtx *ctx,
                                      ASTNode **types,
                                      size_t type_count)
{
    MIRDeclHeaderInventory inventory;
    CodegenTypeDeclIndex index;
    bool *emitted;
    size_t remaining = 0;
    size_t source_value_count = 0;
    bool ok = true;

    if (ctx == NULL)
        return false;
    for (size_t i = 0; i < type_count; i++) {
        ASTNode *node = types != NULL ? types[i] : NULL;

        if (node != NULL
            && (node->type == AST_CLASS_DECL
                || node->type == AST_ENUM_DECL)) {
            source_value_count += 1;
        }
    }
    transpiler_active_decl_header_inventory(ctx, &inventory);
    for (size_t i = 0; i < inventory.count; i++) {
        if (codegen_type_decl_is_value_type(
                mir_decl_header_inventory_get(&inventory, i))) {
            remaining += 1;
        }
    }
    if (remaining != source_value_count) {
        transpiler_set_mir_inventory_missing(ctx,
            "MIR type declaration inventory does not match source identity carriers");
        return false;
    }
    emitted = calloc(inventory.count > 0 ? inventory.count : 1,
                     sizeof(*emitted));
    if (emitted == NULL || !codegen_type_decl_index_init(&index, &inventory)) {
        free(emitted);
        transpiler_set_backend_error(ctx,
            "C backend: type declaration schedule allocation failed");
        return false;
    }
    while (remaining > 0) {
        bool made_progress = false;

        if (!emit_ready_kind(ctx, types, type_count, &index, emitted,
                AST_ENUM_DECL, &remaining, &made_progress)
            || !emit_ready_kind(ctx, types, type_count, &index, emitted,
                AST_CLASS_DECL, &remaining, &made_progress)) {
            ok = false;
            break;
        }
        if (!made_progress) {
            transpiler_set_backend_error(ctx,
                "C backend: cyclic by-value type declaration dependency");
            ok = false;
            break;
        }
    }
    codegen_type_decl_index_free(&index);
    free(emitted);
    return ok;
}
