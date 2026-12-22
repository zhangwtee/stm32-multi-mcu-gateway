/*
 * MSVC 兼容层：unistd.h
 *
 * main.c 里的 usleep(5 * 1000) 用 Win32 的 Sleep 顶上（参数是微秒，Sleep 收毫秒）。
 */
#ifndef LV_COMPAT_UNISTD_H
#define LV_COMPAT_UNISTD_H

#ifdef _WIN32

#include <windows.h>

#ifndef usleep
#define usleep(us) Sleep((DWORD)((us) / 1000U))
#endif

#endif /* _WIN32 */
#endif /* LV_COMPAT_UNISTD_H */
