#ifndef PGY_DEFAULT_AGGREGATE_MOVE_INTERNAL_H
#define PGY_DEFAULT_AGGREGATE_MOVE_INTERNAL_H

/* State the default-aggregate move owner and its copy owner share while
 * they walk one routine in execution order. */

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "function_param_flow/function_param_flow_summary_internal.h"

typedef struct {
    uint32_t binding;
    char *fields;          /* ".a.b" below the binding; "" is the whole value */
    const char *callee;
    ASTNode *callee_decl;  /* exact semantic identity for a moved call */
    const char *param;
    /* The read-and-return call that lent this path, the copy of a path whose
     * other side changed (with no callee), or NULL for a move. */
    ASTNode *lending_call;
    /* Nonzero for a copy row: the binding that shares this path's storage
     * since `lending_call` copied it, at `carrier_fields` below it ("" is
     * the whole value; NULL on other rows). A copy row refuses nothing
     * itself. */
    uint32_t carrier;
    char *carrier_fields;
    /* The argument the moving or lending call took. A copy stands there when
     * a moved path is used again, and when a refused loan has no other place
     * a copy can stand. */
    ASTNode *argument;
    /* This moved/copy-changed row may be repaired by an independent copy. */
    bool copy_on_reuse;
    /* A default formal let the storage escape through a call or channel.
     * Copying the caller's descriptor cannot recover teardown authority; a
     * later use remains a borrow escape rather than an ordinary move. */
    bool outward_borrow_escape;
    /* `lending_call` reads an element at a key whose names were assigned
     * since: the same spelling now names another element. */
    bool key_changed;
} MovedPath;

typedef struct {
    MovedPath *rows;
    size_t count, capacity;
    bool arena_paths;
} MoveState;

typedef struct {
    uint32_t binding;
    const char *fields;
    size_t copy_row;       /* SIZE_MAX for the starting path */
    bool from_source;
    ASTNode *landing;      /* the expression or part a copy of this path lands on */
    ASTNode *first;        /* the landing of the copy row nearest the start */
    bool past_part;        /* a loop or match case binds a part on the way here */
} MoveCopyReach;

/* The original copy rows and their field strings stay live until end. The
 * consumer may append rows/reallocate state->rows, but not retire old rows.
 * Each original edge is visited once, in breadth-first source-row order. */
typedef struct {
    const MoveState *state;
    MoveCopyReach *queue;
    bool *seen;
    size_t row_count, count, parent, row;
    bool root_pending;
    /* Set for a change of which elements the root's container holds: what a
     * read took out of that container before keeps its storage. */
    const SemanticContext *slots_changed;
} MoveCopyTraversal;

typedef struct MoveAssignmentBackingLoan {
    uint32_t binding;
    char fields[512];
    const ASTNode *receiver;
    const ASTNode *assignment;
    struct MoveAssignmentBackingLoan *previous;
} MoveAssignmentBackingLoan;

/* A `defer` whose block has not ended on the current path. */
typedef struct MoveDeferred {
    ASTNode *body;
    struct MoveDeferred *outer;
} MoveDeferred;

typedef struct {
    SemanticContext *ctx;
    ASTNode *routine;
    bool failed;
    /* Path spellings are immutable scratch owned by one routine walk.  Every
     * MoveState borrows them, and the arena is released only after all branch
     * states for that routine have been retired. */
    PgyArena path_arena;
    /* Before escape publication, choose only independently proved copy
     * landings. This pass never owns diagnostics; the ordinary move walk
     * remains the safety and diagnostic consumer. */
    bool landing_only;
    /* After a prior owner has already rejected this generation, run the
     * complete move transitions only to discover exact landing plans.  The
     * reloaded generation remains the sole safety and diagnostic consumer. */
    bool planning_only;
    /* Each refused use is reported once even though loops are walked twice. */
    const ASTNode **reported;
    size_t reported_count, reported_capacity;
    /* Loan verdicts belong to one exact owner and actual of a lending call.
     * A call may lend several owners or disjoint paths of one owner. */
    struct {
        const ASTNode *call;
        const ASTNode *argument;
        uint32_t owner;
        bool admitted;
        FunctionParamFlowLoanFailure failure;
    } *lent;
    size_t lent_count, lent_capacity;
    /* Calls whose result a Clone copies into storage of its own. */
    const ASTNode **copied;
    size_t copied_count, copied_capacity;
    /* Exact argument occurrences whose preceding move was repaired by a
     * selected independent copy during this landing walk.  This is
     * transient walk evidence, not another ownership fact owner. */
    const ASTNode **copy_restored_arguments;
    size_t copy_restored_argument_count;
    size_t copy_restored_argument_capacity;
    /* A direct let/assignment copy may carry an already escaped descriptor
     * into a new binding. The expression walk evaluates it normally but
     * defers the refusal to the new binding's ownership-consuming use. */
    const ASTNode *outward_copy_source;
    /* The call and argument ordinal of the argument being walked, if any. */
    ASTNode *argument_call;
    size_t argument_ordinal;
    /* Stack-local loans held while an indexed assignment has captured an
     * address into collection backing but has not performed its store. */
    MoveAssignmentBackingLoan *assignment_loan;
    /* The value the innermost match takes apart. */
    ASTNode *match_subject;
    /* The innermost loop's break and continue states. */
    MoveState *loop_exits;
    /* The deferred bodies an exit from here runs, innermost first, and the
     * one that stood when the innermost loop began. */
    MoveDeferred *deferred, *loop_deferred;
    /* How many calls and literals the walk is inside of. */
    uint32_t part_depth;
    /* The element store whose container is being evaluated, if any. */
    const ASTNode *put_back_store;
    /* The parts of one value are being recorded for the distinct check. */
    bool recording_parts;
    /* The call whose by-value argument is being marked changed. */
    const ASTNode *changing_call;
    /* The identities of the program's enums, read at the first use and kept
     * for every routine of the walk; the path arena lasts for one. */
    uint32_t *enums;
    size_t enum_count;
    bool enums_read;
} MoveWalk;

