// Hand-tuned override of Matrix_Multiply4x4_8221ACC0, behind
// [perf] native_matrix (default off). The "// Hand-tuned override" first line
// makes tools/make_hotfunc_overrides.py leave this file alone; the function is
// not in its FUNCTIONS table.
//
// Adapted from NSA88's #301 (its src/core/hotfunc/render/NativeMatrix.cpp);
// see docs/feature/native_matrix/.
//
// What it computes: D = A x B for 4x4 float matrices stored as four 16-byte
// rows. r3 = D, r4 = A, r5 = B (each rounded down to 16 bytes, as lvx and
// stvx do). Guest sequence, as transcribed in #301 from the generated body
// (not yet compared with it on this branch):
//
//   li r9,32 / li r10,48 / li r11,16       index registers, left as set
//   lvx  b0..b3 -> v0, v9, v12, v11        lvx  a0..a3 -> v13, v6, v4, v3
//   vmrghw/vmrglw x8                       B transposed: columns in v2, v31, v1, v30
//   vmsum4fp128 x16 -> v14..v29            each Dij, broadcast to all lanes
//   vmrghw x12 -> v52..v63                 pairs, then the rows of D in v59, v56, v53, v52
//   stvx v59, v56, v53, v52 -> D           all eight loads come first, so D may alias A or B
//
// The recompiler emits vmsum4fp128 as DPPS (simde_mm_dp_ps(..., 0xFF)), after
// one ctx.fpscr.SetFlushMode(ctx.vscr.nj). The native path does the same products and
// sums in the same order with MULPS/ADDPS (matrix_multiply.h), so a finite
// result is bit for bit the same; an infinite or NaN result, which could
// differ in the NaN it carries, goes to the recompiled code instead, before
// anything is written. It also writes every register the recompiled body
// writes, with the same values (v0-v31 and v52-v63, r9-r11), since the
// function's callers and their callers may read the "temporaries"; that list
// is the transcription above.
//
// Register model: master's codegen keeps every register in PPCContext (the
// [entrypoint] register flags are all off; see #232). This function touches
// no CR, XER, CTR, reservation or MSR, so it reads the same under #301's
// cr/ctr/xer/reserved_as_local build too.
//
// The native path needs SSSE3 (PSHUFB for the lvx byte reversal), which every
// x86-64 build of the game has: the SDK's rexglue_apply_target_settings adds
// -msse4.1. NSA88's version was AVX2-only, which this project never builds
// with, so it always ran the recompiled code here. Other hosts (ARM64) always
// run the recompiled code, and so does a -ffast-math build, which could reorder
// the sums.

#include "fable_2_pch.h"

#include "fable2_config.h"
#include "matrix_multiply.h"

extern "C" void __imp__Matrix_Multiply4x4_8221ACC0(PPCContext& ctx, uint8_t* base);

#if FABLE2_MATRIX_MULTIPLY_SSE && defined(__SSSE3__)
#include <tmmintrin.h>
#define FABLE2_NATIVE_MATRIX 1
#else
#define FABLE2_NATIVE_MATRIX 0
#endif

#if FABLE2_NATIVE_MATRIX
namespace {

// [perf] native_matrix, read once. The config is loaded in
// OnPostInitLogging, before any guest code runs; caching it keeps this a
// plain load on the guest thread (the function has 84 callers).
bool NativeMatrixEnabled() {
  static const bool enabled = fable2::config::Get().native_matrix;
  return enabled;
}

// lvx and stvx as the recompiler emits them (builders/memory.cpp).
__m128 LoadRow(const uint8_t* host) {
  const __m128i bytes = _mm_load_si128(reinterpret_cast<const __m128i*>(host));
  const __m128i reverse = _mm_load_si128(reinterpret_cast<const __m128i*>(kVectorMaskL));
  return _mm_castsi128_ps(_mm_shuffle_epi8(bytes, reverse));
}
void StoreRow(uint8_t* host, __m128 row) {
  const __m128i reverse = _mm_load_si128(reinterpret_cast<const __m128i*>(kVectorMaskL));
  _mm_store_si128(reinterpret_cast<__m128i*>(host),
                  _mm_shuffle_epi8(_mm_castps_si128(row), reverse));
}

void Put(PPCVRegister& reg, __m128 value) { _mm_store_ps(reg.f32, value); }

}  // namespace
#endif

