/* Shared by the mir_value_release*.c files. */

#ifndef PGY_MIR_VALUE_RELEASE_INTERNAL_H
#define PGY_MIR_VALUE_RELEASE_INTERNAL_H

#include "mir_value_release.h"

#include "../../parser/ast_api.h"
#include "mir_object_storage.h"
#include "mir_storage_type.h"

#define MIR_VALUE_NONE SIZE_MAX

/* The objects a routine names stand for one more parameter. They may be the
 * same object, and whoever calls holds them. */
#define MIR_VALUE_OBJECTS 63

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

/* What an instruction leaves behind with slices of it. The keeper is the
 * value the instruction stores into, or what the routine returns.
 * NOT: nobody looks at the storage through this expression any more.
 * SLICES: the slices in it stay with the keeper, and look where they did.
 * WHOLE: a slice of its storage stays with the keeper.
 * ASTRAY: one of the two may stay with somebody else. */
typedef enum
{
    MIR_VALUE_STAYS_NOT,
    MIR_VALUE_STAYS_SLICES,
    MIR_VALUE_STAYS_WHOLE,
    MIR_VALUE_STAYS_ASTRAY
} MIRValueStay;

enum { MIR_VALUE_LIVE_IN = 1, MIR_VALUE_LIVE_OUT = 2, MIR_VALUE_HANDED_ON = 4 };

typedef struct
{
    uint32_t    syntax_id;
    const char *type_name;
    bool        is_slice, is_text;
    bool        is_view;    /* a slice, or a record that holds nothing else */
    bool        has_parts;  /* released part by part: a record, an Array of texts */
    bool        in_defer;
    bool        is_object;  /* names one of the objects, and has values of its own */
    size_t      param;      /* the parameter this is, or none */
    size_t      element;    /* of the variable of a loop or a case: its value, or none */
    bool        in_out;     /* of a parameter: the caller's place */
    bool        escapes;    /* of a parameter: a use that may keep it */
    bool        loses;      /* of a parameter: a part is released under it */
    size_t      named;      /* occurrences in the instruction being read */
    size_t      answered;   /* of those, the ones with a known use */
    bool        changed;    /* one of them may change the storage in place */
    bool        dropped;    /* a call may release a part of it */
    bool        exposed;    /* something that is not over may see that part */
    bool        looped;     /* of a parameter: a loop still needs what is released */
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
    bool        entry;      /* what a parameter holds before it is assigned */
    bool        loses;      /* a part of it is released while it lives */
    bool        given_back; /* an inout parameter holds it at a return */
    bool        element;    /* lies in what a loop goes over or a case takes apart */
    const MIRInstruction *taken_by; /* of an element: that loop or case */
    const char *label;      /* of an element: its name in the source */
    bool        copied;     /* of an element: the top of the body copies it */
    size_t      row;        /* of a copied one: of its element row, one more */
    bool        born;       /* of a group: storage was made for one of them */
    bool        keeps;      /* it is known where its slices look */
    MIRParamLooks looks;    /* of a group: at these parameters, and at the
                             * values in MIRValuePlan.leads */
} MIRValueRow;

/* Slices that stay with `keeper` look at the value, or else at what the
 * parameter binding holds. Before the plan is settled `whole` says whether
 * that is its own storage or only what its slices look at. */
typedef struct
{
    size_t keeper, value, param, block;
    bool   whole;
} MIRValueLook;
/* Keepers that are no value here: what the routine returns, and its inout
 * records and the objects it was given. */
#define MIR_VALUE_RESULT (SIZE_MAX - 1)
#define MIR_VALUE_INOUT (SIZE_MAX - 2)
#define MIR_VALUE_KEEPS_HERE(keeper) ((keeper) < MIR_VALUE_INOUT)

/* A local object that an expression looks into: the store that keeps the
 * view, and the part of its source, or the slice. */
typedef struct
{
    size_t object, store, part, slice;
} MIRValueHeld;

/* What an expression reaches in the objects: a field, an object with all it
 * holds, or whatever the objects given to `through` hold. */
typedef struct
{
    const ASTNode *node;
    const MIRDeclField *field;
    const MIRDeclHeader *object;
    const MIRRoutine *through;
    size_t value;           /* the slice, or the keeper of one, that looks at it */
    MIRValueUse use;
} MIRValueReach;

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
    const MIRDeclField *field; /* of an object: the field the place lies in */
    const MIRDeclHeader *whole; /* the place is an object that another one replaces */
    size_t from;            /* the value the source names or looks into */
    size_t param;           /* the parameter binding the source names */
    bool   within;          /* the source is a part of `from` */
    bool   adds;            /* the place is a new one, after the last element */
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
    bool   held;            /* it leads into what somebody holds */
    bool   used_after, moves;
} MIRValuePart;

