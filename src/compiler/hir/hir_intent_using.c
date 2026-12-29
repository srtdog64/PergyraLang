#include "hir_intent_using.h"
#include "../../semantic/semantic.h"
#include "../../parser/ast_api.h"
#include <stdlib.h>
#include <string.h>

/* The source skeleton carries each ordinary step once, in declaration order.
 * Typed intents have a different CFG and receive no ordinary-step proof. */
static bool
step_join(const HIRRoutine *r, const PgyIntentUsingFact *rows, size_t count)
{
    size_t n = 0, next = 0;
    ASTNode **steps = ast_intent_decl_steps(r->ast, &n);
    if (!r->has_cfg || !r->cfg.blocks || !r->cfg.block_count ||
        r->cfg.block_count > r->cfg.block_capacity || n != count ||
        (n && (!steps || !rows || !r->intent_using))) return false;
    for (size_t i = 0; i < r->cfg.block_count; ++i) {
        const HIRBasicBlock *b = &r->cfg.blocks[i];
        if (b->statement_count > b->statement_capacity ||
            (b->statement_count && !b->statements)) return false;
        for (size_t j = 0; j < b->statement_count; ++j) {
            const ASTNode *s = b->statements[j];
            if (!s || s->type != AST_INTENT_STEP) continue;
            if (next >= n || s != steps[next] || b->statement_count != 1 ||
                rows[next].intent_id != r->source_syntax_id ||
                rows[next].step_id != ast_node_stable_id(s) ||
                rows[next].step_index != next || rows[next].step_count != n ||
                !pgy_using_same(&rows[next], &r->intent_using[next])) return false;
            ++next;
        }
    }
    return next == n;
}

bool
hir_intent_using_current(const HIRProgram *hir, const ASTNode *program)
{
    if (!hir || !pgy_using_current(hir->intent_using_snapshot, program) ||
        hir->routine_count > hir->routine_capacity || (hir->routine_count && !hir->routines) ||
        hir->decl_count > hir->decl_capacity || (hir->decl_count && !hir->decls) ||
        hir->intent_count > hir->intent_capacity || (hir->intent_count && !hir->intents))
        return false;
    size_t count = 0, next = 0, intent = 0;
    const PgyIntentUsingFact *rows = pgy_using_rows(hir->intent_using_snapshot, &count);
    for (size_t i = 0; i < hir->routine_count; ++i) {
        const HIRRoutine *r = &hir->routines[i];
        if (r->kind == HIR_TOPLEVEL_INTENT) {
            if (intent >= hir->intent_count || r->ast != hir->intents[intent++] ||
                !r->ast || r->ast->type != AST_INTENT_DECL || r->decl_id >= hir->decl_count ||
                r->declaration_ast != r->ast || r->source_syntax_id != ast_node_stable_id(r->ast))
                return false;
            const HIRDecl *decl = &hir->decls[r->decl_id];
            if (decl->kind != r->kind || decl->ast != r->ast || decl->id != r->decl_id ||
                decl->source_syntax_id != r->source_syntax_id) return false;
            if (!ast_intent_decl_has_typed_result(r->ast)) {
                if (!r->ordinary_intent_checked || r->intent_using_count > count - next ||
                    !step_join(r, rows ? rows + next : NULL, r->intent_using_count))
                    return false;
                size_t n = 0;
                ASTNode **params = ast_intent_decl_involves(r->ast, &n);
                for (size_t j = 0; j < n; ++j) {
                    const PgyIntentParticipant *p =
                        pgy_using_participant(hir->intent_using_snapshot, r->source_syntax_id, j);
                    if (!p || !params || !params[j] ||
                        p->declaration_id != ast_node_stable_id(params[j]) ||
                        p->type_ref_id != ast_node_stable_id(ast_intent_involves_subject_type(params[j])))
                        return false;
                }
                next += r->intent_using_count;
                continue;
            }
        }
        if (r->ordinary_intent_checked || r->intent_using || r->intent_using_count) return false;
    }
    return next == count && intent == hir->intent_count;
}

bool
hir_intent_using_attach(HIRProgram *hir, const SemanticResult *sem)
{
    if (!hir || hir->intent_using_snapshot) return false;
    hir->intent_using_snapshot = pgy_using_clone_checked(sem);
    if (!hir->intent_using_snapshot) return false;
    size_t count = 0, next = 0;
    const PgyIntentUsingFact *rows = pgy_using_rows(hir->intent_using_snapshot, &count);
    for (size_t i = 0; i < hir->routine_count; ++i) {
        HIRRoutine *r = &hir->routines[i];
        if (r->kind != HIR_TOPLEVEL_INTENT || ast_intent_decl_has_typed_result(r->ast)) continue;
        size_t n = 0;
        ast_intent_decl_steps(r->ast, &n);
        if (n > count - next) return false;
        if (n) {
            r->intent_using = malloc(n * sizeof(*rows));
            if (!r->intent_using) return false;
            memcpy(r->intent_using, rows + next, n * sizeof(*rows));
        }
        r->intent_using_count = n;
        r->ordinary_intent_checked = true;
        next += n;
    }
    return hir_intent_using_current(hir, sem->annotated_ast);
}
