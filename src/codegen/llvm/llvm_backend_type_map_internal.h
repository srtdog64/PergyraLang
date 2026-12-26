/*
 * Copyright (c) 2025 Pergyra Language Project
 * Internal helpers shared by LLVM backend type-map owners.
 */

#ifndef PERGYRA_LLVM_BACKEND_TYPE_MAP_INTERNAL_H
#define PERGYRA_LLVM_BACKEND_TYPE_MAP_INTERNAL_H

#ifdef PGY_LLVM_ENABLED

#include "llvm_internal.h"

LLVMTypeRef pergyra_type_to_llvm(LLVMGenCtx *ctx, const char *type_name);
LLVMTypeRef llvm_tuple_type_from_rendered_name(LLVMGenCtx *ctx,
                                               const char *type_name);
LLVMTypeRef llvm_resolve_generic_formal_default(LLVMGenCtx *ctx,
                                                const char *type_name);
/* MIR owns callable (EventHandler) shape after signature lowering.  LLVM
 * declaration consumers must use this row instead of reopening the retained
 * AST event-handler node. */
LLVMTypeRef llvm_mir_callable_sig_to_llvm(LLVMGenCtx *ctx,
                                          const MIRCallableSig *sig);
LLVMTypeRef llvm_mir_callable_function_type(LLVMGenCtx *ctx,
                                             const MIRCallableSig *sig);
LLVMTypeRef llvm_mir_callable_component_type(LLVMGenCtx *ctx,
                                              const char *type_name);

char *llvm_render_type_name(ASTNode *type_node);
char *llvm_render_type_name_scratch(ASTNode *type_node, PgyArena *arena);
char *llvm_render_type_name_in_ctx(LLVMGenCtx *ctx, ASTNode *type_node);
char *llvm_render_type_name_scratch_in_ctx(LLVMGenCtx *ctx, ASTNode *type_node,
                                           PgyArena *arena);
const char *llvm_type_name_resolve_aliases(LLVMGenCtx *ctx,
                                           const char *type_name);
char *llvm_render_alias_target_type_name_from_headers(LLVMGenCtx *ctx,
                                                      const char *type_name,
                                                      PgyArena *arena);

#endif /* PGY_LLVM_ENABLED */

#endif /* PERGYRA_LLVM_BACKEND_TYPE_MAP_INTERNAL_H */
