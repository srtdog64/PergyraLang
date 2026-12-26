#ifndef PGY_HIR_DOMAIN_RUNTIME_FACT_PROJECTION_H
#define PGY_HIR_DOMAIN_RUNTIME_FACT_PROJECTION_H
#include "../hir.h"
bool hir_attach_domain_runtime_facts(HIRProgram *hir,
    const PgyDomainParticipantRoleFact *role_facts, size_t role_fact_count,
    const PgyDomainProjectionMemberAssignmentFact *assignment_facts,
    size_t assignment_fact_count, char **error_message);
#endif
