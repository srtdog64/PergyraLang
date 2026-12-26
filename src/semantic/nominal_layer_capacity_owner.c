#include "nominal_layer_capacity_owner.h"
#include "../common/string_compat.h"
#include "../parser/ast_api.h"
#include <stdlib.h>
#include <string.h>

typedef struct {
    const ASTNode *zone, *field, *target;
    uint32_t zone_id, field_id, target_id;
    char *name, *type_name, *target_name;
    bool pool, relation;
    int capacity;
} NominalLayerRow;
struct PgyNominalLayerSnapshot {
    const ASTNode *program;
    uint32_t program_id;
    NominalLayerRow *rows;
    size_t count, allocated;
    bool sealed;
};

void pgy_nominal_layer_destroy(PgyNominalLayerSnapshot *s) {
    if (!s) return;
    for(size_t i=0;i<s->count;i++) { free(s->rows[i].name);free(s->rows[i].type_name);free(s->rows[i].target_name); }
    free(s->rows);free(s);
}
static bool initialize(PgyNominalLayerSnapshot **s,const ASTNode *p) {
    if(!s||!p||!ast_node_stable_id(p)||p->type!=AST_PROGRAM) return false;
    if(!*s) {
        *s=calloc(1,sizeof(**s));if(!*s)return false;
        (*s)->program=p;(*s)->program_id=ast_node_stable_id(p);
    }
    return !(*s)->sealed&&(*s)->program==p&&(*s)->program_id==ast_node_stable_id(p);
}
static size_t field_occurrences(const ASTNode *zone,const ASTNode *field) {
    size_t n=0,found=0;ASTNode **fields=ast_zone_layer_slots(zone,&n);
    for(size_t i=0;i<n;i++)if(fields[i]==field)found++;
    return found;
}
static const char *target_name(const ASTNode *target) {
    return !target?NULL:target->type==AST_EFFECT_DECL?ast_effect_name(target):target->type==AST_RELATION_DECL?ast_relation_name(target):NULL;
}
static bool valid_shape(const ASTNode *zone,const ASTNode *field,const ASTNode *target) {
    if(!zone||zone->type!=AST_ZONE_DECL||!field||field->type!=AST_ZONE_LAYER_SLOT||!target||!ast_node_stable_id(zone)||!ast_node_stable_id(field)||!ast_node_stable_id(target))return false;
    bool pool=ast_zone_layer_slot_is_pool(field),relation=ast_zone_layer_slot_is_relation(field);
    int cap=ast_zone_layer_slot_pool_capacity(field);
    const char *name=ast_zone_layer_slot_name(field),*type=ast_zone_layer_slot_layer_type(field);
    return name&&*name&&type&&*type&&target_name(target)&&*target_name(target)&&target->type==(relation?AST_RELATION_DECL:AST_EFFECT_DECL)&&(!pool?cap==0:!relation&&cap>0)&&field_occurrences(zone,field)==1;
}
static bool row_current(const NominalLayerRow *r) {
    return valid_shape(r->zone,r->field,r->target)
        && r->zone_id==ast_node_stable_id(r->zone)&&r->field_id==ast_node_stable_id(r->field)&&r->target_id==ast_node_stable_id(r->target)
        && r->pool==ast_zone_layer_slot_is_pool(r->field)&&r->relation==ast_zone_layer_slot_is_relation(r->field)&&r->capacity==ast_zone_layer_slot_pool_capacity(r->field)
        && strcmp(r->name,ast_zone_layer_slot_name(r->field))==0&&strcmp(r->type_name,ast_zone_layer_slot_layer_type(r->field))==0&&strcmp(r->target_name,target_name(r->target))==0;
}
bool pgy_nominal_layer_record(PgyNominalLayerSnapshot **store,const ASTNode *program,const ASTNode *zone,const ASTNode *field,const ASTNode *target) {
    if(!initialize(store,program)||!valid_shape(zone,field,target))return false;
    PgyNominalLayerSnapshot *s=*store;
    for(size_t i=0;i<s->count;i++) {
        NominalLayerRow *r=&s->rows[i];
        if(r->field==field||r->field_id==ast_node_stable_id(field))
            return r->zone==zone&&r->field==field&&r->target==target&&row_current(r);
    }
    if(s->count==s->allocated) {
        size_t next=s->allocated?2*s->allocated:8;
        if(next<=s->allocated||next>SIZE_MAX/sizeof(*s->rows))return false;
        NominalLayerRow *rows=realloc(s->rows,next*sizeof(*rows));if(!rows)return false;
        s->rows=rows;s->allocated=next;
    }
    char *name=pergyra_strdup(ast_zone_layer_slot_name(field));char *type=pergyra_strdup(ast_zone_layer_slot_layer_type(field));
    char *target_copy=pergyra_strdup(target_name(target));
    if(!name||!type||!target_copy){free(name);free(type);free(target_copy);return false;}
    s->rows[s->count++]=(NominalLayerRow){.zone=zone,.field=field,.target=target,.zone_id=ast_node_stable_id(zone),.field_id=ast_node_stable_id(field),.target_id=ast_node_stable_id(target),.name=name,.type_name=type,.target_name=target_copy,.pool=ast_zone_layer_slot_is_pool(field),.relation=ast_zone_layer_slot_is_relation(field),.capacity=ast_zone_layer_slot_pool_capacity(field)};
    return true;
}
bool pgy_nominal_layer_seal(PgyNominalLayerSnapshot **store,const ASTNode *program) {
    if(!initialize(store,program))return false;
    PgyNominalLayerSnapshot *s=*store;
    for(size_t i=0;i<s->count;i++)if(!row_current(&s->rows[i]))return false;
    s->sealed=true;return true;
}
bool pgy_nominal_layer_program_current(const PgyNominalLayerSnapshot *s,const ASTNode *p) {
    if(!s||!s->sealed||!p||s->program!=p||s->program_id!=ast_node_stable_id(p))return false;
    for(size_t i=0;i<s->count;i++)if(!row_current(&s->rows[i]))return false;
    return true;
}
bool pgy_nominal_layer_zone_current(const PgyNominalLayerSnapshot *s,const ASTNode *zone,size_t *row_count) {
    if(row_count)*row_count=0;
    if(!s||!s->sealed||!zone||zone->type!=AST_ZONE_DECL||!row_count)return false;
    size_t n=0,owned=0;ASTNode **fields=ast_zone_layer_slots(zone,&n);
    for(size_t i=0;i<s->count;i++)if(s->rows[i].zone==zone) {
        if(!row_current(&s->rows[i]))return false;
        owned++;
    }
    if(n!=owned)return false;
    for(size_t i=0;i<n;i++) {
        size_t matches=0;for(size_t j=0;j<s->count;j++)if(s->rows[j].zone==zone&&s->rows[j].field==fields[i])matches++;
        if(matches!=1)return false;
    }
    *row_count=owned;return true;
}
size_t pgy_nominal_layer_count(const PgyNominalLayerSnapshot *s){return s&&s->sealed?s->count:0;}
const ASTNode *pgy_nominal_layer_target(const PgyNominalLayerSnapshot *s,size_t i,uint32_t *id) {
    if(id)*id=0;
    if(!s||!s->sealed||i>=s->count||!id)return NULL;
    *id=s->rows[i].target_id;return s->rows[i].target;
}

bool pgy_nominal_layer_value(const PgyNominalLayerSnapshot *s,
    const ASTNode *zone,const ASTNode *field,PgyNominalLayerValue *value) {
    if(!s||!s->sealed||!zone||!field||!value)return false;
    const NominalLayerRow *found=NULL;
    for(size_t i=0;i<s->count;i++) {
        const NominalLayerRow *r=&s->rows[i];
        if(r->zone==zone&&r->field==field) {
            if(found||!row_current(r))return false;
            found=r;
        }
    }
    if(!found)return false;
    *value=(PgyNominalLayerValue){.field_id=found->field_id,.target_id=found->target_id,
        .name=found->name,.type_name=found->type_name,.pool=found->pool,
        .relation=found->relation,.capacity=found->capacity};
    return true;
}
