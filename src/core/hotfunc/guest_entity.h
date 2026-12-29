// Guest memory access and entity lookups shared by the overrides that work on the hero: the
// difficulty settings (difficulty/Difficulty.cpp), the invert settings (camera/LookInvert.cpp)
// and the options page rows (options_row.h).
#pragma once

#include "fable_2_pch.h"

#include <cstdint>
#include <cstring>

#include "fable2_patches.h"  // fable2::patches::GuestBase

namespace fable2::guest {

// --- Guest memory (big-endian) ------------------------------------------------------

inline uint8_t* Mem(uint32_t a) {
  return fable2::patches::GuestBase() + a + (a >= 0xE0000000u ? 0x1000u : 0u);
}
inline uint32_t U32(uint32_t a) {
  uint32_t v;
  std::memcpy(&v, Mem(a), 4);
  return __builtin_bswap32(v);
}
inline uint8_t U8(uint32_t a) { return *Mem(a); }
inline void W32(uint32_t a, uint32_t v) {
  v = __builtin_bswap32(v);
  std::memcpy(Mem(a), &v, 4);
}
inline void W16(uint32_t a, uint16_t v) {
  *Mem(a) = static_cast<uint8_t>(v >> 8);
  *Mem(a + 1) = static_cast<uint8_t>(v & 0xFF);
}

// Only follow pointers the game itself would follow, and never page zero.
inline bool Ptr(uint32_t a) { return a >= 0x10000u; }

// --- Entities -------------------------------------------------------------------------

// The player component's type. Its fields used here: the saved Invert Aim byte at +42
// (saved as "CameraLookInverted" by Player_Serialize_823CA178, read by scripts through
// LuaPlayer_IsCameraLookInverted_822D34E0).
constexpr uint32_t kPlayerComponent = 33;
constexpr uint32_t kLookInvertedOffset = 42;

// An entity's component of the given type, as the game looks it up (read in the
// generated code of Item_GetBuyPrice_828E7F78 and Shopkeeper_GetStockComponent_827B0358):
// presence bit `type & 31` of the word at entity + 36 + 4 * (type >> 5), then the fast
// slot table at entity+140, or a binary search of the 8-byte {type, comp} pairs in
// [entity+72, entity+76).
inline uint32_t FindComponent(uint32_t ent, uint32_t type) {
  if (!Ptr(ent)) return 0;
  if (((U32(ent + 36 + 4 * (type >> 5)) >> (type & 31)) & 1u) == 0) return 0;
  const uint32_t vec = U32(ent + 72);
  const uint32_t end = U32(ent + 76);
  const uint32_t table = U32(ent + 140);
  if (!Ptr(vec)) return 0;
  if (Ptr(table)) return U32(vec + 8u * U8(table + type) + 4);
  uint32_t lo = vec;
  int32_t n = static_cast<int32_t>(end - vec) / 8;
  while (n > 0) {
    const int32_t half = n >> 1;
    const uint32_t mid = lo + 8u * static_cast<uint32_t>(half);
    if (static_cast<int32_t>(U32(mid)) < static_cast<int32_t>(type)) {
      lo = mid + 8;
      n -= half + 1;
    } else {
      n = half;
    }
  }
  return (lo != end && U32(lo) == type) ? U32(lo + 4) : 0;
}

// The entity a weak handle {list, record} points at: the record's first word, 0 once the
// entity is gone.
inline uint32_t HandleEntity(uint32_t handle) {
  const uint32_t record = U32(handle + 4);
  return Ptr(record) ? U32(record) : 0;
}

// Player 1's entity: the player object *(*(*(*(*(0x83496920)+12)+88)+4)+0), then the
// weak handle at +104, whose record pointer sits at +108 (Player_GetEntity_8222C210,
// inlined the same way in Item_GetBuyOpinionFactor_828E8C80). Same as the probe's
// lookup, which matched the game's own player-1 checks in game (16.1).
inline uint32_t Player1Entity() {
  if (fable2::patches::GuestBase() == nullptr) return 0;
  uint32_t a = U32(0x83496920u);
  for (const uint32_t off : {12u, 88u, 4u, 0u}) {
    if (!Ptr(a)) return 0;
    a = U32(a + off);
  }
  if (!Ptr(a)) return 0;
  return HandleEntity(a + 104);
}

}  // namespace fable2::guest
