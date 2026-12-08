/* Dedicated bounded row-band worker pool inspired by CPUI parallel.rs. */
#include "parallel_pool.h"
#include <stdbool.h>
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>

enum {CP_PARALLEL_MAX_HELPERS=15,CP_PARALLEL_STACK_BYTES=256*1024};

static struct {
    SRWLOCK gate;
    SRWLOCK lock;
    CONDITION_VARIABLE wake_cv;
    CONDITION_VARIABLE idle_cv;
    HANDLE threads[CP_PARALLEL_MAX_HELPERS];
    unsigned count,target_helpers,active_helpers;
    volatile LONG next;
    uint64_t serial;
    bool job_active,stopping;
    cp_parallel_fn fn;
    void *ctx;
    size_t task_count;
} pool={SRWLOCK_INIT,SRWLOCK_INIT,CONDITION_VARIABLE_INIT,CONDITION_VARIABLE_INIT};

static volatile LONG pool_objects;
static volatile LONG64 pool_creations;

static DWORD WINAPI worker_main(void *arg){
    unsigned slot=(unsigned)(uintptr_t)arg;
    uint64_t seen=0;
    for(;;){
        cp_parallel_fn fn=NULL;
        void *ctx=NULL;
        size_t count=0;
        AcquireSRWLockExclusive(&pool.lock);
        while(!pool.stopping&&!(pool.job_active&&pool.serial!=seen&&slot<=pool.target_helpers)){
            SleepConditionVariableSRW(&pool.wake_cv,&pool.lock,INFINITE,0);
        }
        if(pool.stopping){
            ReleaseSRWLockExclusive(&pool.lock);
            return 0;
        }
        seen=pool.serial;
        pool.active_helpers++;
        fn=pool.fn;ctx=pool.ctx;count=pool.task_count;
        ReleaseSRWLockExclusive(&pool.lock);

        for(;;){
            LONG idx=InterlockedIncrement(&pool.next)-1;
            if(idx<0||(size_t)idx>=count)break;
            fn((size_t)idx,slot,ctx);
        }

        AcquireSRWLockExclusive(&pool.lock);
        pool.active_helpers--;
        if(pool.active_helpers==0&&!pool.job_active)WakeAllConditionVariable(&pool.idle_cv);
        ReleaseSRWLockExclusive(&pool.lock);
    }
}

static void run_serial(size_t task_count,cp_parallel_fn fn,void *ctx){
    for(size_t i=0;i<task_count;i++)fn(i,0,ctx);
}

unsigned cp_parallel_run(unsigned max_workers,size_t task_count,cp_parallel_fn fn,void *ctx){
    if(!fn||task_count==0)return 0;
    if(max_workers<=1||task_count<=1){run_serial(task_count,fn,ctx);return 1;}
    unsigned want_helpers=max_workers-1;
    if(want_helpers>CP_PARALLEL_MAX_HELPERS)want_helpers=CP_PARALLEL_MAX_HELPERS;
    if((size_t)want_helpers>task_count-1)want_helpers=(unsigned)(task_count-1);
    if(!want_helpers||!TryAcquireSRWLockExclusive(&pool.gate)){run_serial(task_count,fn,ctx);return 1;}

    while(pool.count<want_helpers){
        unsigned slot=pool.count+1;
        HANDLE h=CreateThread(NULL,CP_PARALLEL_STACK_BYTES,worker_main,(void *)(uintptr_t)slot,STACK_SIZE_PARAM_IS_A_RESERVATION,NULL);
        if(!h)break;
        pool.threads[pool.count++]=h;
        InterlockedIncrement(&pool_objects);
        InterlockedIncrement64(&pool_creations);
    }
    unsigned active_cap=pool.count<want_helpers?pool.count:want_helpers;
    if(active_cap==0){
        ReleaseSRWLockExclusive(&pool.gate);
        run_serial(task_count,fn,ctx);
        return 1;
    }

    AcquireSRWLockExclusive(&pool.lock);
    pool.fn=fn;
    pool.ctx=ctx;
    pool.task_count=task_count;
    pool.target_helpers=active_cap;
    pool.job_active=true;
    pool.serial++;
    InterlockedExchange(&pool.next,0);
    ReleaseSRWLockExclusive(&pool.lock);
    WakeAllConditionVariable(&pool.wake_cv);

    for(;;){
        LONG idx=InterlockedIncrement(&pool.next)-1;
        if(idx<0||(size_t)idx>=task_count)break;
        fn((size_t)idx,0,ctx);
    }

    AcquireSRWLockExclusive(&pool.lock);
    pool.job_active=false;
    while(pool.active_helpers>0){
        SleepConditionVariableSRW(&pool.idle_cv,&pool.lock,INFINITE,0);
    }
    pool.fn=NULL;
    pool.ctx=NULL;
    pool.task_count=0;
    ReleaseSRWLockExclusive(&pool.lock);
    ReleaseSRWLockExclusive(&pool.gate);
    return active_cap+1;
}

cp_parallel_stats cp_parallel_get_stats(void){
    return (cp_parallel_stats){
        (unsigned)InterlockedCompareExchange(&pool_objects,0,0),
        (uint64_t)InterlockedCompareExchange64(&pool_creations,0,0)
    };
}

void cp_parallel_trim(void){
    AcquireSRWLockExclusive(&pool.gate);
    if(pool.count>0){
        AcquireSRWLockExclusive(&pool.lock);
        pool.stopping=true;
        ReleaseSRWLockExclusive(&pool.lock);
        WakeAllConditionVariable(&pool.wake_cv);
        for(unsigned i=0;i<pool.count;i++){
            if(pool.threads[i]){
                WaitForSingleObject(pool.threads[i],INFINITE);
                CloseHandle(pool.threads[i]);
                pool.threads[i]=NULL;
            }
        }
        pool.count=0;
        pool.target_helpers=0;
        pool.active_helpers=0;
        pool.job_active=false;
        pool.stopping=false;
        InterlockedExchange(&pool_objects,0);
    }
    ReleaseSRWLockExclusive(&pool.gate);
}
#else
unsigned cp_parallel_run(unsigned max_workers,size_t task_count,cp_parallel_fn fn,void *ctx){
    (void)max_workers;
    if(!fn||task_count==0)return 0;
    for(size_t i=0;i<task_count;i++)fn(i,0,ctx);
    return 1;
}
cp_parallel_stats cp_parallel_get_stats(void){return (cp_parallel_stats){0,0};}
void cp_parallel_trim(void){}
#endif
