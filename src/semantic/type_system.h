/*
 * Copyright (c) 2025 Pergyra Language Project
 * Type system implementation
 */

#ifndef PERGYRA_TYPE_SYSTEM_H
#define PERGYRA_TYPE_SYSTEM_H

#include <stdint.h>
#include <stdbool.h>
#include "../parser/ast.h"

/* Type kinds */
typedef enum
{
    TYPE_KIND_PRIMITIVE,    /* Int, Float, Bool, etc. */
    TYPE_KIND_GENERIC,      /* T, U, etc. */
    TYPE_KIND_CONSTRUCTED,  /* Array<T>, Option<T>, etc. */
    TYPE_KIND_FUNCTION,     /* (T) -> U */
    TYPE_KIND_TUPLE,        /* (T, U, V) */
    TYPE_KIND_SLOT,         /* Slot<T>, SecureSlot<T> */
    TYPE_KIND_CLASS,        /* User-defined classes */
    TYPE_KIND_ENUM,         /* User-defined enums (integer-backed) */
    TYPE_KIND_TRAIT,        /* Interfaces/Traits */
    TYPE_KIND_ALIAS         /* Type aliases */
} TypeKind;

typedef enum
{
    TYPE_NOMINAL_NONE,
    TYPE_NOMINAL_CLASS,
    TYPE_NOMINAL_SUBJECT,
    TYPE_NOMINAL_VESSEL,
    TYPE_NOMINAL_STRUCT,
    TYPE_NOMINAL_OBJECT,
    TYPE_NOMINAL_TOBJECT
} TypeNominalFlavor;

/* Inferred function/resource effects.
 * "local" is the zero-effect default: a function with no non-local flags
 * is treated as local-only today. */
typedef enum
{
    EFFECT_NONE             = 0,
    EFFECT_SECURE           = 1u << 0,
    EFFECT_REMOTE           = 1u << 1,
    EFFECT_NONDETERMINISTIC = 1u << 2,
    EFFECT_COLLAPSE         = 1u << 3,
    EFFECT_UNSAFE           = 1u << 4,
    EFFECT_IO               = 1u << 5,
    EFFECT_ALLOC            = 1u << 6,
    EFFECT_AUTHORITY        = 1u << 7
} EffectMask;

typedef enum
{
    BODY_SUMMARY_NONE           = 0,
    BODY_SUMMARY_MAY_RETURN     = 1u << 0,
    BODY_SUMMARY_MAY_ESCAPE_REF = 1u << 1,
    BODY_SUMMARY_MOVES_PARAM    = 1u << 2,
    BODY_SUMMARY_BORROWS_PARAM  = 1u << 3,
    BODY_SUMMARY_DROPS_RESOURCE = 1u << 4,
    BODY_SUMMARY_EFFECTS        = 1u << 5,
    BODY_SUMMARY_REQUIRES_ZONE  = 1u << 6,
    BODY_SUMMARY_SPAWNS_TASK    = 1u << 7,
    BODY_SUMMARY_SENDS_CHANNEL  = 1u << 8,
    BODY_SUMMARY_CAUSES_EFFECT  = 1u << 9,
    /* Every admitted String return transfers a freshly allocated result.
     * This is a semantic fact, not a spelling or ABI inference. */
    BODY_SUMMARY_RETURNS_OWNED_STRING = 1u << 10
} BodySummaryMask;

typedef enum
{
    SLOT_ACCESS_OWNED,
    SLOT_ACCESS_READ_VIEW,
    SLOT_ACCESS_WRITE_VIEW,
    SLOT_ACCESS_MOVE_TOKEN
} SlotAccessMode;

/* Process-local owner identity: high 32 bits are a non-reused registry
 * generation; low 31 bits are a registration ordinal or builtin identity.
 * Bit 31 distinguishes builtins. Zero is invalid, never a source identity.
 * Consumers resolve sealed receipts, not raw Type pointers. */
typedef uint64_t PgyTypeIdentity;

/* Type structure */
typedef struct Type Type;
struct Type
{
    TypeKind kind;
    TypeNominalFlavor nominal_flavor;
    char* name;
    PgyTypeIdentity identity; /* minted at enrollment, or explicit builtin */
    
    union
    {
        /* Primitive type info */
        struct
        {
            size_t size;
            bool is_signed;
        } primitive;
        
        /* Generic type */
        struct
        {
            char* param_name;
            Type** constraints;    /* Trait bounds */
            size_t constraint_count;
        } generic;
        
