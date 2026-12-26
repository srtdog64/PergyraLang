#ifndef PGY_NOMINAL_LAYER_CAPACITY_OWNER_H
#define PGY_NOMINAL_LAYER_CAPACITY_OWNER_H
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "../parser/ast.h"

typedef struct PgyNominalLayerSnapshot PgyNominalLayerSnapshot;
/* Mutable generation recorder only while semantic checker owns it. */
bool pgy_nominal_layer_record(PgyNominalLayerSnapshot **store,
    const ASTNode *program, const ASTNode *zone, const ASTNode *field,
    const ASTNode *checked_target);
bool pgy_nominal_layer_seal(PgyNominalLayerSnapshot **store,
    const ASTNode *program);
void pgy_nominal_layer_destroy(PgyNominalLayerSnapshot *store);
/* Read-only exact identity revalidation. No recapture of capacity. */
bool pgy_nominal_layer_program_current(const PgyNominalLayerSnapshot *store,
    const ASTNode *program);
bool pgy_nominal_layer_zone_current(const PgyNominalLayerSnapshot *store,
    const ASTNode *zone, size_t *row_count);
size_t pgy_nominal_layer_count(const PgyNominalLayerSnapshot *store);
typedef struct {
    uint32_t field_id, target_id;
    const char *name, *type_name;
    bool pool, relation;
    int capacity;
} PgyNominalLayerValue;
bool pgy_nominal_layer_value(const PgyNominalLayerSnapshot *store,
    const ASTNode *zone, const ASTNode *field, PgyNominalLayerValue *value);
const ASTNode *pgy_nominal_layer_target(const PgyNominalLayerSnapshot *store,
    size_t ordinal, uint32_t *id);
#endif
