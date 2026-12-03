// Project-owned app artwork only. No original game artwork is bundled.
// The window title is localized: it is resolved from locales.txt
// (Game_WindowTitle) against the game's own locale, the same file and
// resolver as the menu labels.
#pragma once
#include <cstring>
#include <filesystem>
#include <fstream>
#include <functional>
#include <string>
#include <string_view>
#include <vector>
#include <rex/filesystem.h>
#include <rex/ui/window.h>
#include "game_locales.h"
#include "guest_language.h"

namespace fable2::branding {

// Set once by the app at startup (OnPostSetup). The guest-thread menu rebuild
// calls OnGuestLocaleSeen with the freshly detected game locale; the app
// marshals the actual SetTitle onto the UI thread. Empty until the app
// registers one — the menu then leaves the window title alone.
inline std::function<void(const std::string&)>& TitleRefreshCallback() {
  static std::function<void(const std::string&)> callback;
  return callback;
}
inline void SetTitleRefreshCallback(std::function<void(const std::string&)> fn) {
  TitleRefreshCallback() = std::move(fn);
}

// Called on the guest thread. Do not touch the window here — the callback
// is the only thing that talks to it.
inline void OnGuestLocaleSeen(uint8_t* base) {
  if (!base) return;
  const std::string locale = fable2::menu::CurrentGuestLanguage(base);
  fable2::menu::SetLastGuestLocale(locale);
  if (auto& cb = TitleRefreshCallback(); cb) cb(locale);
}

// Applies the localized window title. The game may still be mid-boot, so
// callers usually pass "en" at startup; the menu rebuild (post-boot) swaps it
// to the live locale.
inline void ApplyTitle(rex::ui::Window* window, const std::string& locale_code) {
  if (!window) return;
  const std::string title = fable2::menu::ResolveGameTextNarrow("Game_WindowTitle", locale_code);
  if (!title.empty()) window->SetTitle(title);
}

inline void Apply(rex::ui::Window* window) {
  if (!window) return;
  ApplyTitle(window, "en");
  std::ifstream file(rex::filesystem::GetExecutableFolder() / "app-icon.png",
                     std::ios::binary | std::ios::ate);
  if (!file) return;
  auto size = file.tellg();
  if (size < 8 || size > 1024 * 1024) return;
  std::vector<unsigned char> png(static_cast<size_t>(size));
  file.seekg(0);
  if (!file.read(reinterpret_cast<char*>(png.data()), png.size())) return;
  constexpr unsigned char signature[] = {137, 80, 78, 71, 13, 10, 26, 10};
  if (std::memcmp(png.data(), signature, 8) == 0) window->SetIcon(png.data(), png.size());
}
}  // namespace fable2::branding
