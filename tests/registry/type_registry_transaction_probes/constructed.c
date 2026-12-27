#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "semantic/type_system.h"
static unsigned step, target, injected;
static bool armed;
void *__real_malloc(size_t);
void *__real_calloc(size_t,size_t);
void *__real_realloc(void*,size_t);
static bool should_fail(void) {
    if (!armed) return false;
    step++;
    if (step==target) { injected++; return true; }
    return false;
}
void *__wrap_malloc(size_t n) { return should_fail()?NULL:__real_malloc(n); }
void *__wrap_calloc(size_t n,size_t k) { return should_fail()?NULL:__real_calloc(n,k); }
void *__wrap_realloc(void *p,size_t n) { return should_fail()?NULL:__real_realloc(p,n); }
int main(int argc,char **argv) {
    if(argc!=2) return 90;
    target=(unsigned)strtoul(argv[1],NULL,10);
    if(target>8) return 91;
    type_system_init();
    Type *items[2]={TYPE_INT,TYPE_LONG}; Type *bad[1]={NULL};
    TypeRegistry *reg=type_registry_begin();
    if(!reg) return 92;
    armed=true;
    Type *t=target==5?type_create_constructed(NULL,items,2):target==6?type_create_constructed(TYPE_ARRAY,NULL,1):target==7?type_create_constructed(TYPE_ARRAY,bad,1):target==8?type_create_constructed(TYPE_ARRAY,NULL,0):type_create_constructed(TYPE_ARRAY,items,2);
    armed=false;
    if(target>=5 && target<=7) {
        if(t || injected) return 95;
    } else if(target==8) {
        if(!t || injected || step!=3 || t->kind!=TYPE_KIND_CONSTRUCTED || strcmp(t->name,"Array<>") || t->data.constructed.arg_count!=0 || t->data.constructed.args!=NULL) return 96;
    } else if(target) {
        if(t || injected!=1 || step!=target) return 93;
        fprintf(stderr,"FAULT_REACHED step=%u\n",step);
    } else if(!t || injected || step!=4 || t->kind!=TYPE_KIND_CONSTRUCTED || strcmp(t->name,"Array<Int, Long>") || t->data.constructed.constructor!=TYPE_ARRAY || t->data.constructed.arg_count!=2 || t->data.constructed.args==items || t->data.constructed.args[0]!=TYPE_INT || t->data.constructed.args[1]!=TYPE_LONG) return 94;
    type_registry_end(reg);type_registry_destroy(reg);type_system_cleanup();
    printf("PASS target=%u step=%u\n",target,step);
    return 0;
}
