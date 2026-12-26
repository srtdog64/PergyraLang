#include "callable_occurrence_receipt.h"
#include "semantic.h"
#include "function_param_flow/function_param_publication_owner.h"
#include "function_param_flow/function_param_publication_internal.h"
#include "../common/string_compat.h"
#include "../parser/ast_api.h"
#include <stdlib.h>
#include <string.h>

#define CALLABLE_RECEIPT_DEPTH 32u
#define CALLABLE_RECEIPT_NODES 256u

typedef struct {
    PgyTypeIdentity identity;
    uint32_t arity;
    ParamMode mode;
} SignatureNode;
typedef struct {
    const ASTNode *node, *caller, *target, *selected;
    uint32_t id, caller_id, binding_id, target_id, target_binding;
    uint32_t declaration, value_binding, selected_id;
    ASTNodeType shape;
    const Type *owner_type;
    PgyTypeIdentity type_identity;
    SignatureNode *signature;
    size_t signature_count;
    bool admitted;
} CallableRow;
struct PgyCallableOccurrenceSnapshot {
    const ASTNode *program;
    uint32_t program_id;
    size_t statements;
    const TypeRegistry *registry;
    CallableRow *rows;
    size_t count, capacity;
};

static const char *scalar_name(const Type *t)
{
    if (t == TYPE_INT) return "Int";
    if (t == TYPE_LONG) return "Long";
    if (t == TYPE_FLOAT) return "Float";
    if (t == TYPE_DOUBLE) return "Double";
    if (t == TYPE_BOOL) return "Bool";
    if (t == TYPE_STRING) return "String";
    if (t == TYPE_DURATION) return "Duration";
    if (t == TYPE_VOID) return "Void";
    return NULL;
}
static bool supported(const Type *t, unsigned depth, size_t *nodes)
{
    if (!t || depth >= CALLABLE_RECEIPT_DEPTH || *nodes >= CALLABLE_RECEIPT_NODES)
        return false;
    ++*nodes;
    if (scalar_name(t)) return true;
    if (t->kind != TYPE_KIND_FUNCTION ||
        (t->data.function.param_count && (!t->data.function.param_types ||
         !t->data.function.param_modes))) return false;
    for (size_t i=0;i<t->data.function.param_count;i++)
        if (t->data.function.param_modes[i] != PARAM_MODE_DEFAULT ||
            !supported(t->data.function.param_types[i], depth+1, nodes)) return false;
    return supported(t->data.function.return_type, depth+1, nodes);
}
static bool signature_current(const TypeRegistry *registry, const Type *t,
                              ParamMode mode, SignatureNode *write,
                              const SignatureNode *read, size_t cap, size_t *pos)
{
    PgyTypeIdentity identity;
    /* This is a live semantic-owned value while publishing, or a Type
     * resolved through its sealed identity while consuming. */
    if (!t || *pos >= cap ||
        !type_registry_bind_identity(registry,t->identity,&identity) ||
        type_registry_resolve_identity(registry,identity)!=t) return false;
    size_t arity=t->kind==TYPE_KIND_FUNCTION?t->data.function.param_count:0;
    if (arity>UINT32_MAX) return false;
    SignatureNode node={identity,(uint32_t)arity,mode};
    size_t i=(*pos)++;
    if (write) write[i]=node;
    else if (!read || read[i].identity!=node.identity ||
             read[i].arity!=node.arity || read[i].mode!=node.mode) return false;
    if (scalar_name(t)) return true;
    if (t->kind!=TYPE_KIND_FUNCTION ||
        (arity && (!t->data.function.param_types || !t->data.function.param_modes))) return false;
    for (size_t p=0;p<arity;p++)
        if (!signature_current(registry,t->data.function.param_types[p],
                             t->data.function.param_modes[p],write,read,cap,pos)) return false;
    return signature_current(registry,t->data.function.return_type,
                             PARAM_MODE_DEFAULT,write,read,cap,pos);
}

