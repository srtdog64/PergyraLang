/* Native ordinary explicit-read section. The only decoder is equality with a
 * fresh projection of independently validated facts. No field of the input
 * controls allocation, offsets, ordering or scope. */
#include "air_evidence_certificate.h"
#include "../air_shared.h"
#include "../rir/rir_intent_projection.h"
#include "../mir.h"
#include "../../semantic/semantic.h"
#include <string.h>

typedef struct {
    uint8_t *data;
    size_t size, capacity;
} Section;

static bool
bytes(Section *s, const void *value, size_t n)
{
    if (!n) return true;
    if (n > SIZE_MAX - s->size) return false;
    size_t end = s->size + n;
    if (end > s->capacity) {
        size_t cap = end <= SIZE_MAX / 2 ? 2 * end : end;
        uint8_t *next = realloc(s->data, cap);
        if (!next) return false;
        s->data = next;
        s->capacity = cap;
    }
    memcpy(s->data + s->size, value, n);
    s->size = end;
    return true;
}

static bool
words(Section *s, const uint64_t *values, size_t n)
{
    for (size_t i = 0; i < n; ++i) {
        uint8_t le[8];
        for (size_t j = 0; j < 8; ++j) le[j] = (uint8_t)(values[i] >> (8 * j));
        if (!bytes(s, le, sizeof(le))) return false;
    }
    return true;
}

#define ROW(s, ...) words(s, (const uint64_t[]){__VA_ARGS__}, \
                         sizeof((const uint64_t[]){__VA_ARGS__}) / sizeof(uint64_t))

/* Ordered checked dependency values form the source revision for this
 * contract. Equal bytes do not confer membership in a live semantic epoch. */
static bool
dependencies(Section *s, const PgyUsingSnapshot *snapshot)
{
    for (size_t i = 0; i < pgy_using_dependency_count(snapshot); ++i) {
        PgyUsingDependency d;
        if (!pgy_using_dependency(snapshot, i, &d)) return false;
        size_t n = d.text ? strlen(d.text) : 0;
        if (!ROW(s, d.id, (uint32_t)d.kind, d.value, d.text != NULL, n) ||
            !bytes(s, d.text, n)) return false;
    }
    return true;
}

static int
compare_id(const void *a, const void *b)
{
    size_t x = *(const size_t *)a, y = *(const size_t *)b;
    return (x > y) - (x < y);
}

/* DCE and intent graph population can retire instruction slots without
 * renumbering them. Count and compare actual live IDs, including gaps. */
static bool
live_ids(Section *s, const MIRRoutine *r, size_t count)
{
    if (!count || count > SIZE_MAX / sizeof(size_t) ||
        !ROW(s, r->instruction_count, count)) return false;
    size_t *ids = malloc(count * sizeof(*ids));
    if (!ids) return false;
    size_t n = 0;
    bool ok = true;
    for (size_t j = 0; j < r->block_count; ++j) {
        const MIRBasicBlock *b = &r->blocks[j];
        for (size_t i = 0; i < b->instruction_count; ++i) {
            size_t id = b->instructions[i].id;
            ids[n++] = id;
            if (id >= r->instruction_count || !ROW(s, id)) ok = false;
        }
    }
    qsort(ids, n, sizeof(*ids), compare_id);
    for (size_t i = 1; i < n; ++i)
        if (ids[i] == ids[i - 1]) ok = false;
    free(ids);
    return ok;
}

static bool
cfg(Section *s, const MIRRoutine *r)
{
    size_t count = 0;
    for (size_t j = 0; j < r->block_count; ++j) {
        const MIRBasicBlock *b = &r->blocks[j];
        if (b->id != j || b->predecessor_count > b->predecessor_capacity ||
            (b->predecessor_count && !b->predecessors) ||
            b->instruction_count > r->instruction_count - count ||
            !ROW(s, j, b->is_entry, b->is_cleanup, b->is_reachable,
                 b->instruction_count, b->predecessor_count)) return false;
        count += b->instruction_count;
        for (size_t i = 0; i < b->predecessor_count; ++i)
            if (b->predecessors[i] >= r->block_count ||
                !ROW(s, b->predecessors[i])) return false;
        const bool present[] = { b->has_succ_true, b->has_succ_false,
            b->has_cleanup_succ, b->has_rollback_succ, b->has_invalidation_succ };
        const size_t targets[] = { b->succ_true, b->succ_false,
            b->cleanup_succ, b->rollback_succ, b->invalidation_succ };
        for (size_t i = 0; i < sizeof(targets) / sizeof(*targets); ++i) {
            if (present[i] && targets[i] >= r->block_count) return false;
            if (!ROW(s, present[i], present[i] ? targets[i] : 0)) return false;
        }
    }
    return live_ids(s, r, count);
}

