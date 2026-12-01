#pragma once
// ReGPU's F3 debug overlay: a toggleable readout of the guest frame rate, drawn
// over the presented frame via ReGPU's overlay path (Host::overlayLines).
//
// The overlay shares ReGPU's shader-progress overlay rendering (GDI text into a
// small RGBA8 texture, copied over the top-left corner), and the same
// rex::perf registry the SDK's F3 overlay reads: the plugin records per-swap
// frame timing there so the same "Guest: X FPS (Y ms)" line works with the
// ReGPU plugin, as it does with xenos.
#include <string>
#include <vector>

namespace fable2::gpuplugin
{
// Called from Host::onSwap (the renderer's thread, once per finished frame):
// records the guest frame interval into the shared perf registry.
void OnFrameDone(uint64_t frame);
// Called from Host::overlayLines (the renderer's thread, once per frame): F3
// toggles visibility on the rising edge; returns false to hide the overlay.
bool OverlayLines(std::vector<std::string>& lines);
}  // namespace fable2::gpuplugin
