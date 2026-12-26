#include "hir_nominal_layer_capacity.h"
#include "../../semantic/semantic.h"
#include "../../semantic/nominal_layer_capacity_owner.h"
#include "../../common/string_compat.h"
#include "../../parser/ast_api.h"

static bool failed(char **error_message) {
    if(error_message&&!*error_message)
        *error_message=pergyra_strdup("Nominal layer capacity semantic snapshot is absent, stale, or incomplete");
    return false;
}
static bool validate(const HIRProgram *hir,const SemanticResult *sem,char **error_message) {
    if(!hir||!sem||!sem->annotated_ast)return failed(error_message);
    const PgyNominalLayerSnapshot *snapshot=sem->nominal_layer_snapshot;
    if(snapshot&&!pgy_nominal_layer_program_current(snapshot,sem->annotated_ast))return failed(error_message);
    if(hir->source_program_syntax_id!=ast_node_stable_id(sem->annotated_ast))return failed(error_message);
    size_t consumed=0;
    for(size_t i=0;i<hir->decl_count;i++) {
        const HIRDecl *d=&hir->decls[i];
        if(d->kind!=HIR_TOPLEVEL_ZONE)continue;
        if(!d->ast||d->ast->type!=AST_ZONE_DECL||d->source_syntax_id!=ast_node_stable_id(d->ast))return failed(error_message);
        size_t n=0;ast_zone_layer_slots(d->ast,&n);
        if(!snapshot){if(n)return failed(error_message);continue;}
        size_t rows=0;if(!pgy_nominal_layer_zone_current(snapshot,d->ast,&rows)||rows>SIZE_MAX-consumed)return failed(error_message);
        consumed+=rows;
    }
    if(consumed!=pgy_nominal_layer_count(snapshot))return failed(error_message);
    /* Target identity must occur exactly once in current typed HIR declarations. */
    for(size_t i=0;i<pgy_nominal_layer_count(snapshot);i++) {
        uint32_t target_id=0;const ASTNode *target=pgy_nominal_layer_target(snapshot,i,&target_id);size_t matched=0;
        if(!target||!target_id)return failed(error_message);
        HIRTopLevelKind kind=target->type==AST_EFFECT_DECL?HIR_TOPLEVEL_EFFECT:HIR_TOPLEVEL_RELATION;
        for(size_t j=0;j<hir->decl_count;j++) {
            const HIRDecl *d=&hir->decls[j];
            if(d->ast==target&&d->source_syntax_id==target_id&&d->kind==kind)matched++;
        }
        if(matched!=1)return failed(error_message);
    }
    return true;
}
bool hir_nominal_layer_capacity_attach(HIRProgram *hir,const SemanticResult *sem,char **error_message) {
    if(!validate(hir,sem,error_message))return false;
    hir->nominal_layer_snapshot=sem->nominal_layer_snapshot;return true;
}
bool hir_nominal_layer_capacity_current(const HIRProgram *hir,const SemanticResult *sem,char **error_message) {
    if(!hir||!sem||hir->nominal_layer_snapshot!=sem->nominal_layer_snapshot)return failed(error_message);
    return validate(hir,sem,error_message);
}
