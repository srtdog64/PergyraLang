/* Raw private-view protocol tests, not source ownership admission evidence. */
#include "compiler/collection_owned_local_transition_owner.h"
#include <stdio.h>
#include <stdlib.h>

static unsigned checks, failures;
static void expect(PgyCollectionTransitionView *view, bool expected, const char *name)
{
    char *error = NULL;
    bool actual = pgy_collection_owned_local_transitions_validate(view, &error);
    checks++;
    if (actual != expected || (!actual && error == NULL)) {
        failures++;
        printf("FAIL %s: actual=%d error=%s\n", name, actual, error != NULL ? error : "none");
    }
    free(error);
}

int main(void)
{
    PgyCollectionOwnershipFact facts[] = {{
        .function_syntax_id = 1, .binding_syntax_id = 10,
        .origin_syntax_id = 11, .element_ownership = PGY_STRING_ARRAY_MAP_KEYS_SNAPSHOT,
        .disposition = PGY_COLLECTION_DISPOSITION_LIVE,
        .origin = PGY_COLLECTION_ORIGIN_MAP_KEYS
    }};
    PgyCollectionTransitionOperation ops[] = {
        {PGY_COLLECTION_TRANSITION_BIRTH, 10, 0, 10},
        {PGY_COLLECTION_TRANSITION_DROP, 10, 0, 30},
        {PGY_COLLECTION_TRANSITION_DROP, 10, 0, 31}
    };
    PgyCollectionTransitionBlock block = {true, true, 0, 0, 0, 1};
    PgyCollectionTransitionView view = {
        .function_syntax_id = 1,
        .bindings = facts,
        .binding_count = 1,
        .blocks = &block,
        .block_count = 1,
        .operations = ops,
        .operation_count = 1,
        .entry_block = 0
    };
    expect(&view, true, "live birth");
    facts[0].disposition = PGY_COLLECTION_DISPOSITION_RETIRED;
    expect(&view, false, "live-to-retired flip");
    block.operation_count = view.operation_count = 2;
    expect(&view, true, "birth deepdrop");
    facts[0].disposition = PGY_COLLECTION_DISPOSITION_LIVE;
    expect(&view, false, "retired-to-live flip");
    facts[0].disposition = PGY_COLLECTION_DISPOSITION_RETIRED;
    block.operation_count = view.operation_count = 3;
    expect(&view, false, "duplicate actual drop");
    block.operation_count = view.operation_count = 1;
    expect(&view, false, "deleted drop retains retired");
    block.operation_count = view.operation_count = 0;
    expect(&view, false, "missing definition");
    block.operation_count = view.operation_count = 2;
    ops[1] = ops[0];
    expect(&view, false, "duplicate static definition");
    ops[1] = (PgyCollectionTransitionOperation){PGY_COLLECTION_TRANSITION_DROP, 10, 0, 30};

    /* The one static fresh allocation is executed repeatedly by the CFG.
     * No-drop LIVE is allowed, but its old live generations cannot be erased
     * by dropping only the final generation. */
    size_t preds[] = {0, 1, 0, 1};
    PgyCollectionTransitionBlock loop[] = {
        {true, false, 0, 0, 0, 0},
        {true, false, 0, 2, 0, 1},
        {true, true, 2, 2, 1, 0}
    };
    view = (PgyCollectionTransitionView){
        .function_syntax_id = 1,
        .bindings = facts,
        .binding_count = 1,
        .blocks = loop,
        .block_count = 3,
        .predecessors = preds,
        .predecessor_count = 4,
        .operations = ops,
        .operation_count = 1,
        .entry_block = 0
    };
    facts[0].disposition = PGY_COLLECTION_DISPOSITION_LIVE;
    expect(&view, true, "fresh no-drop live generations");
    facts[0].disposition = PGY_COLLECTION_DISPOSITION_RETIRED;
    expect(&view, false, "loop deleted drop");
    loop[1].operation_count = 2;
    loop[2].operation_start = view.operation_count = 2;
    expect(&view, true, "balanced loop generations");
    loop[1].operation_count = 1;
    loop[2].operation_start = 1;
    loop[2].operation_count = 1;
    /* This exit can only follow a birth, so rejection proves the sticky
     * earlier-live bit, not an unrelated unborn drop path. */
    preds[2] = 1;
    loop[2].predecessor_count = 1;
    view.predecessor_count = 3;
    expect(&view, false, "final drop cannot retire prior live generations");

    size_t branch_preds[] = {0, 0, 1, 2};
    PgyCollectionTransitionBlock branch[] = {
        {true, false, 0, 0, 0, 0},
        {true, false, 0, 1, 0, 2},
        {true, false, 1, 1, 2, 0},
        {true, true, 2, 2, 2, 0}
    };
    view = (PgyCollectionTransitionView){
        .function_syntax_id = 1,
        .bindings = facts,
        .binding_count = 1,
        .blocks = branch,
        .block_count = 4,
        .predecessors = branch_preds,
        .predecessor_count = 4,
        .operations = ops,
        .operation_count = 2,
        .entry_block = 0
    };
    expect(&view, true, "branch-local unborn or retired");
    branch[1].operation_count = 1;
    branch[2].operation_start = branch[3].operation_start = view.operation_count = 1;
    facts[0].disposition = PGY_COLLECTION_DISPOSITION_LIVE;
    expect(&view, true, "branch-local unborn or live");
    branch[0].operation_count = 1;
    branch[1].operation_start = 1;
    branch[1].operation_count = 1;
    branch[2].operation_start = branch[3].operation_start = view.operation_count = 2;
    expect(&view, false, "born live and retired paths cannot join");

    PgyCollectionOwnershipFact owned_fact = {
        .function_syntax_id = 1, .binding_syntax_id = 20,
        .origin_syntax_id = 21,
        .element_ownership = PGY_STRING_ARRAY_OWNED_ELEMENTS,
        .disposition = PGY_COLLECTION_DISPOSITION_RETIRED,
        .origin = PGY_COLLECTION_ORIGIN_CLONE
    };
    PgyCollectionTransitionOperation push_ops[] = {
        {PGY_COLLECTION_TRANSITION_BIRTH, 20, 0, 20},
        {PGY_COLLECTION_TRANSITION_OWNED_STRING_PUSH, 20, 0, 22},
        {PGY_COLLECTION_TRANSITION_DROP, 20, 0, 23}
    };
    PgyCollectionTransitionBlock push_block = {true, true, 0, 0, 0, 3};
    view = (PgyCollectionTransitionView){
        .function_syntax_id = 1,
        .bindings = &owned_fact,
        .binding_count = 1,
        .blocks = &push_block,
        .block_count = 1,
        .operations = push_ops,
        .operation_count = 3,
        .entry_block = 0
    };
    expect(&view, true, "owned push preserves live generation");
    push_ops[0] = (PgyCollectionTransitionOperation){
        PGY_COLLECTION_TRANSITION_OWNED_STRING_PUSH, 20, 0, 22};
    push_ops[1] = (PgyCollectionTransitionOperation){
        PGY_COLLECTION_TRANSITION_BIRTH, 20, 0, 20};
    expect(&view, false, "owned push before birth");
    push_ops[0] = (PgyCollectionTransitionOperation){
        PGY_COLLECTION_TRANSITION_BIRTH, 20, 0, 20};
    push_ops[1] = (PgyCollectionTransitionOperation){
        PGY_COLLECTION_TRANSITION_DROP, 20, 0, 23};
    push_ops[2] = (PgyCollectionTransitionOperation){
        PGY_COLLECTION_TRANSITION_OWNED_STRING_PUSH, 20, 0, 22};
    expect(&view, false, "owned push after drop");

    owned_fact.origin = PGY_COLLECTION_ORIGIN_OWNED_LITERAL;
    PgyCollectionTransitionOperation loop_owned_ops[] = {
        {PGY_COLLECTION_TRANSITION_BIRTH, 20, 0, 20},
        {PGY_COLLECTION_TRANSITION_OWNED_STRING_PUSH, 20, 0, 22}
    };
    size_t owned_loop_preds[] = {0, 1, 1};
    PgyCollectionTransitionBlock owned_loop[] = {
        {true, false, 0, 0, 0, 0},
        {true, false, 0, 2, 0, 2},
        {true, true, 2, 1, 2, 0}
    };
    PgyCollectionTransitionRetirement retirements[] = {
        {1, 1, 20}, {1, 2, 20}
    };
    view = (PgyCollectionTransitionView){
        .function_syntax_id = 1,
        .bindings = &owned_fact,
        .binding_count = 1,
        .blocks = owned_loop,
        .block_count = 3,
        .predecessors = owned_loop_preds,
        .predecessor_count = 3,
        .operations = loop_owned_ops,
        .operation_count = 2,
        .entry_block = 0
    };
    expect(&view, false, "owned loop requires edge retirement");
    uint32_t pending_retirement = 20;
    view.pending_retirement_bindings = &pending_retirement;
    view.pending_retirement_count = 1;
    expect(&view, true, "HIR defers exact binding retirement to MIR");
    pending_retirement = 21;
    expect(&view, false, "HIR pending retirement rejects unknown binding");
    pending_retirement = 20;
    uint32_t duplicate_pending_retirements[] = {20, 20};
    view.pending_retirement_bindings = duplicate_pending_retirements;
    view.pending_retirement_count = 2;
    expect(&view, false, "HIR pending retirement rejects duplicate binding");
    view.pending_retirement_count = 1;
    view.pending_retirement_bindings = NULL;
    expect(&view, false, "HIR pending retirement requires its exact rows");
    view.pending_retirement_bindings = &pending_retirement;
    owned_fact.disposition = PGY_COLLECTION_DISPOSITION_LIVE;
    expect(&view, false, "HIR cannot defer an active binding retirement");
    owned_fact.disposition = PGY_COLLECTION_DISPOSITION_RETIRED;
    view.pending_retirement_bindings = NULL;
    view.pending_retirement_count = 0;
    view.retirements = retirements;
    view.retirement_count = 2;
    expect(&view, true, "MIR retires owned literal on backedge and exit");
    view.retirement_count = 1;
    expect(&view, false, "owned literal exit retirement cannot disappear");
    view.retirements = &retirements[1];
    expect(&view, false, "owned literal backedge retirement cannot disappear");
    owned_fact.disposition = PGY_COLLECTION_DISPOSITION_LIVE;
    view.retirements = retirements;
    view.retirement_count = 2;
    expect(&view, true, "MIR retirement supersedes active semantic disposition");
    view.retirement_count = 1;
    expect(&view, false, "active owned literal still needs every retirement edge");

    /* A plain `=` (REBIND) leaves the binding REBOUND: it stays live and
     * may gain pushed elements, but nothing drops or writes it as owned. A
     * fresh Clone over a value live on every path (CLONE_REBIND) owns its
     * elements again. */
    owned_fact.disposition = PGY_COLLECTION_DISPOSITION_LIVE;
    PgyCollectionTransitionOperation rebind_ops[] = {
        {PGY_COLLECTION_TRANSITION_BIRTH, 20, 0, 20},
        {PGY_COLLECTION_TRANSITION_REBIND, 20, 0, 24},
        {PGY_COLLECTION_TRANSITION_DROP, 20, 0, 25},
        {PGY_COLLECTION_TRANSITION_DROP, 20, 0, 26}
    };
    PgyCollectionTransitionBlock rebind_block = {true, true, 0, 0, 0, 2};
    view = (PgyCollectionTransitionView){
        .function_syntax_id = 1,
        .bindings = &owned_fact,
        .binding_count = 1,
        .blocks = &rebind_block,
        .block_count = 1,
        .operations = rebind_ops,
        .operation_count = 2,
        .entry_block = 0
    };
    expect(&view, true, "rebound binding stays live");
    rebind_ops[2].kind = PGY_COLLECTION_TRANSITION_OWNED_STRING_PUSH;
    rebind_block.operation_count = view.operation_count = 3;
    expect(&view, true, "owned push into a rebound binding");
    rebind_ops[2].kind = PGY_COLLECTION_TRANSITION_OWNED_STRING_SET;
    expect(&view, false, "owned set after a rebind");
    rebind_ops[2].kind = PGY_COLLECTION_TRANSITION_DROP;
    owned_fact.disposition = PGY_COLLECTION_DISPOSITION_RETIRED;
    expect(&view, false, "drop after a rebind");
    rebind_ops[1].kind = PGY_COLLECTION_TRANSITION_CLONE_REBIND;
    expect(&view, true, "drop after a Clone over a live value");
    rebind_ops[1] = rebind_ops[2];
    rebind_ops[2] = (PgyCollectionTransitionOperation){
        PGY_COLLECTION_TRANSITION_CLONE_REBIND, 20, 0, 24};
    rebind_ops[3].kind = PGY_COLLECTION_TRANSITION_DROP;
    rebind_block.operation_count = view.operation_count = 4;
    expect(&view, false, "drop after a Clone over a dropped value");
    rebind_ops[0] = rebind_ops[2];
    rebind_ops[1] = (PgyCollectionTransitionOperation){
        PGY_COLLECTION_TRANSITION_BIRTH, 20, 0, 20};
    rebind_ops[2] = rebind_ops[3];
    rebind_block.operation_count = view.operation_count = 3;
    expect(&view, false, "Clone rebind before birth");

    printf("OWNED LOCAL TRANSITION %u checks, %u failures\n", checks, failures);
    return failures != 0;
}
