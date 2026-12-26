#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <assert.h>
#include "type_system.c" /* isolated test of saturation, not production TU */
static bool force_reuse, reuse_live;
static Type reuse_storage;
void *__real_calloc(size_t,size_t);
void __real_free(void*);
void *__wrap_calloc(size_t n,size_t k) {
    if(force_reuse && n==1 && k==sizeof(Type)){
        if(reuse_live)return NULL;
        reuse_live=true;memset(&reuse_storage,0,sizeof(reuse_storage));return &reuse_storage;
    }
    return __real_calloc(n,k);
}
void __wrap_free(void *p) {
    if(p==&reuse_storage){assert(reuse_live);reuse_live=false;return;}
    __real_free(p);
}
#define CHECK(cond) do{if(!(cond)){fprintf(stderr,"FAIL line %d: %s\n",__LINE__,#cond);return 1;}}while(0)
int main(void){
    type_system_init();
    CHECK(TYPE_INT && TYPE_LONG && TYPE_UNKNOWN && TYPE_INT->identity && TYPE_LONG->identity);
    CHECK(TYPE_UNKNOWN->identity==0 && TYPE_INT->identity!=TYPE_LONG->identity);
    Type *loose=type_create_primitive("Loose",4,true);
    CHECK(loose && loose->identity==0);
    TypeRegistry *a=type_registry_begin();CHECK(a);
    PgyTypeIdentity builtin=0, long_id=0, absent=123;
    CHECK(type_registry_bind_identity(a,TYPE_INT->identity,&builtin));
    CHECK(type_registry_bind_identity(a,TYPE_LONG->identity,&long_id));
    CHECK(type_registry_resolve_identity(a,builtin)==TYPE_INT);
    CHECK(type_registry_resolve_identity(a,long_id)==TYPE_LONG && builtin!=long_id);
    CHECK(!type_registry_bind_identity(a,loose->identity,&absent) && absent==0);
    CHECK(!type_registry_bind_identity(a,TYPE_UNKNOWN->identity,&absent));
    CHECK(!type_registry_resolve_identity(a,TYPE_INT->identity)); /* unbound */
    Type *n1=type_create_nominal("Same",TYPE_KIND_CLASS,TYPE_NOMINAL_CLASS);
    Type *n2=type_create_nominal("Same",TYPE_KIND_CLASS,TYPE_NOMINAL_CLASS);
    CHECK(n1 && n2 && n1->identity!=n2->identity && strcmp(n1->name,n2->name)==0);
    PgyTypeIdentity n1id=0,n2id=0;
    CHECK(type_registry_bind_identity(a,n1->identity,&n1id) && type_registry_bind_identity(a,n2->identity,&n2id));
    CHECK(type_registry_resolve_identity(a,n1id)==n1 && type_registry_resolve_identity(a,n2id)==n2);
    CHECK(!type_registry_resolve_identity(a,(n1id & UINT64_C(0xffffffff00000000)) | UINT32_C(0x7fffffff)));
    CHECK(!type_registry_resolve_identity(a,(n1id & UINT64_C(0xffffffff00000000)) | UINT32_C(0x80000000)));
    Type *params1[2]={TYPE_INT,n1};Type *params2[2]={n1,TYPE_INT};
    Type *fn1=type_create_function(params1,2,TYPE_LONG);
    Type *fn2=type_create_function(params2,2,TYPE_LONG);
    CHECK(fn1 && fn2 && fn1->identity!=fn2->identity);
    PgyTypeIdentity f1=0,f2=0;
    CHECK(type_registry_bind_identity(a,fn1->identity,&f1) && type_registry_bind_identity(a,fn2->identity,&f2));
    const Type *r1=type_registry_resolve_identity(a,f1),*r2=type_registry_resolve_identity(a,f2);
    CHECK(r1 && r2 && r1->data.function.param_count==2 && r2->data.function.param_count==2);
    CHECK(r1->data.function.param_types[0]==TYPE_INT && r1->data.function.param_types[1]==n1);
    CHECK(r2->data.function.param_types[0]==n1 && r2->data.function.param_types[1]==TYPE_INT);
    PgyTypeIdentity ordered1[2]={0},ordered2[2]={0};
    for(size_t i=0;i<2;i++){
        CHECK(type_registry_bind_identity(a,r1->data.function.param_types[i]->identity,&ordered1[i]));
        CHECK(type_registry_bind_identity(a,r2->data.function.param_types[i]->identity,&ordered2[i]));
    }
    CHECK(ordered1[0]==builtin && ordered1[1]==n1id && ordered2[0]==n1id && ordered2[1]==builtin);
    type_registry_end(a);
    TypeRegistry *b=type_registry_begin();CHECK(b && a!=b);
    Type *foreign=type_create_nominal("Same",TYPE_KIND_CLASS,TYPE_NOMINAL_CLASS);
    PgyTypeIdentity fid=0,builtin_b=0;
    CHECK(foreign && type_registry_bind_identity(b,foreign->identity,&fid));
    CHECK(fid!=n1id && !type_registry_resolve_identity(a,fid) && !type_registry_resolve_identity(b,n1id));
    CHECK(!type_registry_bind_identity(b,n1id,&absent) && absent==0);
    CHECK(!type_registry_bind_identity(b,builtin,&absent) && absent==0);
    CHECK(type_registry_bind_identity(b,TYPE_INT->identity,&builtin_b) && builtin_b!=builtin);
    CHECK(!type_registry_resolve_identity(b,builtin) && type_registry_resolve_identity(a,builtin)==TYPE_INT);
    CHECK(type_registry_resolve_identity(a,f1)==fn1);
    type_registry_end(b);type_registry_destroy(b);type_registry_destroy(a);
    free(loose->name);free(loose);
    /* Force allocator address reuse without reading a dead pointer:
     * both registered Type allocations occupy the same static address. */
    force_reuse=true;TypeRegistry *first=type_registry_begin();CHECK(first);
    Type *old=type_create_nominal("Reuse",TYPE_KIND_CLASS,TYPE_NOMINAL_CLASS);
    PgyTypeIdentity oldid=0,newid=0;CHECK(old==&reuse_storage && type_registry_bind_identity(first,old->identity,&oldid));
    type_registry_end(first);type_registry_destroy(first);CHECK(!reuse_live);
    TypeRegistry *second=type_registry_begin();CHECK(second);
    Type *fresh=type_create_nominal("Reuse",TYPE_KIND_CLASS,TYPE_NOMINAL_CLASS);
    CHECK(fresh==&reuse_storage && type_registry_bind_identity(second,fresh->identity,&newid));
    CHECK(oldid!=newid && !type_registry_resolve_identity(second,oldid) && type_registry_resolve_identity(second,newid)==fresh);
    type_registry_end(second);type_registry_destroy(second);CHECK(!reuse_live);force_reuse=false;
    /* Ordinal saturation is checked before reading vector capacity/entries. */
    TypeRegistry fake={.count=TYPE_ID_ORDINAL_MAX,.generation=1};
    *type_registry_active_slot()=&fake;
    CHECK(type_alloc()==NULL);
    *type_registry_active_slot()=NULL;
    atomic_store_explicit(&type_registry_generation_clock,UINT32_MAX-1,memory_order_relaxed);
    TypeRegistry *last=type_registry_begin();CHECK(last && last->generation==UINT32_MAX);
    type_registry_end(last);type_registry_destroy(last);
    CHECK(type_registry_begin()==NULL && atomic_load_explicit(&type_registry_generation_clock,memory_order_relaxed)==UINT32_MAX);
    type_system_cleanup();
    printf("TYPE_IDENTITY PASS sizeof(Type)=%zu sizeof(identity)=%zu\n",sizeof(Type),sizeof(PgyTypeIdentity));
    return 0;
}
