/*
 * Copyright (c) 2025 Pergyra Language Project
 * All rights reserved.
 *
 * Symbol Table and scope management for semantic analysis
 */

#ifndef PERGYRA_SYMBOL_TABLE_H
#define PERGYRA_SYMBOL_TABLE_H

#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#include "type_system.h"

/* Forward declarations */
typedef struct Symbol  Symbol;
typedef struct Scope   Scope;
typedef struct ASTNode ASTNode;
typedef struct SliceBorrowSource {
    Symbol *root;
    ASTNode *place;
    bool readonly;
    struct SliceBorrowSource *next;
} SliceBorrowSource;

/*
 * Symbol kinds
 */
typedef enum
{
    SYMBOL_VARIABLE,    /* let x = ...              */
    SYMBOL_FUNCTION,    /* func Foo()               */
    SYMBOL_CLASS,       /* class Bar                */
    SYMBOL_TYPE_PARAM,  /* T, U (generic parameter) */
    SYMBOL_SLOT,        /* Slot<T> variable         */
    SYMBOL_TOKEN,       /* SecurityToken for SecureSlot */
    SYMBOL_ABILITY,     /* ability Foo              */
    SYMBOL_ROLE,        /* role Bar for Baz         */
    SYMBOL_PARTY,       /* party Baz                */
    SYMBOL_ROSTER,     /* roster Sys             */
    SYMBOL_WORLD,       /* world W                  */
    SYMBOL_INTENT,      /* intent Purchase          */
    SYMBOL_RELATION,    /* relation R               */
    SYMBOL_EFFECT,      /* effect E                 */
    SYMBOL_ZONE,        /* zone Z                   */
    SYMBOL_ENUM_CONSTRUCTOR /* payload value construction, not body invocation */
} SymbolKind;

/*
 * Slot state machine
 *   UNCLAIMED -> CLAIMED -> RELEASED
 */
typedef enum
{
    SLOT_STATE_UNCLAIMED,
    SLOT_STATE_CLAIMED,
    SLOT_STATE_RELEASED
} SlotState;

#define PGY_SLOT_FLOW_ACCESS_READ    0x01u
#define PGY_SLOT_FLOW_ACCESS_WRITE   0x02u
#define PGY_SLOT_FLOW_ACCESS_RELEASE 0x04u

/*
 * Movable-resource compile-time state machine
 * Current concrete user: QubitSlot
 *   NONE          - not a qubit variable (default, backward compat)
 *   SUPERPOSITION - after ClaimQubit() or H()
 *   ENTANGLED     - after Entangle()
 *   COLLAPSED     - after Measure()
 *   CLASSICAL     - after IntoClassical(), qubit consumed
 */
typedef enum
{
    QUBIT_STATE_NONE,
    QUBIT_STATE_SUPERPOSITION,
    QUBIT_STATE_ENTANGLED,
    QUBIT_STATE_COLLAPSED,
    QUBIT_STATE_CLASSICAL
} QubitSemanticState;

/*
 * Future/RemoteFuture completion-handle lifecycle.
 *
 * NONE      - not an owned completion handle in this scope
 * LIVE      - the scope owns a handle that still requires await/transfer
 * RETIRED   - await completed or ownership moved to an `own` parameter
 * DIVERGED  - alternative CFG paths disagree between LIVE and RETIRED
 */
typedef enum
{
    PGY_FUTURE_LIFECYCLE_NONE,
    PGY_FUTURE_LIFECYCLE_LIVE,
    PGY_FUTURE_LIFECYCLE_RETIRED,
    PGY_FUTURE_LIFECYCLE_DIVERGED
} PgyFutureLifecycleState;

/*
 * Symbol - one entry in the symbol table
 */