bool move_walk_state_add(MoveWalk *walk, MoveState *state, uint32_t binding, const char *fields,
    const char *callee, ASTNode *callee_decl, const char *param,
    ASTNode *lending_call, uint32_t carrier, const char *carrier_fields,
    ASTNode *argument, bool copy_on_reuse, bool outward_borrow_escape);
/* Access path of an identifier, member chain or element access. An element
 * names its whole Array. Returns false for any other expression. */
bool move_walk_access_path(const ASTNode *node, uint32_t *binding, char *buf, size_t size);
/* `prefix` names the same value as `fields` or a value containing it. */
bool move_walk_path_contains(const char *prefix, const char *fields);

bool move_walk_copy_begin(MoveWalk *walk, const MoveState *state,
    uint32_t binding, const char *fields, MoveCopyTraversal *traversal);
bool move_walk_copy_next(MoveCopyTraversal *traversal, MoveCopyReach *reach);
void move_walk_copy_end(MoveCopyTraversal *traversal);

/* Records that `value`, or each path a value built from it copies, now
 * shares storage with the path `carrier_fields` of `carrier`. */
void move_walk_copy_record(MoveWalk *walk, MoveState *state, ASTNode *value, uint32_t carrier,
    const char *carrier_fields);
/* As move_walk_copy_record, for a part of `value` that `made_at` binds. */
void move_walk_copy_record_at(MoveWalk *walk, MoveState *state, ASTNode *value, ASTNode *made_at, uint32_t carrier);
/* As move_walk_copy_record, under MOVE_NEW_VALUE_HOLDER, for an element that
 * `store` puts beside those the container at `carrier_fields` already holds:
 * a value one of the others may share is refused, and copied where the
 * container takes it. */
void move_walk_copy_element(MoveWalk *walk, MoveState *state, const ASTNode *store, ASTNode *value,
    uint32_t carrier, const char *carrier_fields);
/* The value at `fields` of `binding` goes where its parts are no longer told
 * apart: a routine that changes or keeps it, or an element. A part that
 * shares storage with another was stored by a row whose value is refused, and
 * copied where it was stored. */
void move_walk_copy_inside_distinct(MoveWalk *walk, MoveState *state, uint32_t binding, const char *fields,
    const ASTNode *site);
/* From row `*row` on, the next one that stored a part of the value at
 * `fields` of `binding` in storage another part of it holds, at `other`. */
bool move_walk_copy_inside_next(MoveWalk *walk, MoveState *state, uint32_t binding, const char *fields,
    size_t *row, char *other, size_t size);
/* What rows `i` and `k` join through `i`'s source shares storage directly. */
void move_walk_copy_join_rows(MoveWalk *walk, MoveState *state, size_t i, size_t k);
/* Part `index` of the call or literal `value` was read. Until
 * move_walk_parts_read_end a change of the storage it shares, made by a
 * later part, refuses it and copies it where it was read. The holder of
 * depth n is MOVE_READ_PART_HOLDER - n. */
#define MOVE_READ_PART_HOLDER (UINT32_MAX - 2)
void move_walk_part_read(MoveWalk *walk, MoveState *state, ASTNode *value, size_t index);
void move_walk_parts_read_end(MoveWalk *walk, MoveState *state);
/* `binding` (0 for any) takes another value: an element read whose key names
 * it no longer names the place it read. */
void move_walk_key_changed(MoveState *state, uint32_t binding);
void move_walk_keys_end_with_pass(MoveState *state, const MoveState *entry);
void move_walk_call_changes_keys(MoveWalk *walk, MoveState *state, const ASTNode *call);
/* `mark` refuses the container only for the place `store` assigns. The store
 * ends such marks on `binding`, and what was read from the place no longer
 * shares storage with the container. */
