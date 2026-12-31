#include "ast_identity_shared.h"

bool
ast_assign_stable_ids(ASTNode *root)
{
    AstIdentityState next_id = {
        .next_id = 1,
        .exhausted = false,
    };

    ast_assign_node(root, &next_id);
    for (size_t i = 0; i < next_id.param_count && !next_id.exhausted; i++)
        next_id.params[i]->stable_id = ast_take_stable_id(&next_id);
    free(next_id.params);
    return !next_id.exhausted;
}

bool
ast_complete_stable_ids(ASTNode *root)
{
    /* Growth preserves all admitted identities, including delayed formal and
     * destructure identities. New nodes start strictly above that namespace. */
    AstIdentityState state = {
        .next_id = 1, .preserve_existing = true, .inspect_only = true,
    };
    for (size_t pass = 0; pass < 2; pass++) {
        ast_assign_node(root, &state);
        for (size_t i = 0; i < state.param_count && !state.exhausted; i++) {
            FuncParam *param = state.params[i];
            param->stable_id = ast_complete_id(&state, param->stable_id);
        }
        free(state.params);
        if (state.exhausted)
            return false;
        state.params = NULL;
        state.param_count = state.param_capacity = 0;
        state.inspect_only = false;
    }
    return true;
}

typedef struct {
    ASTNode *node;
    uint32_t id;
} AstNumberedNode;

typedef struct {
    AstNumberedNode *rows;
    size_t count, capacity;
    bool failed;
} AstNumberedNodes;

static void
ast_record_numbered(ASTNode *node, void *context)
{
    AstNumberedNodes *nodes = context;

    if (nodes->count == nodes->capacity) {
        size_t capacity = nodes->capacity == 0 ? 1024 : nodes->capacity * 2;
        AstNumberedNode *grown = capacity > SIZE_MAX / sizeof(*grown)
            ? NULL : realloc(nodes->rows, capacity * sizeof(*grown));
        if (grown == NULL) {
            nodes->failed = true;
            return;
        }
        nodes->rows = grown;
        nodes->capacity = capacity;
    }
    nodes->rows[nodes->count++] = (AstNumberedNode){ node, node->stable_id };
}

bool
ast_renumber_stable_ids(ASTNode *root, uint32_t **before, size_t *count)
{
    if (root == NULL || before == NULL || count == NULL)
        return false;
    AstNumberedNodes nodes = {0};
    AstIdentityState state = {
        .next_id = 1, .preserve_existing = true, .inspect_only = true,
        .visit = ast_record_numbered, .visit_context = &nodes,
    };
    ast_assign_node(root, &state);
    free(state.params);
    uint32_t ceiling = 0;
    if (!state.exhausted && !nodes.failed && ast_assign_stable_ids(root))
        ceiling = ast_stable_id_ceiling(root);
    *count = ceiling;
    *before = ceiling != 0 ? calloc(ceiling, sizeof(**before)) : NULL;
    for (size_t i = 0; *before != NULL && i < nodes.count; i++)
        (*before)[nodes.rows[i].node->stable_id] = nodes.rows[i].id;
    free(nodes.rows);
    return *before != NULL;
}

uint32_t
ast_stable_id_ceiling(ASTNode *root)
{
    /* The first identity above every admitted one, formals included. */
    AstIdentityState state = {
        .next_id = 1, .preserve_existing = true, .inspect_only = true,
    };
    ast_assign_node(root, &state);
    for (size_t i = 0; i < state.param_count; i++)
        (void)ast_complete_id(&state, state.params[i]->stable_id);
    free(state.params);
    return state.exhausted || state.next_id > UINT32_MAX ? 0 : (uint32_t)state.next_id;
}

bool
ast_subtree_intersects_stable_ids(const ASTNode *root, const uint32_t *ids,
                                  size_t count, bool *intersects_out)
{
    if (root == NULL || intersects_out == NULL || (count != 0 && ids == NULL))
        return false;
    *intersects_out = false;
    if (count == 0)
        return true;
    for (size_t i = 0; i < count; i++)
        if (ids[i] == 0)
            return false;

    /* The identity walker is read-only in inspect mode. Reuse its complete
     * child coverage instead of growing another partial AST traversal. */
    AstIdentityState state = {
        .next_id = 1, .preserve_existing = true, .inspect_only = true,
        .collect_ids = ids, .collect_count = count,
    };
    ast_assign_node((ASTNode *)root, &state);
    free(state.params);
    if (state.exhausted) {
        free(state.collected);
        return false;
    }
    *intersects_out = state.collected_count != 0;
    free(state.collected);
    return true;
}