        /* Constructed type (Array<T>, etc.) */
        struct
        {
            Type* constructor;     /* Array, Option, etc. */
            Type** args;          /* Type arguments */
            size_t arg_count;
        } constructed;
        
        /* Function type */
        struct
        {
            Type** param_types;
            ParamMode* param_modes;
            uint32_t* param_escape_summary_masks;
            size_t param_count;
            Type* return_type;
            uint32_t effect_mask;
            uint32_t capability_mask; /* Inferred PGY_CAP_* the body exercises */
            uint32_t body_summary_mask;
            bool has_body_summary_facts;
            bool has_param_escape_summary_facts;
        } function;
        
        /* Slot type */
        struct
        {
            Type* inner_type;
            bool is_secure;
            int security_level;
            SlotAccessMode access_mode;
        } slot;

        /* Tuple type (T, U, V, ...) */
        struct
        {
            Type** elements;
            size_t element_count;
        } tuple;
    } data;
};

/* Type environment (for type checking) */
typedef struct TypeEnv TypeEnv;
struct TypeEnv
{
    TypeEnv* parent;    /* Parent scope */
    
    /* Variable types */
    struct
    {
        char* name;
        Type* type;
    }* variables;
    size_t var_count;
    size_t var_capacity;
    
    /* Type definitions */
    struct
    {
        char* name;
        Type* type;
    }* types;
    size_t type_count;
    size_t type_capacity;
    
    /* Generic parameters in scope */
    GenericParams* generic_params;
};

/*
 * Per-analysis Type ownership (WO-SEC-2).
 *
 * type_alloc() is the ONLY way to get a Type: it enrolls the allocation in
 * the registry of the analysis in flight, so nothing can be created down a
 * path that forgets to free it. semantic_analyze_ex opens the registry and
 * hands it to the SemanticResult; semantic_result_destroy frees it, after
 * the whole pipeline has stopped reading types. Outside an analysis (the
 * built-in singletons at type_system_init) the registry is closed and
 * type_alloc just allocates -- type_system_shutdown owns those.
 */
typedef struct TypeRegistry TypeRegistry;

Type*         type_alloc(void);
TypeRegistry* type_registry_begin(void);
void          type_registry_end(TypeRegistry* registry);
void          type_registry_destroy(TypeRegistry* registry);
/* Live producers bind the minted identity to this owned registry. Consumers
 * must preserve the resulting receipt, not ask a raw pointer for a new one.
 * The registry itself must remain alive (SemanticResult owns it). */
bool type_registry_bind_identity(const TypeRegistry *registry,
                                 PgyTypeIdentity minted, PgyTypeIdentity *out);
const Type *type_registry_resolve_identity(const TypeRegistry *registry,
                                           PgyTypeIdentity identity);

/* Type operations */
Type* type_create_primitive(const char* name, size_t size, bool is_signed);
Type* type_create_nominal(const char* name, TypeKind kind, TypeNominalFlavor flavor);
Type* type_create_generic(const char* param_name);
const char* type_generic_param_name(const Type* type);
Type* type_create_constructed(Type* constructor, Type** args, size_t arg_count);
Type* type_create_function(Type** params, size_t param_count, Type* return_type);
Type* type_constructed_constructor(const Type* type);
size_t type_constructed_arg_count(const Type* type);
Type* type_constructed_arg(const Type* type, size_t index);
Type* type_get_constructed_arg(const Type* type, size_t index);
bool type_constructed_is(const Type* type, const Type* constructor,
                         size_t arg_count);
