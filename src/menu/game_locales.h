// Game-side string loader for locales.txt.
//
// The launcher reads its strings from a single plain-text file, locales.txt,
// staged next to fable_2.exe by the build. The game resolves the same file
// for anything it adds that carries text: menu item labels, the window title.
// One section per key, one line per locale:
//
//   [Game_QuitMenuItem]
//     en = Quit
//     pt-br = Sair (credit: lguscouto (github), human)
//
// Lines starting with "#" or ";" and blank lines are ignored. Text is the
// source of truth: a trailing "(credit: ..., human)"-style suffix is stripped
// (credits/flags stay in the file for the launcher; the game only needs the
// text). Resolution: requested locale -> English -> raw id, the same
// fallback chain the launcher applies.
//
// The file is read and parsed ONCE at startup from host context, via
// InitializeGameLocales() (called from Fable2App::OnConfigurePaths, in host
// startup, before any dialog or config load). The resolvers then run on the guest thread and are
// in-memory lookups: no file I/O, so they are safe to call from the menu
// rebuild (see the "no file I/O in hooks" rule). Editing locales.txt takes
// effect on the next launch. SetGameLocaleFileOverrideForTest() points the
// loader elsewhere (tests, alternate layouts); call
// InitializeGameLocales() afterwards.

#pragma once

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <exception>
#include <filesystem>
#include <initializer_list>
#include <fstream>
#include <iterator>
#include <map>
#include <mutex>
#include <sstream>
#include <string>
#include <string_view>

#ifdef _WIN32
#  include <windows.h>
#elif defined(__linux__)
#  include <unistd.h>
#endif

