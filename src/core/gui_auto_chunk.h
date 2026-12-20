// fable_2 - a one-shot GameFace (GUI) Lua chunk that a feature asks for, run by the GUI Lua
// bridge (src/core/fable2_gui_lua.h) in the first GameFace state that calls a hooked native
// and meets `where`.
//
// Why: GUI Lua may only run on the state that is calling a native right now, on the GUI
// thread (running it on any other state corrupted the VM; see fable2_gui_lua.h drain). A
// feature in another file can't include that header (it defines the hooks), so it posts its
// chunk here instead. Used by the rows added to the options pages (Options > Game:
// src/core/hotfunc/difficulty/OptionsDifficultyRow.cpp, Options > Controls:
// src/core/hotfunc/camera/OptionsControlsRows.cpp). The options screen fills all its pages when
// it opens, so several chunks can be waiting at once.
#pragma once

#include <algorithm>
#include <atomic>
#include <cstdint>
#include <deque>
#include <functional>
#include <mutex>
#include <optional>
#include <string>
#include <utility>

#include <rex/ppc/context.h>

namespace fable2::guilua {

struct AutoChunk {
  std::string where;  // a Lua expression; the chunk only runs in a state where it is true
  std::string code;   // the chunk body; it returns a value (the bridge returns "ok <value>")
  // Called on the GUI thread with the chunk's result ("ok ..." / "error ..."); ctx may be used
  // for guest calls but must be left as it was.
  std::function<void(PPCContext&, uint8_t*, const std::string&)> done;
};

struct AutoChunks {
  std::atomic<bool> pending{false};  // the queue isn't empty (read without the lock)
  std::mutex mu;
  std::deque<AutoChunk> queue;
};

inline AutoChunks& Auto() {
  static AutoChunks a;
  return a;
}

// Any thread. Posting the same code again replaces the one that hasn't run yet.
inline void PostAutoChunk(std::string where, std::string code,
                          std::function<void(PPCContext&, uint8_t*, const std::string&)> done) {
  AutoChunks& a = Auto();
  std::lock_guard<std::mutex> lock(a.mu);
  AutoChunk chunk{std::move(where), std::move(code), std::move(done)};
  const auto same = std::find_if(a.queue.begin(), a.queue.end(),
                                 [&](const AutoChunk& c) { return c.code == chunk.code; });
  if (same != a.queue.end()) {
    *same = std::move(chunk);
  } else {
    a.queue.push_back(std::move(chunk));
  }
  a.pending.store(true);
}

// The bridge: the next chunk to try, taken out of the queue.
inline std::optional<AutoChunk> TakeAutoChunk() {
  AutoChunks& a = Auto();
  std::lock_guard<std::mutex> lock(a.mu);
  if (a.queue.empty()) return std::nullopt;
  AutoChunk chunk = std::move(a.queue.front());
  a.queue.pop_front();
  a.pending.store(!a.queue.empty());
  return chunk;
}

// The bridge: this state didn't meet the chunk's `where`. It goes to the back, so a chunk whose
// screen isn't up doesn't hold up the others; one posted again meanwhile wins.
inline void RetryAutoChunk(AutoChunk chunk) {
  AutoChunks& a = Auto();
  std::lock_guard<std::mutex> lock(a.mu);
  const bool posted_again = std::any_of(a.queue.begin(), a.queue.end(),
                                        [&](const AutoChunk& c) { return c.code == chunk.code; });
  if (!posted_again) a.queue.push_back(std::move(chunk));
  a.pending.store(true);
}

}  // namespace fable2::guilua
