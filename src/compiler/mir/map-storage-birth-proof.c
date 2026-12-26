#include "map-storage-birth-proof.h"
#include "compiler/mir/mir_loop_collection_cleanup.h"
#include "compiler/mir/mir_branch_collection_transitions_shared.h"
#include "compiler/mir/mir_call_fact.h"
#include "compiler/mir/mir_json_expression_graph.h"
#include "compiler/mir/mir_json_expression_graph_materialize.h"
#include "compiler/mir/mir_json_dump_internal.h"
#include "compiler/mir/mir_abi_layout.h"
#include "compiler/mir/mir_abi_resource_runtime_internal.h"
#include "parser/ast_api.h"
#include <string.h>
#include <limits.h>

static bool eq(const char *a,const char *b){return a&&b&&!strcmp(a,b);}
static const MIRInstruction *def(const MIRRoutine *r,uint32_t id){
 const MIRInstruction *out=NULL;
 for(size_t b=0;b<r->block_count;b++)for(size_t j=0;j<r->blocks[b].instruction_count;j++){
  const MIRInstruction *v=&r->blocks[b].instructions[j];
  if(v->kind!=MIR_INST_DEF||v->binding_syntax_id!=id)continue;
  if(out)return NULL;
  out=v;
 }
 return out;
}
static const MIRSourceLocalType *local(const MIRRoutine *r,uint32_t id){
 const MIRSourceLocalType *out=NULL;
 for(size_t i=0;i<r->source_local_type_count;i++)if(r->source_local_types[i].binding_syntax_id==id){
  if(out)return NULL;
  out=&r->source_local_types[i];
 }
 return out;
}
static const MIRCollectionOwnershipFact *fact(const MIRRoutine *r,uint32_t id){
 const MIRCollectionOwnershipFact *out=NULL;
 for(size_t i=0;i<r->collection_ownership_fact_count;i++)if(r->collection_ownership_facts[i].binding_syntax_id==id){
  if(out)return NULL;
  out=&r->collection_ownership_facts[i];
 }
 return out;
}
bool pgy_map_storage_birth_prove(const MIRRoutine *r,const MIRBasicBlock *b,const MIRInstruction *c,MirMapStorageBirthProof *out)
{
 if(!out)return false;
 memset(out,0,sizeof(*out));
 if(!r||!b||!c||!r->source_syntax_id||c->kind!=MIR_INST_CLEANUP_EDGE||!eq(c->name,"local-collection-retire")||!c->binding_syntax_id||
    (c->collection_cleanup_kind!=2&&c->collection_cleanup_kind!=3)||!c->arg0||c->use_count!=1||!c->uses||!eq(c->arg0,c->uses[0]))return false;
 bool actual_block=false,actual_cleanup=false;
 for(size_t i=0;i<r->block_count;i++)if(&r->blocks[i]==b){actual_block=true;break;}
 if(!actual_block||!b->is_reachable)return false;
 for(size_t i=0;i<b->instruction_count;i++)if(&b->instructions[i]==c){actual_cleanup=true;break;}
 if(!actual_cleanup||!mir_validate_loop_collection_cleanup(r,NULL))return false;
 const MIRInstruction *d=def(r,c->binding_syntax_id);
 const MIRSourceLocalType *l=local(r,c->binding_syntax_id);
 if(!d||!l||!d->expr0||!d->result_name||!eq(d->result_name,c->arg0)||!eq(d->abi_type_name,l->type_name)||!l->name||!eq(d->arg0,l->name)||!d->ast||
   !ast_node_stable_id(d->expr0)||!mir_checked_stdlib_call(d->expr0))return false;
 const char *origin=NULL;uint32_t arity=0,source=0,release=0;
 if(c->collection_cleanup_kind==3){
  const MIRResourceRuntimeRow *runtime=mir_collection_retirement_runtime_row(c);
  if(!runtime||!eq(runtime->abi_type_name,l->type_name)||!eq(runtime->resource_op_name,"ReleaseStorage")||!eq(runtime->call_shape,"map_ptr_to_void")||
    !mir_abi_resource_runtime_row_matches_owner(runtime)||!runtime->runtime_call_abi_id||!mir_private_map_birth(d))return false;
  origin="map-new";release=runtime->runtime_call_abi_id;
 }else{
  const MIRCollectionOwnershipFact *f=fact(r,c->binding_syntax_id);
  if(!f||f->function_syntax_id!=r->source_syntax_id||f->origin!=PGY_COLLECTION_ORIGIN_MAP_KEYS||
     f->element_ownership!=PGY_STRING_ARRAY_MAP_KEYS_SNAPSHOT||f->disposition!=PGY_COLLECTION_DISPOSITION_LIVE||!mir_collection_owned_birth_ready(r,d,f)||
     !eq(l->type_name,"Array<String>")||l->initializer_collection_producer!=1||l->initializer_call_syntax_id!=ast_node_stable_id(d->expr0)||
     ast_call_arg_count(d->expr0)!=1||c->resource_runtime_fact_present)return false;
  const ASTNode *arg=ast_call_argument(d->expr0,0);
  if(!arg||arg->type!=AST_IDENTIFIER||(source=ast_identifier_binding_syntax_id(arg))==0||source==c->binding_syntax_id)return false;
  const MIRSourceLocalType *sl=local(r,source);const MIRInstruction *sd=def(r,source);
  if(!sl||!sd||!eq(sl->type_name,sd->abi_type_name)||!mir_abi_map_storage_row(sl->type_name)||!mir_private_map_birth(sd))return false;
  origin="map-keys-snapshot";arity=1;
 }
 MIRJsonExpressionGraph graph={0};
 int root=mir_json_expression_graph_build_for_routine(&graph,d->expr0,r);
 size_t digest_root=SIZE_MAX;uint32_t digest=0;bool okay=false;
 if(root>=0&&(size_t)root<graph.count&&mir_expression_graph_identity(d->expr0,&digest_root,&digest)&&digest_root==(size_t)root&&digest!=0){
   int call=arity?graph.nodes[root].left:root;
   if(call>=0&&(size_t)call<graph.count){
    const MIRJsonExpressionGraphNode *n=&graph.nodes[call];
    okay=n->source_call==d->expr0&&n->checked_stdlib_call&&n->call_target_syntax_id==0&&n->runtime_call_abi_id==0&&eq(n->kind,"call")&&eq(n->call_target_kind,"direct")&&eq(n->call_target_name,arity?"MapKeys":"MapNew");
    if(arity){
      int arg=graph.nodes[root].right;
      okay=okay&&eq(graph.nodes[root].kind,"call_argument")&&arg>=0&&(size_t)arg<graph.count&&graph.nodes[arg].source_binding_syntax_id==source;
    }else okay=okay&&ast_call_arg_count(d->expr0)==0;
   }
 }
 mir_json_expression_graph_dispose(&graph);
 if(!okay||d->id>INT_MAX||root>INT_MAX||c->id>INT_MAX||b->id>INT_MAX)return false;
 *out=(MirMapStorageBirthProof){r->source_syntax_id,c->binding_syntax_id,d->id,d->result_name,l->type_name,origin,ast_node_stable_id(d->expr0),arity,source,(size_t)root,digest,0,b->id,c->id,c->collection_cleanup_target,c->collection_cleanup_kind,release};
 out->origin_identity_digest=pgy_map_storage_birth_identity_digest(out);
 return out->origin_identity_digest!=0;
}
uint32_t pgy_map_storage_birth_identity_digest(const MirMapStorageBirthProof *r){
 if(!r||!r->origin)return 0;
 uint32_t kind=eq(r->origin,"map-new")?1u:eq(r->origin,"map-keys-snapshot")?2u:0u;
 if(!kind)return 0;
 const uint64_t n[]={r->routine_syntax_id,r->binding_syntax_id,r->definition_instruction_id,r->origin_call_syntax_id,r->origin_arity,r->source_binding_syntax_id,r->expression_graph_root,r->expression_graph_digest,kind};
 uint64_t h=97;
 for(size_t i=0;i<sizeof(n)/sizeof(n[0]);i++)h=(h*131+(n[i]%268435456u))%268435456u;
 return 1073741824u+(uint32_t)h;
}
bool pgy_map_storage_birth_same(const MirMapStorageBirthProof *a,const MirMapStorageBirthProof *b){
 return a&&b&&a->routine_syntax_id==b->routine_syntax_id&&a->binding_syntax_id==b->binding_syntax_id&&a->definition_instruction_id==b->definition_instruction_id&&
 eq(a->definition_result,b->definition_result)&&eq(a->abi_type_name,b->abi_type_name)&&eq(a->origin,b->origin)&&a->origin_call_syntax_id==b->origin_call_syntax_id&&
 a->origin_arity==b->origin_arity&&a->source_binding_syntax_id==b->source_binding_syntax_id&&a->expression_graph_root==b->expression_graph_root&&a->expression_graph_digest==b->expression_graph_digest&&a->origin_identity_digest==b->origin_identity_digest&&a->origin_identity_digest==pgy_map_storage_birth_identity_digest(a)&&
 a->cleanup_block_id==b->cleanup_block_id&&a->cleanup_instruction_id==b->cleanup_instruction_id&&a->cleanup_target==b->cleanup_target&&a->cleanup_kind==b->cleanup_kind&&a->release_runtime_call_abi_id==b->release_runtime_call_abi_id;
}
void pgy_map_storage_birth_json(FILE *f,const MirMapStorageBirthProof *r){
 fprintf(f,"{\"routine_syntax_id\":%u,\"binding_syntax_id\":%u,\"definition_instruction_id\":%zu,\"definition_result\":",r->routine_syntax_id,r->binding_syntax_id,r->definition_instruction_id);
 mir_json_emit_str(f,r->definition_result);fputs(",\"abi_type_name\":",f);mir_json_emit_str(f,r->abi_type_name);fputs(",\"origin\":",f);mir_json_emit_str(f,r->origin);
 fprintf(f,",\"origin_call_syntax_id\":%u,\"origin_arity\":%u,\"source_binding_syntax_id\":%u,\"expression_graph_root\":%zu,\"expression_graph_digest\":%u,\"origin_identity_digest\":%u,\"cleanup_block_id\":%zu,\"cleanup_instruction_id\":%zu,\"cleanup_target\":",r->origin_call_syntax_id,r->origin_arity,r->source_binding_syntax_id,r->expression_graph_root,r->expression_graph_digest,r->origin_identity_digest,r->cleanup_block_id,r->cleanup_instruction_id);
 if(r->cleanup_target==SIZE_MAX)fputs("null",f);else fprintf(f,"%zu",r->cleanup_target);
 fprintf(f,",\"cleanup_kind\":%u,\"release_runtime_call_abi_id\":%u}",r->cleanup_kind,r->release_runtime_call_abi_id);
}
