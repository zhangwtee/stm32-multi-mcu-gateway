/*
 * MSVC 兼容层：pthread 实现
 *
 * 用 _beginthreadex 而不是 CreateThread —— _beginthreadex 会为线程初始化
 * CRT 的每线程数据（errno、strtok 的缓冲区等），CreateThread 不会，
 * 混用 CRT 时容易出诡异问题。
 */
#include <windows.h>
#include <process.h>
#include <stdlib.h>

#include "pthread.h"

typedef struct {
    void * (* fn)(void *);
    void * arg;
} thread_wrap_t;

static unsigned __stdcall thread_trampoline(void * p)
{
    thread_wrap_t w = *(thread_wrap_t *)p;
    free(p);
    w.fn(w.arg);
    return 0;
}

int pthread_create(pthread_t * t, const void * attr, void * (* fn)(void *), void * arg)
{
    thread_wrap_t * w;
    uintptr_t handle;

    (void)attr;

    if(t == NULL || fn == NULL) return -1;

    w = (thread_wrap_t *)malloc(sizeof(*w));
    if(w == NULL) return -1;

    w->fn  = fn;
    w->arg = arg;

    handle = _beginthreadex(NULL, 0, thread_trampoline, w, 0, NULL);
    if(handle == 0) {
        free(w);
        return -1;
    }

    *t = (pthread_t)handle;
    return 0;
}

int pthread_join(pthread_t t, void ** ret)
{
    if(t != NULL) {
        WaitForSingleObject((HANDLE)t, INFINITE);
        CloseHandle((HANDLE)t);
    }
    if(ret != NULL) *ret = NULL;
    return 0;
}
