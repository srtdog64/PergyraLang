#ifndef PERGYRA_DIR_INTERNAL_H
#define PERGYRA_DIR_INTERNAL_H

#include "../dir.h"

#include <sys/types.h>

bool dir_failf(DIRProgram *dir, const char *fmt, ...);
bool dir_track_owned_name(DIRProgram *dir, char *name);

ssize_t dir_find_node_by_name_kind(const DIRProgram *dir, const char *name, DIRNodeKind kind);
ssize_t dir_find_slot_node(const DIRProgram *dir,
                           DIRNodeKind kind,
                           const char *owner_name,
                           const char *slot_name);
ssize_t dir_find_any_node_by_name(const DIRProgram *dir, const char *name);
ssize_t dir_find_type_node_by_name(const DIRProgram *dir, const char *name);
ssize_t dir_find_ability_node_by_name(const DIRProgram *dir, const char *name);
ssize_t dir_find_role_node_by_name(const DIRProgram *dir, const char *name);
ssize_t dir_find_party_node_by_name(const DIRProgram *dir, const char *name);
ssize_t dir_find_roster_node_by_name(const DIRProgram *dir, const char *name);
ssize_t dir_find_zone_node_by_name(const DIRProgram *dir, const char *name);
ssize_t dir_find_effect_node_by_name(const DIRProgram *dir, const char *name);
ssize_t dir_find_relation_node_by_name(const DIRProgram *dir, const char *name);

bool dir_add_node(DIRProgram *dir, DIRNodeKind kind, const char *name, ASTNode *ast);
ssize_t dir_ensure_qualified_slot_node(DIRProgram *dir,
                                       DIRNodeKind kind,
                                       const char *owner_name,
                                       const char *slot_name,
                                       uint32_t owner_source_syntax_id,
                                       ASTNode *ast);
bool dir_add_named_edge(DIRProgram *dir,
                        DIREdgeKind kind,
                        size_t from_node_id,
                        size_t to_node_id,
                        const char *label,
                        const char *target_name);
bool dir_add_domain_topology_row(DIRProgram *dir,
                                 DIRDomainTopologyRow row);
const char *type_name(DIRProgram *dir, ASTNode *type_node);
bool dir_domain_slot_is_projection(ASTNode *slot);

bool dir_collect_nodes(DIRProgram *dir, ASTNode *program);
bool dir_collect_nodes_from_hir(DIRProgram *dir, const HIRProgram *hir);
bool dir_collect_intent_info(DIRProgram *dir, size_t from_id, ASTNode *node, const HIRProgram *hir);
bool dir_collect_zone_edges(DIRProgram *dir, size_t from_id, ASTNode *node);
bool dir_collect_relation_effect_slot_edges(DIRProgram *dir,
                                             size_t from_id,
                                             const char *owner_name,
                                             uint32_t owner_source_syntax_id,
                                             ASTNode **slots,
                                            size_t slot_count,
                                            ASTNode **refreshes,
                                            size_t refresh_count);
bool dir_collect_edges_and_intents(DIRProgram *dir, ASTNode *program);
bool dir_collect_edges_and_intents_from_hir(DIRProgram *dir,
                                             ASTNode *program,
                                             const HIRProgram *hir);

#endif
