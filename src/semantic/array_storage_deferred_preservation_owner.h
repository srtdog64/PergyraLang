#ifndef PERGYRA_ARRAY_STORAGE_DEFERRED_PRESERVATION_OWNER_H
#define PERGYRA_ARRAY_STORAGE_DEFERRED_PRESERVATION_OWNER_H

/* Order-independent descriptor preservation for public Array release.
 *
 * A preservation summary reads the semantic call identities that a callee's
 * body check records. A callee declared after its caller has none yet, so a
 * summary taken during Pass 2 would refuse by declaration order alone. During
 * Pass 2 a handoff that preserves release authority is recorded, not decided;
 * exclusivity stays provisional. After every body is checked, each recorded
 * handoff is decided once over a fresh summary store, and a release or own
 * handoff that relied on an unproved one is refused with its original
 * diagnostic. */

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "symbol_table.h"
#include "array_storage_element_lifetime_owner.h"

typedef struct SemanticContext SemanticContext;
typedef struct ASTNode ASTNode;
typedef struct FunctionParamFlowIndexClaims FunctionParamFlowIndexClaims;

typedef struct ArrayStorageResultBirthReceipt {
    ASTNode *caller, *call;
    uint32_t caller_id, call_id, binding_id, callee_id;
    const Type *type;
    size_t sequence;
} ArrayStorageResultBirthReceipt;

typedef struct ArrayStoragePendingCallReceipt {
    uint32_t binding_id;
    ASTNode *call;
    uint32_t call_id;
    ASTNode *caller_decl;
    uint32_t caller_id;
    ASTNode *argument;
    uint32_t argument_id;
    ASTNode *callee_decl;
    uint32_t callee_id;
    const Type *binding_type;
    size_t ordinal;
    size_t formal_ordinal;
    uint32_t formal_id;
    size_t sequence;
    bool payload;
    uint32_t source_id;
    /* Captured at the exact call boundary.  A returned default formal may
     * transfer only a descriptor that was exclusive before this call; later
     * symbol state cannot recreate that premise. */
    bool source_exclusive;
    bool elements_captured;
    ArrayStorageReturnElementReceipt elements;
} ArrayStoragePendingCallReceipt;

typedef enum {
    ARRAY_RESULT_UNPROVED,
    ARRAY_RESULT_LITERAL,
    ARRAY_RESULT_INDEPENDENT_CALL,
    ARRAY_RESULT_OWNED_BINDING,
    ARRAY_RESULT_DECLARED_CALL,
    /* Call-supplied ownership: the exact call actual supplies the descriptor.
     * A declaration-only query must not promote this to an owned result. */
    ARRAY_RESULT_DEFAULT_FORMAL,
    /* Storage the caller keeps: an Array inside a parameter, or an `inout`
     * one. The result owns it only as a copy, which the next analysis reads
     * as an independent call. */
    ARRAY_RESULT_CALLER_STORAGE
} ArrayStorageReturnSource;

/* An issued RETURN event is immutable evidence; the private deferred store
 * alone owns its ordering and all-path completion. */
typedef struct ArrayStorageOwnedReturnReceipt {
    ASTNode *decl, *statement, *value;
    uint32_t decl_id, statement_id, value_id, binding_id, callee_id;
    ArrayStorageReturnElementReceipt elements;
    const Type *type;
    size_t sequence;
    ArrayStorageReturnSource source;
} ArrayStorageOwnedReturnReceipt;

/* The original RETURN row is borrowed only for this synchronous callback.
 * The observer must copy stable identities before it returns. */
typedef bool (*ArrayStorageLiteralResultObserver)(SemanticContext *ctx,
    ASTNode *decl, const FunctionParamFlowIndexClaims *claims,
    const ArrayStorageOwnedReturnReceipt *event,
    const ASTNode *literal_declaration_or_null, const ASTNode *literal,
    void *user);

