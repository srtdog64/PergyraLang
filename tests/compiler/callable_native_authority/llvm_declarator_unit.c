#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "codegen/llvm/llvm_internal.h"
#include "codegen/llvm/llvm_backend_type_map_internal.h"
#include "codegen/llvm/llvm_expr_scalar_core.h"
#define CHECK(c) do { if (!(c)) { fprintf(stderr,"FAIL:%d:%s\n",__LINE__,#c); return 1; } } while(0)
int main(void) {
    LLVMGenCtx *ctx=llvm_ctx_create("nested-callable-type-test");CHECK(ctx);
    char *params[]={"Long","func(Int)->Int"};
    MIRCallableSig sig={.is_callable=true,.return_type_name="func(Int,Long)->Int",
        .param_type_names=params,.param_count=2};
    LLVMTypeRef fn=llvm_mir_callable_function_type(ctx,&sig);
    CHECK(fn && !ctx->has_error && LLVMGetTypeKind(fn)==LLVMFunctionTypeKind);
    CHECK(LLVMCountParamTypes(fn)==2);
    LLVMTypeRef types[2];LLVMGetParamTypes(fn,types);
    CHECK(types[0]==ctx->type_i64 && LLVMGetTypeKind(types[1])==LLVMPointerTypeKind);
    CHECK(LLVMGetTypeKind(LLVMGetReturnType(fn))==LLVMPointerTypeKind);
    LLVMTypeRef ptr=llvm_mir_callable_sig_to_llvm(ctx,&sig);
    CHECK(ptr && LLVMGetTypeKind(ptr)==LLVMPointerTypeKind);
    LLVMCallableVarEntry entry={.value_callable_sig=&sig};
    CHECK(llvm_function_signature_from_callable_entry(ctx,&entry)==fn);
    CHECK(LLVMGetTypeKind(llvm_mir_callable_component_type(ctx,"func(Int)->Int"))==LLVMPointerTypeKind);
    llvm_ctx_destroy(ctx);
    const char *bad[]={"func(Int)->","func(Int,)->Int","func(Unknown)->Int",
        "func(Void)->Int","func(Int)->Int)","func(Int)Int","func(own Int)->Int"};
    for(size_t i=0;i<sizeof(bad)/sizeof(bad[0]);i++) {
        ctx=llvm_ctx_create("invalid-nested-callable");CHECK(ctx);
        CHECK(llvm_mir_callable_component_type(ctx,bad[i])==NULL && ctx->has_error);
        llvm_ctx_destroy(ctx);
    }
    char deep[512]="";for(int i=0;i<34;i++)strcat(deep,"func()->");strcat(deep,"Int");
    ctx=llvm_ctx_create("deep-nested-callable");CHECK(ctx);
    CHECK(llvm_mir_callable_component_type(ctx,deep)==NULL && ctx->has_error);
    llvm_ctx_destroy(ctx);
    ctx=llvm_ctx_create("general-type-map-no-callable-fallback");CHECK(ctx);
    CHECK(pergyra_type_to_llvm(ctx,"func(Int)->Int")==NULL && ctx->has_error);
    llvm_ctx_destroy(ctx);
    puts("LLVM nested callable ABI shape checks passed");return 0;
}
