// rexgpu-regpu.dll: loaded by ReXGlue's LoadGpuPlugin("regpu") (--gpu_plugin=regpu).
//
// Fable II's ReGPU plugin: ReGPU (the Xbox 360 GPU for ReXGlue ports) behind the
// ReXGlue GPU plugin interface. Keeps the interface and Host plumbing from the
// Glue2GPU reference plugin and the ReGPU rexglue-driver branch; the FH1-specific
// parts of the reference (effect-file shader scanning, the boot screen, FH1's
// shadow-pass HLSL rewrites, graphics-menu hooks) are deliberately absent: Fable 2
// starts with ReGPU's console-accurate defaults.
#include <string_view>

#include <rex/system/gpu_plugin.h>

#include "fable2_graphics_system.h"

extern "C" REX_GPU_PLUGIN_EXPORT uint32_t rex_gpu_abi_version(void)
{
    return rex::system::kGpuPluginAbiVersion;
}

extern "C" REX_GPU_PLUGIN_EXPORT rex::system::IGraphicsSystem* rex_gpu_create(
    uint32_t abi_version, const rex::system::GpuCreateInfo* info)
{
    if (abi_version != rex::system::kGpuPluginAbiVersion || !info ||
        info->struct_size < sizeof(rex::system::GpuCreateInfo))
        return nullptr;
    // ReGPU is Direct3D 12 only.
    std::string_view backend = info->backend ? info->backend : "any";
    if (backend != "any" && backend != "d3d12")
        return nullptr;
    return new fable2::gpuplugin::Fable2GraphicsSystem();
}
