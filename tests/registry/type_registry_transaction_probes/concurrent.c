#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include "type_system.c"
enum { THREADS=4, REPEATS=1000 };
static uint32_t ids[THREADS*REPEATS];
static void *worker(void *opaque){
    unsigned n=*(unsigned*)opaque;
    for(unsigned i=0;i<REPEATS;i++){
        TypeRegistry *r=type_registry_begin();if(!r)return (void*)1;
        ids[n*REPEATS+i]=r->generation;
        if(i && ids[n*REPEATS+i]<=ids[n*REPEATS+i-1])return (void*)2;
        type_registry_end(r);type_registry_destroy(r);
    }
    return NULL;
}
static int compare(const void *a,const void *b){
    uint32_t x=*(const uint32_t*)a,y=*(const uint32_t*)b;return (x>y)-(x<y);
}
static void *last(void *opaque){
    unsigned *ok=(unsigned*)opaque;
    TypeRegistry *r=type_registry_begin();
    if(r){*ok=(r->generation==UINT32_MAX);type_registry_end(r);type_registry_destroy(r);}
    return NULL;
}
int main(void){
    pthread_t th[THREADS];unsigned ix[THREADS];void *result;
    for(unsigned i=0;i<THREADS;i++){ix[i]=i;if(pthread_create(&th[i],NULL,worker,&ix[i]))return 1;}
    for(unsigned i=0;i<THREADS;i++)if(pthread_join(th[i],&result)||result)return 2;
    qsort(ids,THREADS*REPEATS,sizeof(uint32_t),compare);
    for(unsigned i=0;i<THREADS*REPEATS;i++){
        if(ids[i]!=i+1)return 3;
    }
    atomic_store_explicit(&type_registry_generation_clock,UINT32_MAX-1,memory_order_relaxed);
    unsigned ok[2]={0,0};
    if(pthread_create(&th[0],NULL,last,&ok[0])||pthread_create(&th[1],NULL,last,&ok[1]))return 4;
    if(pthread_join(th[0],NULL)||pthread_join(th[1],NULL))return 5;
    if(ok[0]+ok[1]!=1||atomic_load_explicit(&type_registry_generation_clock,memory_order_relaxed)!=UINT32_MAX)return 6;
    printf("CONCURRENT GENERATION PASS 4000 distinct + saturation winner=1\n");
    return 0;
}
