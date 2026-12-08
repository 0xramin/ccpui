#ifndef CP_PARALLEL_POOL_H
#define CP_PARALLEL_POOL_H
#include <stddef.h>
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
typedef void (*cp_parallel_fn)(size_t index,unsigned worker_slot,void *ctx);
typedef struct {unsigned objects;uint64_t creations;} cp_parallel_stats;
unsigned cp_parallel_run(unsigned max_workers,size_t task_count,cp_parallel_fn fn,void *ctx);
cp_parallel_stats cp_parallel_get_stats(void);
void cp_parallel_trim(void);
#ifdef __cplusplus
}
#endif
#endif
