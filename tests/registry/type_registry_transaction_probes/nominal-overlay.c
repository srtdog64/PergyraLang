#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "semantic/type_system.h"
#include "semantic/type_checker/type_checker_internal.h"
static bool armed;
static unsigned step,target,injected;
void *__real_malloc(size_t); void *__real_calloc(size_t,size_t); void *__real_realloc(void*,size_t);
static bool fail(void){if(!armed)return false; step++; if(step==target){injected++;return true;}return false;}
void *__wrap_malloc(size_t n){return fail()?NULL:__real_malloc(n);}
void *__wrap_calloc(size_t n,size_t k){return fail()?NULL:__real_calloc(n,k);}
void *__wrap_realloc(void *p,size_t n){return fail()?NULL:__real_realloc(p,n);}
int main(int argc,char **argv) {
    if(argc!=2)return 90; target=(unsigned)strtoul(argv[1],NULL,10); if(target>3)return 91;
    type_system_init();
    TypeRegistry *reg=type_registry_begin(); if(!reg)return 92;
    armed=true; Type *t=create_overlay_nominal_type("ProbeNominal"); armed=false;
    int rc=0;
    if(target){
        if(injected!=1 || step!=target) rc=93;
        else if(t!=TYPE_UNKNOWN){
            if(t && t->kind==TYPE_KIND_CLASS && t->name==NULL) fprintf(stderr,"INCOMPLETE_NOMINAL_ENROLLED after exact allocation fault\n");
            rc=94;
        }
    } else if(!t || t==TYPE_UNKNOWN || t->kind!=TYPE_KIND_CLASS || t->nominal_flavor!=TYPE_NOMINAL_CLASS || !t->name || strcmp(t->name,"ProbeNominal") || step!=3)rc=95;
    type_registry_end(reg);type_registry_destroy(reg);type_system_cleanup();
    fprintf(stdout,"target=%u step=%u result=%d\n",target,step,rc);
    return rc;
}
