/*
 * Copyright (c) 2025 Pergyra Language Project
 * All rights reserved.
 *
 * LLVM backend nominal/extern registration helpers split from llvm_pipeline.c.
 */

#ifdef PGY_LLVM_ENABLED

#include "llvm_internal.h"
#include "llvm_registration_names.h"
#include "llvm_inventory_decl_lookup.h"
#include "../../compiler/mir/mir_decl_headers.h"
#include "llvm_inventory_host_methods.h"
#include "llvm_backend_type_map_internal.h"
#include "llvm_generic_method_specialization.h"
#include "../codegen_type_decl_dependency.h"

static LLVMTypeRef
llvm_register_required_ast_type(LLVMGenCtx *ctx,
                                ASTNode *owner,
                                ASTNode *type_node,
                                const char *surface)
{
    if (ctx == NULL)
        return NULL;
    if (type_node != NULL)
        return ast_type_to_llvm(ctx, type_node);

    llvm_set_error_at_with_hints(ctx, owner,
        PGY_CODE_LLVM_TYPE_UNSUPPORTED,
        PGY_CAUSE_LLVM_TYPE_UNSUPPORTED,
        PGY_FIX_ANNOTATE_CONCRETE_TYPE,
        "LLVM registration for %s requires explicit type metadata; silent i32 fallback is not allowed",
        surface != NULL ? surface : "declaration");
    return NULL;
}

