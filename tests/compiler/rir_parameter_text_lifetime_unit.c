/* Own only the RIR publication of sealed HIR parameter text.
 * Test-only replacement objects inject real malloc/calloc/realloc failures. */
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "lexer/lexer.h"
#include "parser/parser.h"
#include "parser/ast_api.h"
#include "semantic/semantic.h"
#include "compiler/hir/hir_cfg.h"
#include "compiler/rir.h"
#include "compiler/rir/rir_resource_flow_symbols.h"

enum Allocation { MALLOC_FAULT, CALLOC_FAULT, REALLOC_FAULT };
static enum Allocation selected;
static size_t remaining;
static bool armed, hit, copy_owner_armed;
static unsigned checks, failures;

static bool fail_allocation(enum Allocation kind)
{
    if (!armed || selected != kind) return false;
    if (remaining != 0) { --remaining; return false; }
    armed = false;
    hit = true;
    return true;
}

void *pgy_rir_text_test_malloc(size_t n)
{
    return fail_allocation(MALLOC_FAULT) ? NULL : malloc(n);
}

void *pgy_rir_text_test_calloc(size_t n, size_t size)
{
    return fail_allocation(CALLOC_FAULT) ? NULL : calloc(n, size);
}

void *pgy_rir_text_test_realloc(void *ptr, size_t n)
{
    return fail_allocation(REALLOC_FAULT) ? NULL : realloc(ptr, n);
}

/* This replacement is armed only around a direct ResourceFlow copy. The
 * original parameter-text allocation_faults walk still sees no new faults. */
void *pgy_rir_resource_copy_test_malloc(size_t n)
{
    return copy_owner_armed && fail_allocation(MALLOC_FAULT) ? NULL : malloc(n);
}

void *pgy_rir_resource_copy_test_calloc(size_t n, size_t size)
{
    return copy_owner_armed && fail_allocation(CALLOC_FAULT) ? NULL : calloc(n, size);
}

#define CHECK(c) do { ++checks; if (!(c)) { ++failures; \
    fprintf(stderr, "RIR parameter text lifetime line %d: %s\n", __LINE__, #c); \
} } while (0)

static const RIRFact *parameter_fact(const RIRProgram *rir, const char *name)
{
    if (rir == NULL) return NULL;
    for (size_t i = 0; i < rir->scope_count; ++i) {
        const RIRScope *scope = &rir->scopes[i];
        for (size_t j = 0; j < scope->fact_count; ++j) {
            const RIRFact *fact = &scope->facts[j];
            if (fact->kind == RIR_FACT_RESOURCE && fact->is_parameter &&
                fact->name != NULL && strcmp(fact->name, name) == 0) return fact;
        }
    }
    return NULL;
}

/* Allocation failures in the replacement arena/fact/storage objects occur
 * after real HIR issuance. In particular failed fact/summary/scope reallocs
 * exercise retirement after successful parameter text copies. */
static void allocation_faults(ASTNode *ast, HIRProgram *hir)
{
    for (enum Allocation kind = MALLOC_FAULT; kind <= REALLOC_FAULT; ++kind) {
        bool reached_success = false;
        size_t rejected = 0;
        for (size_t at = 0; at < 64; ++at) {
            selected = kind;
            remaining = at;
            hit = false;
            armed = true;
            RIRProgram *candidate = rir_lower_with_hir_facts(ast, hir, NULL);
            armed = false;
            if (hit) {
                ++rejected;
                CHECK(candidate == NULL);
                CHECK(hir_cfg_program_execution_current(hir, ast));
            } else {
                CHECK(candidate != NULL);
                reached_success = true;
            }
            rir_destroy(candidate);
            if (reached_success) break;
        }
        CHECK(reached_success);
        CHECK(rejected >= (kind == REALLOC_FAULT ? 3u : 1u));
        printf("allocation kind=%d rejected=%zu restored=%d\n",
               (int)kind, rejected, (int)reached_success);
    }
}

