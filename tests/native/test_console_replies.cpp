// Native tests for src/core/fable2_console_replies.h: which f2 console replies
// count as failures for the remote-control server's `console` command, and the
// reply that says a waitui timeout dropped the queue.
//
// The cases follow tests/tools/test_run_scenario.py (describe_failures and
// describe_dropped_lines), because tools/run_scenario.py applies the same
// rules to console\out.txt.

#include "catch_amalgamated.hpp"

#include <string>

#include "fable2_console_replies.h"

using fable2::console::replies::IsFailingLine;
using fable2::console::replies::IsQueueDroppedLine;

TEST_CASE("IsFailingLine finds the replies that report a failure", "[console_replies]") {
  SECTION("a host command's ERR, from any command") {
    CHECK(IsFailingLine("[expect] ERR 82F01234 = 0x00000063, expected 0x00000064"));
    CHECK(IsFailingLine("[boot] ERR gave up: title"));
    CHECK(IsFailingLine("[shot] ERR capture failed: no renderer"));
  }

  SECTION("a Lua error and a line that is neither a command nor Lua") {
    CHECK(IsFailingLine("[lua] error: attempt to call a nil value"));
    CHECK(IsFailingLine("[lua] unknown command (and not valid Lua): mony  -- try help"));
    CHECK(IsFailingLine("[lua] unknown command: mony  -- try help"));
  }

  SECTION("a Lua command that says its game call didn't work") {
    for (const char* line : {
             "[lua] money failed: attempt to call a nil value",
             "[lua] failed: attempt to index a nil value",
             "[lua] warp failed: bad argument #1",
             "[lua] give ObjectX failed at 3: no such item",
             "[lua] gametime: not available in this game build",
             "[lua] Timing table not available",
             "[lua] landscape height not available here",
             "[lua] entity not found: Bob",
             "[lua] not found: Debug.Nothing",
             "[lua] not found",
             "[lua] no hero (load a save first)",
             "[lua] usage: time <hour>",
             "[lua] cannot compile (or loadstring unavailable): x(",
         }) {
      INFO(line);
      CHECK(IsFailingLine(line));
    }
  }
}

TEST_CASE("IsFailingLine leaves values and harmless replies alone", "[console_replies]") {
  SECTION("ok replies and replies that only mention ERR") {
    CHECK_FALSE(IsFailingLine("[expect] ok: 82F01234 = 0x00000064"));
    CHECK_FALSE(IsFailingLine("[lua] = ERROR_NONE"));
    CHECK_FALSE(IsFailingLine("[echo] ERRANDS done"));
    CHECK_FALSE(IsFailingLine("[lua] the error count is 0"));
    CHECK_FALSE(IsFailingLine("[status] frames 2606, queued 5, frozen 0, trace off, errors 0"));
  }

  SECTION("a failure word inside a value, after '\"' or '='") {
    for (const char* line : {
             "[lua] = \"Quest failed\"",
             "[lua] title: ok -> \"not found yet\"",
             "[lua] target: ok -> Entity: UID = 1 | Name = \"Guard failed\"",
             "[lua] money: ok -> 5599996",
             "[lua] morality: n/a",
             "[lua] no target",
             "[lua] pose ExpressionFlexLoop: made available for now",
             "[lua] places: (none)",
         }) {
      INFO(line);
      CHECK_FALSE(IsFailingLine(line));
    }
  }

  SECTION("a failure word only as part of a longer word") {
    CHECK_FALSE(IsFailingLine("[lua] unfailed: 3"));
    CHECK_FALSE(IsFailingLine("[lua] failedness 3"));
    CHECK_FALSE(IsFailingLine("[lua] not founded"));
  }

  SECTION("lines that aren't console replies") {
    CHECK_FALSE(IsFailingLine(""));
    CHECK_FALSE(IsFailingLine("ERR something"));
    CHECK_FALSE(IsFailingLine("[] ERR x"));
    CHECK_FALSE(IsFailingLine("[echo] __remote_done 3"));
    CHECK_FALSE(IsFailingLine("[gui] failed: x"));  // only Lua's wording is read; [gui] errors carry ERR
  }
}

TEST_CASE("IsQueueDroppedLine finds the waitui timeout that cleared the queue", "[console_replies]") {
  CHECK(IsQueueDroppedLine("[waitui] ERR timed out waiting for LOAD_CARD_ACTIVE; queued commands dropped"));
  CHECK_FALSE(IsQueueDroppedLine("[waitui] fired: END_LEGAL"));
  CHECK_FALSE(IsQueueDroppedLine("[boot] ERR gave up: title"));
  CHECK_FALSE(IsQueueDroppedLine("[waitui] ERR usage: waitui <event> [timeout]"));
  CHECK_FALSE(IsQueueDroppedLine("[lua] = \"queued commands dropped\""));
}
