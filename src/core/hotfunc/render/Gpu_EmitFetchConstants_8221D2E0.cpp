// Hand-tuned override of Gpu_EmitFetchConstants_8221D2E0.
#include "fable_2_pch.h"

#include "../../fable2_config.h"
#include "constant_packets.h"

extern "C" void __imp__Gpu_EmitFetchConstants_8221D2E0(PPCContext&, uint8_t*);
extern "C" void __savegprlr_26(PPCContext&, uint8_t*);
extern "C" void __restgprlr_26(PPCContext&, uint8_t*);

extern "C" void Gpu_EmitFetchConstants_8221D2E0(PPCContext& __restrict ctx, uint8_t* base) {
  REX_FUNC_PROLOGUE();
  using namespace fable2::gpu;
  uint64_t mask = ctx.r4.u64;
  if (!fable2::config::Get().native_constant_packets || std::popcount(mask) < 2) {
    return __imp__Gpu_EmitFetchConstants_8221D2E0(ctx, base);
  }
  const uint32_t state = ctx.r3.u32;
  uint32_t src = state + 1152;
  uint32_t dst = REX_LOAD_U32(state + 48);
  if (!Fits(mask, 24, state, src, dst, REX_LOAD_U32(state + 52))) {
    return __imp__Gpu_EmitFetchConstants_8221D2E0(ctx, base);
  }
  ctx.r12.u64 = ctx.lr;
  __savegprlr_26(ctx, base);
  REX_STORE_U32(ctx.r1.u32 - 144, ctx.r1.u32);
  uint32_t index = 0x4800;
  alignas(16) uint8_t last[24];
  do {
    const uint64_t pending = mask;
    const auto [skip, count] = Next(mask);
    src += skip * 24;
    index += skip * 6;
    ctx.r7.u64 = ~(pending << skip);
    // For an aligned cursor the header replaces the padding word.
    REX_STORE_U32(dst + 4, 0x80000000u);
    dst += (dst & 7) + 4;
    REX_STORE_U32(dst, ((count * 6 - 1) << 16) | index);
    Transfer<24>(REX_RAW_ADDR(dst + 4), REX_RAW_ADDR(src), count, last);
    src += count * 24;
    dst += count * 24;
    index += count * 6;
  } while (mask);
  uint64_t word;
  std::memcpy(&word, last + 8, 8);
  ctx.r9.u64 = __builtin_bswap64(word);
  std::memcpy(&word, last + 16, 8);
  ctx.r8.u64 = __builtin_bswap64(word);
  ctx.r4.u64 = dst;
  ctx.r10.u64 = dst + 16;
  ctx.r11.u64 = uint64_t(37) << 44;
  ctx.xer.ca = 1;
  ctx.cr0.compare<int32_t>(0, 0, ctx.xer);
  ctx.cr6.compare<uint64_t>(0, 0, ctx.xer);
  REX_STORE_U32(state + 48, dst + 16);
  REX_STORE_U64(dst + 4, ctx.r11.u64);
  REX_STORE_U64(dst + 12, ctx.r11.u64);
  __restgprlr_26(ctx, base);
}