static bool
read_event(Section *s, const MIRRoutine *r, const PgyIntentUsingFact *row)
{
    const MIRBasicBlock *b = &r->blocks[r->entry_block];
    for (size_t j = 0; j < b->instruction_count; ++j) {
        const MIRInstruction *inst = &b->instructions[j];
        const RIROp *op = inst->rir_op;
        if (!op || op->intent_read.step_id != row->step_id) continue;
        return inst->id < r->instruction_count &&
            ROW(s, row->kind, row->step_index, row->step_id, row->expression_id,
                op->intent_read_ordinal, row->participant_index, row->participant_decl_id,
                row->zone_decl_id, b->id, j, inst->id, inst->kind);
    }
    return false;
}

static bool
obligations(Section *s, const MIRRoutine *r, const PgyUsingSnapshot *snapshot,
            const PgyIntentUsingFact *head, const RIRIntentCleanup *targets,
            size_t total, size_t *cursor)
{
    const MIRBasicBlock *b = &r->blocks[r->invalidation_block];
    size_t next = 0, ordinal = 0;
    for (size_t i = 0; i < head->participant_count; ++i) {
        const PgyIntentParticipant *p = pgy_using_participant(snapshot, head->intent_id, i);
        if (!p) return false;
        if (p->classification == PGY_INVOLVES_NONZONE) continue;
        if (p->classification != PGY_INVOLVES_ZONE || *cursor >= total) return false;
        const RIRIntentCleanup *t = &targets[(*cursor)++];
        if (t->intent_id != head->intent_id || t->participant_index != i ||
            t->participant_id != p->declaration_id || t->zone_id != p->target_decl_id)
            return false;
        while (next < b->instruction_count &&
               (b->instructions[next].kind != MIR_INST_CLEANUP_EDGE ||
                b->instructions[next].source_node_type != AST_INTENT_INVOLVES)) ++next;
        if (next == b->instruction_count) return false;
        const MIRInstruction *inst = &b->instructions[next];
        if (inst->id >= r->instruction_count || inst->binding_syntax_id != t->participant_id ||
            !ROW(s, ordinal, i, t->participant_id, t->zone_id, b->id, next,
                 inst->id, inst->kind, inst->source_stable_id)) return false;
        ++next;
        ++ordinal;
    }
    return ordinal != 0;
}

/* Called only after air_mir_source_current has joined both RIR receipts,
 * checked AIR step order, every READ marker, and the MIR cleanup ledger. */
