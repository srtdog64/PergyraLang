/*
 * Copyright (c) 2025 Pergyra Language Project
 * All rights reserved.
 *
 * C backend extern declaration emission.
 */

#include <stdio.h>
#include <stdlib.h>

#include "../../parser/ast_api.h"
#include "../../common/string_compat.h"
#include "../../semantic/diag_codes.h"

#include "transpiler_extern.h"
#include "transpiler_context.h"
#include "transpiler_type_declarator.h"
#include "transpiler_type_require.h"
#include "transpiler_type_render.h"

void
emit_extern_block(ASTNode *node, TranspilerCtx *ctx)
{
    codebuf_write(ctx->out, "\n/* extern \"%s\" */\n",
                  ast_extern_block_abi(node) != NULL
                    ? ast_extern_block_abi(node) : "");

    size_t extern_count = 0;
    (void)ast_extern_block_declarations(node, &extern_count);
    for (size_t i = 0; i < extern_count; i++) {
        ASTNode *decl = ast_extern_block_declaration(node, i);
        if (decl == NULL || decl->type != AST_FUNC_DECL)
            continue;

        const char *name = ast_declaration_name(decl);
        if (name == NULL)
            continue;
        const char *ret_type = "void";
        char ret_type_buf[256];
        if (ast_func_return_type(decl) != NULL
            && transpiler_require_ast_c_type_copy(ctx,
                ast_func_return_type(decl),
                "extern return type",
                ret_type_buf,
                sizeof(ret_type_buf))) {
            ret_type = ret_type_buf;
        }

        codebuf_write(ctx->out, "%s %s(", ret_type, name);

        for (size_t j = 0; j < ast_func_param_count(decl); j++) {
            FuncParam *p = ast_func_param(decl, j);
            /* Inout call lowering passes an address. The external
             * declaration must use the same value-result carriage. A
             * function value needs a declarator, with one further pointer
             * level for inout; no raw type spelling or ABI cast. */
            if (p == NULL || p->name == NULL)
                return;
            const bool value_result = p->mode == PARAM_MODE_MUT_REF;
            if (p->type != NULL
                && (p->mode == PARAM_MODE_DEFAULT || value_result)
                && p->type->type == AST_EVENT_HANDLER_TYPE) {
                char *indirect_name = value_result
                    ? pergyra_strdup_printf("*%s", p->name) : NULL;
                if (value_result && indirect_name == NULL) {
                    transpiler_set_backend_error_with_hints(ctx,
                        PGY_CODE_C_TYPE_UNSUPPORTED,
                        PGY_CAUSE_C_TYPE_UNSUPPORTED,
                        PGY_FIX_USE_LLVM_BACKEND_OR_EXTEND_TRANSPILER,
                        "C backend extern declarator allocation failed");
                    return;
                }
                char *param_decl = pergyra_ast_typed_declarator_in_ctx(
                    ctx, p->type, value_result ? indirect_name : p->name);
                free(indirect_name);
                if (param_decl == NULL)
                    return;
                if (j > 0)
                    codebuf_write(ctx->out, ", ");
                codebuf_write(ctx->out, "%s", param_decl);
                free(param_decl);
                continue;
            }
            const char *pt = NULL;
            char pt_buf[256];
            char surface_desc[256];
            snprintf(surface_desc, sizeof(surface_desc),
                "extern parameter '%s' of '%s'",
                p != NULL && p->name != NULL ? p->name : "(anonymous)",
                name != NULL ? name : "(anonymous)");
            if (transpiler_require_ast_c_type_copy(ctx,
                    p != NULL ? p->type : NULL,
                    surface_desc,
                    pt_buf,
                    sizeof(pt_buf))) {
                pt = pt_buf;
            }
            if (pt == NULL)
                return;
            if (j > 0)
                codebuf_write(ctx->out, ", ");
            codebuf_write(ctx->out, "%s %s%s", pt,
                value_result ? "*" : "", p->name);
        }

        codebuf_write(ctx->out, ");\n");
    }
}
