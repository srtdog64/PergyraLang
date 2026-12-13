#ifndef PERGYRA_CODEGEN_TYPE_DECL_DEPENDENCY_H
#define PERGYRA_CODEGEN_TYPE_DECL_DEPENDENCY_H

/*
 * Type declaration dependencies.
 *
 * A value type declaration (a class/struct or an enum) needs some other
 * value type declarations before a backend can lay it out or declare its
 * methods:
 *   - layout: the value types its fields and enum payloads hold by value,
 *     directly or through Option and Result arguments. The declaration
 *     itself counts, so a by-value self reference is a cycle.
 *   - signature: the value types its method return and parameter types
 *     name, except the host itself, `self`, and pointer-carried types.
 * This owner answers which declarations those are, from the MIR
 * declaration headers. The C type declaration schedule and the LLVM
 * nominal registration both read it; each keeps its own order.
 */

#include <stdbool.h>
#include <stddef.h>

#include "../compiler/mir.h"

typedef enum {
    CODEGEN_TYPE_DECL_DEP_LAYOUT = 1u << 0,
    CODEGEN_TYPE_DECL_DEP_SIGNATURE = 1u << 1
} CodegenTypeDeclDepKind;

#define CODEGEN_TYPE_DECL_DEP_ALL \
    (CODEGEN_TYPE_DECL_DEP_LAYOUT | CODEGEN_TYPE_DECL_DEP_SIGNATURE)

typedef enum {
    CODEGEN_TYPE_DECL_DEPS_COMPLETE,
    /* the visitor returned false */
    CODEGEN_TYPE_DECL_DEPS_STOPPED,
    /* a dependency type name is missing or names Unknown */
    CODEGEN_TYPE_DECL_DEPS_MISSING_FACT
} CodegenTypeDeclDepsStatus;

typedef struct {
    const char *name;
    size_t header_index;
} CodegenTypeDeclIndexRow;

/* The value type headers of one inventory, ordered by name and, for one
 * name, by inventory position; a lookup answers the first declaration of
 * that name in inventory order. */
typedef struct {
    const MIRDeclHeaderInventory *inventory;
    CodegenTypeDeclIndexRow *rows;
    size_t count;
} CodegenTypeDeclIndex;

/* Return false to stop the walk. */
typedef bool (*CodegenTypeDeclDepVisit)(void *state,
                                        size_t dependency_index,
                                        CodegenTypeDeclDepKind kind);

bool codegen_type_decl_is_value_type(const MIRDeclHeader *header);

bool codegen_type_decl_index_init(CodegenTypeDeclIndex *index,
                                  const MIRDeclHeaderInventory *inventory);
void codegen_type_decl_index_free(CodegenTypeDeclIndex *index);
bool codegen_type_decl_index_find(const CodegenTypeDeclIndex *index,
                                  const char *name,
                                  size_t *header_index_out);

/* Visit, in declaration order (fields or payloads, then methods), each
 * dependency of the header at `header_index` whose kind is in `kinds`. */
CodegenTypeDeclDepsStatus codegen_type_decl_dependencies(
    const CodegenTypeDeclIndex *index,
    size_t header_index,
    unsigned kinds,
    CodegenTypeDeclDepVisit visit,
    void *state);

#endif /* PERGYRA_CODEGEN_TYPE_DECL_DEPENDENCY_H */
