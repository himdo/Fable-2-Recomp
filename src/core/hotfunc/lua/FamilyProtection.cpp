// Hand-tuned override
//
// [patches] family_protection (src/core/family_protection.h): puts the family checks into the loaded
// script functions: ScriptPatches.cpp calls PatchFunction for every function Lua loads. Game files and
// saves aren't touched.
//
// Also overrides the game's marriage: a villager who was evicted before the wedding stayed evicted
// afterwards, walked out of the region and was deleted, spouse or not. The game never evicts a
// family member, and Lady Grey's quest takes back her eviction, but nobody does it for the others.
#include "family_protection_patch.h"

#include "fable_2_pch.h"

#include <cstring>
#include <vector>

#include <rex/logging/macros.h>

#include "family_protection.h"
#include "fable2_config.h"
#include "hotfunc/guest_entity.h"

// Lua's luaM_realloc_: r3 = the Lua state, r4 = the block, r5 = its size, r6 = the new size.
extern "C" void __imp__LuaMemory_Realloc_82227940(PPCContext& ctx, uint8_t* base);
// Lua's luaS_newlstr: r3 = the Lua state, r4 = the text, r5 = its length. Returns the string.
extern "C" void __imp__LuaString_New_82227EA0(PPCContext& ctx, uint8_t* base);
extern "C" void __imp__PlayerFamily_Marry_82824C38(PPCContext& ctx, uint8_t* base);

namespace fable2::familyprotection {
namespace {

using namespace fable2::guest;

// A compiled Lua function (Proto), as LuaUndump_LoadFunction_82A36D00 fills it in.
constexpr uint32_t kProtoConstants = 8;  // 8-byte values: the value, then its type
constexpr uint32_t kProtoCode = 12;
constexpr uint32_t kProtoLines = 20;     // the source line of each instruction
constexpr uint32_t kProtoConstantCount = 40;
constexpr uint32_t kProtoCodeCount = 44;
constexpr uint32_t kProtoLineCount = 48;
constexpr uint32_t kProtoStackSize = 75;  // a byte
constexpr uint32_t kTypeString = 4;
constexpr uint32_t kStringLength = 12;
constexpr uint32_t kStringText = 16;

class LoadedFunction {
 public:
  LoadedFunction(PPCContext& ctx, uint8_t* base, uint32_t lua, uint32_t proto)
      : ctx_(ctx), base_(base), lua_(lua), proto_(proto) {}

  uint32_t CodeCount() const { return U32(proto_ + kProtoCodeCount); }
  uint32_t Instruction(uint32_t n) const { return U32(U32(proto_ + kProtoCode) + 4 * n); }
  uint32_t ConstantCount() const { return U32(proto_ + kProtoConstantCount); }

  bool IsConstant(uint32_t n, const char* text) const {
    if (n >= ConstantCount()) return false;
    const uint32_t value = U32(proto_ + kProtoConstants) + 8 * n;
    if (U32(value + 4) != kTypeString) return false;
    const uint32_t string = U32(value);
    const size_t length = std::strlen(text);
    return Ptr(string) && U32(string + kStringLength) == length &&
           std::memcmp(Mem(string + kStringText), text, length) == 0;
  }
  bool Uses(const char* text) const { return Find(text) < ConstantCount(); }

  // The number of this constant, added to the function if it isn't there. kNone if that fails.
  static constexpr uint32_t kNone = ~0u;
  uint32_t Constant(const char* text) {
    const uint32_t count = ConstantCount();
    if (const uint32_t n = Find(text); n < count) return n;
    const uint32_t string = NewString(text);
    if (!Ptr(string) || !Grow(kProtoConstants, kProtoConstantCount, 8, count + 1)) return kNone;
    const uint32_t value = U32(proto_ + kProtoConstants) + 8 * count;
    W32(value, string);
    W32(value + 4, kTypeString);
    return count;
  }

  bool Replace(const std::vector<uint32_t>& code, uint32_t inserted_at, uint32_t inserted) {
    const uint32_t old_count = CodeCount(), count = static_cast<uint32_t>(code.size());
    // The line table first: with it one size behind, an error message only names a wrong line.
    if (const uint32_t lines = U32(proto_ + kProtoLineCount); lines == old_count && lines != 0) {
      if (!Grow(kProtoLines, kProtoLineCount, 4, count)) return false;
      const uint32_t table = U32(proto_ + kProtoLines);
      for (uint32_t n = count; n-- > inserted_at + inserted;) W32(table + 4 * n, U32(table + 4 * (n - inserted)));
      const uint32_t line = U32(table + 4 * (inserted_at + inserted));
      for (uint32_t n = 0; n < inserted; ++n) W32(table + 4 * (inserted_at + n), line);
    }
    if (!Grow(kProtoCode, kProtoCodeCount, 4, count)) return false;
    const uint32_t out = U32(proto_ + kProtoCode);
    for (uint32_t n = 0; n < count; ++n) W32(out + 4 * n, code[n]);
    return true;
  }

  uint32_t StackSize() const { return U8(proto_ + kProtoStackSize); }
  void SetStackSize(uint32_t size) { *Mem(proto_ + kProtoStackSize) = static_cast<uint8_t>(size); }

