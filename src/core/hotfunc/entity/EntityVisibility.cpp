// Hand-tuned override of the entity visibility scheduler and its range test.
// Keep calls into the camera, entity and render interfaces at their guest ABI
// boundaries. No pointers or results survive a call except in guest memory.
#include "fable_2_pch.h"
#include "entity_visibility.h"

// The bridges publish CR, carry, CTR and LR across calls. When codegen
// gives these or the working registers local storage, keep its weak
// implementation to preserve the register convention.
#if !defined(REX_CONFIG_CR_AS_LOCAL) && !defined(REX_CONFIG_XER_AS_LOCAL) && \
    !defined(REX_CONFIG_CTR_AS_LOCAL) && !defined(REX_CONFIG_SKIP_LR) && \
    !defined(REX_CONFIG_NON_ARGUMENT_AS_LOCAL) && !defined(REX_CONFIG_NON_VOLATILE_AS_LOCAL)

DECLARE_REX_FUNC(EntityVisibility_Refresh_822142E0);
DECLARE_REX_FUNC(EntityVisibility_InRange_82214420);
DECLARE_REX_FUNC(__savegprlr_29);
DECLARE_REX_FUNC(__restgprlr_29);
DECLARE_REX_FUNC(sub_82199440);
DECLARE_REX_FUNC(sub_82239D70);
DECLARE_REX_FUNC(sub_8262BC58);

