cmake_minimum_required(VERSION 3.20)

project(lvgl_sim C)

# ---------------------------------------------------------------------------
# LVGL v8 PC 模拟器
#
# 官方工程原本是 Makefile + GCC（Linux / MSYS2）方案，这里改成 CMake，
# 让 Windows 上装了 Visual Studio 的人不用再装一套 MinGW 就能编译。
# ---------------------------------------------------------------------------

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "" FORCE)
endif()

set(SIM_ROOT "${CMAKE_CURRENT_SOURCE_DIR}")

# ---------------------------------------------------------------------------
# SDL2：用官方预编译的 VC 开发包，省掉自己编译
#   下载地址 https://www.libsdl.org/release/SDL2-devel-2.32.10-VC.zip
#   解压到 third_party/SDL2-2.32.10
# ---------------------------------------------------------------------------
set(SDL2_ROOT "${SIM_ROOT}/third_party/SDL2-2.32.10")

find_path(SDL2_INCLUDE_DIR
    NAMES SDL.h
    PATHS "${SDL2_ROOT}/include"
    NO_DEFAULT_PATH
    NO_CMAKE_FIND_ROOT_PATH)

find_library(SDL2_LIBRARY
    NAMES SDL2
    PATHS "${SDL2_ROOT}/lib/x64"
    NO_DEFAULT_PATH
    NO_CMAKE_FIND_ROOT_PATH)

if(NOT SDL2_INCLUDE_DIR OR NOT SDL2_LIBRARY)
    message(FATAL_ERROR
        "找不到 SDL2 开发包。\n"
        "请下载 https://www.libsdl.org/release/SDL2-devel-2.32.10-VC.zip\n"
        "解压后保证存在：\n"
        "  ${SDL2_ROOT}/include/SDL.h\n"
        "  ${SDL2_ROOT}/lib/x64/SDL2.lib")
endif()

message(STATUS "SDL2 include : ${SDL2_INCLUDE_DIR}")
message(STATUS "SDL2 library : ${SDL2_LIBRARY}")

# ---------------------------------------------------------------------------
# 源文件
#
# 只收 lvgl/src 和 lvgl/demos/widgets —— 官方 Makefile 是把整个目录树
# 的 .c 全扫进来再靠 LV_USE_xxx 宏屏蔽，那样会把 examples 也编进去，
# 拖慢编译还容易撞重复符号。
# ---------------------------------------------------------------------------
file(GLOB_RECURSE LVGL_CORE  "${SIM_ROOT}/lvgl/src/*.c")
file(GLOB_RECURSE LVGL_DEMOS "${SIM_ROOT}/lvgl/demos/widgets/*.c")
file(GLOB        LV_DRIVERS  "${SIM_ROOT}/lv_drivers/sdl/*.c")
file(GLOB        SIM_MAIN    "${SIM_ROOT}/main/src/*.c")
file(GLOB        SIM_UI      "${SIM_ROOT}/ui/*.c")

add_executable(lvgl_sim
    ${LVGL_CORE}
    ${LVGL_DEMOS}
    ${LV_DRIVERS}
    ${SIM_MAIN}
    ${SIM_UI}
    "${SIM_ROOT}/compat/src/pthread_compat.c"
)

target_include_directories(lvgl_sim PRIVATE
    "${SIM_ROOT}/compat/include"   # 必须排在前面，让 pthread.h / unistd.h 优先命中
    "${SIM_ROOT}"                  # lv_conf.h、lv_drv_conf.h、"lvgl/lvgl.h"
    "${SIM_ROOT}/lvgl"
    "${SIM_ROOT}/ui"               # 自己的界面文件
    "${SDL2_INCLUDE_DIR}"
)

target_compile_definitions(lvgl_sim PRIVATE
    SIMULATOR=1
    LV_BUILD_TEST=0
    USE_SDL=1
    LV_USE_DEMO_WIDGETS=1          # 不改 lv_conf.h，避免污染将来移植到板子的配置
    _CRT_SECURE_NO_WARNINGS
)

target_compile_options(lvgl_sim PRIVATE
    /utf-8            # 源码里带中文注释，不指定会按 GBK 解析导致告警
    /W1               # LVGL 自身在 MSVC 下有不少 C5287 之类的小告警，压低噪音
)

# ---------------------------------------------------------------------------
# 为什么要把 SDL2.lib 复制到 build 目录再用 /LIBPATH:. 链接？
#
# 因为工程路径里带中文。cl.exe 能吃 UTF-8 路径，
# 但 link.exe 读参数时按系统 ANSI 代码页（GBK）解析，绝对路径里的中文会被
# 拆成乱码，报 LNK1181「无法打开输入文件」。
# 把 .lib 放到 build 目录、用相对路径 "." 引用，链接器的输入里就不含中文了。
# ---------------------------------------------------------------------------
file(COPY "${SDL2_LIBRARY}" DESTINATION "${CMAKE_BINARY_DIR}")

target_link_directories(lvgl_sim PRIVATE ".")
target_link_options(lvgl_sim PRIVATE "/LIBPATH:.")
target_link_libraries(lvgl_sim PRIVATE SDL2)

# 把 SDL2.dll 拷到 exe 旁边，否则双击运行会报找不到 SDL2.dll
add_custom_command(TARGET lvgl_sim POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        "${SDL2_ROOT}/lib/x64/SDL2.dll"
        "$<TARGET_FILE_DIR:lvgl_sim>"
    COMMENT "复制 SDL2.dll 到输出目录")

set_target_properties(lvgl_sim PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${SIM_ROOT}/build/bin")

# ---------------------------------------------------------------------------
# 注意：这里刻意不按真机 64KB 限制 LV_MEM_SIZE。
# 模拟器的作用是把界面调好看，内存约束请在移植到 F103 时另配一份 lv_conf.h。
# ---------------------------------------------------------------------------