bool
ast_wrap_nodes_in_builtin_call(ASTNode *root, const uint32_t *ids, size_t count,
                               const char *callee_name)
{
    if (count == 0)
        return true;
    if (root == NULL || ids == NULL || callee_name == NULL)
        return false;
    /* A landing plan is an exact rewrite receipt. Duplicate identities would
     * make its cardinality ambiguous, and a missing identity must not turn a
     * required ownership copy into a successful partial rewrite. */
    for (size_t i = 0; i < count; i++) {
        if (ids[i] == 0)
            return false;
        for (size_t j = 0; j < i; j++)
            if (ids[j] == ids[i])
                return false;
    }
    AstIdentityState state = {
        .next_id = 1, .preserve_existing = true, .inspect_only = true,
        .collect_ids = ids, .collect_count = count,
    };
    ast_assign_node(root, &state);
    for (size_t i = 0; i < state.param_count; i++)
        (void)ast_complete_id(&state, state.params[i]->stable_id);
    free(state.params);
    bool ok = !state.exhausted && state.collected_count == count;
    /* Total cardinality alone is insufficient: two nodes carrying one
     * requested identity can mask another requested identity that is absent.
     * Require the receipt to be a one-to-one match. */
    for (size_t i = 0; ok && i < count; i++) {
        size_t matches = 0;
        for (size_t j = 0; j < state.collected_count; j++)
            if (state.collected[j]->stable_id == ids[i])
                matches++;
        if (matches != 1)
            ok = false;
    }
    uint64_t next = state.next_id;
    uint64_t available = next <= UINT32_MAX
        ? (uint64_t)UINT32_MAX - next + 1 : 0;
    if ((uint64_t)count > available / 2)
        ok = false;

    /* Build every wrapper before changing the tree. Allocation or receipt
     * failure therefore leaves the caller's AST unchanged. */
    ASTNode **wrappers = ok ? calloc(count, sizeof(*wrappers)) : NULL;
    if (ok && wrappers == NULL)
        ok = false;
    for (size_t i = 0; ok && i < count; i++) {
        ASTNode *target = state.collected[i];
        ASTNode *callee = ast_create_identifier(callee_name);
        ASTNode *wrapper = callee != NULL ? ast_create_call(callee) : NULL;
        if (wrapper == NULL) {
            ast_destroy(callee);
            ok = false;
            break;
        }
        ast_add_argument(wrapper, NULL);
        wrapper->line = callee->line = target->line;
        wrapper->column = callee->column = target->column;
        wrapper->origin_path = target->origin_path != NULL
            ? pergyra_strdup(target->origin_path) : NULL;
        wrapper->stable_id = (uint32_t)next++;
        callee->stable_id = (uint32_t)next++;
        if (ast_identifier_name(callee) == NULL ||
            ast_call_arg_count(wrapper) != 1 ||
            !ast_call_set_compiler_builtin(wrapper) ||
            (target->origin_path != NULL && wrapper->origin_path == NULL)) {
            ast_destroy(wrapper);
            ok = false;
            break;
        }
        wrappers[i] = wrapper;
    }
    if (ok) {
        for (size_t i = 0; i < count; i++) {
            ASTNode *node = state.collected[i];
            ASTNode *moved = wrappers[i];
            /* The node keeps its place in its parent and becomes the call;
             * the allocated node takes its content and original identity. */
            ASTNode content = *node;
            *node = *moved;
            *moved = content;
            node->data.call.arguments[0] = moved;
            wrappers[i] = NULL;
        }
    }
    for (size_t i = 0; wrappers != NULL && i < count; i++)
        ast_destroy(wrappers[i]);
    free(wrappers);
    free(state.collected);
    return ok;
}

void
ast_visit_nodes(ASTNode *root, void (*visit)(ASTNode *node, void *context),
                void *context)
{
    /* The identity walk is the one that covers every child. */
    AstIdentityState state = {
        .next_id = 1, .preserve_existing = true, .inspect_only = true,
        .visit = visit, .visit_context = context,
    };
    ast_assign_node(root, &state);
    free(state.params);
}

uint32_t
ast_node_stable_id(const ASTNode *node)
{
    return node != NULL ? node->stable_id : 0;
}