Type* type_create_tuple(Type** elements, size_t element_count);
bool  type_is_tuple(const Type* t);
size_t type_tuple_arity(const Type* t);
Type* type_tuple_get_element(const Type* t, size_t index);
Type* type_create_slot(Type* inner_type, bool is_secure);
Type* type_create_slot_access(Type* inner_type, bool is_secure, SlotAccessMode access_mode);
Type* type_create_read_view(Type* inner_type);
Type* type_create_write_view(Type* inner_type);
Type* type_slot_inner_type(const Type* type);
bool type_slot_is_secure(const Type* type);
SlotAccessMode type_slot_access_mode(const Type* type);
Type* type_function_return_type(const Type* type);
void type_function_set_return_type(Type* type, Type* return_type);
size_t type_function_param_count(const Type* type);
Type* type_function_param_type(const Type* type, size_t index);
Type** type_function_param_types(const Type* type);
ParamMode type_function_param_mode(const Type* type, size_t index);
void type_function_set_param_mode(Type* type, size_t index, ParamMode mode);
uint32_t type_function_param_escape_summary(const Type* type, size_t index);
bool type_function_has_param_escape_summary(const Type* type, size_t index);
void type_function_set_param_escape_summary(Type* type, size_t index, uint32_t summary);
void type_function_finish_param_escape_summaries(Type* type);
void type_function_set_effects(Type* type, uint32_t effect_mask);
void type_function_set_capabilities(Type* type, uint32_t capability_mask);
void type_function_set_body_summary(Type* type, uint32_t body_summary_mask);
uint32_t type_function_effects(const Type* type);
uint32_t type_function_capabilities(const Type* type);
uint32_t type_function_body_summary(const Type* type);
bool type_function_has_body_summary(const Type* type);
uint32_t type_effect_mask_closure(uint32_t mask);
uint32_t type_effect_mask_join(uint32_t left, uint32_t right);
uint32_t type_effect_mask_meet(uint32_t left, uint32_t right);
bool type_effect_mask_requires_authority(uint32_t mask);
bool type_effect_mask_touches_resource_boundary(uint32_t mask);
bool type_effect_mask_has(uint32_t mask, uint32_t effect);
bool type_effect_mask_subsumes(uint32_t available, uint32_t required);
bool type_effect_mask_conflicts(uint32_t left, uint32_t right);
typedef enum {
    EFFECT_REL_EQUAL = 0,
    EFFECT_REL_SUPERSET,
    EFFECT_REL_SUBSET,
    EFFECT_REL_INCOMPARABLE
} EffectMaskRelation;
EffectMaskRelation type_effect_mask_compare(uint32_t left, uint32_t right);

/* Type checking */
bool type_equals(const Type* a, const Type* b);
bool type_is_assignable(const Type* from, const Type* to);
bool type_satisfies_constraint(const Type* type, const Type* constraint);

/* Type inference */
Type* type_infer_expression(const ASTNode* expr, TypeEnv* env);
bool type_unify(Type* a, Type* b, TypeEnv* env);

/* Type environment operations */
TypeEnv* type_env_create(TypeEnv* parent);
void type_env_destroy(TypeEnv* env);
void type_env_add_variable(TypeEnv* env, const char* name, Type* type);
Type* type_env_lookup_variable(TypeEnv* env, const char* name);
void type_env_add_type(TypeEnv* env, const char* name, Type* type);
Type* type_env_lookup_type(TypeEnv* env, const char* name);

/* Type instantiation (for generics) */
Type* type_instantiate(Type* generic_type, Type** type_args, size_t arg_count);

/* Built-in types */
extern Type* TYPE_INT;
extern Type* TYPE_LONG;
/* Duration (docs/181 SS2.3): a Long-backed distinct primitive carrying
 * normalized nanoseconds. Distinctness is the point -- Int/Long never
 * mix with it implicitly, so a bare number cannot pose as time. */
extern Type* TYPE_DURATION;
extern Type* TYPE_FLOAT;
extern Type* TYPE_DOUBLE;
extern Type* TYPE_BOOL;
extern Type* TYPE_STRING;
extern Type* TYPE_PROJECTION;
extern Type* TYPE_QUBIT;
extern Type* TYPE_VOID;
/* Return type of a call that never completes (docs/205 L1). */
extern Type* TYPE_NEVER;
extern Type* TYPE_UNKNOWN;
extern Type* TYPE_ARRAY;
extern Type* TYPE_SLICE;
extern Type* TYPE_LIST;
extern Type* TYPE_QUEUE;
extern Type* TYPE_HASHMAP;
extern Type* TYPE_SET;
extern Type* TYPE_BOX;
extern Type* TYPE_RC;
extern Type* TYPE_WEAK;
extern Type* TYPE_CHANNEL;
extern Type* TYPE_FUTURE;
extern Type* TYPE_REMOTE_FUTURE;
extern Type* TYPE_TOKEN;
extern Type* TYPE_DEVICE_SLOT;
extern Type* TYPE_ALLOCATOR;
extern Type* TYPE_TEXT_BUILDER;
extern Type* TYPE_RESULT;
extern Type* TYPE_OPTION;

void type_system_init(void);
void type_system_cleanup(void);

#endif /* PERGYRA_TYPE_SYSTEM_H */