typedef enum {
    ARRAY_STORAGE_RELEASE_DROP_STORAGE,
    ARRAY_STORAGE_RELEASE_DROP_OWNED_STRINGS,
    ARRAY_STORAGE_RELEASE_MOVE_OWNED_STRINGS,
    ARRAY_STORAGE_MUTATE_STORAGE,
    ARRAY_STORAGE_MUTATE_OWNED_STRINGS,
    ARRAY_STORAGE_CALL_AFTER_PENDING
} ArrayStorageReleaseOperation;

bool semantic_array_storage_deferral_begin(SemanticContext *ctx);
bool semantic_array_storage_deferral_active(const SemanticContext *ctx);

/* Records one authority-bearing handoff of `binding` to `callee_decl`. */
bool semantic_array_storage_record_pending_call(SemanticContext *ctx,
    Symbol *binding, ASTNode *call, ASTNode *callee_decl, size_t ordinal);
/* Replays the exact non-payload handoff just recorded for this call actual.
 * This is identity evidence only; it grants neither preservation nor owned
 * elements. Consumers validate those facets after the store is finalized. */
bool semantic_array_storage_exact_pending_call_identity(SemanticContext *ctx,
    const Symbol *binding, const ASTNode *call, const ASTNode *callee_decl,
    size_t ordinal, size_t formal_ordinal, size_t *sequence_out);
/* Replays one immutable call-entry receipt after the deferred store is
 * finalized.  This proves the exact call edge that issued `sequence`; it does
 * not recreate the pre-call ownership premise from post-call Symbol state. */
bool semantic_array_storage_pending_call_entry_current(SemanticContext *ctx,
    uint32_t binding_id, const ASTNode *call, const ASTNode *callee_decl,
    size_t ordinal, size_t formal_ordinal, size_t sequence);
bool semantic_array_storage_record_pending_payload(SemanticContext *ctx,
    Symbol *binding, ASTNode *call, ASTNode *callee_decl, size_t ordinal);
bool semantic_array_storage_record_pending_call_consumer(SemanticContext *ctx,
    const Symbol *binding, ASTNode *call, size_t actual_ordinal);
bool semantic_array_storage_has_pending_elements(SemanticContext *ctx,
    uint32_t binding_id);
/* A routine's return value is checked between these two calls: every
 * handoff it records ends the path, so it constrains nothing sequenced
 * after the value. Not for a return inside a closure. */
size_t semantic_array_storage_return_value_begin(const SemanticContext *ctx);
void semantic_array_storage_return_value_checked(SemanticContext *ctx, size_t first);
/* `binding = value` was checked: the handoffs of the binding's old Array
 * that the value itself makes end here when the callee cannot return that
 * Array and the value is a call whose result is proved to own its storage. */
void semantic_array_storage_rebind_checked(SemanticContext *ctx,
    const Symbol *binding, const ASTNode *value);

/* A returned Array descriptor is separate from its elements' backing. A
 * call-result birth stays provisional until every reachable return in the
 * selected routine has a current storage certificate. */
bool semantic_array_storage_record_pending_result(SemanticContext *ctx,
    Symbol *binding, ASTNode *call);
bool semantic_array_storage_record_owned_return(SemanticContext *ctx,
    ASTNode *ret, ASTNode *value, const Type *type);
/* Selects a Clone of each place `call` passes to a default Array formal its
 * callee returns whole. False when none was selected. */
bool semantic_array_storage_select_result_actual_copies(SemanticContext *ctx,
    const ASTNode *call);
bool semantic_array_storage_owned_result_current(SemanticContext *ctx,
    const ASTNode *call);
/* String-element lifetime is independent of the outer Array descriptor. */
bool semantic_array_storage_owned_string_result_current(SemanticContext *ctx,
    const ASTNode *call);
/* The result also has a non-vacuous fresh-owner source: Clone/MapKeys, a
 * recursively proved result, or an owned push into the returned local. */
bool semantic_array_storage_fresh_owned_string_result_current(
    SemanticContext *ctx, const ASTNode *call);