static bool
project(Section *s, const AIRProgram *air, const MIRProgram *mir)
{
    const AIRSourceOriginWitness *w = air->source_origin;
    const PgyUsingSnapshot *snapshot = rir_intent_snapshot(w->intent_receipt);
    if (!w->intent_epoch_checked ||
        !pgy_using_same_epoch(snapshot, rir_intent_snapshot(mir->intent_receipt))) return false;
    size_t n = 0, total = 0, groups = 0, cursor = 0;
    const PgyIntentUsingFact *rows = pgy_using_rows(snapshot, &n);
    const RIRIntentCleanup *targets = rir_intent_cleanups(w->intent_receipt, &total);
    if (!rows || !targets || !total || n != air->intent_count) return false;
    for (size_t i = 0; i < n; ++i)
        if (rows[i].step_index == 0) ++groups;
    size_t owners = 0;
    for (size_t i = 0; i < mir->routine_count; ++i)
        if (mir->routines[i].kind == MIR_SCOPE_INTENT) ++owners;
    if (owners != groups ||
        !ROW(s, UINT64_C(0x49594750), 1, 1, w->program_id, groups, n, total,
             pgy_using_dependency_count(snapshot), mir->routine_count)) return false;
    for (size_t i = 0; i < n;) {
        const PgyIntentUsingFact *head = &rows[i];
        const MIRRoutine *r = NULL;
        for (size_t k = 0; k < mir->routine_count; ++k) {
            const MIRRoutine *candidate = &mir->routines[k];
            if (candidate->kind == MIR_SCOPE_INTENT &&
                candidate->source_syntax_id == head->intent_id) {
                if (r || candidate->id != k) return false;
                r = candidate;
            }
        }
        if (!r || !head->step_count || head->step_count > n - i ||
            !r->has_invalidation_block || r->invalidation_block >= r->block_count ||
            !ROW(s, head->intent_id, r->id, i, head->step_count, head->participant_count,
                 r->entry_block, r->invalidation_block, r->block_count)) return false;
        for (size_t j = 0; j < head->participant_count; ++j) {
            const PgyIntentParticipant *p = pgy_using_participant(snapshot, head->intent_id, j);
            if (!p || !ROW(s, p->ordinal, p->declaration_id, p->type_ref_id,
                           p->classification, p->target_decl_id)) return false;
        }
        for (size_t j = 0; j < head->step_count; ++j)
            if (!read_event(s, r, &rows[i + j])) return false;
        if (!obligations(s, r, snapshot, head, targets, total, &cursor) ||
            !cfg(s, r)) return false;
        i += head->step_count;
    }
    return cursor == total && dependencies(s, snapshot);
}

static bool
eligible(const AIRSourceOriginWitness *w)
{
    return w && pgy_using_explicit_scope(rir_intent_snapshot(w->intent_receipt));
}

bool
air_capture_intent_certificate(AIRProgram *air, const MIRProgram *mir)
{
    AIRSourceOriginWitness *w = air->source_origin;
    if (!eligible(w)) return true;
    Section s = {0};
    if (w->intent_wire || !mir_validate(mir, NULL) || !project(&s, air, mir)) {
        free(s.data);
        return false;
    }
    w->intent_wire = s.data;
    w->intent_wire_size = s.size;
    return true;
}

bool
air_intent_certificate_current(const AIRProgram *air, const MIRProgram *mir)
{
    const AIRSourceOriginWitness *w = air->source_origin;
    if (!eligible(w)) return !w || (!w->intent_wire && !w->intent_wire_size);
    Section s = {0};
    bool ok = w->intent_wire && project(&s, air, mir) && w->intent_wire_size == s.size &&
        !memcmp(w->intent_wire, s.data, s.size);
    free(s.data);
    return ok;
}

static const AIRSourceOriginWitness *
authority(const AIRProgram *air, const MIRProgram *mir, const SemanticResult *sem)
{
    const AIRSourceOriginWitness *w = air ? air->source_origin : NULL;
    if (!eligible(w) || !mir || !pgy_using_semantic_current(sem) ||
        sem->annotated_ast != w->program) return NULL;
    const PgyUsingSnapshot *snapshot = rir_intent_snapshot(w->intent_receipt);
    if (!pgy_using_same_epoch(snapshot, sem->intent_using_snapshot) ||
        !pgy_using_snapshots_match(snapshot, sem->intent_using_snapshot, w->program) ||
        !mir_validate(mir, NULL) || !air_mir_evidence_binding_current(air, mir) ||
        !pgy_air_evidence_certificate_ready(air, NULL)) return NULL;
    return w;
}

uint8_t *
pgy_air_intent_export(const AIRProgram *air, const MIRProgram *mir,
                      const SemanticResult *sem, size_t *size)
{
    if (!size) return NULL;
    *size = 0;
    const AIRSourceOriginWitness *w = authority(air, mir, sem);
    if (!w) return NULL;
    uint8_t *copy = malloc(w->intent_wire_size);
    if (!copy) return NULL;
    *size = w->intent_wire_size;
    return memcpy(copy, w->intent_wire, *size);
}

bool
pgy_air_intent_admit(const AIRProgram *air, const MIRProgram *mir,
                     const SemanticResult *sem, const uint8_t *wire, size_t n)
{
    if (!wire || !n) return false;
    const AIRSourceOriginWitness *w = authority(air, mir, sem);
    return w && w->intent_wire_size == n && !memcmp(w->intent_wire, wire, n);
}
