#ifndef PERGYRA_MIR_DECL_HEADER_FIELDS_H
#define PERGYRA_MIR_DECL_HEADER_FIELDS_H

#include "../mir.h"

struct PgyNominalLayerSnapshot;
bool mir_decl_header_set_fields(MIRDeclHeader *header, ASTNode *decl,
    const struct PgyNominalLayerSnapshot *snapshot);
void mir_decl_header_free_fields(MIRDeclHeader *header);

#endif /* PERGYRA_MIR_DECL_HEADER_FIELDS_H */