struct Symbol
{
    char*      name;
    SymbolKind kind;
    Type*      type;
    uint32_t   decl_line;
    uint32_t   decl_col;
    uint32_t   decl_syntax_id;
    /* Given by the root scope when the Symbol is first declared, distinct
     * for every declared Symbol; 0 until then. */
    uint64_t   birth_serial;
    bool       is_forward_placeholder;
    bool       is_used;
    bool       is_consumed;
    /* The consumption moved the storage to another owner (an own handoff),
     * unlike an in-place release that leaves an empty descriptor. */
    bool       storage_moved_out;
    /* Public ArrayDrop authority; descriptor copies/escapes invalidate it. */
    bool       has_exclusive_array_storage;
    /* A recorded descriptor store is distinct from unproved call-result storage. */
    bool       has_escaped_array_storage;
    /* An inout handoff whose preservation is decided after Pass 2. */
    bool       has_pending_inout_preservation;
    /* Provisional Array-return storage authority, distinct from input preservation. */
    bool       has_pending_array_result;
    /* A non-String Array copied out of an inout aggregate field is not
     * release authority until that exact field receives fresh storage.  The
     * AST owns this pointer; the remaining identities reject shadow/reuse. */
    const ASTNode *array_storage_member_move_source;
    uint32_t   array_storage_member_move_source_id;
    uint32_t   array_storage_member_move_root_binding_id;
    uint64_t   array_storage_member_move_root_birth_serial;
    /* Stable semantic identity for Array storage and String element borrows.
     * These are syntax identities, never Symbol pointers or runtime addresses. */
    uint32_t   collection_storage_source_syntax_id;
    uint32_t   indexed_string_borrow_source_syntax_id;
    bool       indexed_string_borrow_invalidated;
    /* The String may be an element a Slice lent, which does not say whose
     * element it is. */
    bool       indexed_string_view_element;
    /* The latest inout call this String loan was live across, as a 1-based
     * edge index chaining the earlier ones; 0 when none since the binding
     * was last initialized (indexed_string_borrow_owner). */
    uint32_t   indexed_string_call_release_head;
    /* HashMap<K, String> storage, and the map storage a value read through
     * MapGet points into (map_string_payload_view_owner). */
    uint32_t   map_storage_source_syntax_id;
    uint32_t   map_payload_view_source_syntax_id;
    bool       map_payload_view_invalidated;
    /* Owned String transfer (owned_string_transfer_owner): whether the
     * String storage this binding holds (a String, a struct or Array built
     * from one) is an owned allocation, the storage identity aliases share,
     * the user call whose result decides ownership after Pass 2, and whether
     * an own hand-off or deep drop released it. */
    uint8_t    owned_string_state;
    uint32_t   owned_string_source_syntax_id;
    const ASTNode *owned_string_producer;
    const ASTNode *owned_string_literal;
    bool       owned_string_released;
    /* The binding whose storage a value read from an element or field path
     * names (`let first = holder.tables.names[0]` and `var tables =
     * holder.tables` both read holder); an alias keeps its source's root. */
    uint32_t   storage_root_binding_id;
    /* Two parts of this value share one storage (`Pair(seed, seed)`,
     * `names.right = names.left`), or a part holds String elements it does
     * not own (a literal, a plain push of a borrowed String). A routine that
     * releases its formal's storage frees such parts twice or frees borrowed
     * storage. */
    bool       storage_fields_aliased;
    bool       storage_elements_borrowed;
    PgyFutureLifecycleState future_lifecycle_state;
    bool       future_lifecycle_reported;
    bool       is_parameter;
    bool       is_host_field;
    ParamMode  param_mode;
    bool       embedded_in_world;
    uint8_t    slot_flow_access_mask;
    char*      reflect_target_name;  /* reflect(): type name for projection lets */

    /* Slot-specific metadata */
    struct
    {
        SlotState state;
        bool      is_secure;
        char*     paired_token_name;  /* SecureSlot: name of its token */
        char*     paired_slot_name;   /* Token: name of its slot       */
        uint32_t  scope_depth;
    } slot_info;

