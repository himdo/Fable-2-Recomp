// Hand-tuned override of recompiled DestructRefCounted_82214F08 and
// CopyAssign_RefCounted_821F0108, behind [perf] native_refcount (default off).
// The "// Hand-tuned override" first line makes tools/make_hotfunc_overrides.py
// leave this file alone; neither function is in its FUNCTIONS table.
//
// Adapted from NSA88's #301 (its NativeRefcount.cpp); see
// docs/feature/native_memory_refcount/.
//
// What changes: one global-lock cycle less per atomic update. Both functions
// update a counter under the guest "interrupt lock", which the recompiler
// emits as
//
//   mfmsr  r9     fence; r9 = REX_CHECK_GLOBAL_LOCK()   lock, read depth, unlock
//   mtmsrd r13    fence; msr = ...; REX_ENTER_GLOBAL_LOCK()   lock, depth + 1
//   lwarx / addi / stwcx.
//   mtmsrd r9     fence; msr = ...; REX_LEAVE_GLOBAL_LOCK()   depth - 1, unlock
//
// REX_CHECK_GLOBAL_LOCK and REX_ENTER_GLOBAL_LOCK take the same recursive mutex
// (rex::thread::global_critical_region::mutex(), a function static in the
// SDK's src/core/mutex.cpp; see the SDK's resources/templates/codegen/
// pch_h.inja). A thread that has entered the lock holds that mutex until it
// leaves, so once this thread holds the mutex the depth counter
// (ppc_global_lock_count_()) can only hold this thread's own nesting, which
// nothing else can change. The value the depth had before our increment is
// therefore exactly what the separate REX_CHECK_GLOBAL_LOCK would have read,
// and r9 is computed from it without the extra lock/unlock. Everything else
// is kept: the three fences, the ctx.msr writes, the reservation, the CAS
// retry, cr0 and the r9/r10 values.
//
// Unlike ConstructRefCounted_8222CF18 and Release_RefCounted_821C67D8, the
// MSR writes and fences are kept and r9 is the value the guest computes, so
// the only difference from the generated code is one lock acquisition fewer.
//
// The register model: master's codegen keeps CR, XER, CTR, the reservation and
// MSR in PPCContext (the [entrypoint] codegen register flags are all off; see
// #232), which is what the ctx.cr0 / ctx.xer / ctx.reserved / ctx.msr uses
// below assume, as in the other refcount overrides.
//
// Guest logic (transcribed in #301 from the generated code; return addresses
// match the instruction count from each entry point):
//
//   void DestructRefCounted(u32* slot)               // 0x82214F08
//   {
//     Release_RefCounted_821C67D8(slot);              // bl, returns to 0x82214F20
//     global_lock { --g_live_object_count; }          // 0x83496EB8
//     *slot = 0;
//   }
//
//   u32* CopyAssign_RefCounted(u32* slot, u32* src)   // 0x821F0108
//   {
//     *slot = 0;                                      // even when slot == src
//     global_lock { ++g_live_object_count; }          // 0x83496EB8
//     if (src != slot) {
//       if (*slot) Release_RefCounted_821C67D8(slot); // bl, returns to 0x821F016C
//       if (*src) {
//         *slot = *src;
//         global_lock { ++(*src)->refcount; }         // at object + 12
//       }
//     }
//     return slot;
//   }

#include "fable_2_pch.h"

#include <atomic>
#include <cassert>
#include <mutex>

#include "fable2_config.h"

extern "C" void __imp__DestructRefCounted_82214F08(PPCContext& ctx, uint8_t* base);
extern "C" void __imp__CopyAssign_RefCounted_821F0108(PPCContext& ctx, uint8_t* base);
extern "C" void Release_RefCounted_821C67D8(PPCContext& ctx, uint8_t* base);

