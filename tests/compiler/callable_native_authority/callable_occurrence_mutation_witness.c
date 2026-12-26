#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "lexer/lexer.h"
#include "parser/parser.h"
#include "parser/ast_api.h"
#include "semantic/semantic.h"
#include "semantic/type_system_registry_internal.h" /* test-only access to registered owner ordinals */
/* Test-only access to the opaque receipt owner for deliberate mutations.
 * Link without a second callable_occurrence_receipt.c object. */
#include "semantic/callable_occurrence_receipt.c"
#define CHECK(c) do { if (!(c)) { fprintf(stderr,"FAIL:%d:%s\n",__LINE__,#c); goto done; } } while (0)
static CallableRow *row_for(PgyCallableOccurrenceSnapshot *s,const ASTNode *value) {
    for(size_t i=0;i<s->count;i++) {
        if(s->rows[i].node==value)return &s->rows[i];
    }
    return NULL;
}
static bool equal_query(const SemanticResult *s,const ASTNode *caller,const ASTNode *value,const char *expected) {
    const Type *t=NULL; if(semantic_callable_occurrence_query(s,caller,value,&t)!=PGY_CALLABLE_RECEIPT_CURRENT)return false;
    char *name=semantic_callable_receipt_type_name(t); bool ok=name&&strcmp(name,expected)==0;free(name);return ok;
}
static bool invalid_query(const SemanticResult *s,const ASTNode *caller,const ASTNode *value) {
    const Type *t=TYPE_STRING;return semantic_callable_occurrence_query(s,caller,value,&t)==PGY_CALLABLE_RECEIPT_INVALID&&t==NULL;
}
static int run(const char *source,size_t main_index,size_t let_index,const char *expected,bool ordered) {
    int rc=1; Lexer *lex=lexer_create(source); Parser *parser=parser_create(lex);
    ASTNode *ast=parser_parse_program(parser); SemanticResult *sem=parser_has_error(parser)?NULL:semantic_analyze(ast);
    TypeRegistry *foreign=NULL; CHECK(sem&&sem->success&&semantic_callable_occurrence_snapshot_current(sem));
    ASTNode *caller=ast_program_statement(ast,main_index);
    ASTNode *let=ast_block_statement(ast_func_body(caller),let_index);ASTNode *value=ast_let_initializer(let);
    CHECK(value&&equal_query(sem,caller,value,expected));
    CallableRow *row=row_for(sem->callable_occurrences,value);CHECK(row&&row->admitted&&row->signature_count);
    ASTNode copied=*value;CHECK(invalid_query(sem,caller,&copied));
    CHECK(invalid_query(sem,ast_program_statement(ast,main_index==0?1:0),value));
    uint32_t saved_id=row->caller_id;row->caller_id=0;
    bool refused=invalid_query(sem,caller,value);row->caller_id=saved_id;CHECK(refused);
    /* Same live registry, another valid ordinal/code cannot authorize this occurrence. */
    PgyTypeIdentity original=row->type_identity, wrong=0;
    CHECK(type_registry_bind_identity(sem->owned_types,TYPE_STRING->identity,&wrong)&&wrong!=original);
    row->type_identity=wrong;row->signature[0].identity=wrong;
    refused=invalid_query(sem,caller,value);row->type_identity=original;row->signature[0].identity=original;CHECK(refused);
    /* A declared callable from the fixture, independently known to have an
     * alternate signature. Inspect the live registry rather than occurrence
     * rows (the local Int fixture intentionally has no other callable row).
     * This is a real registered nonbuiltin type, not a forged ordinal. */
    const char *alternate = strcmp(expected,"func(Int)->Int")==0
        ? "func()->func(Int)->Int" : "func(Int)->Int";
    PgyTypeIdentity other_ordinal=0;
    for(size_t i=0;i<sem->owned_types->count;i++) {
        const Type *different=sem->owned_types->types[i];
        PgyTypeIdentity id=0;
        if(!different || different==row->owner_type ||
            different->kind!=TYPE_KIND_FUNCTION ||
            !type_registry_bind_identity(sem->owned_types,different->identity,&id) ||
            (id & UINT32_C(0x80000000)) || id==original ||
            (uint32_t)(id>>32)!=(uint32_t)(original>>32)) continue;
        char *shape=semantic_callable_receipt_type_name(different);
        bool known=shape && strcmp(shape,alternate)==0;
        free(shape);
        if(known && type_registry_resolve_identity(sem->owned_types,id)==different) {
            other_ordinal=id;break;
        }
    }
    CHECK(other_ordinal!=0 && type_registry_resolve_identity(sem->owned_types,other_ordinal));
    row->type_identity=other_ordinal;row->signature[0].identity=other_ordinal;
    refused=invalid_query(sem,caller,value);row->type_identity=original;row->signature[0].identity=original;CHECK(refused);
    /* A foreign live generation and an old-generation token must fail, even for a builtin. */
    TypeRegistry *registry=sem->owned_types;foreign=type_registry_begin();CHECK(foreign);
    CHECK(type_registry_bind_identity(foreign,TYPE_STRING->identity,&wrong));
    type_registry_end(foreign);
    sem->owned_types=foreign;refused=invalid_query(sem,caller,value);sem->owned_types=registry;CHECK(refused);
    row->type_identity=wrong;row->signature[0].identity=wrong;
    refused=invalid_query(sem,caller,value);row->type_identity=original;row->signature[0].identity=original;CHECK(refused);
    type_registry_destroy(foreign);foreign=NULL;
    row->type_identity=wrong;row->signature[0].identity=wrong;
    refused=invalid_query(sem,caller,value);row->type_identity=original;row->signature[0].identity=original;CHECK(refused);
    if(value->type==AST_CALL){
        ASTNode *target=ast_call_callee(value);uint32_t binding=ast_identifier_binding_syntax_id(target);
        ast_identifier_set_binding_syntax_id(target,binding==1?2:1);
        refused=invalid_query(sem,caller,value);ast_identifier_set_binding_syntax_id(target,binding);CHECK(refused);
        uint32_t decl=ast_call_semantic_callee_decl_id(value);
        CHECK(ast_call_set_semantic_callee_decl_id(value,decl==1?2:1));
        refused=invalid_query(sem,caller,value);CHECK(ast_call_set_semantic_callee_decl_id(value,decl));CHECK(refused);
    } else {
        uint32_t binding=ast_identifier_binding_syntax_id(value);ast_identifier_set_binding_syntax_id(value,binding==1?2:1);
        refused=invalid_query(sem,caller,value);ast_identifier_set_binding_syntax_id(value,binding);CHECK(refused);
    }
    if(ordered){
        const Type *type=NULL;CHECK(semantic_callable_occurrence_query(sem,caller,value,&type)==PGY_CALLABLE_RECEIPT_CURRENT);
        CHECK(type&&type->kind==TYPE_KIND_FUNCTION&&type->data.function.param_count==2);
        Type **params=type->data.function.param_types;Type *a=params[0],*b=params[1];CHECK(a!=b);
        params[0]=b;params[1]=a;refused=invalid_query(sem,caller,value);params[0]=a;params[1]=b;CHECK(refused);
    }
    CHECK(semantic_callable_occurrence_snapshot_current(sem)&&equal_query(sem,caller,value,expected));
    rc=0;
done:
    type_registry_destroy(foreign);semantic_result_destroy(sem);ast_destroy(ast);parser_destroy(parser);lexer_destroy(lex);return rc;
}
int main(void) {
    static const char local[]="func AddOne(x:Int)->Int{return x+1;}func Pick()->func(Int)->Int{return AddOne;}func Main()->Void{let Pick:func(Int)->Int=(x:Int)=>x*2;let n=Pick(4);Log(n);}";
    static const char bare[]="func AddOne(x:Int)->Int{return x+1;}func Pick()->func(Int)->Int{return AddOne;}func Main()->Void{let factory=Pick;let f=factory();Log(f(4));}";
    static const char forward[]="func AddOne(x:Int)->Int{return x+1;}func Main()->Void{let f=Pick();Log(f(4));}func Pick()->func(Int)->Int{return AddOne;}";
    static const char ordered[]="func Pair(a:Int,b:Long)->Int{return a;}func Main()->Void{let f=Pair;let g=Again;Log(1);}func Again(a:Int)->Int{return a;}";
    if(run(local,2,1,"Int",false)||run(bare,2,0,"func()->func(Int)->Int",false)||run(bare,2,1,"func(Int)->Int",false)||run(forward,1,0,"func(Int)->Int",false)||run(ordered,1,0,"func(Int,Long)->Int",true))return 1;
    puts("callable occurrence mutation checks passed");return 0;
}