    /* QubitSlot compile-time state tracking */
    struct
    {
        QubitSemanticState semantic_state;
        int32_t           entangle_pool_id;  /* -1 = no pool */
    } qubit_info;

    /* `var` vs `let` for locals (parameters use param_mode instead). */
    bool is_mut_binding;
    /* A for-in variable or match payload binding names storage its iterable
     * or subject holds. Rebinding the name is refused like `let`; changing
     * that storage takes the owner's permission, never more. */
    bool is_storage_alias_binding;
    bool storage_alias_owner_writable;
    Symbol *storage_alias_owner;  /* the owner's root binding; NULL for a temporary */

    /*
     * Disjoint slice-split provenance (docs/178 WO-DOP-1 rung 0).
     * Recorded on Slice bindings whose initializer is the
     * canonical split shape over one Array local:
     *   var lo = base.Slice(0, B);      -> lower half, [0, B)
     *   var hi = base.Slice(B, LEN);    -> upper half, [B, B+LEN)
     * [0,B) and [B,B+LEN) are disjoint for every B and LEN, so the fact
     * only needs base identity and the shared boundary (an immutable Int
     * local or an Int literal). Descriptor replacement retires the fact;
     * replacement during an admitted parallel split is refused. Consumed
     * as Disjointness evidence by the parallel boundary check.
     */
    struct
    {
        bool      has_fact;
        bool      is_upper;
        Symbol*   base_sym;       /* Array<T> local the view was taken from */
        Symbol*   boundary_sym;   /* NULL when the boundary is a literal */
        long long boundary_lit;   /* valid when boundary_sym == NULL */
    } slice_split_info;

    /* Backing Array place for a local borrowed Slice. The root symbol keeps
     * lexical identity stable under shadowing; the non-owning AST place keeps
     * the exact member projection (`array` or `record.field...`) so unrelated
     * fields of one root are not conflated. The AST outlives semantic scopes. */
    /* A reassigned view retains all lexical backing loans. Keeping the union
     * is conservative across branches and loop backedges; it cannot grant a
     * capability on just one path. A missing place records an unproved origin. */
    SliceBorrowSource *slice_borrow_sources;

    /*
     * Memo for flow-snapshot tracking (docs/183 round 2). Branch/loop flow
     * snapshots classify every in-scope symbol per snapshot; the ownership
     * classification of a (symbol, type) pair is stable while the type
     * pointer is unchanged, so it is computed once per pointer. A type
     * re-resolution swaps the pointer and invalidates the memo naturally.
     * 0 = unset, 1 = not tracked, 2 = tracked.
     */
    const Type* flow_tracks_memo_type;
    uint8_t     flow_tracks_memo;

    /* Cache of this symbol's function-local ResourceFlowUniverse identity.
     * The epoch prevents an index from leaking across function analyses. */
    size_t      flow_universe_epoch;
    size_t      flow_universe_index;
};

/*
 * Scope kind
 */
typedef enum
{
    SCOPE_GLOBAL,
    SCOPE_FUNCTION,
    SCOPE_CLASS,
    SCOPE_BLOCK,
    SCOPE_WITH      /* with slot<T> as s { ... } */
} ScopeKind;

/*
 * Scope - one level in the scope chain
 */
typedef struct {
    const ASTNode *assignment, *value, *target;
    uint32_t assignment_id, value_id, target_id, binding_id, source_id;
    size_t ordinal, receipt_sequence;
} IndexedStringDeferredAssignment;

typedef struct IndexedStringDeferredRead {
    const ASTNode *function, *body, *use, *bound;
    uint32_t function_id, body_id, use_id, use_kind, bound_id;
    uint32_t binding_id, source_id, issued_source_id;
    size_t sequence;
    bool array_receiver, nested, owner_release;
    IndexedStringDeferredAssignment *assignments;
    size_t assignment_count, assignment_capacity;
} IndexedStringDeferredRead;

