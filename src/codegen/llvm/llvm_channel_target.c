/*
 * Copyright (c) 2026 Pergyra Language Project
 * LLVM channel target resolution.
 */

#ifdef PGY_LLVM_ENABLED

#include "llvm_expr_call_collections_extended.h"
#include "llvm_internal.h"

#include <string.h>

/* A channel operation passes the channel's address, so its operand names
 * storage: a local, or a field of one. */
bool
llvm_channel_is_place(const ASTNode *channel)
{
    return channel != NULL && (channel->type == AST_IDENTIFIER
        || channel->type == AST_MEMBER_ACCESS);
}

const char *
llvm_resolve_channel_target_inner(LLVMGenCtx *ctx, const ASTNode *channel)
{
    const char *inner = llvm_collection_receiver_inner(ctx, channel, "Channel");

    return inner != NULL && inner[0] != '\0' ? inner : NULL;
}

bool
llvm_resolve_channel_target(LLVMGenCtx *ctx, ASTNode *node,
                            ASTNode *channel,
                            const char *operation_name,
                            LLVMChannelTarget *out)
{
    LLVMVarEntry storage;

    if (out != NULL)
        memset(out, 0, sizeof(*out));
    if (ctx == NULL || out == NULL)
        return false;
    memset(&storage, 0, sizeof(storage));
    out->inner = llvm_resolve_channel_target_inner(ctx, channel);
    if (out->inner == NULL) {
        llvm_expr_set_missing_type_error(ctx, node, operation_name);
        return false;
    }
    if (!llvm_collection_required_receiver_var(ctx, node, channel,
            operation_name, "Channel", &storage, NULL))
        return false;
    out->name = storage.name;
    out->ptr = storage.alloca;
    return true;
}

#endif /* PGY_LLVM_ENABLED */
