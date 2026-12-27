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
    if(argc!=3)return 90;
    int mode=atoi(argv[1]); target=(unsigned)strtoul(argv[2],NULL,10);
    if(mode<0||mode>11||target>3)return 91;
    type_system_init();
    TypeRegistry *reg=type_registry_begin(); if(!reg)return 92;
    TypeKind kind=mode==0?TYPE_KIND_ENUM:TYPE_KIND_CLASS;
    TypeNominalFlavor flavor=mode==0?TYPE_NOMINAL_NONE:(TypeNominalFlavor)mode;
    const char *name="ProbeNominal";
    if(mode==7) flavor=TYPE_NOMINAL_NONE;
    if(mode==8) {kind=TYPE_KIND_ENUM;flavor=TYPE_NOMINAL_CLASS;}
    if(mode==9) {kind=TYPE_KIND_PRIMITIVE;flavor=TYPE_NOMINAL_NONE;}
    if(mode==10) {flavor=TYPE_NOMINAL_CLASS;name=NULL;}
    if(mode==11) {flavor=TYPE_NOMINAL_CLASS;name="";}
    armed=true;Type *t=type_create_nominal(name,kind,flavor);armed=false;
    int rc=0;
    if(mode>=7) {
        if(t || injected || step)rc=96;
    } else if(target) {
        if(t || injected!=1 || step!=target)rc=93;
    } else if(!t || t->kind!=kind || t->nominal_flavor!=flavor || !t->name || strcmp(t->name,name) || step!=3)rc=95;
    type_registry_end(reg);type_registry_destroy(reg);type_system_cleanup();
    fprintf(stdout,"mode=%d target=%u step=%u result=%d\n",mode,target,step,rc);
    return rc;
}