namespace fable2::visibility {
namespace {

// The guest materializes the high address before adding a signed low half.
constexpr int32_t kFrameDataPage = static_cast<int32_t>(0x83320000u);
constexpr uint32_t kWorldTick = 0x8331950c;
constexpr uint32_t kGame = 0x83496920;
constexpr uint32_t kHistoryEnabled = 0x8331937d;
constexpr uint32_t kVisibilityArgument = 0x820994c0;

enum Field : uint32_t {
  Actor = 4,
  History = 24,
  LastCheck = 100,
  DistanceSquared = 104,
  AlwaysVisible = 202,
  WasVisible = 203,
  LastRefresh = 232,
};

// The guest vector units align down and reverse the 16 bytes.
inline simde__m128i reverse(simde__m128i v) {
  return simde_mm_shuffle_epi8(v, simde_mm_load_si128(
      reinterpret_cast<const simde__m128i*>(kVectorMaskL)));
}
inline void readVector(uint8_t* base, uint32_t address, void* dest) {
  const auto* src = reinterpret_cast<const simde__m128i*>(REX_RAW_ADDR(address & ~15u));
  simde_mm_store_si128(static_cast<simde__m128i*>(dest), reverse(simde_mm_load_si128(src)));
}
inline void writeVector(uint8_t* base, uint32_t address, const void* src) {
  auto* dst = reinterpret_cast<simde__m128i*>(REX_RAW_ADDR(address & ~15u));
  simde_mm_store_si128(dst, reverse(simde_mm_load_si128(static_cast<const simde__m128i*>(src))));
}

// Materialize the guest's observable temporaries once from the phase, including
// the signed divide-by-four carry and the 64-bit intermediate at wraparound.
inline bool phaseDue(PPCContext& c, uint32_t high, uint32_t low) {
  const Phase phase = ActorPhase(high, low);
  const uint64_t frame = c.r30.u64 + phase.offset;
  const int32_t signed_frame = std::bit_cast<int32_t>(uint32_t(frame));
  const int32_t quotient = signed_frame / 4;
  c.r3.u64 = phase.high;
  c.r4.u64 = phase.mixed;
  c.r6.u64 = uint32_t(quotient) * 4u;
  c.r5.u64 = frame - c.r6.u64;
  c.r7.s64 = quotient;
  c.r8.s64 = signed_frame >> 2;
  c.r9.u64 = frame;
  c.r10.u64 = phase.mixed - phase.offset;
  c.r11.u64 = phase.offset;
  c.xer.ca = c.r7.u32 < c.r8.u32;
  c.cr0.Compare<int32_t>(c.r5.s32, 0, c.xer);
  return phase.Due(c.r30.u32);
}

inline bool needsRefresh(PPCContext& c, uint8_t* base) {
  const uint32_t self = c.r31.u32;
  c.r11.s64 = kFrameDataPage;
  c.r10.u64 = REX_LOAD_U32(self + LastCheck);
  c.r30.u64 = REX_LOAD_U32(kWorldTick);
  c.cr6.Compare<int32_t>(c.r30.s32, c.r10.s32, c.xer);
  if (!c.cr6.gt) return false;

  const uint32_t previous = c.r10.u32;
  c.r10.u64 = REX_LOAD_U32(self + LastRefresh);
  c.r11.u64 = REX_LOAD_U32(self + Actor);
  c.r9.u64 = c.r30.u64 - c.r10.u64;
  REX_STORE_U32(self + LastCheck, c.r30.u32);
  c.cr6.Compare<int32_t>(c.r9.s32, 5, c.xer);
  if (NextCheck(c.r30.u32, previous, c.r10.u32) == Check::Refresh) return true;
  const uint32_t high = REX_LOAD_U32(c.r11.u32 + 24);
  const uint32_t low = REX_LOAD_U32(c.r11.u32 + 20);
  return phaseDue(c, high, low);
}

inline void refresh(PPCContext& ctx, uint8_t* base) {
  // A non-null second argument supplies a view position. Otherwise request
  // the current one from the world, including the original stack result.
  ctx.cr6.Compare<uint32_t>(ctx.r29.u32, 0, ctx.xer);
  if (ctx.r29.u32) {
    readVector(base, ctx.r29.u32, ctx.v127.u8);
  } else {
    ctx.r3.u64 = ctx.r1.u64 + 80;
    ctx.r11.u64 = REX_LOAD_U32(kGame);
    ctx.r10.u64 = REX_LOAD_U32(ctx.r11.u32 + 12);
    ctx.r9.u64 = REX_LOAD_U32(ctx.r10.u32 + 88);
    ctx.r4.u64 = REX_LOAD_U32(ctx.r9.u32 + 4);
    ctx.lr = 0x8221439c;
    sub_82199440(ctx, base);
    ctx.r8.u64 = ctx.r1.u64 + 80;
    readVector(base, ctx.r8.u32, ctx.v127.u8);
  }

  // Fetch the actor position through its own virtual interface.
  ctx.r11.u64 = REX_LOAD_U32(ctx.r31.u32 + Actor);
  ctx.r3.u64 = ctx.r1.u64 + 96;
  ctx.r4.u64 = REX_LOAD_U32(ctx.r11.u32 + 124);
  ctx.r10.u64 = REX_LOAD_U32(ctx.r4.u32);
  ctx.r9.u64 = REX_LOAD_U32(ctx.r10.u32 + 64);
  ctx.ctr.u64 = ctx.r9.u64;
  ctx.lr = 0x822143c0;
  REX_CALL_INDIRECT_FUNC(ctx.ctr.u32);

  // The dot product excludes the fourth component in guest order. Retain
  // the stack spill and the separate scalar/vector flush modes.
  ctx.r8.u64 = ctx.r1.u64 + 96;
  ctx.r7.u64 = ctx.r1.u64 + 80;
  ctx.r3.u64 = REX_LOAD_U32(ctx.r31.u32 + Actor);
  ctx.r11.s64 = static_cast<int32_t>(0x820a0000u);
  ctx.cr6.Compare<uint32_t>(ctx.r29.u32, 0, ctx.xer);
  readVector(base, ctx.r8.u32, ctx.v0.u8);
  ctx.fpscr.SetFlushMode(ctx.vscr.nj);
  const auto delta = simde_mm_sub_ps(simde_mm_load_ps(ctx.v127.f32), simde_mm_load_ps(ctx.v0.f32));
  simde_mm_store_ps(ctx.v13.f32, delta);
  ctx.fpscr.DisableFlushModeUnconditional();
  ctx.f1.f64 = std::bit_cast<float>(uint32_t(REX_LOAD_U32(kVisibilityArgument)));
  ctx.fpscr.SetFlushMode(ctx.vscr.nj);
  simde_mm_store_ps(ctx.v12.f32, simde_mm_dp_ps(delta, delta, 0xef));
  writeVector(base, ctx.r7.u32, ctx.v12.u8);
  ctx.fpscr.DisableFlushModeUnconditional();
  ctx.f0.f64 = std::bit_cast<float>(uint32_t(REX_LOAD_U32(ctx.r1.u32 + 80)));
  REX_STORE_U32(ctx.r31.u32 + DistanceSquared, std::bit_cast<uint32_t>(float(ctx.f0.f64)));

  if (ctx.r29.u32) {
    ctx.r4.u64 = ctx.r29.u64;
    ctx.lr = 0x822143fc;
    sub_82239D70(ctx, base);
  } else {
    ctx.lr = 0x82214404;
    sub_8262BC58(ctx, base);
  }
  REX_STORE_U8(ctx.r31.u32 + WasVisible, ctx.r3.u8);
  REX_STORE_U32(ctx.r31.u32 + LastRefresh, ctx.r30.u32);
}

inline Decision renderDecision(PPCContext& ctx, uint8_t* base) {
  ctx.r10.s64 = kFrameDataPage;
  ctx.r9.u64 = REX_LOAD_U8(kHistoryEnabled);
  ctx.cr6.Compare<uint32_t>(ctx.r9.u32, 0, ctx.xer);
  if (!ctx.r9.u32) return Decision::UseCached;
  ctx.r11.u64 = REX_LOAD_U32(ctx.r31.u32 + History);
  ctx.cr6.Compare<uint32_t>(ctx.r11.u32, 0, ctx.xer);
  if (!ctx.r11.u32) return Decision::UseCached;

  ctx.r11.s64 = static_cast<int32_t>(kGame & 0xffff0000u);
  ctx.r3.u64 = REX_LOAD_U32(kGame);
  ctx.r10.u64 = REX_LOAD_U32(ctx.r3.u32);
  ctx.r9.u64 = REX_LOAD_U32(ctx.r10.u32 + 16);
  ctx.ctr.u64 = ctx.r9.u64;
  ctx.lr = 0x822144b0;
  REX_CALL_INDIRECT_FUNC(ctx.ctr.u32);
  // A callback can change the history pointer. Reload it for this decision.
  ctx.r10.u64 = REX_LOAD_U32(ctx.r3.u32 + 4);
  ctx.r11.u64 = REX_LOAD_U32(ctx.r31.u32 + History);
  ctx.r8.u64 = REX_LOAD_U32(ctx.r10.u32 + 112);
  ctx.r7.u64 = REX_LOAD_U32(ctx.r11.u32 + 8);
  ctx.r11.u64 = ctx.r8.u64 - ctx.r7.u64;
  const auto decision = RenderHistory(ctx.r11.s32, ctx.r30.u8 != 0);
  if (decision == Decision::Reject) ctx.cr6.Compare<int32_t>(ctx.r11.s32, 30, ctx.xer);
  return decision;
}

inline bool testRange(PPCContext& ctx, uint8_t* base) {
  ctx.r11.u64 = REX_LOAD_U8(ctx.r31.u32 + AlwaysVisible);
  ctx.cr6.Compare<uint32_t>(ctx.r11.u32, 0, ctx.xer);
  if (ctx.r11.u32) return true;
  ctx.r4.u64 = ctx.r5.u64;
  ctx.r3.u64 = ctx.r31.u64;
  ctx.lr = 0x82214460;
  EntityVisibility_Refresh_822142E0(ctx, base);
  ctx.fpscr.DisableFlushMode();
  ctx.f0.f64 = float(ctx.f31.f64 * ctx.f31.f64);
  ctx.f13.f64 = std::bit_cast<float>(uint32_t(REX_LOAD_U32(ctx.r31.u32 + DistanceSquared)));
  ctx.cr6.Compare(ctx.f13.f64, ctx.f0.f64);
  ctx.r11.u64 = ctx.cr6.lt;
  ctx.r30.u64 = ctx.r11.u64;

  switch (renderDecision(ctx, base)) {
    case Decision::Reject:
      return false;
    case Decision::Accept:
      ctx.r11.u64 = 1;
      ctx.cr6.Compare<uint32_t>(1, 0, ctx.xer);
      return true;
    case Decision::UseCached:
      ctx.r11.u64 = REX_LOAD_U8(ctx.r31.u32 + WasVisible) && ctx.r30.u8;
      ctx.cr6.Compare<uint32_t>(ctx.r11.u32, 0, ctx.xer);
      return ctx.r11.u32 != 0;
  }
  return false;
}

}  // namespace
}  // namespace fable2::visibility