void
llvm_register_enum_decl(LLVMGenCtx *ctx, ASTNode *stmt)
{
    if (ctx == NULL || stmt == NULL || stmt->type != AST_ENUM_DECL)
        return;

    const char *enum_name = llvm_decl_node_name(stmt);
    size_t variant_count = 0;
    const MIRDeclHeader *enum_header = NULL;
    if (enum_name == NULL)
        return;
    enum_header = llvm_find_decl_header_in_context_of_type(
        ctx, AST_ENUM_DECL, enum_name);
    if (enum_header == NULL) {
        llvm_set_mir_inventory_missing(ctx,
            "MIR-only LLVM path missing enum variant metadata for '%s'",
            enum_name);
        return;
    }
    variant_count = mir_decl_header_enum_variant_count(enum_header);

    bool has_data = false;
    for (size_t j = 0; j < variant_count; j++) {
        const MIRDeclEnumVariant *variant_meta =
            mir_decl_header_enum_variant(enum_header, j);
        const char *variant_name = mir_decl_enum_variant_name(variant_meta);
        size_t param_count = mir_decl_enum_variant_param_count(variant_meta);
        if (param_count > 0) {
            has_data = true;
        }
        if (variant_name == NULL) {
            llvm_set_mir_inventory_missing(ctx,
                "MIR-only LLVM path has invalid enum variant metadata row for '%s'",
                enum_name);
            return;
        }
        if (llvm_lookup_enum_variant_qualified(ctx, enum_name,
                variant_name) == NULL) {
            llvm_register_enum_variant(ctx, enum_name,
                variant_name, (int)j);
        }
    }

    if (has_data && llvm_lookup_class(ctx, enum_name) == NULL) {
        /* Type-array buffers used to feed LLVMStructSetBody and
         * llvm_class_add_field.  LLVM copies the array contents into its
         * own type definitions, so the buffers never need to outlive this
         * function.  Allocated from the ctx-scope scratch arena, which
         * shares block reuse with other LLVM-lowering scratch sites. */
        LLVMTypeRef *enum_fields = pgy_arena_calloc(&ctx->scratch,
            (variant_count + 1) * sizeof(LLVMTypeRef));
        if (enum_fields == NULL) {
            llvm_set_error(ctx,
                "LLVM enum field allocation failed for '%s'",
                enum_name);
            return;
        }
        LLVMTypeRef enum_ty = LLVMStructCreateNamed(ctx->context, enum_name);
        LLVMClassTypeEntry *enum_entry =
            llvm_register_class(ctx, enum_name, enum_ty, false, false);

        enum_fields[0] = ctx->type_i32;
        if (enum_entry != NULL)
            llvm_class_add_field(enum_entry, "tag", ctx->type_i32, 0);

        for (size_t j = 0; j < variant_count; j++) {
            const MIRDeclEnumVariant *variant_meta =
                mir_decl_header_enum_variant(enum_header, j);
            const char *variant_name = mir_decl_enum_variant_name(variant_meta);
            size_t param_count = mir_decl_enum_variant_param_count(variant_meta);

            if (param_count == 0) {
                enum_fields[j + 1] = LLVMStructTypeInContext(ctx->context, NULL, 0, 0);
                continue;
            }

            char payload_name[256];
            if (!llvm_register_join_name(ctx, payload_name,
                    sizeof(payload_name), enum_name, "$", variant_name,
                    "enum variant payload")) {
                return;
            }

            LLVMTypeRef *payload_fields = pgy_arena_calloc(&ctx->scratch,
                param_count * sizeof(LLVMTypeRef));
            if (payload_fields == NULL) {
                llvm_set_error(ctx,
                    "LLVM enum payload field allocation failed for '%s.%s'",
                    enum_name,
                    variant_name != NULL ? variant_name : "<anonymous>");
                return;
            }
            for (size_t p = 0; p < param_count; p++) {
                const char *ptn =
                    mir_decl_enum_variant_param_type_name(variant_meta, p);
                payload_fields[p] = ptn != NULL
                    ? pergyra_type_to_llvm(ctx, ptn)
                    : NULL;
                if (payload_fields[p] == NULL && !ctx->has_error) {
                    llvm_set_mir_inventory_missing(ctx,
                        "MIR-only LLVM path missing enum variant payload type-name metadata for '%s.%s'",
                        enum_name,
                        variant_name != NULL ? variant_name : "<anonymous>");
                }
                if (ctx->has_error || payload_fields[p] == NULL)
                    return;
            }

            LLVMTypeRef payload_ty = LLVMStructCreateNamed(ctx->context, payload_name);
            LLVMStructSetBody(payload_ty, payload_fields, (unsigned)param_count, 0);

            LLVMClassTypeEntry *payload_entry =
                llvm_register_class(ctx, pergyra_strdup(payload_name), payload_ty, false, false);
            if (payload_entry != NULL) {
                for (size_t p = 0; p < param_count; p++) {
                    char field_name[32];
                    if (!llvm_register_payload_field_name(ctx, field_name,
                            sizeof(field_name), p)) {
                        return;
                    }
                    llvm_class_add_field(payload_entry,
                        pergyra_strdup(field_name),
                        payload_fields[p], (int)p);
                }
            }

            enum_fields[j + 1] = payload_ty;
            if (enum_entry != NULL)
                llvm_class_add_field(enum_entry, variant_name, payload_ty, (int)(j + 1));
            /* payload_fields is arena-owned. */
        }

        LLVMStructSetBody(enum_ty, enum_fields, (unsigned)(variant_count + 1), 0);
        /* enum_fields / payload_fields are ctx->scratch-owned;
         * destroyed in llvm_ctx_destroy(). */
    }

    LLVMHostedMethodView enum_method_view =
        llvm_hosted_method_view_from_decl(ctx, enum_name, stmt);
    if (llvm_hosted_method_view_missing_mir_metadata(&enum_method_view)) {
        llvm_set_mir_inventory_missing(ctx,
            "MIR-only LLVM path missing enum method declaration metadata");
        return;
    }
    if (!llvm_require_hosted_method_view_rows(
            ctx,
            &enum_method_view,
            "MIR-only LLVM path has invalid method declaration metadata row for enum '%s'",
            enum_name != NULL ? enum_name : "(anonymous-enum)")) {
        return;
    }

    if (!enum_method_view.uses_mir_metadata)
        return;
    for (size_t j = 0; j < enum_method_view.count; j++) {
        const MIRDeclMethod *method_meta =
            llvm_hosted_method_view_metadata(&enum_method_view, j);
        const char *method_name = NULL;
        size_t pc = 0;
        const char *return_type_name = NULL;
        const MIRRoutine *method_routine = NULL;
        const MIRCallableSig *return_callable_sig = NULL;

        method_name = llvm_mir_decl_method_name(method_meta);
        pc = llvm_mir_decl_method_param_count(method_meta);
        return_type_name = llvm_mir_decl_method_return_type_name(method_meta);
        method_routine = llvm_mir_decl_method_routine(ctx, method_meta);
        return_callable_sig = method_routine != NULL
            ? llvm_mir_routine_return_callable_sig(method_routine)
            : NULL;
        if (method_name == NULL)
            continue;
        if (!llvm_mir_decl_method_metadata_complete_for(ctx,
                method_meta,
                enum_name,
                method_name,
                LLVM_MIR_DECL_METHOD_REQUIRE_ALL_TYPE_NAMES,
                "MIR-only LLVM path missing enum method registry return type-name metadata for '%s.%s'",
                "MIR-only LLVM path missing enum method registry parameter type-name metadata for '%s.%s'")) {
            return;
        }

        LLVMTypeRef ret_type = NULL;
        if (return_callable_sig != NULL)
            ret_type = llvm_mir_callable_sig_to_llvm(ctx, return_callable_sig);
        else if (return_type_name != NULL)
            ret_type = pergyra_type_to_llvm(ctx, return_type_name);
        else
            llvm_set_mir_inventory_missing(ctx,
                "MIR-only LLVM path missing enum method return ABI fact for '%s.%s'",
                enum_name, method_name);
        if (ctx->has_error || ret_type == NULL)
            return;

        size_t user_pc = 0;
        for (size_t k = 0; k < pc; k++) {
            FuncParam *p = llvm_mir_decl_method_param(method_meta, k);
            if (llvm_param_is_implicit_self(p))
                continue;
            user_pc++;
        }

        LLVMTypeRef self_type = NULL;
        LLVMClassTypeEntry *enum_entry = llvm_lookup_class(ctx, enum_name);
        if (has_data) {
            if (enum_entry == NULL || enum_entry->struct_type == NULL) {
                llvm_set_error(ctx,
                    "LLVM payload enum method self type requires registered enum metadata for '%s.%s'",
                    enum_name,
                    method_name != NULL ? method_name : "<anonymous>");
                return;
            }
            self_type = enum_entry->struct_type;
        } else if (llvm_enum_type_exists(ctx, enum_name)) {
            self_type = ctx->type_i32;
        } else {
            llvm_set_error(ctx,
                "LLVM enum method self type requires enum metadata for '%s.%s'",
                enum_name,
                method_name != NULL ? method_name : "<anonymous>");
            return;
        }
        /* Param-type buffer is consumed by LLVMFunctionType (copies). */
        LLVMTypeRef *param_types = pgy_arena_calloc(&ctx->scratch,
            (user_pc + 1) * sizeof(LLVMTypeRef));
        if (param_types == NULL) {
            llvm_set_error(ctx,
                "LLVM enum method parameter allocation failed for '%s.%s'",
                enum_name,
                method_name != NULL ? method_name : "<anonymous>");
            return;
        }
        param_types[0] = self_type;
        size_t pidx = 1;
        for (size_t k = 0; k < pc; k++) {
            FuncParam *p = llvm_mir_decl_method_param(method_meta, k);
            const char *param_type_name =
                llvm_mir_decl_method_param_type_name(method_meta, k);
            const MIRCallableSig *param_callable_sig = method_routine != NULL
                ? llvm_mir_routine_param_callable_sig(method_routine, k)
                : NULL;
            if (llvm_param_is_implicit_self(p))
                continue;
            if (param_callable_sig != NULL) {
                param_types[pidx++] = llvm_mir_callable_sig_to_llvm(
                    ctx, param_callable_sig);
            } else if (param_type_name != NULL) {
                param_types[pidx++] =
                    pergyra_type_to_llvm(ctx, param_type_name);
            } else {
                llvm_set_mir_inventory_missing(ctx,
                    "MIR-only LLVM path missing enum method parameter ABI fact for '%s.%s'",
                    enum_name, method_name);
                return;
            }
            if (ctx->has_error || param_types[pidx - 1] == NULL)
                return;
        }

        LLVMTypeRef ft = LLVMFunctionType(ret_type, param_types, (unsigned)(user_pc + 1), 0);
        char full_name[256];
        if (!llvm_register_join_name(ctx, full_name, sizeof(full_name),
                enum_name, "_", method_name, "enum method")) {
            return;
        }
        LLVMValueRef fn = LLVMAddFunction(ctx->module, full_name, ft);
        llvm_register_function(ctx, LLVMGetValueName(fn), fn, ft, ret_type);
        /* param_types is ctx->scratch-owned. */
    }
}