/* Storage that the expression of a store leads into. */
typedef struct
{
    size_t store, part;     /* part: none for the source as a whole */
    size_t value, param;
    MIRValueReach reach;    /* of the objects */
    bool   apart;           /* a call releases it while the store waits for more */
} MIRValueSight;

typedef struct
{
    const ASTNode *node;
    MIRValueUse use;
    size_t part;
    bool   freed;           /* the parent releases a text made here */
    MIRValueStay stay;
    size_t keeper;          /* of what stays */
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
    bool   backing;         /* an Array literal whose elements stay theirs */
    const ASTNode *call;    /* that hands the copy on in its result */
} MIRValueMade;

/* When in its block the element of a loop is read, or something is released
 * that `value`, or else the parameter `param`, holds. */
typedef struct
{
    size_t value, param, block, order;
    bool   loses;
    bool   early;           /* a guard reads it before its case is taken */
} MIRValueMoment;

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
    size_t binding;
    const ASTNode *call;    /* may release a part of what the name holds */
} MIRValueDrop;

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
    MIRInstruction entry;   /* stores the entry values, ahead of the others */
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
    MIRValueMoment *moments;
    size_t   moment_count, moment_capacity;
    size_t   objects;       /* the binding all objects share, or none */
    bool     stores_over;   /* a store releases what a field of one held */
    MIRValueReach *sliced;  /* what slices look at */
    size_t   sliced_count, sliced_capacity;
    MIRValueReach *reached, *denied; /* in this instruction; in the routine */
    size_t   reached_count, reached_capacity, denied_count, denied_capacity;
    MIRValueHeld *held;
    size_t   held_count, held_capacity;
    size_t   sliced_before;
    MIRValueLook *looks, *leads; /* as read; settled, from groups to roots */
    size_t   look_count, look_capacity, lead_count, lead_capacity;
    MIRParamLooks result_looks, inout_looks;
    size_t   keeper;        /* of what the instruction leaves behind, or none */
    uint32_t keeper_object; /* the name of the object it lies in, if any */
    const ASTNode **losing; /* calls that may release what objects hold */
    size_t   losing_count, losing_capacity;
    size_t   sights_before, looks_before; /* this instruction */
    MIRValueDrop *drops;    /* in this instruction */
    size_t   drop_count, drop_capacity;
    uint64_t spends;        /* parameters copied to be changed here */
    const MIRInstruction *reading;
    size_t   reading_block, order;
    size_t   open;          /* the store being read, or none */
    const ASTNode *changing; /* the call whose change of an Array is known */
    bool     opaque, failed;
} MIRValuePlan;

/* mir_value_release_read.c */
bool mir_value_routine_has_plan(const MIRRoutine *r);
bool mir_value_plan_read(MIRValuePlan *p, const MIRRoutine *r);
size_t mir_value_plan_group(MIRValuePlan *p, size_t value);
uint8_t *mir_value_plan_state(const MIRValuePlan *p, size_t block, size_t value);

/* mir_value_release_expr.c */

/* Settle what happens to the storage `node` leads to. */
void mir_value_lend(MIRValuePlan *p, const ASTNode *node, MIRValueUse use, size_t part);
void mir_value_lend_staying(MIRValuePlan *p, const ASTNode *node, MIRValueUse use, size_t part, MIRValueStay stay);

/* Reads one node, after its parent said what happens to it. */
void mir_value_visit(ASTNode *node, void *plan);

/* The binding a place lies in, and what kind of storage it holds. */
size_t mir_value_root_binding(const MIRValuePlan *p, const ASTNode *node);
MIRStorageKind mir_value_part_kind(const MIRValuePlan *p, const ASTNode *node);

/* `value`, or else the parameter binding `param`, is read or loses a part
 * at, or right after, the instruction being read. */
void mir_value_note_moment(MIRValuePlan *p, size_t value, size_t param, bool loses, bool after);

/* Whether the expression is a slice. */
bool mir_value_names_slice(const MIRValuePlan *p, const ASTNode *node);

