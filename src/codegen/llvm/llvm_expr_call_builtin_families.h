/*
 * Copyright (c) 2026 Pergyra Language Project
 * Builtin call families that own a call spelling before declaration
 * selection.
 */

#ifndef PGY_LLVM_EXPR_CALL_BUILTIN_FAMILIES_H
#define PGY_LLVM_EXPR_CALL_BUILTIN_FAMILIES_H

#include "llvm_internal.h"

#include <stdbool.h>
#include <stddef.h>

/* Tries clone, constructors, subject projection, domain queries, Log, Rc,
 * slots, math, Array/allocator/text-builder builtins, collections, stdlib
 * string/file and runtime I/O, intent observability, Result/Option and
 * task/channel calls in that order. Sets *handled when one family owns the
 * spelling: the return value is then the call's value, NULL after a reported
 * error. With *handled false the call goes on to declaration selection. */
LLVMValueRef llvm_emit_builtin_family_call(ASTNode *node, LLVMGenCtx *ctx,
                                           const char *callee_name,
                                           size_t argc, bool *handled);

#endif