namespace {

// The global live-object count (lis r11,-31927 = 0x83490000; addi 28344 =
// 0x6EB8). ConstructRefCounted_8222CF18 and CopyAssign_RefCounted_821F0108
// increment it, DestructRefCounted_82214F08 decrements it, all under the
// global lock.
constexpr uint32_t kLiveObjectCountAddr = 0x83496EB8u;
static_assert(uint32_t(-2092367872) + 28344u == kLiveObjectCountAddr);

// [perf] native_refcount, read once. The config is loaded in
// OnPostInitLogging, before any guest code runs; caching it keeps this a
// plain load on the guest thread (these functions have thousands of callers).
bool NativeRefcountEnabled() {
  static const bool enabled = fable2::config::Get().native_refcount;
  return enabled;
}

// mfmsr r9; mtmsrd r13; lwarx r10; addi r10,r10,Delta; stwcx. r10; mtmsrd r9;
// bne retry - with one lock acquisition per pass instead of two (see the file
// header). guest_addr is the big-endian counter word.
template <int Delta>
void UpdateUnderGlobalLock(PPCContext& ctx, uint8_t* base, uint32_t guest_addr) {
  static_assert(Delta == -1 || Delta == 1);
  static std::recursive_mutex& mutex = rex::thread::global_critical_region::mutex();
  auto& depth = ppc_global_lock_count_();
  auto* const word = reinterpret_cast<uint32_t*>(REX_RAW_ADDR(guest_addr));
  do {
    std::atomic_thread_fence(std::memory_order_seq_cst);  // mfmsr
    std::lock_guard<std::recursive_mutex> locked(mutex);
    std::atomic_thread_fence(std::memory_order_seq_cst);  // mtmsrd r13
    ctx.msr = (ctx.r13.u32 & 0x8020u) | (ctx.msr & ~0x8020u);
    // REX_CHECK_GLOBAL_LOCK's value (0 if locked, 0x8000 if not), read as
    // REX_ENTER_GLOBAL_LOCK's increment.
    ctx.r9.u64 = depth.fetch_add(1) ? 0u : 0x8000u;

    ctx.reserved.u32 = *word;                             // lwarx r10
    ctx.r10.u64 = __builtin_bswap32(ctx.reserved.u32);
    ctx.r10.s64 += Delta;                                 // addi r10,r10,Delta
    ctx.cr0.lt = 0;                                       // stwcx. r10
    ctx.cr0.gt = 0;
    ctx.cr0.eq = __sync_bool_compare_and_swap(word, ctx.reserved.s32,
                                              __builtin_bswap32(ctx.r10.s32));
    ctx.cr0.so = ctx.xer.so;

    std::atomic_thread_fence(std::memory_order_seq_cst);  // mtmsrd r9
    ctx.msr = (ctx.r9.u32 & 0x8020u) | (ctx.msr & ~0x8020u);
    [[maybe_unused]] const auto old_depth = depth.fetch_sub(1);
    assert(old_depth >= 1);
  } while (!ctx.cr0.eq);  // the mutex is released at the end of each pass
}

// Prologue: mflr r12; stw r12,-8(r1); [std r30,-24(r1);] std r31,-16(r1);
// stwu r1,-size(r1); mr r31,r3. stwu writes the low word of r1 only, as the
// generated code does.
template <bool SaveR30>
void PushFrame(PPCContext& ctx, uint8_t* base) {
  constexpr uint32_t size = SaveR30 ? 112u : 96u;
  ctx.r12.u64 = ctx.lr;
  REX_STORE_U32(ctx.r1.u32 - 8, ctx.r12.u32);
  if constexpr (SaveR30) REX_STORE_U64(ctx.r1.u32 - 24, ctx.r30.u64);
  REX_STORE_U64(ctx.r1.u32 - 16, ctx.r31.u64);
  const uint32_t next = ctx.r1.u32 - size;
  REX_STORE_U32(next, ctx.r1.u32);
  ctx.r1.u32 = next;
  ctx.r31.u64 = ctx.r3.u64;
}

// Epilogue: addi r1,r1,size (full width); lwz r12,-8(r1); mtlr r12;
// [ld r30,-24(r1);] ld r31,-16(r1).
template <bool SaveR30>
void PopFrame(PPCContext& ctx, uint8_t* base) {
  ctx.r1.s64 += SaveR30 ? 112 : 96;
  ctx.r12.u64 = REX_LOAD_U32(ctx.r1.u32 - 8);
  ctx.lr = ctx.r12.u64;
  if constexpr (SaveR30) ctx.r30.u64 = REX_LOAD_U64(ctx.r1.u32 - 24);
  ctx.r31.u64 = REX_LOAD_U64(ctx.r1.u32 - 16);
}

}  // namespace

extern "C" void DestructRefCounted_82214F08(PPCContext& __restrict ctx, uint8_t* base) {
  REX_FUNC_PROLOGUE();
  if (!NativeRefcountEnabled()) {
    __imp__DestructRefCounted_82214F08(ctx, base);
    return;
  }
  PushFrame<false>(ctx, base);
  ctx.lr = 0x82214F20;
  Release_RefCounted_821C67D8(ctx, base);
  ctx.r11.s64 = -2092367872;  // lis r11,-31927
  ctx.r8.s64 = ctx.r11.s64 + 28344;  // addi r8,r11,28344 = kLiveObjectCountAddr
  UpdateUnderGlobalLock<-1>(ctx, base, ctx.r8.u32);
  ctx.r7.s64 = 0;
  REX_STORE_U32(ctx.r31.u32, ctx.r7.u32);  // stw r7,0(r31)
  PopFrame<false>(ctx, base);
}

extern "C" void CopyAssign_RefCounted_821F0108(PPCContext& __restrict ctx, uint8_t* base) {
  REX_FUNC_PROLOGUE();
  if (!NativeRefcountEnabled()) {
    __imp__CopyAssign_RefCounted_821F0108(ctx, base);
    return;
  }
  PushFrame<true>(ctx, base);
  ctx.r11.s64 = -2092367872;  // lis r11,-31927
  ctx.r8.s64 = 0;
  ctx.r30.u64 = ctx.r4.u64;
  ctx.r7.s64 = ctx.r11.s64 + 28344;  // addi r7,r11,28344 = kLiveObjectCountAddr
  // The slot is cleared even on self-assignment, and read again below (a
  // write from another thread in between is seen, as in the guest).
  REX_STORE_U32(ctx.r31.u32, ctx.r8.u32);
  UpdateUnderGlobalLock<1>(ctx, base, ctx.r7.u32);
  ctx.cr6.compare<uint32_t>(ctx.r30.u32, ctx.r31.u32, ctx.xer);
  if (!ctx.cr6.eq) {
    ctx.r11.u64 = REX_LOAD_U32(ctx.r31.u32);
    ctx.cr6.compare<uint32_t>(ctx.r11.u32, 0, ctx.xer);
    if (!ctx.cr6.eq) {
      ctx.r3.u64 = ctx.r31.u64;
      ctx.lr = 0x821F016C;
      Release_RefCounted_821C67D8(ctx, base);
    }
    ctx.r11.u64 = REX_LOAD_U32(ctx.r30.u32);
    ctx.cr6.compare<uint32_t>(ctx.r11.u32, 0, ctx.xer);
    if (!ctx.cr6.eq) {
      REX_STORE_U32(ctx.r31.u32, ctx.r11.u32);
      ctx.r11.s64 += 12;  // the object's refcount
      UpdateUnderGlobalLock<1>(ctx, base, ctx.r11.u32);
    }
  }
  ctx.r3.u64 = ctx.r31.u64;
  PopFrame<true>(ctx, base);
}
