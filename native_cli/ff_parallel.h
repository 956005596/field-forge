#ifndef FF_PARALLEL_H
#define FF_PARALLEL_H

#include <stdlib.h>
#ifdef _WIN32
#include <windows.h>
#else
#include <unistd.h>
#endif
#ifdef __APPLE__
#include <pthread/qos.h>
#endif

// Keep CPU load low by default (2 workers on E-cores when available).
// CLI callers can opt into higher concurrency via FF_THREADS=1..10.
static inline int ff_thread_budget(int requested) {
    long limit = 2;
    const char* env = getenv("FF_THREADS");
    if (env && *env) {
        char* end;
        long n = strtol(env,&end,10);
        if (*end == '\0' && n >= 1 && n <= 10) limit = n;
    }
#ifdef _WIN32
    long hardware = (long)GetActiveProcessorCount(ALL_PROCESSOR_GROUPS);
#else
    long hardware = sysconf(_SC_NPROCESSORS_ONLN);
#endif
    if (hardware > 0 && hardware < limit) limit = hardware;
    if (requested < 1) return 1;
    return requested < limit ? requested : (int)limit;
}

static inline void ff_apply_low_cpu_qos(void) {
#ifdef __APPLE__
    const char* qos = getenv("FF_QOS");
    if (qos && qos[0] == 'h') return;
    pthread_set_qos_class_self_np(QOS_CLASS_UTILITY, 0);
#endif
}
#endif