void
llvm_register_nominal_decl(LLVMGenCtx *ctx, ASTNode *stmt)
{
    const MIRDeclHeader *class_header = NULL;

    if (ctx == NULL || stmt == NULL)
        return;
    if (stmt->type == AST_ENUM_DECL) {
        llvm_register_enum_decl(ctx, stmt);
        return;
    }
    if (stmt->type != AST_CLASS_DECL)
        return;

    const char *cls_name = llvm_decl_node_name(stmt);
    if (cls_name == NULL || llvm_lookup_class(ctx, cls_name) != NULL)
        return;
    class_header = llvm_find_decl_header_in_context_of_type(
        ctx, AST_CLASS_DECL, cls_name);
    if (llvm_active_has_mir(ctx) && class_header == NULL) {
        llvm_set_mir_inventory_missing(ctx,
            "MIR-only LLVM path missing class declaration header for '%s'",
            cls_name);
        return;
    }
    LLVMHostedFieldView field_view =
        llvm_hosted_class_field_view_from_decl(ctx, cls_name, stmt);
    if (llvm_hosted_field_view_missing_mir_metadata(&field_view)) {
        llvm_set_mir_inventory_missing(ctx,
            "MIR-only LLVM path missing class-field declaration metadata for '%s'",
            cls_name);
        return;
    }
    size_t fc = field_view.count;
    /* The named struct registers before its field types resolve, so a
     * field may hold it through a container (Array<Self>). A by-value self
     * reference never gets here: the registration order refuses it as a
     * cycle (llvm_register_active_nominal_types). */
    LLVMTypeRef struct_ty = LLVMStructCreateNamed(ctx->context, cls_name);
    NominalDeclKind nominal_kind = llvm_active_has_mir(ctx)
        ? mir_decl_header_nominal_kind_or(class_header, NOMINAL_DECL_CLASS)
        : ast_class_nominal_kind(stmt);
    bool is_subject = nominal_kind == NOMINAL_DECL_SUBJECT;
    bool is_pointer_self_host = llvm_active_has_mir(ctx)
        ? mir_decl_header_uses_pointer_self(class_header)
        : (is_subject || nominal_kind == NOMINAL_DECL_VESSEL);
    LLVMClassTypeEntry *entry = llvm_register_class(ctx, cls_name, struct_ty,
                                                    is_subject, is_pointer_self_host);
    /* Field-type buffer: consumed by LLVMStructSetBody (copies) and read
     * once for llvm_class_add_field below; never retained. */
    LLVMTypeRef *field_types = pgy_arena_calloc(&ctx->scratch,
        (fc > 0 ? fc : 1) * sizeof(LLVMTypeRef));
    if (field_types == NULL) {
        llvm_set_error(ctx,
            "LLVM class field allocation failed for '%s'",
            cls_name);
        return;
    }
    for (size_t j = 0; j < fc; j++) {
        const char *field_type_name =
            llvm_hosted_field_view_type_name(&field_view, j);
        if (llvm_active_has_mir(ctx)) {
            if (field_type_name == NULL || field_type_name[0] == '\0') {
                llvm_set_mir_inventory_missing(ctx,
                    "MIR-only LLVM path missing class field type-name metadata for '%s' index %zu",
                    cls_name, j);
                return;
            }
            field_types[j] = pergyra_type_to_llvm(ctx, field_type_name);
        } else {
            ASTNode *field_type = llvm_hosted_field_view_type(
                &field_view, j);
            field_types[j] = llvm_register_required_ast_type(
                ctx, stmt, field_type, "class field");
        }
        if (ctx->has_error || field_types[j] == NULL)
            return;
    }

    LLVMStructSetBody(struct_ty, field_types, (unsigned)fc, 0);

    bool is_immutable = llvm_nominal_uses_immutable_projection_storage(nominal_kind);
    bool is_boundary_transfer = llvm_nominal_is_boundary_transfer_contract(nominal_kind);
    if (entry != NULL) {
        entry->is_immutable = is_immutable;
        entry->is_boundary_transfer_contract = is_boundary_transfer;
        for (size_t j = 0; j < fc; j++) {
            const char *field_name =
                llvm_hosted_field_view_name(&field_view, j);
            if (field_name == NULL)
                continue;
            llvm_class_add_field(entry, field_name, field_types[j], (int)j);
        }
    }

    /* field_types is ctx->scratch-owned. */

}