 private:
  uint32_t Find(const char* text) const {
    const uint32_t count = ConstantCount();
    uint32_t n = 0;
    while (n < count && !IsConstant(n, text)) ++n;
    return n;
  }

  // Lua allocates and counts its arrays by their exact size, so they are resized through Lua.
  bool Grow(uint32_t array, uint32_t array_count, uint32_t item, uint32_t count) {
    const PPCContext saved = ctx_;
    ctx_.r3.u64 = lua_;
    ctx_.r4.u64 = U32(proto_ + array);
    ctx_.r5.u64 = item * U32(proto_ + array_count);
    ctx_.r6.u64 = item * count;
    __imp__LuaMemory_Realloc_82227940(ctx_, base_);
    const uint32_t block = ctx_.r3.u32;
    ctx_ = saved;
    if (!Ptr(block)) return false;
    W32(proto_ + array, block);
    W32(proto_ + array_count, count);
    return true;
  }

  // The text goes on the game's stack, below the frame in use, for as long as the call takes.
  uint32_t NewString(const char* text) {
    const PPCContext saved = ctx_;
    const uint32_t length = static_cast<uint32_t>(std::strlen(text));
    const uint32_t frame = ctx_.r1.u32 - 256;
    W32(frame, ctx_.r1.u32);
    std::memcpy(Mem(frame + 128), text, length + 1);
    ctx_.r1.u64 = frame;
    ctx_.r3.u64 = lua_;
    ctx_.r4.u64 = frame + 128;
    ctx_.r5.u64 = length;
    __imp__LuaString_New_82227EA0(ctx_, base_);
    const uint32_t string = ctx_.r3.u32;
    ctx_ = saved;
    return string;
  }

  PPCContext& ctx_;
  uint8_t* base_;
  uint32_t lua_;
  uint32_t proto_;
};

bool Apply(LoadedFunction& function, const Check& check) {
  const uint32_t stack = check.scratch + kScratchRegisters;
  if (stack > 250) return false;
  const uint32_t player_family = function.Constant("PlayerFamily");
  const uint32_t question = function.Constant(check.question);
  const uint32_t get_player_hero = function.Constant("GetPlayerHero");
  // An instruction only reaches the first 256 constants as an operand.
  if (player_family == LoadedFunction::kNone || get_player_hero == LoadedFunction::kNone || question > 255)
    return false;

  std::vector<uint32_t> code(function.CodeCount());
  for (uint32_t n = 0; n < code.size(); ++n) code[n] = function.Instruction(n);
  const auto instructions = Instructions(check, player_family, question, get_player_hero);
  if (!Insert(code, check, instructions)) return false;
  if (function.StackSize() < stack) function.SetStackSize(stack);
  return function.Replace(code, check.at, static_cast<uint32_t>(instructions.size()));
}

}  // namespace

void PatchFunction(PPCContext& ctx, uint8_t* base, uint32_t lua, uint32_t proto) {
  LoadedFunction function(ctx, base, lua, proto);
  if (!Ptr(U32(proto + kProtoCode)) || !Ptr(U32(proto + kProtoConstants))) return;
  const auto instruction = [&](uint32_t n) { return function.Instruction(n); };
  const auto is_constant = [&](uint32_t n, const char* text) { return function.IsConstant(n, text); };
  const auto uses = [&](const char* text) { return function.Uses(text); };

  if (IsCleanup(function.CodeCount(), uses)) {
    uint32_t done = 0;
    for (const Check& check : FindCleanupLoops(function.CodeCount(), instruction, is_constant))
      done += Apply(function, check) ? 1 : 0;
    if (done) REXLOG_INFO("[family_protection] {} villager clean-up loop(s) spare the hero's family", done);
  }
  if (IsMonkFilter(function.CodeCount(), uses)) {
    if (const auto check = FindMonkFilter(function.CodeCount(), instruction, is_constant))
      if (Apply(function, *check)) REXLOG_INFO("[family_protection] the monk quest spares the hero's family");
  }
  if (uses("InitialHealth")) {
    if (const auto check = FindAlexHealthCheck(function.CodeCount(), instruction, is_constant))
      if (Apply(function, *check)) REXLOG_INFO("[family_protection] a married Alex isn't killed at low health");
  }
}

}  // namespace fable2::familyprotection

// r3 = the hero's family component, r4 = the villager.
extern "C" void PlayerFamily_Marry_82824C38(PPCContext& __restrict ctx, uint8_t* base) {
  using namespace fable2::guest;
  constexpr uint32_t kVillagerComponent = 26;
  constexpr uint32_t kEvicted = 165;  // a byte, LuaVillager_SetEvicted_827A0DE0
  const uint32_t spouse = ctx.r4.u32;
  __imp__PlayerFamily_Marry_82824C38(ctx, base);
  if (!fable2::config::Get().family_protection) return;
  const uint32_t villager = FindComponent(spouse, kVillagerComponent);
  if (!Ptr(villager) || U8(villager + kEvicted) == 0) return;
  *Mem(villager + kEvicted) = 0;
  REXLOG_INFO("[family_protection] the hero's new spouse is no longer evicted");
}