extern "C" void EntityVisibility_Refresh_822142E0(PPCContext& __restrict ctx, uint8_t* base) {
  REX_FUNC_PROLOGUE();
  using namespace fable2::visibility;
  ctx.r12.u64 = ctx.lr;
  ctx.lr = 0x822142e8;
  __savegprlr_29(ctx, base);
  ctx.r12.s64 = -48;
  writeVector(base, ctx.r1.u32 - 48, ctx.v127.u8);
  REX_STORE_U32(ctx.r1.u32 - 160, ctx.r1.u32);
  ctx.r1.u32 -= 160;
  ctx.r31.u64 = ctx.r3.u64;
  ctx.r29.u64 = ctx.r4.u64;
  if (needsRefresh(ctx, base)) refresh(ctx, base);
  ctx.r1.u64 += 160;
  ctx.r0.s64 = -48;
  readVector(base, ctx.r1.u32 - 48, ctx.v127.u8);
  __restgprlr_29(ctx, base);
}

extern "C" void EntityVisibility_InRange_82214420(PPCContext& __restrict ctx, uint8_t* base) {
  REX_FUNC_PROLOGUE();
  ctx.r12.u64 = ctx.lr;
  REX_STORE_U32(ctx.r1.u32 - 8, ctx.r12.u32);
  REX_STORE_U64(ctx.r1.u32 - 24, ctx.r30.u64);
  REX_STORE_U64(ctx.r1.u32 - 16, ctx.r31.u64);
  ctx.fpscr.DisableFlushMode();
  REX_STORE_U64(ctx.r1.u32 - 32, ctx.f31.u64);
  REX_STORE_U32(ctx.r1.u32 - 112, ctx.r1.u32);
  ctx.r1.u32 -= 112;
  ctx.r31.u64 = ctx.r3.u64;
  ctx.f31.f64 = ctx.f1.f64;
  ctx.r3.u64 = fable2::visibility::testRange(ctx, base);
  ctx.r1.u64 += 112;
  ctx.lr = ctx.r12.u64 = REX_LOAD_U32(ctx.r1.u32 - 8);
  ctx.fpscr.DisableFlushMode();
  ctx.f31.u64 = REX_LOAD_U64(ctx.r1.u32 - 32);
  ctx.r30.u64 = REX_LOAD_U64(ctx.r1.u32 - 24);
  ctx.r31.u64 = REX_LOAD_U64(ctx.r1.u32 - 16);
}

#endif
