# rexgpu-regpu: Fable II's ReGPU plugin (loaded by --gpu_plugin=regpu).
# ReGPU's rexglue-driver branch (thirdparty/ReGPU) behind ReXGlue's GPU plugin
# interface (rex/system/gpu_plugin.h, ABI 1). Builds with the same toolchain as the
# SDK; staged next to the fable_2 exe by rexglue_setup_target (GPU_PLUGINS regpu).
cmake_minimum_required(VERSION 3.25)
project(rexgpu_regpu CXX)

# Top-level source dir of the whole repo in both contexts (add_subdirectory from the game
# build and standalone).
get_filename_component(REPO_ROOT "${CMAKE_CURRENT_LIST_DIR}/.." ABSOLUTE)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# ReGPU builds against ReXGlue's headers (REGPU_GUEST_ABI=rexglue: no Vd* exports, no
# XenonRecomp output needed) and ReXGlue's PPCContext. The ReXGlue SDK is the in-tree
# submodule, exactly the tree the game builds against.
set(REGPU_GUEST_ABI rexglue)
set(REGPU_REXGLUE_DIR "${REPO_ROOT}/thirdparty/rexglue-sdk" CACHE PATH "ReXGlue SDK source (headers, SIMDe)")
# The FSR 1 shader headers (vendored subset of the FidelityFX SDK, thirdparty/fidelityfx).
set(REGPU_FFX "${REPO_ROOT}/thirdparty/fidelityfx" CACHE PATH "FidelityFX FSR 1 headers")
if(NOT TARGET rex::runtime)
    find_package(rexglue CONFIG REQUIRED)
endif()

add_subdirectory("${REPO_ROOT}/thirdparty/ReGPU" regpu)

add_library(rexgpu-regpu SHARED
    src/plugin_main.cpp
    src/fable2_graphics_system.cpp
    src/debug_overlay.cpp
    src/stack_dump.cpp)
target_link_libraries(rexgpu-regpu PRIVATE regpu rex::runtime dbghelp shell32)
# ReGPU's microcode and texture decoders (the shader search, the boot screen's art).
target_include_directories(rexgpu-regpu PRIVATE "${REPO_ROOT}/thirdparty/ReGPU/src")
# The plugin's per-config DLL name must match rexruntime's REXGLUE_BUILD_CONFIG (the
# loader builds the filename from it).
target_compile_definitions(rexgpu-regpu PRIVATE REXGLUE_BUILD_CONFIG="$<CONFIG>")
# Match the SDK's per-config DLL naming (Debug -> rexgpu-regpud.dll).
set_target_properties(rexgpu-regpu PROPERTIES DEBUG_POSTFIX "d")

