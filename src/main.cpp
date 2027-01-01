// fable_2 - ReXGlue Recompiled Project

#include "generated/default/fable_2_init.h"

// F5 -> run external Lua file. Must be included before fable_2_app.h (which
// pulls in keyboard_gamepad.h, which calls fable2::f5lua::poll_f5() per frame).
#include "fable2_f5_lua.h"
#include "fable2_console.h"  // opt-in developer command line

// Photo mode (F6): world freeze, free camera, lens and colour settings,
// screenshots. Defines strong overrides of three recompiled functions and must
// come before fable2_state_probe.h (which chains the pad-read override).
#include "fable2_photo_mode.h"

#include "fable_2_app.h"
#include "fps_meter.h"
#include "fable2_morph_release_defer.h"
#include "fable2_text_probe.h"
#include "fable2_glyph_probe.h"
#include "fable2_hotfuncs.h"
#include "fable2_heap_scan.h"
#include "fable2_text_append.h"
#include "fable2_state_probe.h"
#include "fable2_menu_probe.h"  // main-menu input path (mod-menu hook points)
#include "fable2_modmenu.h"  // 6th "MOD OPTION" selectable main-menu item
#ifdef _WIN32
// Windows-only diagnostics (vectored exception handler / toolhelp thread dump).
#include "fable2_av_probe.h"  // self-installs a guest-PC AV logger (VEH)
#include "fable2_stall_dump.h"  // self-installs a render-stall thread dumper
#endif
// #include "fable2_ui_render_probe.h"
#include "keyboard_gamepad.h"

REX_TITLE_APP(Fable2App)