static void
llvm_register_nominal_method_decls(LLVMGenCtx *ctx, ASTNode *stmt)
{
    const char *cls_name;
    LLVMClassTypeEntry *entry;
    LLVMTypeRef struct_ty;
    bool is_pointer_self_host;
    LLVMHostedMethodView class_method_view;

    if (ctx == NULL || stmt == NULL || stmt->type != AST_CLASS_DECL)
        return;
    cls_name = llvm_decl_node_name(stmt);
    entry = cls_name != NULL ? llvm_lookup_class(ctx, cls_name) : NULL;
    if (entry == NULL || entry->struct_type == NULL) {
        llvm_set_mir_inventory_missing(ctx,
            "MIR-only LLVM path class method schedule requires registered nominal type '%s'",
            cls_name != NULL ? cls_name : "(anonymous-class)");
        return;
    }
    struct_ty = entry->struct_type;
    is_pointer_self_host = entry->is_pointer_self_host;
    class_method_view = llvm_hosted_method_view_from_decl(
        ctx, cls_name, stmt);
    if (llvm_hosted_method_view_missing_mir_metadata(&class_method_view)) {
        llvm_set_mir_inventory_missing(ctx,
            "MIR-only LLVM path missing class method declaration metadata");
        return;
    }
    if (!llvm_require_hosted_method_view_rows(
            ctx,
            &class_method_view,
            "MIR-only LLVM path has invalid method declaration metadata row for class '%s'",
            cls_name != NULL ? cls_name : "(anonymous-class)")) {
        return;
    }

    if (!class_method_view.uses_mir_metadata)
        return;
    for (size_t j = 0; j < class_method_view.count; j++) {
        const MIRDeclMethod *method_meta =
            llvm_hosted_method_view_metadata(&class_method_view, j);
        const char *method_name = llvm_mir_decl_method_name(method_meta);
        size_t pc = llvm_mir_decl_method_param_count(method_meta);
        const char *return_type_name =
            llvm_mir_decl_method_return_type_name(method_meta);
        bool method_is_action =
            llvm_mir_decl_method_is_action_like(method_meta);
        const MIRRoutine *method_routine =
            llvm_mir_decl_method_routine(ctx, method_meta);
        const MIRCallableSig *return_callable_sig = method_routine != NULL
            ? llvm_mir_routine_return_callable_sig(method_routine)
            : NULL;
        LLVMTypeRef ret_type = NULL;
        size_t user_pc = 0;

        if (method_name == NULL)
            continue;
        if (!llvm_mir_decl_method_metadata_complete_for(ctx,
                method_meta,
                cls_name,
                method_name,
                LLVM_MIR_DECL_METHOD_REQUIRE_ALL_TYPE_NAMES,
                "MIR-only LLVM path missing class method registry return type-name metadata for '%s.%s'",
                "MIR-only LLVM path missing class method registry parameter type-name metadata for '%s.%s'")) {
            return;
        }
        if (method_routine != NULL
            && llvm_mir_routine_generic_param_count(method_routine) > 0) {
            if (!llvm_register_generic_method_specializations(ctx, cls_name,
                    struct_ty, is_pointer_self_host, method_meta,
                    method_routine)) {
                return;
            }
            continue;
        }

        if (return_callable_sig != NULL)
            ret_type = llvm_mir_callable_sig_to_llvm(ctx, return_callable_sig);
        else if (return_type_name != NULL)
            ret_type = pergyra_type_to_llvm(ctx, return_type_name);
        else
            llvm_set_mir_inventory_missing(ctx,
                "MIR-only LLVM path missing class method return ABI fact for '%s.%s'",
                cls_name, method_name);
        if (ctx->has_error || ret_type == NULL)
            return;

        for (size_t k = 0; k < pc; k++) {
            FuncParam *p = llvm_mir_decl_method_param(method_meta, k);
            if (!llvm_param_is_implicit_self(p))
                user_pc++;
        }

        /* The domain pass has registered every zone/world type before this
         * method-signature phase, so by-value parameters never rely on an
         * unregistered scalar fallback. */
        LLVMTypeRef *param_types = pgy_arena_calloc(&ctx->scratch,
            (user_pc + 1) * sizeof(LLVMTypeRef));
        if (param_types == NULL) {
            llvm_set_error(ctx,
                "LLVM class method parameter allocation failed for '%s.%s'",
                cls_name,
                method_name != NULL ? method_name : "<anonymous>");
            return;
        }
        param_types[0] = is_pointer_self_host
            ? LLVMPointerType(struct_ty, 0) : struct_ty;
        size_t pidx = 1;
        for (size_t k = 0; k < pc; k++) {
            FuncParam *p = llvm_mir_decl_method_param(method_meta, k);
            const char *param_type_name =
                llvm_mir_decl_method_param_type_name(method_meta, k);
            const MIRCallableSig *param_callable_sig = method_routine != NULL
                ? llvm_mir_routine_param_callable_sig(method_routine, k)
                : NULL;
            if (llvm_param_is_implicit_self(p))
                continue;
            if (param_callable_sig != NULL) {
                param_types[pidx] = llvm_mir_callable_sig_to_llvm(
                    ctx, param_callable_sig);
            } else if (param_type_name != NULL) {
                param_types[pidx] =
                    pergyra_type_to_llvm(ctx, param_type_name);
            } else {
                llvm_set_mir_inventory_missing(ctx,
                    "MIR-only LLVM path missing class method parameter ABI fact for '%s.%s'",
                    cls_name, method_name);
                return;
            }
            if (ctx->has_error || param_types[pidx] == NULL)
                return;
            if (param_callable_sig == NULL && param_type_name != NULL
                && llvm_type_name_uses_pointer_self(ctx, param_type_name)) {
                param_types[pidx] = LLVMPointerType(param_types[pidx], 0);
            }
            pidx++;
        }

        LLVMTypeRef ft = LLVMFunctionType(ret_type, param_types,
            (unsigned)(user_pc + 1), 0);
        char full_name[256];
        if (!llvm_register_join_name(ctx, full_name, sizeof(full_name),
                cls_name, "_", method_name, "class method")) {
            return;
        }
        LLVMValueRef fn = LLVMAddFunction(ctx->module, full_name, ft);
        llvm_register_function(ctx, LLVMGetValueName(fn), fn, ft, ret_type);
        llvm_set_function_flags(ctx, LLVMGetValueName(fn),
                                method_is_action,
                                method_is_action && user_pc == 0);
        /* param_types is ctx->scratch-owned. */
    }
}

