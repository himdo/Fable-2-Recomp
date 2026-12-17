// Title bar (game_branding.h + fable2_title_bar.h): the composed title --
// localized name, renderer, live "FPS/Host: real/internal" meter -- and the
// fps sampler's pure math.
#include <filesystem>
#include <fstream>
#include <string>

// The game PCH (generated) carries the REX_LOAD_* macros guest_language.h
// needs; the native tests have no PCH of their own. CI never runs codegen, so
// without the generated PCH fall back to the load macros that header uses;
// its addresses are all below 0xE0000000, so the host offset is always 0.
#if __has_include("fable_2_pch.h")
#include "fable_2_pch.h"
#else
#define REX_PHYS_HOST_OFFSET(addr) 0u
#define REX_LOAD_U8(x) \
  (*(const volatile uint8_t*)(base + (uint32_t)(x) + REX_PHYS_HOST_OFFSET(x)))
#define REX_LOAD_U16(x) \
  (__builtin_bswap16(*(const volatile uint16_t*)(base + (uint32_t)(x) + REX_PHYS_HOST_OFFSET(x))))
#define REX_LOAD_U32(x) \
  (__builtin_bswap32(*(const volatile uint32_t*)(base + (uint32_t)(x) + REX_PHYS_HOST_OFFSET(x))))
#define REX_LOAD_U64(x) \
  (__builtin_bswap64(*(const volatile uint64_t*)(base + (uint64_t)(x) + REX_PHYS_HOST_OFFSET(x))))
#endif

#include "catch_amalgamated.hpp"
#include "fable2_title_bar.h"
#include "game_branding.h"

namespace {

namespace fs = std::filesystem;

const char* kSample =
    "[Game_WindowTitle]\n"
    "  en = Fable 2 Recompiled\n"
    "  de-de = Fable 2 Recompiled\n";

struct LocaleFile {
  fs::path dir;
  fs::path file;
  explicit LocaleFile(const char* name) {
    dir = fs::temp_directory_path() / "fable2-title-bar-test" / name;
    fs::remove_all(dir);
    fs::create_directories(dir);
    file = dir / "locales.txt";
    { std::ofstream out(file, std::ios::binary | std::ios::trunc);
      out << kSample; }
  }
  ~LocaleFile() {
    std::error_code ec;
    fs::remove_all(dir, ec);
  }
};

// The branding state is process-wide; every TEST_CASE in this file starts
// from the same clean slate.
void ResetBranding() {
  fable2::branding::RendererName() = "";
  fable2::branding::TitleRealFps().store(-1);
  fable2::branding::TitleGuestFps().store(-1);
}

}  // namespace

TEST_CASE("the title composes the localized name alone before anything is measured") {
  LocaleFile tmp("title-only");
  fable2::menu::SetGameLocaleFileOverrideForTest(tmp.file.string());
  fable2::menu::InitializeGameLocales();
  ResetBranding();

  CHECK(fable2::branding::ComposeTitle("en") == "Fable 2 Recompiled");
  // An unknown locale falls back to English, like every other title string.
  CHECK(fable2::branding::ComposeTitle("fr-fr") == "Fable 2 Recompiled");
}

TEST_CASE("the title adds the renderer once the app has named it") {
  LocaleFile tmp("renderer");
  fable2::menu::SetGameLocaleFileOverrideForTest(tmp.file.string());
  fable2::menu::InitializeGameLocales();
  ResetBranding();

  fable2::branding::RendererName() = "Vulkan";
  CHECK(fable2::branding::ComposeTitle("en") == "Fable 2 Recompiled - Vulkan");
  fable2::branding::RendererName() = "D3D12";
  CHECK(fable2::branding::ComposeTitle("en") == "Fable 2 Recompiled - D3D12");
}

TEST_CASE("the title adds the FPS/Host meter once the guest renders") {
  LocaleFile tmp("meter");
  fable2::menu::SetGameLocaleFileOverrideForTest(tmp.file.string());
  fable2::menu::InitializeGameLocales();
  ResetBranding();
  fable2::branding::RendererName() = "Vulkan";

  // Measured rates: the real system's present rate first, the guest's second.
  fable2::branding::TitleRealFps().store(60);
  fable2::branding::TitleGuestFps().store(30);
  CHECK(fable2::branding::ComposeTitle("en") ==
        "Fable 2 Recompiled - Vulkan - FPS/Host: 60/30");

  // Before the guest produces its first frame the meter stays out, even
  // though the present rate is already measured.
  fable2::branding::TitleGuestFps().store(-1);
  CHECK(fable2::branding::ComposeTitle("en") == "Fable 2 Recompiled - Vulkan");

  // The localized name carries through with the meter attached.
  fable2::branding::TitleGuestFps().store(30);
  CHECK(fable2::branding::ComposeTitle("de-de") ==
        "Fable 2 Recompiled - Vulkan - FPS/Host: 60/30");
}

TEST_CASE("the fps sampler's math rounds to whole fps") {
  // Real system: present-count delta over the sample window.
  CHECK(fable2::titlebar::HostFpsFromPresents(60, 1.0) == 60);
  CHECK(fable2::titlebar::HostFpsFromPresents(30, 1.0) == 30);
  CHECK(fable2::titlebar::HostFpsFromPresents(299, 10.0) == 30);  // 29.9 -> 30
  CHECK(fable2::titlebar::HostFpsFromPresents(0, 1.0) == 0);      // a stalled present rate
  CHECK(fable2::titlebar::HostFpsFromPresents(60, 0.0) == -1);    // no window yet

  // Guest: microseconds per frame from the perf registry.
  CHECK(fable2::titlebar::GuestFpsFromFrameUs(33333) == 30);   // 1e6/33333 = 30.0003
  CHECK(fable2::titlebar::GuestFpsFromFrameUs(16667) == 60);   // 1e6/16667 = 59.9988
  CHECK(fable2::titlebar::GuestFpsFromFrameUs(0) == -1);       // no frame yet
  CHECK(fable2::titlebar::GuestFpsFromFrameUs(-5) == -1);      // uninitialised
}
