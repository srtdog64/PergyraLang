#ifndef PERGYRA_MIR_STMT_POPULATION_H
#define PERGYRA_MIR_STMT_POPULATION_H

#include <stdbool.h>

#include "../mir.h"

bool mir_stmt_is_def_source(const ASTNode *stmt);
const char *mir_stmt_def_name(const ASTNode *stmt);
uint32_t mir_stmt_binding_syntax_id(const ASTNode *stmt);
bool mir_let_decl_requires_stmt_preservation(const ASTNode *stmt);
bool mir_stmt_requires_source_local_preservation(const ASTNode *stmt);
bool mir_stmt_is_control_flow(const ASTNode *stmt,
                              const MIRBasicBlock *mir_block);
void mir_set_inst_source_statement_fact(MIRInstruction *inst,
                                        const ASTNode *stmt,
                                        size_t index);
size_t mir_block_source_inventory_count(const MIRBasicBlock *block);
ASTNode **mir_block_source_inventory_items(const MIRBasicBlock *block);
bool mir_populate_stmt_instructions(MIRRoutine *routine);
bool mir_stmt_is_owned_transaction_failure(const MIRRoutine *routine,
                                          const MIRBasicBlock *block,
                                          const ASTNode *stmt);

#endif /* PERGYRA_MIR_STMT_POPULATION_H */