/* Nominal registration order.
 *
 * LLVM sets a struct body from its field types, so a nominal's by-value
 * layout dependencies (codegen_type_decl_dependency.h) register before it.
 * An enum registers its method signatures with itself, so its signature
 * dependencies register first too; class methods register in a later pass.
 * Nominals that depend on no later declaration keep the active inventory
 * order. A layout dependency that is still registering is a by-value cycle
 * and is refused, as the C type declaration schedule refuses it. */
typedef enum {
    LLVM_NOMINAL_ORDER_PENDING = 0,
    LLVM_NOMINAL_ORDER_REGISTERING,
    LLVM_NOMINAL_ORDER_DONE
} LLVMNominalOrderState;

typedef struct {
    LLVMGenCtx *ctx;
    const CodegenTypeDeclIndex *index;
    LLVMNominalOrderState *state;   /* by declaration header index */
    ASTNode **node;                 /* by declaration header index */
} LLVMNominalOrder;

static void
llvm_register_nominal_in_order(LLVMNominalOrder *order, size_t header_index);

static bool
llvm_register_nominal_dependency(void *state, size_t dependency_index,
                                 CodegenTypeDeclDepKind kind)
{
    LLVMNominalOrder *order = state;

    if (order->state[dependency_index] == LLVM_NOMINAL_ORDER_PENDING) {
        llvm_register_nominal_in_order(order, dependency_index);
        return !order->ctx->has_error;
    }
    if (order->state[dependency_index] == LLVM_NOMINAL_ORDER_REGISTERING
        && kind == CODEGEN_TYPE_DECL_DEP_LAYOUT) {
        llvm_set_error(order->ctx,
            "LLVM backend: cyclic by-value type declaration dependency");
        return false;
    }
    return true;
}

