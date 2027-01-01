// Hand-tuned override of Pose_UploadTransforms_82207A90.
#include "fable_2_pch.h"

#include "../../fable2_config.h"
#include "pose_pack.h"

extern "C" void __imp__Pose_UploadTransforms_82207A90(PPCContext&, uint8_t*);
extern "C" void __savegprlr_27(PPCContext&, uint8_t*);
extern "C" void __restgprlr_27(PPCContext&, uint8_t*);
extern "C" void GpuBuffer_BeginWrite_822C6288(PPCContext&, uint8_t*);
extern "C" void GpuBuffer_EndWrite_822C2628(PPCContext&, uint8_t*);

namespace {

// Read one aligned row, then write two guest words before reading the
// next row. Preserve all vector registers that the caller can observe.
void UploadRow(uint8_t* base, uint32_t src, uint32_t dst, PPCVRegister& input,
               PPCVRegister& packed, PPCVRegister& first, PPCVRegister& second) {
  const uint32_t aligned = src & ~15u;
  auto row = simde_mm_load_si128(reinterpret_cast<const simde__m128i*>(REX_RAW_ADDR(aligned)));
  row = simde_mm_shuffle_epi8(
      row, simde_mm_load_si128(reinterpret_cast<const simde__m128i*>(kVectorMaskL)));
  simde_mm_store_si128(reinterpret_cast<simde__m128i*>(input.u8), row);
  fable2::pose::PackRow(packed.u16, input.u32);
  const auto halves = simde_mm_load_si128(reinterpret_cast<const simde__m128i*>(packed.u8));
  simde_mm_store_si128(reinterpret_cast<simde__m128i*>(first.u8),
                       simde_mm_shuffle_epi32(halves, 0xff));
  simde_mm_store_si128(reinterpret_cast<simde__m128i*>(second.u8),
                       simde_mm_shuffle_epi32(halves, 0xaa));
  REX_STORE_U32(dst & ~3u, first.u32[0]);
  REX_STORE_U32((dst + 4) & ~3u, second.u32[0]);
}

}  // namespace

extern "C" void Pose_UploadTransforms_82207A90(PPCContext& __restrict ctx, uint8_t* base) {
  REX_FUNC_PROLOGUE();
  if (!fable2::config::Get().native_pose_pack) {
    return __imp__Pose_UploadTransforms_82207A90(ctx, base);
  }
  const uint32_t owner = ctx.r3.u32;
  const uint32_t list = ctx.r4.u32;
  const uint32_t slot = (REX_LOAD_U32(owner + 676) - 1) & 1;
  const uint32_t begin = REX_LOAD_U32(list + 4);
  const uint32_t end = REX_LOAD_U32(list + 8);
  const uint32_t bytes = end - begin;
  const uint32_t capacity = REX_LOAD_U32(owner + slot * 12 + 656);
  // Keep allocation, unusual ranges and empty lists on the original path.
  if (!bytes || end < begin || bytes > INT32_MAX || bytes % 48 || capacity < bytes / 2) {
    return __imp__Pose_UploadTransforms_82207A90(ctx, base);
  }

  ctx.r12.u64 = ctx.lr;
  __savegprlr_27(ctx, base);
  REX_STORE_U32(ctx.r1.u32 - 144, ctx.r1.u32);
  ctx.r1.u32 -= 144;
  REX_STORE_U32(owner + 676, slot);
  ctx.r27.u64 = ctx.r3.u64 + slot * 12 + 652;
  ctx.r28.u64 = 48;
  ctx.r29.u64 = ctx.r4.u64 + 4;
  ctx.r30.u64 = ctx.r4.u64 + 8;
  ctx.r31.u64 = begin;
  ctx.cr6.Compare<uint32_t>(capacity, bytes / 2, ctx.xer);
  ctx.r7.u64 = ctx.r9.u64 = bytes;
  ctx.r8.u64 = bytes / 48;
  ctx.cr0.Compare<int32_t>(ctx.r8.s32, 0, ctx.xer);
  ctx.r10.u64 = end;
  ctx.r11.u64 = begin;
  ctx.r3.u64 = ctx.r27.u64;
  ctx.r4.u64 = ctx.r5.u64 = ctx.r6.u64 = 0;
  ctx.lr = 0x82207B60;
  GpuBuffer_BeginWrite_822C6288(ctx, base);

  // The buffer helper is a real guest call. Reload bounds after it, and
  // after each transform in case the output overlaps the range descriptor.
  auto count = [&]() -> uint32_t {
    const uint32_t last = REX_LOAD_U32(ctx.r30.u32);
    const uint32_t first = REX_LOAD_U32(ctx.r29.u32);
    return uint32_t(int32_t(last - first) / 48);
  };
  ctx.r11.u64 = REX_LOAD_U32(ctx.r30.u32);
  ctx.r9.u64 = REX_LOAD_U32(ctx.r29.u32);
  ctx.r8.u64 = ctx.r11.u64 - ctx.r9.u64;
  ctx.r10.u64 = 0;
  ctx.r7.u64 = uint32_t(ctx.r8.s32 / 48);
  ctx.cr0.Compare<int32_t>(ctx.r7.s32, 0, ctx.xer);
  if (ctx.r7.u32) {
    ctx.v0 = {};
    ctx.r7.u64 = 16;
    ctx.r8.u64 = 32;
    ctx.r9.u64 = 4;
    ctx.fpscr.SetFlushMode(ctx.vscr.nj);
    do {
      const uint32_t src = ctx.r31.u32, dst = ctx.r3.u32;
      UploadRow(base, src, dst, ctx.v12, ctx.v13, ctx.v9, ctx.v8);
      UploadRow(base, src + 16, dst + 8, ctx.v7, ctx.v11, ctx.v6, ctx.v5);
      UploadRow(base, src + 32, dst + 16, ctx.v4, ctx.v10, ctx.v3, ctx.v2);
      ctx.r31.u64 += 48;
      ctx.r3.u64 += 24;
      ++ctx.r10.u64;
      ctx.r6.u64 = count();
      ctx.cr6.Compare<uint32_t>(ctx.r10.u32, ctx.r6.u32, ctx.xer);
    } while (ctx.cr6.lt);
  }
  const uint32_t buffer = REX_LOAD_U32(ctx.r27.u32);
  ctx.r3.u64 = uint64_t(buffer) + 8;
  ctx.r11.u64 = REX_LOAD_U32(buffer + 32);
  ctx.r4.u64 = ctx.r11.u32 & ~3u;
  ctx.r5.u64 = 0;
  ctx.lr = 0x82207C24;
  GpuBuffer_EndWrite_822C2628(ctx, base);
  ctx.r1.u64 += 144;
  __restgprlr_27(ctx, base);
}
