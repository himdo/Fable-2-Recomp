// Menu items the recomp adds to the game's own menus.

#pragma once

#include <functional>
#include <string>
#include <string_view>

// The co-op items' own logic: their labels carry an address, and they are
// hidden unless [net] online_coop is on.
#include "coop_menu.h"

namespace fable2::menu {

struct MenuItem {
  // Unique item name the game passes back when the item is chosen.
  std::string_view id;
  // Key into locales.txt (namespaced Game_<ID>), resolved per build against
  // the guest's active locale: requested -> en -> raw id.
  std::string_view label;
  void (*activate)();
  // Optional. When set, the label is this instead of `label` resolved -- for
  // an item whose text carries something only known at runtime, such as an
  // address. It is called while the menu is being built, on the game thread,
  // so it must do no more than read and format.
  std::u16string (*text)(std::string_view locale) = nullptr;
  // Optional. When set and false, the item is not added at all. An item that
  // belongs to a feature nobody turned on should not be in the menu.
  bool (*visible)() = nullptr;
};

// Called on the game thread; the app closes the window from the UI thread.
void SetQuitHandler(std::function<void()> handler);
void QuitGame();

inline constexpr MenuItem kMainMenuItems[] = {
    {"RecompCoopHost", "Game_CoopHostMenuItem", CoopHost, CoopHostLabel, CoopItemsVisible},
    {"RecompCoopJoin", "Game_CoopJoinMenuItem", CoopJoin, CoopJoinLabel, CoopItemsVisible},
    {"RecompQuit", "Game_QuitMenuItem", QuitGame},
};

}  // namespace fable2::menu