namespace fable2::menu {

namespace locales_detail {

// Shared shape: lowercased id -> lowercased locale code -> UTF-8 text.
using Parsed = std::map<std::string, std::map<std::string, std::string>>;

inline std::string Trim(std::string_view s) {
  size_t begin = 0;
  while (begin < s.size() && std::isspace(static_cast<unsigned char>(s[begin]))) ++begin;
  size_t end = s.size();
  while (end > begin && std::isspace(static_cast<unsigned char>(s[end - 1]))) --end;
  return std::string(s.substr(begin, end - begin));
}

inline std::string Lowercase(std::string_view s) {
  std::string out(s);
  for (auto& c : out) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
  return out;
}

// Decodes the file's backslash-n escape into a real newline. The file is
// line-based, so multi-line values carry literal backslash-n sequences.
inline std::string DecodeEscapes(std::string_view text) {
  std::string out;
  out.reserve(text.size() + 8);
  for (size_t i = 0; i < text.size(); ++i) {
    if (text[i] == '\\' && i + 1 < text.size() && text[i + 1] == 'n') {
      out += '\n';
      ++i;
    } else {
      out += text[i];
    }
  }
  return out;
}

inline std::u16string Utf8ToUtf16(std::string_view utf8) {
  std::u16string out;
  auto append = [&out](uint32_t cp) {
    if (cp < 0x10000) {
      out.push_back(static_cast<uint16_t>(cp));
    } else {
      cp -= 0x10000;
      out.push_back(static_cast<uint16_t>(0xD800 + (cp >> 10)));
      out.push_back(static_cast<uint16_t>(0xDC00 + (cp & 0x3FF)));
    }
  };
  size_t i = 0;
  while (i < utf8.size()) {
    const uint8_t c = static_cast<uint8_t>(utf8[i]);
    if (c < 0x80) {
      append(c);
      ++i;
      continue;
    }
    uint32_t cp = 0;
    int need = 0;
    if ((c & 0xE0) == 0xC0) { cp = c & 0x1F; need = 1; }
    else if ((c & 0xF0) == 0xE0) { cp = c & 0x0F; need = 2; }
    else if ((c & 0xF8) == 0xF0) { cp = c & 0x07; need = 3; }
    else { ++i; continue; }
    if (i + static_cast<size_t>(need) >= utf8.size()) break;
    bool ok = true;
    for (int k = 1; k <= need; ++k) {
      const uint8_t cc = static_cast<uint8_t>(utf8[i + k]);
      if ((cc & 0xC0) != 0x80) { ok = false; break; }
      cp = (cp << 6) | (cc & 0x3F);
    }
    if (!ok) { ++i; continue; }
    append(cp);
    i += static_cast<size_t>(need) + 1;
  }
  return out;
}

inline bool IsValidKey(std::string_view key) {
  // <Project>_<ID>, Project is Launcher or Game. Only Game_ keys are for the
  // game, but the parser accepts both like the launcher does.
  const std::string_view launcher = "launcher_";
  const std::string_view game = "game_";
  const std::string lower = Lowercase(key);
  std::string rest;
  if (lower.size() >= launcher.size() && lower.substr(0, launcher.size()) == launcher)
    rest = lower.substr(launcher.size());
  else if (lower.size() >= game.size() && lower.substr(0, game.size()) == game)
    rest = lower.substr(game.size());
  else
    return false;
  if (rest.empty()) return false;
  for (char c : rest) {
    if (!std::isalnum(static_cast<unsigned char>(c)) && c != '_') return false;
  }
  return true;
}

inline bool IsValidLocale(std::string_view code) {
  if (code.empty()) return false;
  for (char c : code) {
    if (!std::isalnum(static_cast<unsigned char>(c)) && c != '-') return false;
  }
  return code.front() != '-' && code.back() != '-';
}

// Strip a trailing "(credit: ..., human)"-style suffix. Parentheses that only
// wrap plain text (no credit/human key) are kept, mirroring the launcher.
//
// The opening parenthesis is the one that *matches* the closing one, found by
// counting depth from the right, not the last '(' in the line: a credit may
// contain parentheses of its own ("credit: Jane (github), human"), and taking
// the last one cut the text at the inner bracket and left half the suffix on
// screen -- "Sair (credit: Jane" on the main menu. The launcher's
// MetaSuffixPattern already allows a nested pair; this is the same rule.
inline std::string_view StripMetaSuffix(std::string_view rest) {
  while (!rest.empty() && std::isspace(static_cast<unsigned char>(rest.back())))
    rest.remove_suffix(1);
  if (rest.empty() || rest.back() != ')') return rest;
  size_t open = std::string_view::npos;
  for (size_t i = rest.size(), depth = 0; i > 0; --i) {
    const char c = rest[i - 1];
    if (c == ')') {
      ++depth;
    } else if (c == '(') {
      if (--depth == 0) {
        open = i - 1;
        break;
      }
    }
  }
  if (open == std::string_view::npos) return rest;
  const std::string meta = Lowercase(std::string_view(rest).substr(open));
  if (meta.find("credit") == std::string::npos && meta.find("human") == std::string::npos)
    return rest;
  rest = std::string_view(rest).substr(0, open);
  while (!rest.empty() && std::isspace(static_cast<unsigned char>(rest.back())))
    rest.remove_suffix(1);
  return rest;
}

inline Parsed ParseLocales(const std::string& content) {
  Parsed entries;
  std::string section;
  size_t pos = 0;
  while (pos < content.size()) {
    const size_t nl = content.find('\n', pos);
    const std::string_view raw = nl == std::string::npos
        ? std::string_view(content).substr(pos)
        : std::string_view(content).substr(pos, nl - pos);
    pos = nl == std::string::npos ? content.size() : nl + 1;
    const std::string line = Trim(raw);
    if (line.empty() || line.front() == '#' || line.front() == ';') continue;
    if (line.front() == '[' && line.back() == ']' && line.size() >= 3) {
      const std::string name = Trim(std::string_view(line).substr(1, line.size() - 2));
      section = IsValidKey(name) ? Lowercase(name) : std::string();
      continue;
    }
    if (section.empty()) continue;
    const size_t eq = line.find('=');
    if (eq == std::string::npos) continue;
    const std::string code = Lowercase(Trim(std::string_view(line).substr(0, eq)));
    const std::string text = Trim(StripMetaSuffix(Trim(std::string_view(line).substr(eq + 1))));
    if (!IsValidLocale(code) || text.empty()) continue;
    entries[section][code] = text;
  }
  return entries;
}

inline std::string ExeDirectory() {
#ifdef _WIN32
  wchar_t buf[MAX_PATH];
  const DWORD n = GetModuleFileNameW(nullptr, buf, MAX_PATH);
  if (n > 0 && n < MAX_PATH)
    return std::filesystem::path(buf).parent_path().string();
#elif defined(__linux__)
  char buf[4096];
  const ssize_t len = ::readlink("/proc/self/exe", buf, sizeof(buf) - 1);
  if (len > 0) {
    buf[len] = '\0';
    return std::filesystem::path(buf).parent_path().string();
  }
#endif
  return std::string();
}

}  // namespace locales_detail

struct GameLocalesState {
  std::mutex mutex;
  std::string override_path;
  locales_detail::Parsed parsed;
  bool loaded = false;
};

inline GameLocalesState& GameLocalesMutableState() {
  static GameLocalesState state;
  return state;
}

// Points the loader at a specific file instead of the exe-adjacent default.
// Pass an empty string to restore the default. Call InitializeGameLocales()
// afterwards to re-read; the game never does file I/O per menu rebuild.
inline void SetGameLocaleFileOverrideForTest(const std::string& path) {
  auto& state = GameLocalesMutableState();
  std::lock_guard<std::mutex> lock(state.mutex);
  state.override_path = path;
}

// Reads and parses locales.txt once. Called from host startup, not from the
// guest thread (menu rebuilds). Safe to call repeatedly; re-reading replaces
// the cached data. A missing/unreadable file resolves every key to the raw
// id.
inline void InitializeGameLocales() {
  auto& state = GameLocalesMutableState();
  std::lock_guard<std::mutex> lock(state.mutex);
  std::string path;
  if (!state.override_path.empty()) {
    path = state.override_path;
  } else {
    const std::string exe_dir = locales_detail::ExeDirectory();
    path = exe_dir.empty() ? "locales.txt"
                         : (std::filesystem::path(exe_dir) / "locales.txt").string();
  }
  std::ifstream in(path, std::ios::binary | std::ios::in);
  if (!in) {
    state.parsed = locales_detail::Parsed{};
    state.loaded = true;
    return;
  }
  std::ostringstream ss;
  ss << in.rdbuf();
  state.parsed = locales_detail::ParseLocales(ss.str());
  state.loaded = true;
}

// Resolves `id` to its UTF-8 text in the requested locale: requested -> en ->
// raw id. Runs on the guest thread; the returned text is freshly built (no
// persistent views), so the caller owns it.
inline std::string ResolveGameTextNarrow(std::string_view id, std::string_view locale) {
  auto& state = GameLocalesMutableState();
  std::lock_guard<std::mutex> lock(state.mutex);
  const std::string want = locales_detail::Lowercase(id);
  const std::string lang = locales_detail::Lowercase(locales_detail::Trim(locale));
  std::string result;
  if (state.loaded) {
    const auto it = state.parsed.find(want);
    if (it != state.parsed.end()) {
      const auto sel = it->second.find(lang);
      if (sel != it->second.end()) result = sel->second;
      else {
        const auto en = it->second.find("en");
        if (en != it->second.end()) result = en->second;
      }
    }
  }
  if (result.empty()) result = std::string(id);
  return locales_detail::DecodeEscapes(result);
}

// Formats a resolved string with {0}/{1}/... placeholders, the same style the
// launcher supports. Unknown or out-of-range placeholders are left as-is.
inline std::string FormatGameText(std::string_view text, std::initializer_list<std::string_view> args) {
  std::string out;
  out.reserve(text.size() + args.size() * 8);
  for (size_t i = 0; i < text.size();) {
    if (text[i] == '{') {
      const size_t close = text.find('}', i);
      if (close != std::string_view::npos && close > i + 1 && close < i + 12) {
        try {
          const int n = std::stoi(std::string(text.substr(i + 1, close - i - 1)));
          const std::string_view fallback_key = text.substr(i, close - i + 1);
          if (n >= 0 && n < static_cast<int>(args.size())) {
            out += std::string(*(args.begin() + n));
            i = close + 1;
            continue;
          }
          out += fallback_key;
          i = close + 1;
          continue;
        } catch (const std::exception&) {
          // not a placeholder -- fall through and emit the character
        }
      }
    }
    out += text[i++];
  }
  return out;
}

// Resolves `id` in the requested locale and formats it with the given
// {0}-style placeholders (see FormatGameText).
inline std::string ResolveGameTextF(std::string_view id, std::string_view locale,
                                    std::initializer_list<std::string_view> args) {
  return FormatGameText(ResolveGameTextNarrow(id, locale), args);
}

// The live game locale as seen on the guest thread (set by the menu rebuild
// hook): the same source that swaps the window title, reused by every
// surface that needs the current locale after boot (dialogs, toasts).
struct GuestLocaleState {
  std::mutex mutex;
  std::string last = "en";
};

inline GuestLocaleState& GetGuestLocaleState() {
  static GuestLocaleState state;
  return state;
}

inline void SetLastGuestLocale(const std::string& locale) {
  auto& st = GetGuestLocaleState();
  std::lock_guard<std::mutex> lock(st.mutex);
  st.last = locales_detail::Lowercase(locales_detail::Trim(locale));
  if (st.last.empty()) st.last = "en";
}

inline std::string LastGuestLocale() {
  auto& st = GetGuestLocaleState();
  std::lock_guard<std::mutex> lock(st.mutex);
  return st.last;
}

// Resolves `id` to its UTF-16 text in the requested locale: requested -> en ->
// raw id. Same fallback chain as the launcher; the caller hands the wide text
// to the guest's wide-string slot.
inline std::u16string ResolveGameText(std::string_view id, std::string_view locale) {
  return locales_detail::Utf8ToUtf16(ResolveGameTextNarrow(id, locale));
}

}  // namespace fable2::menu
