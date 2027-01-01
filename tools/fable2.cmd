@echo off
rem ===========================================================================
rem Fable 2 launcher - picks the GPU backend before launching fable_2.exe.
rem
rem   fable2.cmd            D3D12
rem   fable2.cmd vulkan     Vulkan
rem
rem Both drivers (rexgpu-xenos-d3d12.dll, rexgpu-xenos-vulkan.dll) sit next to
rem fable_2.exe: "xenos" picks D3D12, "xenos-vulkan" picks Vulkan.
rem ===========================================================================
setlocal
cd /d "%~dp0"
set "MODE=d3d12"
if /i "%~1"=="vulkan" set "MODE=vulkan"

if /i "%MODE%"=="vulkan" (
    if not exist "rexgpu-xenos-vulkan.dll" (
        echo Error: rexgpu-xenos-vulkan.dll not found next to fable_2.exe. 1>&2
        exit /b 1
    )
    "fable_2.exe" --gpu_plugin=xenos-vulkan
) else (
    "fable_2.exe" --gpu_plugin=xenos
)
endlocal