void semantic_callable_occurrence_snapshot_destroy(PgyCallableOccurrenceSnapshot *s)
{
    if (!s) return;
    for (size_t i=0;i<s->count;i++) free(s->rows[i].signature);
    free(s->rows);
    free(s);
}
static bool claim(const PublishedNode *r)
{
    if (!r->id || !r->node || !r->value_present || r->meta || !r->value_type ||
        !r->caller || r->caller->type!=AST_FUNC_DECL || !r->caller_id) return false;
    if (r->node->type==AST_IDENTIFIER)
        return r->binding_id && r->value_type->kind==TYPE_KIND_FUNCTION;
    if (r->node->type!=AST_CALL || !r->call_present || r->target_shape!=AST_IDENTIFIER)
        return false;
    return r->value_binding || (r->declaration && r->declared_callable &&
                                r->value_type->kind==TYPE_KIND_FUNCTION);
}
bool semantic_callable_occurrence_snapshot_take(
    SemanticContext *ctx, const TypeRegistry *registry,
    PgyCallableOccurrenceSnapshot **out)
{
    if (!out || *out || !registry || !semantic_param_publication_ready(ctx))
        return false;
    FunctionParamPublicationStore *store=ctx->function_param_publications;
    PgyCallableOccurrenceSnapshot *s=calloc(1,sizeof(*s));
    if (!s) return false;
    s->program=store->program; s->program_id=store->program_id;
    s->statements=store->statement_count; s->registry=registry;
    bool prior=store->verify_currency_memo; store->verify_currency_memo=true;
    bool ok=publication_generation_ready(ctx);
    for (size_t i=1;ok && i<store->node_capacity;i++) {
        PublishedNode *r=&store->nodes[i];
        if (!claim(r)) continue;
        size_t count=0;
        /* Preserve existing unsupported shape paths. No identity receipt is
         * issued for nominal, generic, resource or non-default-mode types. */
        bool admitted=supported(r->value_type,0,&count);
        if (i!=r->id || publication_current_value(ctx,r->node)!=r ||
            r->caller_id!=ast_node_stable_id(r->caller) ||
            (r->node->type==AST_CALL && r->declaration &&
             (!r->selected_callable || r->selected_callable_id!=r->declaration ||
              !semantic_param_publication_routine_inputs_current(ctx,r->selected_callable,false)))) {
            ok=false; break;
        }
        if (r->node->type==AST_CALL && r->value_binding &&
            (r->declaration || r->target_binding!=r->value_binding)) {
            ok=false; break;
        }
        if (!semantic_param_publication_reserve_storage((void**)&s->rows,
                &s->capacity,s->count,sizeof(*s->rows))) {ok=false;break;}
        CallableRow *row=&s->rows[s->count++];
        *row=(CallableRow){.node=r->node,.caller=r->caller,.target=r->target,
            .selected=r->selected_callable,.id=r->id,.caller_id=r->caller_id,
            .binding_id=r->binding_id,.target_id=r->target_id,.target_binding=r->target_binding,
            .declaration=r->declaration,.value_binding=r->value_binding,
            .selected_id=r->selected_callable_id,.shape=r->node->type,.owner_type=r->value_type,
            .admitted=admitted};
        if (r->node->type==AST_IDENTIFIER) {
            PendingRoutine *resolved=publication_routine(store,r->binding_id);
            if (resolved) {
                if (!resolved->decl || resolved->id!=r->binding_id ||
                    !semantic_param_publication_routine_inputs_current(ctx,resolved->decl,false)) {
                    ok=false;break;
                }
                row->selected=resolved->decl;row->selected_id=resolved->id;
            }
        }
        if (!admitted) continue;
        row->signature=calloc(count,sizeof(*row->signature));
        if (!row->signature) {ok=false;break;}
        size_t pos=0;
        if (!signature_current(registry,r->value_type,PARAM_MODE_DEFAULT,
                              row->signature,NULL,count,&pos) || pos!=count) {ok=false;break;}
        row->signature_count=count;
        row->type_identity=row->signature[0].identity;
    }
    store->verify_currency_memo=prior;
    if (!ok) {semantic_callable_occurrence_snapshot_destroy(s);return false;}
    *out=s;
    return true;
}
static bool row_source_current(const CallableRow *r)
{
    if (!r->node || !r->caller || !r->id ||
        r->id!=ast_node_stable_id(r->node) ||
        r->caller_id!=ast_node_stable_id(r->caller) || r->shape!=r->node->type)
        return false;
    if (r->shape==AST_IDENTIFIER)
        return r->binding_id && r->binding_id==ast_identifier_binding_syntax_id(r->node) &&
            (!r->selected || (r->selected_id==r->binding_id &&
                              r->selected_id==ast_node_stable_id(r->selected)));
    if (r->shape!=AST_CALL) return false;
    const ASTNode *target=ast_call_callee(r->node);
    return target==r->target && target &&
        r->target_id==ast_node_stable_id(target) &&
        r->target_binding==ast_identifier_binding_syntax_id(target) &&
        r->declaration==ast_call_semantic_callee_decl_id(r->node) &&
        r->value_binding==ast_call_semantic_callee_value_binding_id(r->node) &&
        (r->declaration==0 || (r->selected && r->selected_id==r->declaration &&
         r->selected_id==ast_node_stable_id(r->selected))) &&
        (r->value_binding==0 || (!r->declaration && r->target_binding==r->value_binding));
}
static bool row_signature_current(const PgyCallableOccurrenceSnapshot *s,
                                  const CallableRow *r,const Type **type)
{
    if (!r->admitted) return !r->signature && !r->signature_count && !r->type_identity;
    if (!r->signature || !r->signature_count ||
        r->type_identity!=r->signature[0].identity) return false;
    const Type *resolved=type_registry_resolve_identity(s->registry,r->type_identity);
    if (!resolved || resolved!=r->owner_type) return false;
    size_t pos=0;
    if (!signature_current(s->registry,resolved,PARAM_MODE_DEFAULT,NULL,
                          r->signature,r->signature_count,&pos) ||
        pos!=r->signature_count) return false;
    *type=resolved;
    return true;
}
static bool snapshot_source_current(const SemanticResult *sem)
{
    if (!sem || !sem->success || !sem->callable_occurrences) return false;
    const PgyCallableOccurrenceSnapshot *s=sem->callable_occurrences;
    return s->registry==sem->owned_types && s->program==sem->annotated_ast &&
        s->program_id && s->program_id==ast_node_stable_id(s->program) &&
        s->statements==ast_program_statement_count(s->program) && s->count<=s->capacity;
}
bool semantic_callable_occurrence_snapshot_current(const SemanticResult *sem)
{
    if (!snapshot_source_current(sem)) return false;
    const PgyCallableOccurrenceSnapshot *s=sem->callable_occurrences;
    for(size_t i=0;i<s->count;i++){
        const Type *ignored=NULL;
        if ((i && s->rows[i-1].id>=s->rows[i].id) ||
            !row_source_current(&s->rows[i]) ||
            !row_signature_current(s,&s->rows[i],&ignored)) return false;
    }
    return true;
}
PgyCallableReceiptStatus semantic_callable_occurrence_query(
    const SemanticResult *sem, const ASTNode *caller, const ASTNode *value,
    const Type **type)
{
    if (!type) return PGY_CALLABLE_RECEIPT_INVALID;
    *type=NULL;
    if (!snapshot_source_current(sem) || !caller || !value)
        return PGY_CALLABLE_RECEIPT_INVALID;
    const PgyCallableOccurrenceSnapshot *s=sem->callable_occurrences;
    uint32_t id=ast_node_stable_id(value);
    size_t lo=0,hi=s->count;
    while (lo<hi) {size_t mid=lo+(hi-lo)/2;if(s->rows[mid].id<id)lo=mid+1;else hi=mid;}
    if (lo>=s->count || s->rows[lo].id!=id) return PGY_CALLABLE_RECEIPT_ABSENT;
    const CallableRow *r=&s->rows[lo];
    if (r->node!=value || r->caller!=caller || !row_source_current(r) ||
        !row_signature_current(s,r,type)) return PGY_CALLABLE_RECEIPT_INVALID;
    return r->admitted?PGY_CALLABLE_RECEIPT_CURRENT:PGY_CALLABLE_RECEIPT_UNSUPPORTED;
}

