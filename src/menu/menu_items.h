// Menu items the recomp adds to the game's own menus.

#pragma once

#include <functional>
#include <string_view>

#include "../core/fable2_bench_menu.h"

namespace fable2::menu {

struct MenuItem {
  // Unique item name the game passes back when the item is chosen.
  std::string_view id;
  // Key into locales.txt (namespaced Game_<ID>), resolved per build against
  // the guest's active locale: requested -> en -> raw id.
  std::string_view label;
  // Nothing for an item that only opens its submenu: the game does that.
  void (*activate)();
  // The id of the item whose submenu it is in; "Root" is the main menu itself.
  std::string_view parent = "Root";
};

// Called on the game thread; the app closes the window from the UI thread.
void SetQuitHandler(std::function<void()> handler);
void QuitGame();

inline constexpr MenuItem kMainMenuItems[] = {
    {"RecompOptions", "Game_OptionsMenuItem", nullptr},
    {"RecompBenchmark", "Game_BenchmarkMenuItem", fable2::bench::OpenMenu, "RecompOptions"},
    {"RecompQuit", "Game_QuitMenuItem", QuitGame},
};

}  // namespace fable2::menu
