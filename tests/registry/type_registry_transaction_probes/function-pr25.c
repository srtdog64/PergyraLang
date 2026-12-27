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
    if(target>6) return 91;
    type_system_init();
    Type *items[2]={TYPE_INT,TYPE_LONG};
    TypeRegistry *reg=type_registry_begin();
    if(!reg) return 92;
    armed=true;
    Type *t=type_create_function(items,2,TYPE_BOOL);
    armed=false;
    if(target) {
        if(t || injected!=1 || step!=target) return 93;
        fprintf(stderr,"FAULT_REACHED step=%u\n",step);
    } else if(!t || injected || step!=6 || t->kind!=TYPE_KIND_FUNCTION || strcmp(t->name,"(Int, Long) -> Bool") || t->data.function.param_count!=2 || t->data.function.param_types==items || t->data.function.param_types[0]!=TYPE_INT || t->data.function.param_types[1]!=TYPE_LONG || t->data.function.return_type!=TYPE_BOOL || !t->data.function.param_modes || !t->data.function.param_escape_summary_masks) return 94;
    type_registry_end(reg);type_registry_destroy(reg);type_system_cleanup();
    printf("PASS target=%u step=%u\n",target,step);
    return 0;
}