/* An expression that goes into a place holding storage of its own. */
void mir_value_place_part(MIRValuePlan *p, const ASTNode *source, const char *type, MIRValueStay stay);
bool mir_value_keeps_values(const MIRInstruction *inst);
void mir_value_add_sight(MIRValuePlan *p, size_t part, size_t value, size_t param, MIRValueReach reach);
void mir_value_add_made(MIRValuePlan *p, MIRValueMade made);
size_t mir_value_names_within(const MIRValuePlan *p, const ASTNode *node, size_t binding);
/* Whether a call releases a part of `binding` while something else in the
 * instruction still looks into it. */
bool mir_value_drops_beside(const MIRValuePlan *p, ASTNode *const roots[2], size_t binding);
bool mir_value_lies_within(const ASTNode *node, const ASTNode *wanted);

/* mir_value_release_object.c */

/* A place in an object, or an object. `use` is what its parent does. */
void mir_value_read_bare(MIRValuePlan *p, const ASTNode *name);
void mir_value_read_object(MIRValuePlan *p, const ASTNode *node, MIRValueUse use, size_t part, MIRValueStay stay);

/* The slice `value` looks at a place in an object. */
void mir_value_slice_object(MIRValuePlan *p, const ASTNode *whole, size_t value);

/* Whether the call is one a field of an object may be changed by, and which
 * arguments take a copy because of it. */
/* No field the node names releases what a store replaces. */
void mir_value_deny_within(MIRValuePlan *p, const ASTNode *node);
uint64_t mir_value_lose_objects(MIRValuePlan *p, const ASTNode *call);

/* The objects among the arguments, what goes into an object made here, and
 * where a result leads into an object. True: the call constructs one. */
bool mir_value_read_object_call(MIRValuePlan *p, const ASTNode *call, const MIRValueLent *how);

/* `Clone(x)`. */
bool mir_value_is_clone(const ASTNode *call);

/* Whether a call hands out a new object. */
bool mir_value_object_is_new(const MIRRoutine *r, const ASTNode *expr);

/* The instruction is read. `roots` are its expressions. */
void mir_value_settle_objects(MIRValuePlan *p, const MIRInstruction *inst, ASTNode *const roots[2]);

/* A local object stays until nothing looks into it. */
void mir_value_settle_ends(MIRValuePlan *p);

/* Whether what the store keeps looks into an object that ends here. */
bool mir_value_store_sees_local(const MIRValuePlan *p, size_t store);

/* The routine is read: fields whose storage somebody else may keep. */
void mir_value_deny_objects(MIRValuePlan *p);

/* Whether the callee is given an object of its caller. */
bool mir_value_takes_objects(const MIRRoutine *callee);

/* Take the promise back for what the routine denies. True: one was held. */
bool mir_value_apply_denials(const MIRValuePlan *p);
bool mir_value_denials_hold(const MIRValuePlan *p);

/* mir_value_release_look.c */

/* The keeper of the instruction goes on looking at the value, or at what
 * the parameter binding `param` holds. */
void mir_value_add_look(MIRValuePlan *p, size_t value, size_t param, bool whole);

/* The value, or the keeper beyond this routine, that a slice put into the
 * place stays with. None: nobody the plan follows. */
size_t mir_value_keeper_at(MIRValuePlan *p, const ASTNode *place);

/* The one record or object in which a call leaves slices of its arguments. */
size_t mir_value_call_keeper(MIRValuePlan *p, const ASTNode *call);

/* Every value stays until the slices that look at it are done. */
void mir_value_settle_looks(MIRValuePlan *p);

/* What is looked at by somebody the plan does not follow is not released.
 * True: that was news. */
bool mir_value_lose_looks(MIRValuePlan *p);

/* Whether the value, what it views, or what its slices look at was made
 * here, and, with `owned`, is released here. */
bool mir_value_made_here(MIRValuePlan *p, size_t v);
bool mir_value_leads_to_local(MIRValuePlan *p, size_t value, bool owned);

/* The parameters a value may look into, itself or through what it sees. */
uint64_t mir_value_params_behind(MIRValuePlan *p, size_t value);

/* `object`, and what its slices look at, is needed as long as `value`, or
 * one joined with that, is. */
void mir_value_outlive(MIRValuePlan *p, size_t object, size_t value);

/* mir_value_release_flow.c */

/* The value is not released here. */
void mir_value_lose(MIRValuePlan *p, size_t value);
bool mir_value_plan_make(MIRValuePlan *p, const MIRRoutine *r);
void mir_value_plan_free(MIRValuePlan *p);
bool mir_value_plan_owns(MIRValuePlan *p, size_t value);

