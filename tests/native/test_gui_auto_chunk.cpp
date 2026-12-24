// The queue of GUI Lua chunks that features post (src/core/gui_auto_chunk.h). Only the queue:
// running the Lua needs the game.
#include "catch_amalgamated.hpp"

#include "src/core/gui_auto_chunk.h"

using namespace fable2::guilua;

TEST_CASE("GUI auto chunks") {
  while (TakeAutoChunk()) {
  }
  SECTION("nothing is pending at first") {
    CHECK_FALSE(Auto().pending.load());
    CHECK_FALSE(TakeAutoChunk().has_value());
  }
  SECTION("two features posting at once both get their turn, in order") {
    PostAutoChunk("game page", "difficulty row", nullptr);
    PostAutoChunk("controls page", "invert rows", nullptr);
    CHECK(TakeAutoChunk()->code == "difficulty row");
    CHECK(Auto().pending.load());
    CHECK(TakeAutoChunk()->code == "invert rows");
    CHECK_FALSE(Auto().pending.load());
  }
  SECTION("posting the same chunk again keeps one, with the new callback") {
    int old_calls = 0, new_calls = 0;
    PostAutoChunk("page", "row", [&](PPCContext&, uint8_t*, const std::string&) { ++old_calls; });
    PostAutoChunk("page", "row", [&](PPCContext&, uint8_t*, const std::string&) { ++new_calls; });
    const auto chunk = TakeAutoChunk();
    REQUIRE(chunk.has_value());
    PPCContext ctx{};
    chunk->done(ctx, nullptr, "ok ready");
    CHECK(old_calls == 0);
    CHECK(new_calls == 1);
    CHECK_FALSE(TakeAutoChunk().has_value());
  }
  SECTION("a chunk whose screen isn't up goes behind the others and stays pending") {
    PostAutoChunk("closed page", "waits", nullptr);
    PostAutoChunk("open page", "runs", nullptr);
    RetryAutoChunk(std::move(*TakeAutoChunk()));
    CHECK(TakeAutoChunk()->code == "runs");
    CHECK(Auto().pending.load());
    CHECK(TakeAutoChunk()->code == "waits");
  }
  SECTION("a chunk posted again while it was being tried isn't doubled") {
    PostAutoChunk("page", "row", nullptr);
    auto tried = TakeAutoChunk();
    PostAutoChunk("new page", "row", nullptr);
    RetryAutoChunk(std::move(*tried));
    CHECK(TakeAutoChunk()->where == "new page");
    CHECK_FALSE(TakeAutoChunk().has_value());
  }
}
