// Pub games: the mouse as a cursor while a table is open.
//
// Shared state between three places:
//   - PubGame_SendPadToMovie_82EEAF60 (src/core/hotfunc/pubgame/), the guest
//     function that hands the pad to the pub game's Flash movie every frame. Its
//     override stamps "a pub game is running" (Stamp) and passes the cursor to the
//     movie's recomp script (src/gui/pubgame_swf.h, recompCursor.Update).
//   - fable2_hook_pubgame_movie_path (src/core/fable2_hooks.cpp), which picks the
//     patched movie when a table opens and records its stage size (SetMovie).
//   - KeyboardGamepadDriver (src/input/keyboard_gamepad.h): while Active() and the
//     pubgame_mouse_cursor setting is on, it leaves the cursor free (no mouse look),
//     hides the Windows cursor over a patched movie (the movie draws its own
//     pointer), publishes where it is (Publish), reads the keys through the
//     table key map (TableKeyMap), and turns wheel notches into short
//     right-stick pulses (the games change the bet with the right stick).
//
// Everything is atomics: the guest thread and the input poll run apart.
#pragma once

#include <algorithm>
#include <atomic>
#include <cctype>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace fable2::pubgame {

namespace detail {

inline std::string_view Trim(std::string_view s) {
  while (!s.empty() && (s.front() == ' ' || s.front() == '\t')) s.remove_prefix(1);
  while (!s.empty() && (s.back() == ' ' || s.back() == '\t')) s.remove_suffix(1);
  return s;
}

// A key name as the map compares it: upper case, mouse buttons by one name each
// (the spellings input_detail::ParseKey accepts).
inline std::string KeyId(std::string_view name) {
  std::string u;
  for (char c : Trim(name)) u.push_back(static_cast<char>(std::toupper(static_cast<unsigned char>(c))));
  if (u == "LEFTMOUSE") return "LMB";
  if (u == "RIGHTMOUSE") return "RMB";
  if (u == "MIDDLEMOUSE") return "MMB";
  if (u == "XBUTTON1" || u == "SIDEBUTTON1") return "XMB1";
  if (u == "XBUTTON2" || u == "SIDEBUTTON2") return "XMB2";
  return u;
}

inline std::vector<std::string_view> Entries(std::string_view map) {
  std::vector<std::string_view> out;
  size_t start = 0;
  while (start <= map.size()) {
    const size_t comma = map.find(',', start);
    std::string_view entry = Trim(map.substr(start, comma == std::string_view::npos ? map.npos : comma - start));
    if (!entry.empty()) out.push_back(entry);
    if (comma == std::string_view::npos) break;
    start = comma + 1;
  }
  return out;
}

inline std::string EntryKey(std::string_view entry) {
  const size_t colon = entry.find(':');
  return KeyId(colon == std::string_view::npos ? entry : entry.substr(0, colon));
}

}  // namespace detail

// The key map used while a table is open: the overlay's entries
// (pubgame_key_map, "LMB:A,RMB:B,...") first, then every entry of the normal map
// (keyboard_gamepad_map) whose key the overlay doesn't name. A key named in the
// overlay loses all its normal bindings, so "E:X" stops E from also being A.
inline std::string TableKeyMap(std::string_view normal, std::string_view overlay) {
  const auto extra = detail::Entries(overlay);
  std::vector<std::string> taken;
  for (std::string_view e : extra) taken.push_back(detail::EntryKey(e));
  std::string out;
  auto add = [&out](std::string_view e) {
    if (!out.empty()) out.push_back(',');
    out.append(e);
  };
  for (std::string_view e : extra) add(e);
  for (std::string_view e : detail::Entries(normal)) {
    if (std::find(taken.begin(), taken.end(), detail::EntryKey(e)) == taken.end()) add(e);
  }
  return out;
}

inline int64_t NowUs() {
  return std::chrono::duration_cast<std::chrono::microseconds>(
             std::chrono::steady_clock::now().time_since_epoch())
      .count();
}

// The movie update runs once per frame; a gap this long means the table closed.
inline constexpr int64_t kActiveTimeoutUs = 250'000;

struct CursorState {
  std::atomic<int64_t> last_frame_us{0};
  // The patched movie (with recompCursor) is the one playing.
  std::atomic<bool> patched{false};
  std::atomic<double> stage_width{1800};
  std::atomic<double> stage_height{1300};
  // Cursor in the window's client area, 0..1, and the window's shape.
  std::atomic<float> nx{0.5f};
  std::atomic<float> ny{0.5f};
  std::atomic<float> window_aspect{16.0f / 9.0f};
  std::atomic<bool> inside{false};
  std::atomic<bool> moved{false};  // since the guest last took it
  std::atomic<int64_t> last_move_us{0};  // when the mouse was last used: moved or a button held (NowUs)
  std::atomic<int64_t> last_key_us{0};   // when a key of the table key map was last held (NowUs)
  // The input poll's say on the drawn pointer: off while a controller has priority.
  std::atomic<bool> pointer_allowed{true};
  // A mouse button that the table key map sends to A is held (the movie routes
  // that press to a dialog's prompt, see pubgame_swf.h kFlagMouseA).
  std::atomic<bool> mouse_a{false};
  std::atomic<int32_t> wheel{0};   // notches not yet turned into pulses (+ = away from you)
  // The game's aspect float (0x8209FE7C) as the fit-window code first wrote it at
  // startup (0 until then, or with fit_game_to_window off). See NeedsBars.
  std::atomic<float> startup_aspect{0.0f};
  // The table being drawn now needs NeedsBars' letterbox (set by the
  // PubGame_SendPadToMovie_82EEAF60 override every frame, read by TickVideo in
  // src/core/fable2_fit_window_ui.h).
  std::atomic<bool> bars{false};
};

