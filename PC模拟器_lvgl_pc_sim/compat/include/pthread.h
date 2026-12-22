/*
 * MSVC 兼容层：pthread.h
 *
 * 官方 lv_port_pc_vscode 假设你在 Linux / MSYS2 下编译，main.c 直接用了
 * pthread_create / pthread_join。MSVC 没有 pthread，这里用 Win32 线程做一层薄封装，
 * 好处是 main.c 一行都不用改，将来 git pull 更新示例也不会冲突。
 */
#ifndef LV_COMPAT_PTHREAD_H
#define LV_COMPAT_PTHREAD_H

#ifdef _WIN32

#include <windows.h>

typedef HANDLE pthread_t;
typedef void * pthread_attr_t;

#ifdef __cplusplus
extern "C" {
#endif

int pthread_create(pthread_t * t, const void * attr, void * (* fn)(void *), void * arg);
int pthread_join(pthread_t t, void ** ret);

#ifdef __cplusplus
}
#endif

#endif /* _WIN32 */
#endif /* LV_COMPAT_PTHREAD_H */