bool move_walk_put_back_ends(const MoveWalk *walk, const ASTNode *store, const MovedPath *mark);
void move_walk_put_back(MoveWalk *walk, MoveState *state, const ASTNode *store, uint32_t binding);
/* The storage `path` names changes in place: every other side of a copy
 * that shares it, directly or through other copies, is refused at its next
 * use. */
void move_walk_copy_changed(MoveWalk *walk, MoveState *state,
    const ASTNode *path, bool copy_on_reuse);
/* The call at `path`'s container changes which elements it holds. A copy of
 * the container is refused as above; an element read before keeps its value. */
void move_walk_copy_slots_changed(MoveWalk *walk, MoveState *state, const ASTNode *path);
/* The storage at an already-resolved path changes.  This is the field-level
 * counterpart of move_walk_copy_changed; callers must obtain `binding` and
 * `fields` from the same current access-path owner. */
void move_walk_copy_changed_at(MoveWalk *walk, MoveState *state,
    const ASTNode *path, uint32_t binding, const char *fields,
    bool copy_on_reuse);
/* An inout call changes `arg`: a struct in the fields its callee's formal
 * does not preserve, anything else whole. */
void move_walk_copy_inout_changed(MoveWalk *walk, MoveState *state, const ASTNode *arg, ASTNode *callee,
    size_t formal);
/* Two parts of the value `value` builds name one storage: the earlier one
 * is refused and copied where the value takes it. */
void move_walk_copy_parts_distinct(MoveWalk *walk, MoveState *state, ASTNode *value);
/* True the first time `node` is reported: loops are walked twice. */
bool move_walk_reported(const MoveWalk *walk, const ASTNode *node);
bool move_walk_reported_once(MoveWalk *walk, const ASTNode *node);
/* The value at `fields` of `binding` is replaced: what its copy rows joined
 * still share the old storage, and are joined directly. Call it before
 * those rows end. */
void move_walk_copy_join_past(MoveWalk *walk, MoveState *state, uint32_t binding, const char *fields);
/* The holder of an assigned value until the value it replaces has ended: the
 * two may share storage, as in `b = Bag(b.xs)`. move_walk_copy_hold then
 * gives its rows to the assigned place. */
#define MOVE_NEW_VALUE_HOLDER (UINT32_MAX - 1)
void move_walk_copy_hold(MoveWalk *walk, MoveState *state, uint32_t holder, const char *fields);
/* Ends every copy row of `binding`; what they joined is not joined past it. */
void move_walk_copy_forget(MoveState *state, uint32_t binding);
/* `binding` takes a fresh value: its copies and the rows on it end. */
void move_walk_copy_rebound(MoveWalk *walk, MoveState *state, uint32_t binding);
/* At an exit of the routine, an inout formal's path that shares storage
 * with a copy changed since is refused. */
void move_walk_copy_inout_at_exit(MoveWalk *walk, const MoveState *state, ASTNode *exit);
/* At an exit that returns `result` (NULL for none), no two of the result
 * and the inout formals' places share one storage. Ends `state`. */
void move_walk_copy_places_distinct_at_exit(MoveWalk *walk, MoveState *state, ASTNode *exit,
    ASTNode *result);

/* Call and indexed-assignment effects are a separate responsibility from
 * control-flow joining, but consume the same per-routine move state. */
bool move_walk_note_copied_argument(MoveWalk *walk, const ASTNode *call);
bool move_walk_note_copy_restored_argument(
    MoveWalk *walk, const ASTNode *argument);
bool move_walk_copy_restored_argument(
    const MoveWalk *walk, const ASTNode *argument);
MoveAssignmentBackingLoan *move_walk_assignment_loan_for_path(
    MoveWalk *walk, const MoveState *state, const ASTNode *path,
    MoveAssignmentBackingLoan *loans);
void move_walk_refuse_assignment_loan_change(MoveWalk *walk,
    const MoveAssignmentBackingLoan *loan, ASTNode *site);
void move_walk_check_assignment_loan_call(MoveWalk *walk,
    const MoveState *state, ASTNode *call);
void move_walk_apply_call_moves(MoveWalk *walk, MoveState *state,
    ASTNode *call);
/* A call that lends a ref formal is checked at the call even when the formal
 * has no later use. If its result crosses the borrowed lifetime, the existing
 * loan owner selects only an independently copyable carrier. */
void move_walk_prepare_lent_argument(MoveWalk *walk, uint32_t binding,
    const char *fields, const char *callee, const char *param,
    ASTNode *call, ASTNode *argument);
/* A nominal constructor takes an owned moved-member Array<String>.  Record
 * that transfer in the same ordered state that owns ordinary moving calls so
 * a later use selects one independent Clone instead of observing a value that
 * was already transferred. */
void move_walk_apply_constructor_moves(MoveWalk *walk, MoveState *state,
    ASTNode *call);
bool move_walk_reject_argument_moved_by_later(MoveWalk *walk, const MoveState *state,
    ASTNode *call, size_t later, size_t moves_before);
bool move_walk_reject_overlapping_moving_arguments(MoveWalk *walk,
    ASTNode *call);
#endif
