/* Shared by the mir_value_release*.c files. */

#ifndef PGY_MIR_VALUE_RELEASE_INTERNAL_H
#define PGY_MIR_VALUE_RELEASE_INTERNAL_H

#include "mir_value_release.h"

#include "../../parser/ast_api.h"
#include "mir_storage_type.h"

#define MIR_VALUE_NONE SIZE_MAX

/* What one occurrence of a value does to the storage the value holds.
 * SCALAR takes a part that holds none. READ leaves the storage and its
 * address alone. HOLD may change either in place and leaves the storage with
 * the value. KEPT says a local map holds the storage until the routine
 * returns. SEEN leads into the storage from the place the expression is
 * stored in, TAKEN names the whole value there, and PLACED is a record
 * constructor whose arguments have answers of their own. */
typedef enum
{
    MIR_VALUE_USE_UNKNOWN,
    MIR_VALUE_USE_SCALAR,
    MIR_VALUE_USE_READ,
    MIR_VALUE_USE_HOLD,
    MIR_VALUE_USE_KEPT,
    MIR_VALUE_USE_SEEN,
    MIR_VALUE_USE_TAKEN,
    MIR_VALUE_USE_PLACED
} MIRValueUse;

enum { MIR_VALUE_LIVE_IN = 1, MIR_VALUE_LIVE_OUT = 2, MIR_VALUE_HANDED_ON = 4 };

typedef struct
{
    uint32_t    syntax_id;
    const char *type_name;
    bool        is_slice, is_text, is_record;
    bool        in_defer;
    size_t      param;      /* the parameter this is, or none */
    bool        in_out;     /* of a parameter: the caller's place */
    bool        escapes;    /* of a parameter: a use that may keep it */
    bool        loses;      /* of a parameter: a part is released under it */
    size_t      named;      /* occurrences in the instruction being read */
    size_t      answered;   /* of those, the ones with a known use */
    bool        changed;    /* one of them may change the storage in place */
    bool        dropped;    /* a call may release a part of it */
    bool        exposed;    /* that call, or what runs beside it, may see it */
    size_t      within;     /* occurrences inside that call */
    bool        kept;       /* one of them puts it in a local map */
    bool        replaced;   /* the instruction stores another value over it */
} MIRValueBinding;

typedef struct
{
    const char *name;
    size_t      binding, block;
    size_t      group;      /* union-find parent */
    size_t      looks_at;   /* the value this one only reads through */
    size_t      readers;    /* other names made from this one */
    uint64_t    of_params;  /* the parameters this one may look into */
    bool        joined, changed, kept, replaced, unknown;
    bool        shared;     /* may be the storage the caller passed */
    bool        loses;      /* a part of it is released while it lives */
    bool        born;       /* of a group: storage was made for one of them */
} MIRValueRow;

/* An expression put into a value, into a part of one, or returned. */
typedef struct
{
    const MIRInstruction *inst;
    const ASTNode *source;
    const char *type;
    size_t block;
    size_t value;           /* the value it defines or replaces */
    size_t place;           /* the binding whose part it replaces */
    size_t place_value;     /* the value of that binding */
    size_t from;            /* the value the source names or looks into */
    size_t param;           /* the parameter binding the source names */
    bool   within;          /* the source is a part of `from` */
    bool   born, in_place;
    bool   used_after;      /* `from` is needed again in this block */
    bool   alias;           /* `from` stays in use, and a view will not do */
} MIRValueStore;

/* An argument of a record constructor, or what a part of a record takes. */
typedef struct
{
    size_t store;
    const ASTNode *site;
    const char *type;
    size_t from;            /* the value it names */
    bool   born;            /* made here, so nobody else holds it */
    bool   used_after, moves;
} MIRValuePart;

/* Storage that the expression of a store leads into. */
typedef struct
{
    size_t store, part;     /* part: none for the source as a whole */
    size_t value, param;
} MIRValueSight;

typedef struct
{
    const ASTNode *node;
    MIRValueUse use;
    size_t part;
    bool   freed;           /* the parent releases a text made here */
} MIRValueLent;

/* A value made here that no name takes. `store` is the store that leads into
 * it, and has to take a copy for the value to be released. */
typedef struct
{
    const MIRInstruction *inst;
    const ASTNode *node;
    const char *type;
    size_t store, part;
    bool   copied;          /* it is a copy of what the node names */
    const ASTNode *call;    /* that hands the copy on in its result */
} MIRValueMade;

/* A record given to a parameter the callee hands back changed. */
typedef struct
{
    const MIRRoutine *callee;
    size_t ordinal;
    size_t value, param;    /* what the caller passes, or none of both */
    const ASTNode *call;
} MIRValuePassed;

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
    MIRValuePart *parts;
    size_t   part_count, part_capacity;
    MIRValueSight *sights;
    size_t   sight_count, sight_capacity;
    MIRValueLent *lent;     /* uses a parent settled for the nodes below */
    size_t   lent_count, lent_capacity;
    MIRValueMade *made;
    size_t   made_count, made_capacity;
    MIRValuePassed *passed;
    size_t   passed_count, passed_capacity;
    uint64_t spends;        /* parameters copied to be changed here */
    const MIRInstruction *reading;
    size_t   open;          /* the store being read, or none */
    bool     opaque, failed;
} MIRValuePlan;

