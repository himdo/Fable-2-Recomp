// rexgpu-regpu against ReXGlue's own runtime (rexglue-driver branch of ReGPU).
// Fable II's plugin: the interface and Host plumbing of the Glue2GPU reference plugin,
// with the Forza-Horizon-specific hooks removed. The game starts on ReGPU's
// console-accurate defaults; a shader or draw quirk found with Fable II goes here,
// the same way FH1's quirks went into Glue2GPU's plugin.
#include "debug_overlay.h"
#include "fable2_graphics_system.h"
#include "stack_dump.h"

#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <mutex>
#include <thread>
#include <vector>

#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <shellapi.h> // CommandLineToArgvW

#include <rex/ppc/context.h>
#include <rex/cvar.h>
#include <rex/runtime.h>
#include <rex/ui/window.h>
#include <rex/kernel/xboxkrnl/video.h>
#include <rex/logging.h>
#include <rex/system/function_dispatcher.h>
#include <rex/system/kernel_state.h>
#include <rex/system/mmio_handler.h>
#include <rex/system/thread_state.h>
#include <rex/system/xmemory.h>
#include <rex/system/xthread.h>
#include <rex/system/xvideo.h>

#include <regpu/driver.h>
#include <regpu/regpu.h>

namespace fable2::gpuplugin
{
namespace
{
constexpr uint32_t kRegisterBase = 0x7FC80000;

// ReGPU's Host takes plain function pointers, so its callbacks reach ReXGlue through these.
rex::memory::Memory* g_memory = nullptr;
rex::runtime::FunctionDispatcher* g_dispatcher = nullptr;
rex::system::KernelState* g_kernel = nullptr;

// ReGPU's threads (vblank interrupt, command processor) are guest threads: they need a
// PPCContext, and the interrupt one calls the title's callback on it.
std::mutex g_threadsMutex;
std::vector<rex::system::object_ref<rex::system::XHostThread>> g_threads;

std::atomic<bool> g_running{ false };

// The game window's title: ReGPU presents into ReXGlue's own window (config.hostWindow), whose
// title the launcher owns, so the plain windowTitle in the config is only a fallback.

// "--name=value" from the command line ("" when absent).
std::string StartingFlag(const char* name)
{
    int argc = 0;
    LPWSTR* argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    std::string value;
    const std::wstring prefix = L"--" + std::wstring(name, name + strlen(name)) + L"=";
    for (int i = 1; argv && i < argc; i++)
        if (std::wstring_view(argv[i]).rfind(prefix, 0) == 0)
            for (const wchar_t* p = argv[i] + prefix.size(); *p; p++)
                value += char(*p);
    LocalFree(argv);
    return value;
}

// The kernel's exported PPC wrappers, for the two guest-side allocators the plugin needs.
// Called directly with a fabricated context (the wrappers only read r3..r8 and write r3).
extern "C" void __imp__ExAllocatePoolTypeWithTag(PPCContext& ctx, uint8_t* base);
extern "C" void __imp__MmAllocatePhysicalMemoryEx(PPCContext& ctx, uint8_t* base);

uint32_t Alloc(bool physical, uint32_t size, uint32_t)
{
    PPCContext ctx{};
    if (!physical)
    {
        // ExAllocatePoolTypeWithTag(size, tag, zero): the kernel's own virtual heap allocator,
        // the same one the guest uses. (Larger than 0xFD8 bytes, which is all the plugin needs.)
        ctx.r3.u32 = size;
        ctx.r4.u32 = 0x656E6F4E; // 'None'
        ctx.r5.u32 = 0;          // zero: leave the pages alone
        __imp__ExAllocatePoolTypeWithTag(ctx, g_memory->virtual_membase());
        const uint32_t address = ctx.r3.u32;
        if (!address)
            REXLOG_ERROR("regpu: virtual alloc of {:#x} bytes failed", size);
        return address;
    }
    // MmAllocatePhysicalMemoryEx(flags, region_size, protect_bits, min, max, alignment): the
    // physical heap at 0xA0000000, for the GPU's zero-copy reads.
    ctx.r3.u32 = 0;                  // flags
    ctx.r4.u32 = size;               // region_size
    ctx.r5.u32 = 0x00000004;         // protect_bits: X_PAGE_READWRITE
    ctx.r6.u32 = 0;                  // min_addr_range
    ctx.r7.u32 = 0xFFFFFFFFu;        // max_addr_range
    ctx.r8.u32 = 0;                  // alignment: page-size rounded by the kernel
    __imp__MmAllocatePhysicalMemoryEx(ctx, g_memory->virtual_membase());
    const uint32_t address = ctx.r3.u32;
    if (!address)
        REXLOG_ERROR("regpu: physical alloc of {:#x} bytes failed", size);
    else
        REXLOG_INFO("regpu: physical alloc {:#x} bytes at {:08X}", size, address);
    return address;
}

void CreateThread(const char* name, void (*body)(PPCContext&))
{
    auto* thread = new rex::system::XHostThread(g_kernel, 128 * 1024, 0, [body]() {
        body(*rex::system::XThread::GetCurrentThread()->thread_state()->context());
        return 0;
    });
    thread->set_name(name);
    thread->Create();
    std::lock_guard lock(g_threadsMutex);
    g_threads.emplace_back(thread);
}

uint32_t CurrentPcr()
{
    return rex::system::XThread::GetCurrentThread()->pcr_ptr();
}

// ReGPU sets r3/r4 (source, user data) and calls this between interruptLockAcquire/Release.
// ExecuteInterrupt takes the dispatcher's global lock and sets the arguments itself, so the
// lock hooks are empty. ReGPU writes the PCR's CurrentCpu itself; ReXGlue's own dispatch calls
// XThread::SetActiveCpu (SPIKE.md, open question 4).
void GuestCall(PPCContext& ctx, uint32_t address)
{
    auto* thread = rex::system::XThread::GetCurrentThread();
    uint64_t args[] = { ctx.r3.u64, ctx.r4.u64 };
    g_dispatcher->ExecuteInterrupt(thread->thread_state(), address, args, 2);
}

void InterruptLockAcquire(int) {}
void InterruptLockRelease() {}

// ReXGlue's VdQueryVideoMode reports the refresh rate the title paces itself by (Fable 2:
// 60 Hz), so ReGPU's vblank follows it, as ReXGlue's own vsync thread does.
void RefreshRateLoop()
{
    while (g_running)
    {
        rex::system::X_VIDEO_MODE mode;
        rex::kernel::xboxkrnl::VdQueryVideoMode(&mode);
        regpu::driver::SetRefreshRate(std::max(1.0, double(float(mode.refresh_rate))));
        std::this_thread::sleep_for(std::chrono::milliseconds(250));
    }
}

} // namespace

Fable2GraphicsSystem::~Fable2GraphicsSystem() { Shutdown(); }

X_STATUS Fable2GraphicsSystem::SetupPresentation(rex::ui::WindowedAppContext*)
{
    // ReGPU creates its window and device in regpu::Start(), which needs Host filled, so the real
    // work waits for SetupGuestGpu.
    presentation_ = true;
    return X_STATUS_SUCCESS;
}

void Fable2GraphicsSystem::FillHost()
{
    regpu::Host& host = regpu::GetHost();
    host.base = g_memory->virtual_membase();
    // ReXGlue keeps one 4.5 GB file mapping for all of guest memory (physical at file offset
    // 0x100000000) and doesn't expose its handle, so ReGPU opens the 0xA0000000 view by address
    // (OpenExistingHeapFromAddress1), or falls back to copying.
    host.physicalSection = nullptr;
    host.alloc = Alloc;
    host.createThread = CreateThread;
    host.currentPcr = CurrentPcr;
    host.guestCall = GuestCall;
    host.interruptLockAcquire = InterruptLockAcquire;
    host.interruptLockRelease = InterruptLockRelease;
    host.logThreadStacks = LogThreadStacks;
    // F3 debug overlay: the frame timing (shared perf registry, the same one the
    // SDK's F3 overlay reads) and the overlay itself, drawn over the frame.
    host.onSwap = OnFrameDone;
    host.overlayLines = OverlayLines;
}

X_STATUS Fable2GraphicsSystem::SetupGuestGpu(rex::runtime::FunctionDispatcher* dispatcher,
                                             rex::system::KernelState* kernel_state)
{
    g_dispatcher = dispatcher;
    g_memory = dispatcher->memory();
    g_kernel = kernel_state;
    FillHost();

    regpu::Config& config = regpu::GetConfig();

    // The launcher's output size and the guest's draw-resolution scale (1-4): the scene renders
    // at the scale's size (1280x720 per scale), like ReXGlue's own renderer.
    // The launcher writes the output size to fable_2.toml (window_width/window_height):
    // read the cvars, not the command line (which the launcher never sets). A --window_width
    // command-line flag still overrides, and REGPU_RES wins over both.
    const std::string flagW = StartingFlag("window_width"), flagH = StartingFlag("window_height");
    const std::string cvarW = rex::cvar::GetFlagByName("window_width");
    const std::string cvarH = rex::cvar::GetFlagByName("window_height");
    uint32_t width = flagW.empty() ? (cvarW.empty() ? 1280 : std::atoi(cvarW.c_str())) : std::atoi(flagW.c_str());
    uint32_t height = flagH.empty() ? (cvarH.empty() ? 720 : std::atoi(cvarH.c_str())) : std::atoi(flagH.c_str());
    const int scale = std::max(1, std::atoi(rex::cvar::GetFlagByName("resolution_scale").c_str()));
    if (scale > 1)
    {
        width = std::max(width, 1280u * uint32_t(scale));
        height = std::max(height, 720u * uint32_t(scale));
    }
    config.width = width;
    config.height = height;
    REXLOG_INFO("regpu: size {:#x}x{:#x} (scale x{:d})", config.width, config.height, scale);
    // REGPU_RES=WxH overrides the size.
    if (const char* res = std::getenv("REGPU_RES"))
        std::sscanf(res, "%ux%u", &config.width, &config.height);

    // Anti-aliasing: the setup guide uses 4x (the renderer supports 1/2/4/8 and falls
    // back to the highest the device supports). The game's own mode is 2x; 4x edges
    // still look better on this 1280x720 scene.
    config.msaa = 4;

    // The launcher's vsync setting (false outside windowed with the guest pacing itself).
    config.vsync = rex::cvar::GetFlagByName("vsync") == "true";
    // Frame cap: the guest's own limiter (frame_limit, 0-60) wins; otherwise host_frame_limit,
    // otherwise ReGPU's default (60).
    const std::string frameLimit = rex::cvar::GetFlagByName("frame_limit");
    const std::string hostFrameLimit = rex::cvar::GetFlagByName("host_frame_limit");
    const int fps = frameLimit.empty() ? std::atoi(hostFrameLimit.c_str()) : std::atoi(frameLimit.c_str());
    if (fps > 0)
        config.maxFps = std::max(30, fps);

    // Texture filtering: the launcher's anisotropic_override (-1 the guest's default, 1-5 = 1x-16x).
    const int aniso = std::atoi(rex::cvar::GetFlagByName("anisotropic_override").c_str());
    regpu::SetAnisotropy(aniso <= 0 ? aniso : 1 << (aniso - 1));

    config.windowTitle = L"Fable II";

    // ReXGlue has already opened its game window (and keeps its input, focus, closing and
    // fullscreen handling on it); ReGPU presents there instead of opening a second one, which
    // left ReXGlue's black and empty. REGPU_OWN_WINDOW=1: ReGPU's own window.
    if (!std::getenv("REGPU_OWN_WINDOW"))
        if (auto* runtime = rex::Runtime::instance(); runtime && runtime->display_window())
            config.hostWindow = runtime->display_window()->GetNativeWindowHandle();

    // Cache root: ReXGlue calls InitializeShaderStorage after this, so the root comes from its
    // setting. ReGPU's shader/pipeline caches go under <cache_root>/regpu.
    if (cacheRoot_.empty())
        if (const std::string root = rex::cvar::GetFlagByName("cache_root"); !root.empty())
            cacheRoot_ = root;
    if (!cacheRoot_.empty())
        config.userDir = cacheRoot_ / "regpu";

    // ReXGlue maps the register file at 0x7FC80000 as an MMIO range of its memory.
    g_memory->AddVirtualMappedRange(
        kRegisterBase, 0xFFFF0000, 0x0000FFFF, this,
        reinterpret_cast<rex::runtime::MMIOReadCallback>(ReadRegisterThunk),
        reinterpret_cast<rex::runtime::MMIOWriteCallback>(WriteRegisterThunk));

    // REGPU_TEXTURE_GAMMA, if set, makes gamma-signed fetches and gamma-encoding resolves of
    // k_8_8_8_8_GAMMA surfaces decode correctly. Off by default for this port; the shader
    // behaviour is ReGPU's console-accurate default.
    // (Left to the environment: REGPU_TEXTURE_GAMMA=1, REGPU_RESOLVE_GAMMA=1.)

    regpu::Start();
    started_ = true;
    g_running = true;
    std::thread(RefreshRateLoop).detach();
    return X_STATUS_SUCCESS;
}

uint32_t Fable2GraphicsSystem::ReadRegisterThunk(void*, Fable2GraphicsSystem*, uint32_t addr)
{
    return regpu::driver::ReadRegister((addr & 0xFFFF) >> 2);
}

void Fable2GraphicsSystem::WriteRegisterThunk(void*, Fable2GraphicsSystem*, uint32_t addr,
                                              uint32_t value)
{
    regpu::driver::WriteRegister((addr & 0xFFFF) >> 2, value);
}

void Fable2GraphicsSystem::SetInterruptCallback(uint32_t callback, uint32_t user_data)
{
    regpu::driver::SetInterruptCallback(callback, user_data);
}

void Fable2GraphicsSystem::InitializeRingBuffer(uint32_t ptr, uint32_t size_log2)
{
    regpu::driver::InitializeRingBuffer(ptr, size_log2);
}

void Fable2GraphicsSystem::EnableReadPointerWriteBack(uint32_t ptr, uint32_t block_size_log2)
{
    regpu::driver::EnableReadPointerWriteBack(ptr, block_size_log2);
}

void Fable2GraphicsSystem::InitializeShaderStorage(const std::filesystem::path& cache_root,
                                                   uint32_t, bool)
{
    cacheRoot_ = cache_root;
}

void Fable2GraphicsSystem::Shutdown()
{
    if (!started_)
        return;
    started_ = false;
    g_running = false;
    regpu::SaveCaches();
    // ReGPU has no Stop(); its threads run until process exit.
}
} // namespace fable2::gpuplugin