static void lifetime_case(const char *source, bool resource)
{
    Lexer *lexer = lexer_create(source);
    Parser *parser = lexer != NULL ? parser_create(lexer) : NULL;
    ASTNode *ast = parser != NULL ? parser_parse_program(parser) : NULL;
    SemanticResult *sem = ast != NULL && !parser_has_error(parser)
        ? semantic_analyze(ast) : NULL;
    HIRProgram *hir = sem != NULL && sem->success
        ? hir_lower_with_resource_and_param_flow_facts(
            sem->annotated_ast, sem->resource_flow_facts, sem->resource_flow_fact_count,
            sem->function_param_flow_facts, sem->function_param_flow_fact_count, NULL)
        : NULL;
    RIRProgram *strict = NULL, *legacy = NULL;
    CHECK(hir != NULL);
    if (hir == NULL) goto cleanup;
    ASTNode *annotated = sem->annotated_ast;
    CHECK(hir_cfg_program_execution_current(hir, annotated));
    legacy = rir_lower(annotated, NULL);
    strict = rir_lower_with_hir_facts(annotated, hir, NULL);
    CHECK(legacy != NULL && strict != NULL);
    if (legacy == NULL || strict == NULL) goto cleanup;
    CHECK(legacy->parameter_text_owner == NULL);
    CHECK((strict->parameter_text_owner != NULL) == resource);
    CHECK(legacy->scope_count == strict->scope_count);
    if (!resource) goto cleanup;

    allocation_faults(annotated, hir);
    CHECK(hir->routine_count == 2);
    if (hir->routine_count != 2) goto cleanup;
    const HIRRoutine *routine = &hir->routines[0];
    const HIRRoutine *hidden = &hir->routines[1];
    CHECK(hidden->owner_name != NULL && strcmp(hidden->owner_name, "Buyer") == 0);
    FuncParam *ast_param = ast_func_param(routine->ast, 0);
    const HIRRoutineParameter *row = hir_cfg_parameter_from_current(routine, 0);
    const RIRFact *fact = parameter_fact(strict, "slot");
    CHECK(ast_param != NULL && row != NULL && fact != NULL);
    if (ast_param == NULL || row == NULL || fact == NULL) goto cleanup;
    const char *ast_type = ast_type_name(ast_param->type);
    CHECK(row->name != NULL && row->type_name != NULL && ast_type != NULL &&
          row->name != ast_param->name && row->type_name != ast_type &&
          strcmp(row->name, "slot") == 0 && strcmp(row->type_name, "Slot") == 0);
    CHECK(fact->name != NULL && fact->arg0 != NULL &&
          fact->name != row->name && fact->name != ast_param->name &&
          fact->arg0 != row->type_name && fact->arg0 != ast_type &&
          fact->name == fact->slot_anchor &&
          strcmp(fact->name, "slot") == 0 && strcmp(fact->arg0, "Slot") == 0);
    CHECK(rir_enrich_with_hir_flow(strict, hir, NULL) && rir_validate(strict, NULL));
    fact = parameter_fact(strict, "slot");
    CHECK(fact != NULL);
    if (fact == NULL || fact->name == NULL || fact->slot_anchor == NULL ||
        fact->arg0 == NULL || ast_param->name == NULL || ast_type == NULL) goto cleanup;
    hir_destroy(hir);
    hir = NULL;
    /* RIR still borrows the AST, which intentionally remains live here. */
    char *type_text = (char *)ast_type;
    char name_first = ast_param->name[0], type_first = type_text[0];
    ast_param->name[0] = 'X';
    type_text[0] = 'Y';
    CHECK(strcmp(fact->name, "slot") == 0 && strcmp(fact->slot_anchor, "slot") == 0 &&
          strcmp(fact->arg0, "Slot") == 0);
    ast_param->name[0] = name_first;
    type_text[0] = type_first;

cleanup:
    rir_destroy(strict);
    rir_destroy(legacy);
    hir_destroy(hir);
    semantic_result_destroy(sem);
    ast_destroy(ast);
    parser_destroy(parser);
    lexer_destroy(lexer);
}

