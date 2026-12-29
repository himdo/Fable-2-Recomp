// Scheduling decisions shared by the entity visibility hooks.
// The entity owns its two timestamps and its last visibility result.
#pragma once

#include <bit>
#include <cstdint>

namespace fable2::visibility {

// A wrapped difference is signed, including at the frame counter boundary.
constexpr int32_t Age(uint32_t now, uint32_t previous) {
  return std::bit_cast<int32_t>(now - previous);
}

// The two fields are different. LastCheck advances even on a skipped phase,
// LastRefresh advances only after the actual distance and visibility queries.
enum class Check { AlreadyChecked, Refresh, CheckPhase };
constexpr Check NextCheck(uint32_t tick, uint32_t last_check, uint32_t last_refresh) {
  if (std::bit_cast<int32_t>(tick) <= std::bit_cast<int32_t>(last_check))
    return Check::AlreadyChecked;
  return Age(tick, last_refresh) > 5 ? Check::Refresh : Check::CheckPhase;
}

// Retain the intermediate values consumed by the guest calling convention.
// The high product implements division by 251 for unsigned 32-bit keys.
struct Phase {
  uint32_t mixed;
  uint32_t high;
  uint32_t offset;
  constexpr bool Due(uint32_t tick) const { return ((tick + offset) & 3u) == 0; }
};

constexpr Phase ActorPhase(uint32_t high_word, uint32_t low_word) {
  const auto mixed = std::rotl((high_word | low_word) * 9377u + 9439u, 19);
  const auto high = static_cast<uint32_t>((uint64_t{mixed} * 0x828cbfbfu) >> 32);
  return {mixed, high, mixed - (high >> 7) * 251u};
}

// Read the cached visibility byte only when needed. A recent timestamp is
// sufficient for nearby actors. A stale one always rejects the actor.
enum class Decision { UseCached, Accept, Reject };
constexpr Decision RenderHistory(int32_t age, bool in_range) {
  if (age > 30) return Decision::Reject;
  if (age < 4 && in_range) return Decision::Accept;
  return Decision::UseCached;
}

}  // namespace fable2::visibility
