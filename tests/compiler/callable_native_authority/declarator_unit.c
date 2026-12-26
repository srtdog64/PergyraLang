#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include "codegen/c/transpiler_type_declarator.h"
#define CHECK(c) do { if (!(c)) { fprintf(stderr,"FAIL:%d:%s\n",__LINE__,#c); return 1; } } while(0)
static int same(char *a,const char *want) {
    int ok=a&&strcmp(a,want)==0;
    if(!ok)fprintf(stderr,"got [%s], expected [%s]\n",a?a:"NULL",want);
    free(a);return ok;
}
int main(void) {
    char *outer[]={"Long","func(Int)->Int"};
    CHECK(same(pergyra_func_pointer_declarator_from_type_names_in_ctx(NULL,
        "func(Int,Long)->Int",2,outer,"factory"),
        "int32_t (*(*factory)(int64_t, int32_t (*)(int32_t)))(int32_t, int64_t)"));
    char *nested_params[]={"func(Int)->Int","Int"};
    CHECK(same(pergyra_func_pointer_declarator_from_type_names_in_ctx(NULL,
        "Int",2,nested_params,"apply"),
        "int32_t (*apply)(int32_t (*)(int32_t), int32_t)"));
    MIRCallableSig sig={.is_callable=true,.return_type_name="func(Int)->Int",
        .param_type_names=outer,.param_count=2};
    CHECK(same(pergyra_func_signature_declarator_from_callable_sig_in_ctx(NULL,
        &sig,"Make","void"),
        "int32_t (*(*Make(void))(int64_t, int32_t (*)(int32_t)))(int32_t)"));
    const char *bad[]={"func(Int)->","func(Int,)->Int","func(Unknown)->Int",
        "func(Void)->Int","func(Int)->Int)","func(Int)Int","func(own Int)->Int"};
    for(size_t i=0;i<sizeof(bad)/sizeof(bad[0]);i++)
        CHECK(pergyra_func_pointer_declarator_from_type_names_in_ctx(NULL,bad[i],0,NULL,"x")==NULL);
    char deep[512]="";for(int i=0;i<34;i++)strcat(deep,"func()->");strcat(deep,"Int");
    CHECK(pergyra_func_pointer_declarator_from_type_names_in_ctx(NULL,deep,0,NULL,"x")==NULL);
    puts("nested callable declarator shape checks passed");
    return 0;
}