static char *render(const Type *t,unsigned depth)
{
    const char *name=scalar_name(t);
    if(name)return pergyra_strdup(name);
    if(!t || depth>=CALLABLE_RECEIPT_DEPTH || t->kind!=TYPE_KIND_FUNCTION) return NULL;
    size_t n=t->data.function.param_count;
    if(n>CALLABLE_RECEIPT_NODES) return NULL;
    char **parts=calloc(n+1,sizeof(*parts));
    if(!parts)return NULL;
    size_t total=9;
    bool ok=true;
    for(size_t i=0;i<=n;i++) {
        parts[i]=render(i==n?t->data.function.return_type:t->data.function.param_types[i],depth+1);
        if(!parts[i] || strlen(parts[i])>SIZE_MAX-total-1){ok=false;break;}
        total+=strlen(parts[i])+1;
    }
    char *result=ok?malloc(total):NULL;
    if(result){
        size_t at=0;memcpy(result,"func(",5);at=5;
        for(size_t i=0;i<n;i++){if(i)result[at++]=',';size_t len=strlen(parts[i]);memcpy(result+at,parts[i],len);at+=len;}
        memcpy(result+at,")->",3);at+=3;
        size_t len=strlen(parts[n]);memcpy(result+at,parts[n],len);at+=len;result[at]=0;
    }
    for(size_t i=0;i<=n;i++)free(parts[i]);
    free(parts);return result;
}
char *semantic_callable_receipt_type_name(const Type *type)
{
    return render(type,0);
}