/* Whether what the store puts down is released where it lies. */
bool mir_value_store_is_owned(MIRValuePlan *p, const MIRValueStore *s);

/* Whether the place keeps nothing of somebody else's. A field of an object
 * that releases nothing still takes its own copy, so what it holds is the
 * only storage that stays behind. */
bool mir_value_store_takes_its_own(MIRValuePlan *p, const MIRValueStore *s);

/* Whether the store puts down a copy, where the source is not new. */
bool mir_value_store_copies(MIRValuePlan *p, const MIRValueStore *s);

/* Room for one more row. The rows are zeroed by whoever fills them. */
bool mir_value_grow(void **rows, size_t count, size_t *capacity, size_t size);

/* The names, the values and the liveness of the routine. */
bool mir_value_plan_collect(MIRValuePlan *p);
size_t mir_value_binding_named(const MIRValuePlan *p, const ASTNode *node);

/* The binding of its own that the name of an object has, or NONE. */
size_t mir_value_object_named(const MIRValuePlan *p, const ASTNode *node);

/* Whether every way to `block` runs through `dom`. */
bool mir_value_dominates(const MIRRoutine *r, size_t dom, size_t block);

/* Whether a join at the top of the block takes the value over. */
bool mir_value_join_takes(const MIRValuePlan *p, size_t block, size_t value);
size_t mir_value_of(const MIRValuePlan *p, const char *name);

/* The one value of the binding the instruction being read uses, or NONE. */
size_t mir_value_touched(const MIRValuePlan *p, size_t binding);

/* Whether the plan follows what the loop or the case gives a name to, as far
 * as it holds storage. */
bool mir_value_loop_is_followed(const MIRValuePlan *p, const MIRInstruction *loop);

/* Whether the instruction being read means what the caller passed. */
bool mir_value_is_passed(const MIRValuePlan *p, size_t binding);

/* Whether a part of a record takes a copy. */
bool mir_value_part_copies(MIRValuePlan *p, const MIRValuePart *part);

/* Whether a value without a name is released after its instruction. */
/* The call may not release what its argument leads into. */
void mir_value_leave_whole(MIRValuePlan *p, const ASTNode *call, const ASTNode *argument);
bool mir_value_made_is_released(MIRValuePlan *p, const MIRValueMade *made);

/* Whether a return hands a value of its own to the caller. */
bool mir_value_store_hands_over(MIRValuePlan *p, const MIRValueStore *s);

/* The parameters the routine only reads while it runs, and, of those, the
 * ones its result may look into. */
uint64_t mir_value_plan_params_read(MIRValuePlan *p);
/* All it returns are parts of what no caller releases. */
bool mir_value_result_is_spent(MIRValuePlan *p);
uint64_t mir_value_plan_result_sees(MIRValuePlan *p);
/* The parameters it may look into, whoever releases it. */
uint64_t mir_value_result_params(MIRValuePlan *p);

/* How slices of an argument stay with the value `how` tells of, or in what
 * the call changes. Sets MIRValuePlan.keeper. */
MIRValueStay mir_value_argument_stays(MIRValuePlan *p, const ASTNode *call, size_t param, const MIRValueLent *how);

/* The parameters handed back changed that lose a part on the way. */
uint64_t mir_value_plan_params_lose(const MIRValuePlan *p);

/* mir_value_release_calls.c */

/* Every expression the instructions of the routine run. */
void mir_value_walk(const MIRRoutine *r, void (*visit)(ASTNode *, void *), void *context);
void mir_value_walk_instruction(const MIRInstruction *inst, void (*visit)(ASTNode *, void *), void *context);

/* Settle what each function promises its callers, over the whole program. */
bool mir_value_settle_promises(MIRProgram *mir);

/* Whether what the store puts together has storage of its own. */
bool mir_value_store_makes_parts(MIRValuePlan *p, size_t store);

/* Whether a result of the routine is made in it. */
bool mir_value_result_is_made(MIRValuePlan *p);

/* Whether the routine owns every record it passes to be stored into. */
bool mir_value_passes_hold(MIRValuePlan *p);

/* mir_value_release_makers.c */

/* Pairs of routines by number: a caller and what it calls. */
typedef struct
{
    const MIRProgram *mir;
    const MIRRoutine *caller;
    size_t *pairs, count, capacity;
    bool failed;
} MIRValueCalls;
void mir_value_add_pair(MIRValueCalls *calls, const MIRRoutine *callee);
void mir_value_add_numbers(MIRValueCalls *calls, size_t from, size_t to);

