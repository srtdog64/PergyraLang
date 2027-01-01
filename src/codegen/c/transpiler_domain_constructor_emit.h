#ifndef PGY_TRANSPILER_DOMAIN_CONSTRUCTOR_EMIT_H
#define PGY_TRANSPILER_DOMAIN_CONSTRUCTOR_EMIT_H

#include "../transpiler.h"
#include "../../compiler/mir/mir_decl_headers.h"

char *transpiler_emit_class_constructor_with_type(ASTNode *call,
                                                  ASTNode *class_decl,
                                                  const char *ctor_type,
                                                  TranspilerCtx *ctx);
char *transpiler_emit_domain_constructor_for_decl(ASTNode *call,
                                                  ASTNode *decl,
                                                  const char *type_name,
                                                  TranspilerCtx *ctx);
char *transpiler_emit_enum_variant_constructor(ASTNode *call,
                                               const MIRDeclHeader *enum_header,
                                               const char *variant_name,
                                               const char *qualified_name,
                                               TranspilerCtx *ctx);

#endif /* PGY_TRANSPILER_DOMAIN_CONSTRUCTOR_EMIT_H */