static void
llvm_register_nominal_in_order(LLVMNominalOrder *order, size_t header_index)
{
    LLVMGenCtx *ctx = order->ctx;
    const MIRDeclHeader *header =
        mir_decl_header_inventory_get(order->index->inventory, header_index);
    const char *name = mir_decl_header_name(header);
    unsigned kinds =
        mir_decl_header_ast_type_or(header, AST_PROGRAM) == AST_ENUM_DECL
            ? CODEGEN_TYPE_DECL_DEP_ALL
            : CODEGEN_TYPE_DECL_DEP_LAYOUT;

    order->state[header_index] = LLVM_NOMINAL_ORDER_REGISTERING;
    if (order->node[header_index] == NULL) {
        llvm_set_mir_inventory_missing(ctx,
            "MIR type declaration '%s' has no source identity carrier",
            name != NULL ? name : "(anonymous-type)");
        return;
    }
    if (codegen_type_decl_dependencies(order->index, header_index, kinds,
            llvm_register_nominal_dependency, order)
            == CODEGEN_TYPE_DECL_DEPS_MISSING_FACT
        && !ctx->has_error) {
        llvm_set_mir_inventory_missing(ctx,
            "MIR type declaration '%s' has a missing dependency type fact",
            name != NULL ? name : "(anonymous-type)");
    }
    if (!ctx->has_error)
        llvm_register_nominal_decl(ctx, order->node[header_index]);
    order->state[header_index] = LLVM_NOMINAL_ORDER_DONE;
}