/* A function that only hands back literals or what it was given makes
 * nothing. `dropped` says which routines lost the promise. */
bool mir_value_drop_makers(MIRProgram *mir, bool *dropped);

/* `spends` are the parameters each routine copies to change them. */
bool mir_value_spend_params(MIRProgram *mir, const uint64_t *spends, bool *dropped);

/* mir_value_release_uses.c */

/* The type of a parameter. An object that is only read has the type its
 * method belongs to. */
const char *mir_value_param_type(const MIRRoutine *r, size_t p);

/* A parameter the plan follows: a String or a record passed plainly. */
bool mir_value_param_is_followed(const MIRRoutine *r, size_t p);

/* The argument `ordinal` of `call`. `is_text` says it is a String. */
MIRValueUse mir_value_call_use(const MIRRoutine *r, const MIRInstruction *inst,
                               const ASTNode *call, size_t ordinal, bool is_text);

/* What the call passes for a parameter: the object a method is called on
 * comes before the arguments. NULL: the call does not name it. */
const ASTNode *mir_value_call_actual(const MIRRoutine *callee, const ASTNode *call, size_t param);

/* The object this call of a method runs on. */
MIRValueUse mir_value_receiver_use(const MIRRoutine *r, const ASTNode *call);

/* The parameters before the arguments: the object, or none. */
size_t mir_value_receivers(const MIRRoutine *callee);

/* The parameters the result of this call may look into. */
uint64_t mir_value_call_sees(const MIRRoutine *r, const ASTNode *call);

/* A function of the program that keeps nothing of the text it is passed. */
bool mir_value_callee_reads_text(const MIRRoutine *callee, const ASTNode *call, size_t ordinal);

/* The left (0) or right (1) text operand of a built-in operator. */
bool mir_value_operand_is_read(const MIRRoutine *r, const ASTNode *node, size_t ordinal);

/* `ToString` of a text is that text: the expression whose storage it is. */
const ASTNode *mir_value_text_source(const MIRRoutine *r, const ASTNode *expr);

/* Whether the expression makes a value of the type out of its parts, such as
 * `Row(a, b)`, `Some(a)`, `Dot` and `Word(a)`, with an argument for each. */
bool mir_value_constructed(const MIRRoutine *r, const ASTNode *expr, const char *type_name,
                           MIRStorageCase *made);
/* The type of the part argument `i` becomes: of the field it names, as in
 * `Row { b: x, a: y }`, or of the one at its place. */
const char *mir_value_argument_part(const MIRStorageCase *made, const ASTNode *call, size_t i);

/* `Unwrap(r)` leads into its operand, and `a ?? b` into either of two. How
 * many operands that are: 0 for any other expression. */
size_t mir_value_opens(const ASTNode *node);
const ASTNode *mir_value_opened(const ASTNode *node, size_t i);

/* A builtin call at the top of a statement that changes an Array. */
typedef enum
{
    MIR_ARRAY_KEPT,
    MIR_ARRAY_PUSH,         /* ArrayPush(xs, element) */
    MIR_ARRAY_SET,          /* ArraySet(xs, at, element) */
    MIR_ARRAY_POP,
    MIR_ARRAY_DROP
} MIRArrayChange;
MIRArrayChange mir_value_array_change(const ASTNode *call);

/* The type of the elements of an Array literal when they hold storage. The
 * literal has the type of its place, or NULL for its own. */
const char *mir_value_literal_part(const MIRRoutine *r, const ASTNode *expr, const char *type_name);

/* Whether reading the place twice does what reading it once does. */
bool mir_value_place_is_quiet(const MIRRoutine *r, const ASTNode *place);

/* The type of the storage this expression makes for nobody, or NULL. */
const char *mir_value_made_type(const MIRRoutine *r, const ASTNode *expr);

/* Whether the value has no storage: an empty Array, a text of the program,
 * or a record of such parts. */
bool mir_value_holds_nothing(const MIRRoutine *r, const ASTNode *expr, const char *type_name);

/* Whether the expression makes storage nothing else holds. */
bool mir_value_is_born(const MIRRoutine *r, const ASTNode *expr, const char *type_name);

/* The Array a `xs.Slice(from, to)` call looks into, or NULL. */
bool mir_value_is_slice(const char *type_name);
const ASTNode *mir_value_slice_source(const ASTNode *expr);

/* Whether the walk of an instruction knows what this node does with the
 * names below it. A body that can outlive the statement is not known. */
bool mir_value_node_is_plain(const ASTNode *node);

#endif