// The movie's pointer stays up this long after the mouse last moved, so keyboard
// or controller play doesn't keep an arrow on the board.
inline constexpr int64_t kPointerIdleUs = 5'000'000;

inline CursorState& State() {
  static CursorState s;
  return s;
}

inline void Stamp(int64_t now_us) { State().last_frame_us.store(now_us, std::memory_order_relaxed); }

inline bool Active(int64_t now_us) {
  const int64_t last = State().last_frame_us.load(std::memory_order_relaxed);
  return last != 0 && now_us - last < kActiveTimeoutUs;
}

// The fit-window code's first aspect write (ApplySize). Only the first one counts.
inline void NoteStartupAspect(float aspect) {
  float none = 0.0f;
  State().startup_aspect.compare_exchange_strong(none, aspect, std::memory_order_relaxed);
}

// Whether a table has to be letterboxed at 16:9 instead of squeezed into the
// window. Something the pub game draws behind the board takes its shape from the
// game's aspect once, at startup, and never again (Reported: start at 16:9, sit
// down, maximize to 21:9: the background beside the board is stretched; getting
// up and sitting down again doesn't fix it; a game started wide is fine). Which
// game code caches it is not traced yet (like the frozen-scene snapshots in
// docs/feature/fit_window/technical.md). So once the aspect has moved away from
// the startup one, the table is shown as the original game shows it: the 16:9
// frame, letterboxed, the board not squeezed.
inline bool NeedsBars(float startup_aspect, float guest_aspect) {
  return startup_aspect > 0.0f && std::abs(guest_aspect - startup_aspect) >= 0.01f;
}

// The letterbox for this frame of a table: NeedsBars now, or it was on at this
// same table (`seated`: a frame of it came just before). Once on, it stays until
// the player leaves, since the table also keeps a picture from when it opened:
// (Reported) forcing 21:9 at a table, then back to the window's own shape, left
// a thin strip of old picture at each side until the table was reopened.
inline bool KeepBars(bool needs_bars, bool seated, bool had_bars) {
  return needs_bars || (seated && had_bars);
}

inline void SetMovie(bool patched, double stage_width, double stage_height) {
  CursorState& s = State();
  s.patched.store(patched);
  s.stage_width.store(stage_width);
  s.stage_height.store(stage_height);
}

// The input poll's view of the cursor. `moved` latches until TakeMoved.
inline void Publish(float nx, float ny, float window_aspect, bool inside) {
  CursorState& s = State();
  const float old_x = s.nx.exchange(nx, std::memory_order_relaxed);
  const float old_y = s.ny.exchange(ny, std::memory_order_relaxed);
  s.window_aspect.store(window_aspect, std::memory_order_relaxed);
  s.inside.store(inside, std::memory_order_relaxed);
  if (old_x != nx || old_y != ny) {
    s.moved.store(true, std::memory_order_relaxed);
    s.last_move_us.store(NowUs(), std::memory_order_relaxed);
  }
}

inline bool TakeMoved() { return State().moved.exchange(false, std::memory_order_relaxed); }

// Whether the movie should draw its pointer: the cursor is over the window, the
// mouse moved lately, and no controller has priority. Pure over its inputs.
// The dialogs show their prompts as plain words (no key icons) while the mouse is
// the way in: keyboard and mouse are the active device, no controller has
// priority, and the mouse was used since the last key. Unlike PointerShown this
// doesn't depend on focus, the window or idling.
inline bool MouseWords(bool enabled, bool allowed, bool keyboard_device, int64_t last_mouse_us,
                       int64_t last_key_us) {
  return enabled && allowed && keyboard_device && last_mouse_us != 0 && last_mouse_us >= last_key_us;
}

inline bool PointerShown(bool inside, bool allowed, int64_t last_move_us, int64_t now_us) {
  return inside && allowed && last_move_us != 0 && now_us - last_move_us < kPointerIdleUs;
}

inline void FeedWheel(int notches) { State().wheel.fetch_add(notches, std::memory_order_relaxed); }

// Turns wheel notches into right-stick pulses, one notch at a time: the stick is
// held for kPulsePolls polls, then left centred for as long, so each notch reads
// as one new push (the games repeat a held stick on a timer). Returns the stick
// Y to report this poll (0 when idle). Pure over `phase`, so it can be tested.
inline constexpr int kPulsePolls = 3;
inline int32_t WheelPulse(int& phase, int& direction, std::atomic<int32_t>& wheel) {
  if (phase == 0) {
    const int32_t pending = wheel.load(std::memory_order_relaxed);
    if (pending == 0) return 0;
    direction = pending > 0 ? 1 : -1;
    wheel.fetch_sub(direction, std::memory_order_relaxed);
    phase = 2 * kPulsePolls;
  }
  --phase;
  return phase >= kPulsePolls ? direction * 32767 : 0;
}

}  // namespace fable2::pubgame