static bool
llvm_nominal_node_is_value_type(const ASTNode *stmt)
{
    return stmt != NULL
        && (stmt->type == AST_CLASS_DECL || stmt->type == AST_ENUM_DECL);
}

void
llvm_register_active_nominal_types(LLVMGenCtx *ctx)
{
    ASTNode **nominal_nodes = NULL;
    size_t nominal_count = 0;
    MIRDeclHeaderInventory inventory = { NULL, 0 };
    CodegenTypeDeclIndex index;
    LLVMNominalOrder order;
    size_t header_index;

    if (ctx == NULL)
        return;

    llvm_active_nominal_inventory(ctx, &nominal_nodes, &nominal_count);
    if (ctx->mir != NULL)
        mir_decl_header_inventory_from_program(ctx->mir, &inventory);
    if (!codegen_type_decl_index_init(&index, &inventory)) {
        llvm_set_error(ctx, "LLVM nominal registration order allocation failed");
        return;
    }
    order.ctx = ctx;
    order.index = &index;
    order.state = pgy_arena_calloc(&ctx->scratch,
        (inventory.count > 0 ? inventory.count : 1) * sizeof(*order.state));
    order.node = pgy_arena_calloc(&ctx->scratch,
        (inventory.count > 0 ? inventory.count : 1) * sizeof(*order.node));
    if (order.state == NULL || order.node == NULL) {
        codegen_type_decl_index_free(&index);
        llvm_set_error(ctx, "LLVM nominal registration order allocation failed");
        return;
    }
    for (size_t i = 0; i < nominal_count; i++) {
        ASTNode *stmt = nominal_nodes != NULL ? nominal_nodes[i] : NULL;
        if (llvm_nominal_node_is_value_type(stmt)
            && codegen_type_decl_index_find(&index,
                   llvm_decl_node_name(stmt), &header_index)
            && order.node[header_index] == NULL) {
            order.node[header_index] = stmt;
        }
    }
    for (size_t i = 0; i < nominal_count && !ctx->has_error; i++) {
        ASTNode *stmt = nominal_nodes != NULL ? nominal_nodes[i] : NULL;
        if (!llvm_nominal_node_is_value_type(stmt))
            continue;
        if (!codegen_type_decl_index_find(&index, llvm_decl_node_name(stmt),
                &header_index)
            || order.node[header_index] != stmt) {
            /* No declaration header of its own: registration reports the
             * missing header, or skips a duplicate name, as before. */
            llvm_register_nominal_decl(ctx, stmt);
            continue;
        }
        if (order.state[header_index] == LLVM_NOMINAL_ORDER_PENDING)
            llvm_register_nominal_in_order(&order, header_index);
    }
    codegen_type_decl_index_free(&index);
}