extern "C" void Matrix_Multiply4x4_8221ACC0(PPCContext& __restrict ctx, uint8_t* base) {
  REX_FUNC_PROLOGUE();
#if FABLE2_NATIVE_MATRIX
  if (!NativeMatrixEnabled()) {
    return __imp__Matrix_Multiply4x4_8221ACC0(ctx, base);
  }
  const uint32_t d_ea = ctx.r3.u32 & ~15u;
  const uint32_t a_ea = ctx.r4.u32 & ~15u;
  const uint32_t b_ea = ctx.r5.u32 & ~15u;
  // Unusual mappings, and unmasked host FP exceptions (which would trap at a
  // different instruction), are left to the recompiled code.
  constexpr uint32_t kExceptionMasks = PPCFPSCRRegister::Platform::kExceptionMask;
  using fable2::matrix::CrossesMappingSeam;
  if (CrossesMappingSeam(d_ea) || CrossesMappingSeam(a_ea) || CrossesMappingSeam(b_ea) ||
      (ctx.fpscr.csr & kExceptionMasks) != kExceptionMasks) [[unlikely]] {
    return __imp__Matrix_Multiply4x4_8221ACC0(ctx, base);
  }
  const uint8_t* a = REX_RAW_ADDR(a_ea);
  const uint8_t* b = REX_RAW_ADDR(b_ea);
  const __m128 a0 = LoadRow(a), a1 = LoadRow(a + 16), a2 = LoadRow(a + 32), a3 = LoadRow(a + 48);
  const __m128 b0 = LoadRow(b), b1 = LoadRow(b + 16), b2 = LoadRow(b + 32), b3 = LoadRow(b + 48);

  // Before the first product, as in the recompiled body: flush-to-zero and
  // denormals-are-zero change the result.
  ctx.fpscr.SetFlushMode(ctx.vscr.nj);
  fable2::matrix::Multiply4x4Registers r;
  if (!fable2::matrix::Multiply4x4(a0, a1, a2, a3, b0, b1, b2, b3, &r)) [[unlikely]] {
    // Nothing written yet; the recompiled body reloads and redoes it all.
    return __imp__Matrix_Multiply4x4_8221ACC0(ctx, base);
  }

  ctx.r9.s64 = 32;
  ctx.r10.s64 = 48;
  ctx.r11.s64 = 16;
  Put(ctx.v0, b0);
  Put(ctx.v9, b1);
  Put(ctx.v12, b2);
  Put(ctx.v11, b3);
  Put(ctx.v13, a0);
  Put(ctx.v6, a1);
  Put(ctx.v4, a2);
  Put(ctx.v3, a3);
  Put(ctx.v10, r.v10);
  Put(ctx.v8, r.v8);
  Put(ctx.v7, r.v7);
  Put(ctx.v5, r.v5);
  Put(ctx.v2, r.v2);
  Put(ctx.v31, r.v31);
  Put(ctx.v1, r.v1);
  Put(ctx.v30, r.v30);
  Put(ctx.v14, r.v14);
  Put(ctx.v15, r.v15);
  Put(ctx.v16, r.v16);
  Put(ctx.v17, r.v17);
  Put(ctx.v18, r.v18);
  Put(ctx.v19, r.v19);
  Put(ctx.v20, r.v20);
  Put(ctx.v21, r.v21);
  Put(ctx.v22, r.v22);
  Put(ctx.v23, r.v23);
  Put(ctx.v24, r.v24);
  Put(ctx.v25, r.v25);
  Put(ctx.v26, r.v26);
  Put(ctx.v27, r.v27);
  Put(ctx.v28, r.v28);
  Put(ctx.v29, r.v29);
  Put(ctx.v52, r.v52);
  Put(ctx.v53, r.v53);
  Put(ctx.v54, r.v54);
  Put(ctx.v55, r.v55);
  Put(ctx.v56, r.v56);
  Put(ctx.v57, r.v57);
  Put(ctx.v58, r.v58);
  Put(ctx.v59, r.v59);
  Put(ctx.v60, r.v60);
  Put(ctx.v61, r.v61);
  Put(ctx.v62, r.v62);
  Put(ctx.v63, r.v63);

  uint8_t* d = REX_RAW_ADDR(d_ea);
  StoreRow(d, r.v59);
  StoreRow(d + 16, r.v56);
  StoreRow(d + 32, r.v53);
  StoreRow(d + 48, r.v52);
#else
  __imp__Matrix_Multiply4x4_8221ACC0(ctx, base);
#endif
}
