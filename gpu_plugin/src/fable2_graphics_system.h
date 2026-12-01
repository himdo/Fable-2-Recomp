#pragma once
// rexgpu-regpu: ReGPU behind ReXGlue's GPU plugin interface (rex/system/gpu_plugin.h, ABI 1).
// Fable II's instance of the Glue2GPU design: ReXGlue fills the Vd* video exports, this is the
// GPU they reach, with no game-specific hooks beyond the host plumbing.
#include <filesystem>

#include <rex/system/interfaces/graphics.h>

namespace fable2::gpuplugin
{
using rex::X_STATUS;

class Fable2GraphicsSystem final : public rex::system::IGraphicsSystem
{
public:
    Fable2GraphicsSystem() = default;
    ~Fable2GraphicsSystem() override;

    X_STATUS SetupPresentation(rex::ui::WindowedAppContext* app_context) override;
    X_STATUS SetupGuestGpu(rex::runtime::FunctionDispatcher* dispatcher,
                          rex::system::KernelState* kernel_state) override;
    bool has_presentation() const override { return presentation_; }

    void SetInterruptCallback(uint32_t callback, uint32_t user_data) override;
    void InitializeRingBuffer(uint32_t ptr, uint32_t size_log2) override;
    void EnableReadPointerWriteBack(uint32_t ptr, uint32_t block_size_log2) override;
    void InitializeShaderStorage(const std::filesystem::path& cache_root, uint32_t title_id,
                                 bool blocking) override;
    void Shutdown() override;

private:
    static uint32_t ReadRegisterThunk(void* ppc_context, Fable2GraphicsSystem* self, uint32_t addr);
    static void WriteRegisterThunk(void* ppc_context, Fable2GraphicsSystem* self, uint32_t addr,
                                   uint32_t value);

    void FillHost();

    bool presentation_ = false;
    bool started_ = false;
    std::filesystem::path cacheRoot_;
};
} // namespace fable2::gpuplugin