void
llvm_register_active_nominal_methods(LLVMGenCtx *ctx)
{
    ASTNode **nominal_nodes = NULL;
    size_t nominal_count = 0;

    if (ctx == NULL)
        return;
    llvm_active_nominal_inventory(ctx, &nominal_nodes, &nominal_count);
    for (size_t i = 0; i < nominal_count; i++) {
        ASTNode *stmt = nominal_nodes != NULL ? nominal_nodes[i] : NULL;
        if (stmt == NULL || stmt->type != AST_CLASS_DECL)
            continue;
        llvm_register_nominal_method_decls(ctx, stmt);
        if (ctx->has_error)
            return;
    }
}

void
llvm_register_active_extern_prototypes(LLVMGenCtx *ctx)
{
    ASTNode **externs = NULL;
    size_t extern_count = 0;

    if (ctx == NULL)
        return;

    llvm_active_externs(ctx, &externs, &extern_count);
    if (externs == NULL)
        return;

    for (size_t i = 0; i < extern_count; i++) {
        ASTNode *stmt = externs[i];
        if (stmt == NULL || stmt->type != AST_EXTERN_BLOCK)
            continue;

        size_t extern_decl_count = 0;
        (void)ast_extern_block_declarations(stmt, &extern_decl_count);
        for (size_t j = 0; j < extern_decl_count; j++) {
            ASTNode *decl = ast_extern_block_declaration(stmt, j);
            if (decl == NULL || decl->type != AST_FUNC_DECL)
                continue;

            const char *fname = ast_declaration_name(decl);
            if (fname == NULL)
                continue;
            if (llvm_lookup_function(ctx, fname) != NULL)
                continue;

            LLVMTypeRef ret = ctx->type_void;
            if (ast_func_return_type(decl) != NULL)
                ret = ast_type_to_llvm(ctx, ast_func_return_type(decl));
            if (ctx->has_error || ret == NULL)
                return;

            size_t pc = ast_func_param_count(decl);
            /* Extern param-type buffer: consumed by LLVMFunctionType. */
            LLVMTypeRef *ptypes = pgy_arena_calloc(&ctx->scratch,
                (pc > 0 ? pc : 1) * sizeof(LLVMTypeRef));
            if (ptypes == NULL) {
                llvm_set_error(ctx,
                    "LLVM extern parameter allocation failed for '%s'",
                    fname);
                return;
            }
            for (size_t k = 0; k < pc; k++) {
                FuncParam *p = ast_func_param(decl, k);
                ptypes[k] = llvm_register_required_ast_type(
                    ctx, decl, p != NULL ? p->type : NULL, "extern parameter");
                if (ctx->has_error || ptypes[k] == NULL)
                    return;
            }

            LLVMTypeRef ft = LLVMFunctionType(ret, ptypes, (unsigned)pc, 0);
            LLVMValueRef fn = LLVMAddFunction(ctx->module, fname, ft);
            llvm_register_function(ctx, LLVMGetValueName(fn), fn, ft, ret);
            /* ptypes is ctx->scratch-owned. */
        }
    }
}

#endif