static void copy_prefix_failure(RIRScope *scope, HIRRoutine *hir,
                                const char *reason, bool injected)
{
    char *error = NULL;
    hit = false;
    armed = copy_owner_armed = injected;
    bool copied = rir_copy_resource_flow_symbols(scope, hir, &error);
    armed = copy_owner_armed = false;
    CHECK(!copied);
    CHECK(hit == injected);
    CHECK(error != NULL && strcmp(error, reason) == 0);
    CHECK(scope->resource_flow_symbols == NULL &&
          scope->resource_flow_symbol_count == 0 &&
          scope->resource_flow_symbol_capacity == 0);
    free(error);
    /* Also clean unexpected success so a failing functional check does not
     * contaminate the independent LSan error-path test. */
    HIRRoutine empty = {0};
    CHECK(rir_copy_resource_flow_symbols(scope, &empty, NULL));
}

static void resource_copy_prefix_case(void)
{
    HIRResourceFlowSymbol rows[] = {
        {.stable_index=1,.declaration_syntax_id=10,.name="first",
         .is_parameter=true,.parameter_index=0},
        {.stable_index=2,.declaration_syntax_id=20,.name="second",
         .is_parameter=true,.parameter_index=1},
        {.stable_index=3,.declaration_syntax_id=30,.name="third"}
    };
    HIRRoutine hir = {.resource_flow_symbols=rows,.resource_flow_symbol_count=3};
    HIRRoutine empty = {0};
    RIRScope scope = {0};
    bool copied = rir_copy_resource_flow_symbols(&scope, &hir, NULL);
    CHECK(copied && scope.resource_flow_symbols != NULL &&
          scope.resource_flow_symbol_count == 3 &&
          scope.resource_flow_symbol_capacity == 3);
    if (copied && scope.resource_flow_symbols != NULL &&
        scope.resource_flow_symbol_count == 3) {
        for (size_t i = 0; i < 3; ++i) {
            const RIRResourceFlowSymbol *row = &scope.resource_flow_symbols[i];
            CHECK(row->name != NULL && row->name != rows[i].name &&
                  strcmp(row->name, rows[i].name) == 0 &&
                  row->stable_index == rows[i].stable_index &&
                  row->declaration_syntax_id == rows[i].declaration_syntax_id);
        }
    }
    CHECK(rir_copy_resource_flow_symbols(&scope, &empty, NULL));
    CHECK(scope.resource_flow_symbols == NULL &&
          scope.resource_flow_symbol_count == 0 &&
          scope.resource_flow_symbol_capacity == 0);

    rows[2].name = NULL;
    copy_prefix_failure(&scope, &hir, "RIR ResourceFlowUniverse row has no name", false);
    rows[2].name = "third";
    rows[2].stable_index = 1;
    copy_prefix_failure(&scope, &hir,
        "RIR ResourceFlowUniverse rows have duplicate identity", false);
    rows[2].stable_index = 3;
    rows[2].is_parameter = true;
    rows[2].parameter_index = 1;
    copy_prefix_failure(&scope, &hir,
        "RIR ResourceFlowUniverse rows have duplicate identity", false);
    rows[2].is_parameter = false;
    rows[2].parameter_index = 0;

    for (size_t prefix = 0; prefix < 3; ++prefix) {
        selected = MALLOC_FAULT;
        remaining = prefix;
        copy_prefix_failure(&scope, &hir, "out of memory", true);
    }
    selected = CALLOC_FAULT;
    remaining = 0;
    copy_prefix_failure(&scope, &hir, "out of memory", true);

    /* Replacing a previously successful scope also releases that old copy. */
    CHECK(rir_copy_resource_flow_symbols(&scope, &hir, NULL));
    rows[2].name = "";
    copy_prefix_failure(&scope, &hir, "RIR ResourceFlowUniverse row has no name", false);
    printf("RIR ResourceFlow copy prefix failure controls complete\n");
}

int main(void)
{
    lifetime_case(
        "func Inspect(ref slot: Slot<Int>) -> Int { return 1; }\n"
        "subject Buyer { let hp: Int; action Pay(self, amount: Int) -> Void { return; } }\n",
        true);
    lifetime_case("func Plain(value: Int) -> Int { return value; }\n", false);
    resource_copy_prefix_case();
    printf("RIR parameter text lifetime: %u checks, %u failures\n", checks, failures);
    return failures == 0 ? 0 : 1;
}
