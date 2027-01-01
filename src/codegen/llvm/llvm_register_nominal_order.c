/*
 * Copyright (c) 2025 Pergyra Language Project
 * All rights reserved.
 *
 * LLVM backend nominal registration order: each active struct or enum
 * registers after the by-value layout dependencies that
 * codegen_type_decl_dependency.h names for it.
 */

#ifdef PGY_LLVM_ENABLED

#include "llvm_internal.h"
#include "llvm_inventory_decl_lookup.h"
#include "../../compiler/mir/mir_decl_headers.h"
#include "../codegen_type_decl_dependency.h"

/* Nominal registration order.
 *
 * LLVM sets a struct body from its field types, so a nominal's by-value
 * layout dependencies (codegen_type_decl_dependency.h) register before it.
 * An enum registers its method signatures with itself, so its signature
 * dependencies register first too; class methods register in a later pass.
 * Nominals that depend on no later declaration keep the active inventory
 * order. A layout dependency that is still registering is a by-value cycle
 * and is refused, as the C type declaration schedule refuses it. Every named
 * struct is declared first, without its body, so a container of a later
 * declaration needs no order. */
typedef enum {
    LLVM_NOMINAL_ORDER_PENDING = 0,
    LLVM_NOMINAL_ORDER_REGISTERING,
    LLVM_NOMINAL_ORDER_DONE
} LLVMNominalOrderState;

typedef struct {
    LLVMGenCtx *ctx;
    const CodegenTypeDeclIndex *index;
    LLVMNominalOrderState *state;   /* by declaration header index */
    ASTNode **node;                 /* by declaration header index */
} LLVMNominalOrder;

static void
llvm_register_nominal_in_order(LLVMNominalOrder *order, size_t header_index);

static bool
llvm_register_nominal_dependency(void *state, size_t dependency_index,
                                 CodegenTypeDeclDepKind kind)
{
    LLVMNominalOrder *order = state;

    if (order->state[dependency_index] == LLVM_NOMINAL_ORDER_PENDING) {
        llvm_register_nominal_in_order(order, dependency_index);
        return !order->ctx->has_error;
    }
    if (order->state[dependency_index] == LLVM_NOMINAL_ORDER_REGISTERING
        && kind == CODEGEN_TYPE_DECL_DEP_LAYOUT) {
        llvm_set_error(order->ctx,
            "LLVM backend: cyclic by-value type declaration dependency");
        return false;
    }
    return true;
}

static void
llvm_register_nominal_in_order(LLVMNominalOrder *order, size_t header_index)
{
    LLVMGenCtx *ctx = order->ctx;
    const MIRDeclHeader *header =
        mir_decl_header_inventory_get(order->index->inventory, header_index);
    const char *name = mir_decl_header_name(header);
    unsigned kinds =
        mir_decl_header_ast_type_or(header, AST_PROGRAM) == AST_ENUM_DECL
            ? CODEGEN_TYPE_DECL_DEP_ALL
            : CODEGEN_TYPE_DECL_DEP_LAYOUT;

    order->state[header_index] = LLVM_NOMINAL_ORDER_REGISTERING;
    if (order->node[header_index] == NULL) {
        llvm_set_mir_inventory_missing(ctx,
            "MIR type declaration '%s' has no source identity carrier",
            name != NULL ? name : "(anonymous-type)");
        return;
    }
    if (codegen_type_decl_dependencies(order->index, header_index, kinds,
            llvm_register_nominal_dependency, order)
            == CODEGEN_TYPE_DECL_DEPS_MISSING_FACT
        && !ctx->has_error) {
        llvm_set_mir_inventory_missing(ctx,
            "MIR type declaration '%s' has a missing dependency type fact",
            name != NULL ? name : "(anonymous-type)");
    }
    if (!ctx->has_error)
        llvm_register_nominal_decl(ctx, order->node[header_index]);
    order->state[header_index] = LLVM_NOMINAL_ORDER_DONE;
}

static bool
llvm_nominal_node_is_value_type(const ASTNode *stmt)
{
    return stmt != NULL
        && (stmt->type == AST_CLASS_DECL || stmt->type == AST_ENUM_DECL);
}

void
llvm_register_active_nominal_types(LLVMGenCtx *ctx)
{
    ASTNode **nominal_nodes = NULL;
    size_t nominal_count = 0;
    MIRDeclHeaderInventory inventory = { NULL, 0 };
    CodegenTypeDeclIndex index;
    LLVMNominalOrder order;
    size_t header_index;

    if (ctx == NULL)
        return;

    llvm_active_nominal_inventory(ctx, &nominal_nodes, &nominal_count);
    if (ctx->mir != NULL)
        mir_decl_header_inventory_from_program(ctx->mir, &inventory);
    if (!codegen_type_decl_index_init(&index, &inventory)) {
        llvm_set_error(ctx, "LLVM nominal registration order allocation failed");
        return;
    }
    order.ctx = ctx;
    order.index = &index;
    order.state = pgy_arena_calloc(&ctx->scratch,
        (inventory.count > 0 ? inventory.count : 1) * sizeof(*order.state));
    order.node = pgy_arena_calloc(&ctx->scratch,
        (inventory.count > 0 ? inventory.count : 1) * sizeof(*order.node));
    if (order.state == NULL || order.node == NULL) {
        codegen_type_decl_index_free(&index);
        llvm_set_error(ctx, "LLVM nominal registration order allocation failed");
        return;
    }
    for (size_t i = 0; i < nominal_count; i++) {
        ASTNode *stmt = nominal_nodes != NULL ? nominal_nodes[i] : NULL;
        if (llvm_nominal_node_is_value_type(stmt)
            && codegen_type_decl_index_find(&index,
                   llvm_decl_node_name(stmt), &header_index)
            && order.node[header_index] == NULL) {
            order.node[header_index] = stmt;
            llvm_declare_nominal_type(ctx, stmt);
        }
    }
    for (size_t i = 0; i < nominal_count && !ctx->has_error; i++) {
        ASTNode *stmt = nominal_nodes != NULL ? nominal_nodes[i] : NULL;
        if (!llvm_nominal_node_is_value_type(stmt))
            continue;
        if (!codegen_type_decl_index_find(&index, llvm_decl_node_name(stmt),
                &header_index)
            || order.node[header_index] != stmt) {
            /* No declaration header of its own: registration reports the
             * missing header, or skips a duplicate name, as before. */
            llvm_register_nominal_decl(ctx, stmt);
            continue;
        }
        if (order.state[header_index] == LLVM_NOMINAL_ORDER_PENDING)
            llvm_register_nominal_in_order(&order, header_index);
    }
    codegen_type_decl_index_free(&index);
}

#endif /* PGY_LLVM_ENABLED */
