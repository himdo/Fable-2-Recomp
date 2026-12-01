# FidelityFX FSR 1 headers (vendored)

Source: GPUOpen-LibrariesAndSDKs/FidelityFX-SDK, commit `7539ae8b6568ad29ed78a753404351daf3b5cca7` ("AMD FSR SDK 2.4.0").

Only the two header trees ReGPU's FSR 1 shader embedding needs, vendored rather than cloned:

- `api/internal/gpu/` — `ffx_core.h` and the GPU core headers (`embed_hlsl.py` flattens `#include "..."` here before running fxc)
- `upscalers/fsr3/include/gpu/fsr1/` — `ffx_fsr1.h` (the EASU/RCAS templates `src/gpu/fsr1.hlsl` includes)

Each file carries AMD's MIT-style permission notice inline. ReGPU's `CMakeLists.txt` points `REGPU_FFX` here.
