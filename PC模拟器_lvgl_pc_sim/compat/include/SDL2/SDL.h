/*
 * MSVC 兼容层：<SDL2/SDL.h> 转发
 *
 * SDL 官方的 VC 开发包把头文件直接放在 include/ 下（include/SDL.h），
 * 而 lv_port_pc_vscode 里写的是 #include <SDL2/SDL.h>（Linux 发行版的布局）。
 * 这里做一层转发，两个平台写法都能编译。
 */
#ifndef LV_COMPAT_SDL2_SDL_H
#define LV_COMPAT_SDL2_SDL_H

#include <SDL.h>

#endif /* LV_COMPAT_SDL2_SDL_H */
