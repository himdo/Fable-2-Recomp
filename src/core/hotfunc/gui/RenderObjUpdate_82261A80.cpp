// Wrapper override of ProcessAndProcessAndProcess640_82261A80 (generated file:
// fable_2_recomp.283.cpp): update a render object's transform. Not generated
// by tools/make_hotfunc_overrides.py, and not a copy: it forwards to the
// original.
//
// r3 = the render object's handle, r4 = the transform object, r5 = channel.
// With r5 > 0 the original writes the update as a command on render channel
// r5 (the table at 0x8349F6B0), which the render frame applies; with r5 <= 0
// it applies it at once under the scene lock. Many game objects call it.
//
// While the smooth meter dot samples the dot's transform (src/gui/
// job_meter_host.h, CaptureSamples, on the GUI thread), the transform is
// copied there and nothing is posted. At every other time, one thread-local
// load, then the original with the registers untouched.
#include "fable_2_pch.h"

#include "job_meter_host.h"

extern "C" void ProcessAndProcessAndProcess640_82261A80(PPCContext& __restrict ctx, uint8_t* base) {
  namespace jm = fable2::jobmeter;
  if (jm::Capturing()) [[unlikely]] {
    jm::CaptureXform(base, ctx.r3.u32, ctx.r4.u32, ctx.r5.s32);
    return;
  }
  __imp__ProcessAndProcessAndProcess640_82261A80(ctx, base);
}