/* mir_value_release_read.c */
bool mir_value_routine_has_plan(const MIRRoutine *r);
bool mir_value_plan_read(MIRValuePlan *p, const MIRRoutine *r);
size_t mir_value_plan_group(MIRValuePlan *p, size_t value);
uint8_t *mir_value_plan_state(const MIRValuePlan *p, size_t block, size_t value);

/* mir_value_release_flow.c */
bool mir_value_plan_make(MIRValuePlan *p, const MIRRoutine *r);
void mir_value_plan_free(MIRValuePlan *p);
bool mir_value_plan_owns(MIRValuePlan *p, size_t value);

/* Whether what the store puts down is released where it lies. */
bool mir_value_store_is_owned(MIRValuePlan *p, const MIRValueStore *s);

/* Whether the store puts down a copy, where the source is not new. */
bool mir_value_store_copies(MIRValuePlan *p, const MIRValueStore *s);

/* Room for one more row. The rows are zeroed by whoever fills them. */
bool mir_value_grow(void **rows, size_t count, size_t *capacity, size_t size);

/* The names, the values and the liveness of the routine. */
bool mir_value_plan_collect(MIRValuePlan *p);
size_t mir_value_binding_named(const MIRValuePlan *p, const ASTNode *node);
size_t mir_value_of(const MIRValuePlan *p, const char *name);

/* The one value of the binding the instruction being read uses, or NONE. */
size_t mir_value_touched(const MIRValuePlan *p, size_t binding);

/* Whether the instruction being read means what the caller passed. */
bool mir_value_is_passed(const MIRValuePlan *p, size_t binding);

/* Whether a part of a record takes a copy. */
bool mir_value_part_copies(MIRValuePlan *p, const MIRValuePart *part);

/* Whether a value without a name is released after its instruction. */
/* The call may not release a part of any record it is given. */
void mir_value_leave_whole(MIRValuePlan *p, const ASTNode *call);
bool mir_value_made_is_released(MIRValuePlan *p, const MIRValueMade *made);

/* Whether a return hands a value of its own to the caller. */
bool mir_value_store_hands_over(MIRValuePlan *p, const MIRValueStore *s);

/* The parameters the routine only reads while it runs, and, of those, the
 * ones its result may look into. */
uint64_t mir_value_plan_params_read(MIRValuePlan *p);
/* All it returns are parts of what no caller releases. */
bool mir_value_result_is_spent(MIRValuePlan *p);
uint64_t mir_value_plan_result_sees(MIRValuePlan *p);

/* The parameters handed back changed that lose a part on the way. */
uint64_t mir_value_plan_params_lose(const MIRValuePlan *p);

/* mir_value_release_calls.c */

/* Every expression the instructions of the routine run. */
void mir_value_walk(const MIRRoutine *r, void (*visit)(ASTNode *, void *), void *context);

/* Settle what each function promises its callers, over the whole program. */
bool mir_value_settle_promises(MIRProgram *mir);

/* Whether a result of the routine is made in it. */
bool mir_value_result_is_made(MIRValuePlan *p);

/* Whether the routine owns every record it passes to be stored into. */
bool mir_value_passes_hold(MIRValuePlan *p);

/* mir_value_release_uses.c */

/* A parameter the plan follows: a String or a record passed plainly. */
bool mir_value_param_is_followed(const MIRRoutine *r, size_t p);

/* The argument `ordinal` of `call`. `is_text` says it is a String. */
MIRValueUse mir_value_call_use(const MIRRoutine *r, const MIRInstruction *inst,
                               const ASTNode *call, size_t ordinal, bool is_text);

/* The parameters the result of this call may look into. */
uint64_t mir_value_call_sees(const MIRRoutine *r, const ASTNode *call);

/* A function of the program that keeps nothing of the text it is passed. */
bool mir_value_callee_reads_text(const MIRRoutine *callee, const ASTNode *call, size_t ordinal);

/* The left (0) or right (1) text operand of a built-in operator. */
bool mir_value_operand_is_read(const MIRRoutine *r, const ASTNode *node, size_t ordinal);

/* `ToString` of a text is that text: the expression whose storage it is. */
const ASTNode *mir_value_text_source(const MIRRoutine *r, const ASTNode *expr);

/* The declaration a call constructs, when every field has its argument. */
const MIRDeclHeader *mir_value_constructed(const MIRRoutine *r, const ASTNode *expr,
                                           const char *type_name);

/* The type of the storage this expression makes for nobody, or NULL. */
const char *mir_value_made_type(const MIRRoutine *r, const ASTNode *expr);

/* Whether the expression makes storage nothing else holds. */
bool mir_value_is_born(const MIRRoutine *r, const ASTNode *expr, const char *type_name);

/* The Array a `xs.Slice(from, to)` call looks into, or NULL. */
const ASTNode *mir_value_slice_source(const ASTNode *expr);

/* Whether the walk of an instruction knows what this node does with the
 * names below it. A body that can outlive the statement is not known. */
bool mir_value_node_is_plain(const ASTNode *node);

#endif
