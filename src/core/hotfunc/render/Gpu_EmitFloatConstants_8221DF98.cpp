// Hand-tuned override of Gpu_EmitFloatConstants_8221DF98.
#include "fable_2_pch.h"

#include "../../fable2_config.h"
#include "constant_packets.h"

extern "C" void __imp__Gpu_EmitFloatConstants_8221DF98(PPCContext&, uint8_t*);
extern "C" void __savegprlr_21(PPCContext&, uint8_t*);
extern "C" void __restgprlr_21(PPCContext&, uint8_t*);

extern "C" void Gpu_EmitFloatConstants_8221DF98(PPCContext& __restrict ctx, uint8_t* base) {
  REX_FUNC_PROLOGUE();
  using namespace fable2::gpu;
  if (!fable2::config::Get().native_constant_packets) {
    return __imp__Gpu_EmitFloatConstants_8221DF98(ctx, base);
  }
  const uint32_t state = ctx.r3.u32;
  uint64_t mask = ctx.r4.u64;
  uint32_t src = ctx.r6.u32 & ~15u;
  uint32_t dst = REX_LOAD_U32(state + 48);
  const uint32_t end = REX_LOAD_U32(state + 52);
  if (!Fits(mask, 64, state, src, dst, end)) {
    return __imp__Gpu_EmitFloatConstants_8221DF98(ctx, base);
  }
  ctx.r12.u64 = ctx.lr;
  __savegprlr_21(ctx, base);
  REX_STORE_U32(ctx.r1.u32 - 176, ctx.r1.u32);
  alignas(16) uint8_t last[64];
  do {
    const uint64_t pending = mask;
    const auto [skip, count] = Next(mask);
    src += skip * 64;
    const uint32_t padding = (8 - dst) & 15;
    for (uint32_t i = 0; i < padding; i += 4) {
      dst += 4;
      REX_STORE_U32(dst, 0x80000000u);
    }
    const uint64_t first = ctx.r5.u64 + skip * 16;
    ctx.r5.u64 = first + count * 16;
    ctx.r11.u64 = first | ((count * 16 - 1) << 16);
    dst += 4;
    REX_STORE_U32(dst, ctx.r11.u32);
    Transfer<64>(REX_RAW_ADDR(dst + 4), REX_RAW_ADDR(src), count, last);
    src += count * 64;
    dst += count * 64;
    if (!mask) {
      ctx.r8.u64 = ~(pending << skip);
      ctx.r9.s64 = padding == 12 ? -2147483648LL : int64_t(end);
      ctx.r10.s64 = padding >= 8 ? -2147483648LL : int64_t(skip * 16);
    }
  } while (mask);

  // Only the final four vector loads are visible on return.
  const auto restore = [&](PPCVRegister& reg, unsigned offset) {
    for (unsigned i = 0; i < 16; ++i) reg.u8[15 - i] = last[offset + i];
  };
  restore(ctx.v0, 0);
  restore(ctx.v13, 16);
  restore(ctx.v12, 32);
  restore(ctx.v11, 48);
  ctx.r4.u64 = dst;
  ctx.xer.ca = 1;
  ctx.cr0.compare<int32_t>(0, 0, ctx.xer);
  ctx.cr6.compare<uint64_t>(0, 0, ctx.xer);
  REX_STORE_U32(state + 48, dst);
  __restgprlr_21(ctx, base);
}
