/* Shared by the mir_value_release*.c files. */

#ifndef PGY_MIR_VALUE_RELEASE_INTERNAL_H
#define PGY_MIR_VALUE_RELEASE_INTERNAL_H

#include "mir_value_release.h"

#include "../../parser/ast_api.h"

#define MIR_VALUE_NONE SIZE_MAX

/* What one occurrence of a value does to the storage the value holds.
 * READ leaves the storage and its address alone, HOLD may change either in
 * place and leaves the storage with the value, KEPT says a local map holds
 * the storage until the routine returns. */
typedef enum
{
    MIR_VALUE_USE_UNKNOWN,
    MIR_VALUE_USE_READ,
    MIR_VALUE_USE_HOLD,
    MIR_VALUE_USE_KEPT
} MIRValueUse;

enum { MIR_VALUE_LIVE_IN = 1, MIR_VALUE_LIVE_OUT = 2, MIR_VALUE_HANDED_ON = 4 };

typedef struct
{
    uint32_t    syntax_id;
    const char *type_name;
    MIRResourceRuntimeRow release;
    bool        is_slice;
    bool        is_text;
    bool        in_defer;
    size_t      param;      /* the parameter this is, or none */
    bool        escapes;    /* of a parameter: a use that may keep it */
    size_t      named;      /* occurrences in the instruction being read */
    size_t      answered;   /* of those, the ones with a known use */
    bool        changed;    /* one of them may change the storage in place */
    bool        kept;       /* one of them puts it in a local map */
    bool        replaced;   /* the instruction stores another value over it */
} MIRValueBinding;

typedef struct
{
    const char *name;
    size_t      binding, block;
    size_t      group;      /* union-find parent */
    size_t      looks_at;   /* the value this one only reads through */
    bool        joined, changed, kept, replaced, unknown;
    bool        born;       /* of a group: storage was made for one of them */
} MIRValueRow;

/* An expression put into a value, or returned when `value` is none. */
typedef struct
{
    const MIRInstruction *inst;
    const ASTNode *source;
    size_t block, value;
    size_t from;            /* the value the source names */
    size_t param;           /* the parameter binding the source names */
    bool   born, in_place;
    bool   used_after;      /* `from` is needed again in this block */
    bool   alias;           /* `from` stays in use, and a view will not do */
} MIRValueStore;

typedef struct
{
    const MIRRoutine *r;
    MIRValueBinding *bindings;
    size_t   binding_count;
    MIRValueRow *values;
    size_t   value_count;
    size_t  *slots, slot_mask;
    uint8_t *state;         /* block_count rows of value_count flags */
    size_t  *touched, touched_count;
    MIRValueStore *stores;
    size_t   store_count, store_capacity;
    const MIRInstruction *reading;
    bool     opaque;
} MIRValuePlan;

/* mir_value_release_flow.c */
bool mir_value_routine_has_plan(const MIRRoutine *r);
bool mir_value_plan_make(MIRValuePlan *p, const MIRRoutine *r);
void mir_value_plan_free(MIRValuePlan *p);
bool mir_value_plan_owns(MIRValuePlan *p, size_t value);
size_t mir_value_plan_group(MIRValuePlan *p, size_t value);
uint8_t *mir_value_plan_state(const MIRValuePlan *p, size_t block, size_t value);

/* mir_value_release_uses.c */

/* The release of a type whose storage one local value can own. */
const MIRResourceRuntimeRow *mir_value_release_row(const char *type_name);

/* The argument `ordinal` of `call`, passed as a plain name. */
MIRValueUse mir_value_call_use(const MIRRoutine *r, const MIRInstruction *inst,
                               const ASTNode *call, size_t ordinal, bool is_text);

/* A String parameter the plan follows. */
bool mir_value_param_is_text(const MIRRoutine *r, size_t p);

/* A function of the program that keeps nothing of the text it is passed. */
bool mir_value_callee_reads_text(const MIRRoutine *callee, const ASTNode *call, size_t ordinal);

/* The left (0) or right (1) text operand of a built-in operator. */
bool mir_value_operand_is_read(const MIRRoutine *r, const ASTNode *node, size_t ordinal);

/* `ToString` of a text is that text: the expression whose storage it is. */
const ASTNode *mir_value_text_source(const MIRRoutine *r, const ASTNode *expr);

/* Whether the expression makes storage nothing else holds. */
bool mir_value_is_born(const MIRRoutine *r, const ASTNode *expr, const char *type_name);

/* The Array a `xs.Slice(from, to)` call looks into, or NULL. */
const ASTNode *mir_value_slice_source(const ASTNode *expr);

/* Whether the walk of an instruction knows what this node does with the
 * names below it. A body that can outlive the statement is not known. */
bool mir_value_node_is_plain(const ASTNode *node);

#endif