bool semantic_array_storage_function_result_owned(SemanticContext *ctx,
    ASTNode *decl, const Type *result);
/* Declaration admission for one default Array formal. It proves that every
 * reachable Array return transfers this exact whole formal. Call-specific
 * descriptor ownership is still required by
 * semantic_array_storage_owned_result_current. */
bool semantic_array_storage_default_formal_result_current(
    SemanticContext *ctx, ASTNode *decl, uint32_t formal_id);
/* Declaration admission for one default formal returned only as the single
 * element of returned Array literals (`return [value]`). The literal's
 * descriptor is fresh; the element's storage moves at each call. */
bool semantic_array_storage_default_formal_element_result_current(
    SemanticContext *ctx, ASTNode *decl, uint32_t formal_id);
/* An exact default Array formal returned on only some reachable exits cannot
 * carry one path-dependent transfer contract at the call boundary. Select
 * those exact return carriers for the existing whole-value Clone landing;
 * replay must then publish an independent result. False means the current
 * typed owner could not prove and record every selected carrier. */
/* Copies every return of `decl` that hands out storage its caller keeps in
 * `formal_id`, or in any parameter when that is zero. */
bool semantic_array_storage_select_return_copies(
    SemanticContext *ctx, ASTNode *decl, uint32_t formal_id,
    bool *selected_out);
/* The transfer result must flow into a real expression consumer. A CALL used
 * directly as a block statement would otherwise discard its cleanup right. */
bool semantic_array_storage_default_formal_call_result_consumed_current(
    SemanticContext *ctx, const ArrayStoragePendingCallReceipt *source);
bool semantic_array_storage_literal_result_prepare(SemanticContext *ctx,
    const ASTNode *result_call, ArrayStorageLiteralResultObserver observer,
    void *user);
bool semantic_array_storage_literal_result_current(SemanticContext *ctx,
    const ASTNode *result_call, ArrayStorageLiteralResultObserver observer,
    void *user);

/* Records a storage-dependent use after prior handoffs;
 * a missing identity or record fails closed at the caller. */
bool semantic_array_storage_record_pending_drop(SemanticContext *ctx,
    ASTNode *receiver, const Symbol *binding, ArrayStorageReleaseOperation operation);
/* Records an ordinary ArrayPush whose String result is an exact unpublished
 * owned-result candidate.  The row carries no ownership verdict: finalization
 * replays the producer receipt before a dependent deep drop may succeed. */
bool semantic_array_storage_record_pending_owned_string_result(
    SemanticContext *ctx, ASTNode *push_call, ASTNode *receiver,
    ASTNode *result_call,
    uint32_t producer_syntax_id);
bool semantic_array_storage_has_pending_owned_string_result(
    const SemanticContext *ctx, uint32_t binding_id);
/* Provisional only: the exact parameter push is admitted through flow
 * preparation because this owner will fail finalization unless the declared
 * result and every caller-owned-element requirement become current. */
bool semantic_array_storage_pending_owned_string_parameter_push(
    SemanticContext *ctx, const ASTNode *push_call,
    const ASTNode *function_decl, size_t formal_index);

/* Ordering point for consumers that snapshot exclusivity during Pass 2. */
size_t semantic_array_storage_pending_sequence(const SemanticContext *ctx);

/* Valid after finalize: whether every handoff of `binding_id` recorded before
 * `sequence` preserved the descriptor. */
bool semantic_array_storage_pending_preserved(SemanticContext *ctx,
    uint32_t binding_id, size_t sequence);
bool semantic_array_storage_pending_owned_elements(SemanticContext *ctx,
    uint32_t binding_id, size_t sequence);

/* Decides every recorded handoff and refuses each release that relied on an
 * unproved one. Call after Pass 2 and before consumers of the decisions. */
bool semantic_array_storage_deferral_finalize(SemanticContext *ctx);

void semantic_array_storage_deferral_destroy(SemanticContext *ctx);

#endif
