cmake_minimum_required(VERSION 3.20)
project(StarLove LANGUAGES C CXX ASM_MASM)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_C_STANDARD 11)

set(CMAKE_RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")
foreach(cfg DEBUG RELEASE RELWITHDEBINFO MINSIZEREL)
    set(CMAKE_RUNTIME_OUTPUT_DIRECTORY_${cfg} "${CMAKE_BINARY_DIR}/bin")
endforeach()

if (MSVC)
    # 启用 UTF-8 源码编码、高警告等级、控制流防护 (/guard:cf) 与外部汇编桩
    add_compile_options($<$<COMPILE_LANGUAGE:CXX>:/utf-8> $<$<COMPILE_LANGUAGE:CXX>:/W4> $<$<COMPILE_LANGUAGE:CXX>:/guard:cf>)
    add_compile_options($<$<COMPILE_LANGUAGE:C>:/utf-8> $<$<COMPILE_LANGUAGE:C>:/W3> $<$<COMPILE_LANGUAGE:C>:/guard:cf>)
    add_link_options(/guard:cf)
    add_compile_definitions(STAR_HV_USE_EXTERNAL_ASM NOMINMAX WIN32_LEAN_AND_MEAN _CRT_SECURE_NO_WARNINGS)
endif()

# Dear ImGui 静态库（Win32 + DirectX 11）
add_library(imgui STATIC
    third_party/imgui/imgui.cpp
    third_party/imgui/imgui_draw.cpp
    third_party/imgui/imgui_tables.cpp
    third_party/imgui/imgui_widgets.cpp
    third_party/imgui/backends/imgui_impl_win32.cpp
    third_party/imgui/backends/imgui_impl_dx11.cpp
)
target_include_directories(imgui PUBLIC
    third_party/imgui
    third_party/imgui/backends
)
if (MSVC)
    target_compile_options(imgui PRIVATE /W0)
endif()

# 核心通用模块库（Core + Game + Dumper + Config + Input）
add_library(star_core STATIC
    sdk/star_vmmcall.asm
    src/core/hv_session.cpp
    src/core/cr3_resolver.cpp
    src/core/memory.cpp
    src/core/process_watcher.cpp
    src/game/offsets.cpp
    src/game/ballistics.cpp
    src/game/studio_hdr.cpp
    src/game/matrix_estimator.cpp
    src/game/entity_scanner.cpp
    src/input/star_mouse.cpp
    src/input/hotkey_manager.cpp
    src/dumper/pattern_scanner.cpp
    src/dumper/offset_dumper.cpp
    src/dumper/pe_dumper.cpp
    src/config/app_config.cpp
)
target_include_directories(star_core PUBLIC
    src
    sdk
    third_party
)

# 主程序：全功能 Base + ImGui 透明覆盖层 + 自瞄/扳机/雷达/ESP/Dumper UI
add_executable(StarBase
    src/main.cpp
    src/features/esp_renderer.cpp
    src/features/radar.cpp
    src/features/aim_curves.cpp
    src/features/humanizer.cpp
    src/features/aimbot.cpp
    src/features/triggerbot.cpp
    src/ui/theme.cpp
    src/ui/ui_widgets.cpp
    src/ui/overlay_window.cpp
    src/ui/menu_ui.cpp
)
target_link_libraries(StarBase PRIVATE
    star_core
    imgui
    d3d11
    dxgi
    d3dcompiler
    dwmapi
    winmm
)

# 独立命令行工具：偏移与 PE 镜像 Dumper
add_executable(StarDumper
    tools/dumper_cli.cpp
)
target_link_libraries(StarDumper PRIVATE star_core)

# SDK ABI 校验测试程序
add_executable(StarVerifyAbi
    sdk/verify_abi.c
)
target_include_directories(StarVerifyAbi PRIVATE sdk)
if (MSVC)
    target_sources(StarVerifyAbi PRIVATE sdk/star_vmmcall.asm)
    target_compile_options(StarVerifyAbi PRIVATE /W3)
endif()