/* An Array release that a defer cleanup makes when the routine exits.
 * `settled` once the binding's block has ended: nothing names it after. */
typedef struct DeferredArrayRelease {
    ASTNode *receiver;
    uint32_t binding_id;
    /* read_only: the cleanup reads the storage instead of releasing it. */
    bool owned_strings, settled, read_only;
} DeferredArrayRelease;

struct Scope
{
    Scope*    parent;
    ScopeKind kind;
    uint32_t  depth;
    /* The SCOPE_FUNCTION of a lambda. Its body sees the enclosing
     * function's locals, so the local name rule walks past it. */
    bool      is_lambda;

    Symbol**  symbols;
    size_t    symbol_count;
    size_t    symbol_capacity;
    Symbol**  symbol_index;
    size_t    symbol_index_capacity;

    /*
     * Slots that were opened in this scope and must be released
     * before or at the end of the scope.
     * Used by with-block automatic release.
     */
    Symbol**  owned_slots;
    size_t    owned_slot_count;
    size_t    owned_slot_capacity;
    /* Native routine-exit obligations, held by the nearest function scope. */
    IndexedStringDeferredRead *indexed_string_deferred_reads;
    size_t indexed_string_deferred_read_count, indexed_string_deferred_read_capacity;
    DeferredArrayRelease *deferred_array_releases;
    size_t deferred_array_release_count, deferred_array_release_capacity;
    /* Held by the root scope: the last Symbol.birth_serial it gave out. A
     * binding a loop recheck declares again is a new Symbol with a new
     * serial, a new incarnation of the same syntax. */
    uint64_t declaration_serials;
};

/* -----------------------------------------------------------------
 * Scope operations
 * ----------------------------------------------------------------- */

Scope*   scope_create(Scope* parent, ScopeKind kind);
void     scope_destroy(Scope* scope);
void     scope_enter(Scope** current, ScopeKind kind);
void     scope_exit(Scope** current);

/* -----------------------------------------------------------------
 * Symbol registration
 * ----------------------------------------------------------------- */

/*
 * Returns false and sets error if a symbol with the same name
 * already exists in the CURRENT scope (shadowing across scopes
 * is allowed).
 */
bool     scope_declare(Scope* scope, Symbol* symbol);

Symbol*  scope_lookup(Scope* scope, const char* name);
Symbol*  scope_lookup_current(Scope* scope, const char* name);

/* -----------------------------------------------------------------
 * Slot helpers
 * ----------------------------------------------------------------- */

void     scope_register_slot(Scope* scope, Symbol* slot_sym);
void     scope_release_slot(Scope* scope, const char* slot_name);

/*
 * Called when exiting a with-block scope:
 * marks all owned slots as RELEASED.
 */
void     scope_auto_release_slots(Scope* scope);

/* -----------------------------------------------------------------
 * Symbol construction helpers
 * ----------------------------------------------------------------- */

Symbol* symbol_create_variable(const char* name, Type* type,
                                uint32_t line, uint32_t col);

Symbol* symbol_create_function(const char* name, Type* func_type,
                                uint32_t line, uint32_t col);

Symbol* symbol_create_slot(const char* name, Type* slot_type,
                            bool is_secure, const char* paired_token,
                            uint32_t line, uint32_t col);

Symbol* symbol_create_token(const char* name, const char* paired_slot,
                             uint32_t line, uint32_t col);
Symbol* symbol_create_view(const char* name, Type* view_type,
                           const char* source_slot,
                           uint32_t line, uint32_t col);

void symbol_mark_declaration(Symbol* symbol, uint32_t syntax_id,
                             bool is_forward_placeholder);
bool symbol_is_forward_declaration_for(const Symbol* symbol,
                                       SymbolKind expected_kind,
                                       uint32_t syntax_id);
void symbol_complete_forward_declaration(Symbol* symbol);

void    symbol_destroy(Symbol* sym);

#endif /* PERGYRA_SYMBOL_TABLE_H */
