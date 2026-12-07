// fable_2 - Reading f2 console replies: which ones report a failure, and which
// one says the console dropped its queue.
//
// Used by the remote-control server's `console` command
// (src/input/remote_control_server.h) and by run_remote in fable2_console.h.
// tools/run_scenario.py applies the same rules to console\out.txt (FAILURE,
// LUA_FAILURES, LUA_FAILURE and DROPPED there); change both together.
//
// No SDK or game dependencies, so tests/native/test_console_replies.cpp can
// test it on its own.

#pragma once

#include <initializer_list>
#include <string_view>

namespace fable2::console::replies {

namespace detail {

inline bool IsWordChar(char c) {
  return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_';
}

inline bool StartsWith(std::string_view s, std::string_view prefix) {
  return s.substr(0, prefix.size()) == prefix;
}

inline bool EndsWith(std::string_view s, std::string_view suffix) {
  return s.size() >= suffix.size() && s.substr(s.size() - suffix.size()) == suffix;
}

// True when `word` appears in `line` as a whole word (or words) and starts
// before `limit`: run_scenario.py's [^"=]*\b(failed|...)\b.
inline bool HasWordBefore(std::string_view line, size_t limit, std::string_view word) {
  for (size_t at = line.find(word); at != std::string_view::npos && at < limit;
       at = line.find(word, at + 1)) {
    const bool start_ok = at == 0 || !IsWordChar(line[at - 1]);
    const size_t end = at + word.size();
    const bool end_ok = end >= line.size() || !IsWordChar(line[end]);
    if (start_ok && end_ok) return true;
  }
  return false;
}

}  // namespace detail

// A reply that reports a failure:
//  - "[tag] ERR ..." from any host command (a failed `expect`, `boot`, `shot`);
//  - "[lua] error: ..." (a Lua error) and "[lua] unknown command ..." (a line
//    that is neither a console command nor Lua, such as a typo);
//  - a Lua command whose game call didn't work, as console_cmds.lua words it:
//    "<label> failed: ...", "<label>: not available in this game build",
//    "entity not found: ...", "no hero (load a save first)", "usage: ...",
//    "cannot compile ...". The word must come before any '"' or '=', so a
//    value such as `[lua] = "Quest failed"` doesn't count.
inline bool IsFailingLine(std::string_view line) {
  using detail::StartsWith;
  if (line.empty() || line[0] != '[') return false;
  const size_t close = line.find(']');
  if (close != std::string_view::npos && close > 1 && line.substr(close + 1, 5) == " ERR ") return true;

  constexpr std::string_view kLua = "[lua] ";
  if (!StartsWith(line, kLua)) return false;
  const std::string_view rest = line.substr(kLua.size());
  for (std::string_view start : {"error:", "unknown command", "no hero (load a save first)", "usage: ",
                                 "cannot compile"})
    if (StartsWith(rest, start)) return true;

  const size_t limit = rest.find_first_of("\"=");
  for (std::string_view word : {"failed", "not available", "not found"})
    if (detail::HasWordBefore(rest, limit, word)) return true;
  return false;
}

// The reply a timed-out `waitui` prints when it clears the console's queue
// (poll in fable2_console.h). Everything queued after it, a remote request's
// end marker included, is gone.
inline bool IsQueueDroppedLine(std::string_view line) {
  return detail::StartsWith(line, "[waitui] ERR ") && detail::EndsWith(line, "queued commands dropped");
}

}  // namespace fable2::console::replies
