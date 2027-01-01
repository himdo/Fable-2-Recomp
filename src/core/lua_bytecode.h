// Lua 5.1 instructions, for the options that change one check in a game script as it is loaded
// (src/core/hotfunc/lua/ScriptPatches.cpp).
//
// An instruction is 32 bits: opcode in bits 0-5, A in 6-13, C in 14-22, B in 23-31, Bx in 14-31.
// A B or C of 256 or more is constant number (value - 256).
//
// No dependencies, so the native tests build it on their own.
#pragma once

#include <cstdint>

namespace fable2::lua {

enum Op : uint32_t {
  kMove = 0,
  kLoadK = 1,
  kLoadBool = 2,
  kGetGlobal = 5,
  kGetTable = 6,
  kSetTable = 9,
  kJmp = 22,
  kEq = 23,
  kTest = 26,
  kCall = 28,
};

inline constexpr uint32_t Opcode(uint32_t i) { return i & 0x3F; }
inline constexpr uint32_t A(uint32_t i) { return (i >> 6) & 0xFF; }
inline constexpr uint32_t B(uint32_t i) { return i >> 23; }
inline constexpr uint32_t C(uint32_t i) { return (i >> 14) & 0x1FF; }
inline constexpr uint32_t Bx(uint32_t i) { return i >> 14; }

// A jump's distance is Bx minus this, counted from the instruction after it.
inline constexpr uint32_t kJumpBias = 131071;

// Reads a function's code. `code(n)` is instruction n; `is_constant(n, text)` says whether constant
// n is that string.
template <typename Code, typename IsConstant>
struct Reader {
  Code code;
  IsConstant is_constant;

  bool Global(uint32_t n, const char* name) const {
    return Opcode(code(n)) == kGetGlobal && is_constant(Bx(code(n)), name);
  }
  bool Field(uint32_t n, const char* name) const {
    const uint32_t i = code(n);
    return Opcode(i) == kGetTable && C(i) >= 256 && is_constant(C(i) - 256, name);
  }
  bool Is(uint32_t n, Op op) const { return Opcode(code(n)) == op; }
};
template <typename Code, typename IsConstant>
Reader(Code, IsConstant) -> Reader<Code, IsConstant>;

}  // namespace fable2::lua
