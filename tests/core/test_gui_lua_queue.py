"""Check that the GUI Lua queue is only touched under its lock.

src/core/fable2_gui_lua.h runs developer-console Lua chunks inside GameFace's own Lua state.
The console thread queues a chunk (enqueue, enqueue_all) in State::pending, a std::deque
guarded by State::mu, and the GUI thread runs it from drain(). drain() is called by the three
GameFace native hooks: GameFace_LuaGetElement_82BB68D8, GameFace_LuaGetAttribute_82BB6CA0 and
GameFace_LuaSetAttribute_82BB7100. Those hooks used to check `s.pending.empty()` without the
lock while the console thread pushed. That is a data race on the deque, which is undefined
behaviour (a torn read can crash the game or lose a command). getAttribute alone runs about
2,700 times a second, so the unlocked read ran constantly; it races whenever a window resize
or a console command pushes at the same moment.

The fix keeps a State::has_work flag (std::atomic<bool>) next to the deque. Every change to the
queue is followed by has_work.store(...) while s.mu is held, and the hooks read
has_work.load(...) instead of the deque. CI can't build the game, so these tests read the
header and check these rules in the source:

1. The hook bodies never read `.pending` and do call `has_work.load(`.
2. Every queue change (`pending.push_back(`, `push_front(`, `pop_front(` and the other deque
   mutators) is followed by a `has_work.store(` placed directly in the same block (not in a
   nested one) before that block closes, so the flag is updated on every path that changed
   the queue.
3. Every `has_work.store(`, and every use of s.pending, s.states and s.results, sits in a
   block that holds s.mu: a std::lock_guard, unique_lock or scoped_lock on s.mu declared
   earlier in the same block or in an enclosing one.

Comments, string literals (the Lua prelude is a raw string full of braces) and preprocessor
lines are blanked out first, and blocks are found by matching braces.
"""
from functools import lru_cache
from pathlib import Path
import re

ROOT = Path(__file__).resolve().parents[2]
HEADER = ROOT / "src" / "core" / "fable2_gui_lua.h"

RAW_STRING = re.compile(r'(?:u8|[uUL])?R"([^()\\\s]{0,16})\(')
QUEUE_READ = re.compile(r"(?:\.|->)\s*pending\b")
QUEUE_CHANGE = re.compile(
    r"\bpending\s*(?:\.|->)\s*(push_back|push_front|pop_front|pop_back|emplace_back|"
    r"emplace_front|erase|insert|clear)\s*\(")
FLAG_STORE = re.compile(r"\bhas_work\s*\.\s*store\s*\(")
FLAG_LOAD = re.compile(r"\bhas_work\s*\.\s*load\s*\(")
GUARDED_USE = re.compile(r"\bs\s*\.\s*(pending|states|results)\b")
LOCK = re.compile(
    r"\bstd\s*::\s*(?:lock_guard|unique_lock|scoped_lock)\s*(?:<[^<>;]*>)?\s*\w+\s*"
    r"[({]\s*s\s*\.\s*mu\s*[)}]")


def strip_comments_and_strings(text):
    """Blank out comments, string and char literals and preprocessor lines, keeping length and newlines."""
    out = list(text)
    n = len(text)

    def blank(start, end):
        for k in range(start, min(end, n)):
            if out[k] != "\n":
                out[k] = " "

    i = 0
    line_start = True
    while i < n:
        c = text[i]
        if c == "\n":
            line_start = True
            i += 1
        elif c in " \t\r":
            i += 1
        elif line_start and c == "#":
            j = i
            while j < n and not (text[j] == "\n" and text[j - 1] != "\\"):
                j += 1
            blank(i, j)
            i = j
        elif text.startswith("//", i):
            j = text.find("\n", i)
            j = n if j < 0 else j
            blank(i, j)
            i = j
        elif text.startswith("/*", i):
            j = text.find("*/", i + 2)
            j = n if j < 0 else j + 2
            blank(i, j)
            i = j
        elif (raw := RAW_STRING.match(text, i)) and (i == 0 or not (text[i - 1].isalnum() or text[i - 1] == "_")):
            close = text.find(")" + raw.group(1) + '"', raw.end())
            j = n if close < 0 else close + len(raw.group(1)) + 2
            blank(i, j)
            i = j
        elif c in "\"'":
            j = i + 1
            while j < n and text[j] != c and text[j] != "\n":
                j += 2 if text[j] == "\\" else 1
            blank(i, j + 1)
            i = j + 1
        else:
            line_start = False
            i += 1
    return "".join(out)


def blocks(code):
    """Every brace pair in stripped `code` as (open, close) offsets, or None if the braces don't balance."""
    pairs, stack = [], []
    for m in re.finditer(r"[{}]", code):
        if m.group() == "{":
            stack.append(m.start())
        elif not stack:
            return None
        else:
            pairs.append((stack.pop(), m.start()))
    return sorted(pairs) if not stack else None


def enclosing(pairs, pos):
    """The blocks around `pos`, innermost first."""
    return sorted((b for b in pairs if b[0] < pos < b[1]), reverse=True)


def innermost(pairs, pos):
    """The innermost block around `pos`, or None at file level."""
    around = enclosing(pairs, pos)
    return around[0] if around else None


def line_of(code, pos):
    """The 1-based line number of offset `pos`."""
    return code.count("\n", 0, pos) + 1


def function_body(code, name):
    """The text between the braces of the definition of `name` in stripped `code`, or None.

    A call such as `name(x);` is skipped: only `name(...)` followed by `{` is a definition.
    """
    pairs = blocks(code) or []
    for m in re.finditer(r"(?<![\w:])" + re.escape(name) + r"\s*\(", code):
        depth, j = 0, m.end() - 1
        while j < len(code):
            depth += {"(": 1, ")": -1}.get(code[j], 0)
            if depth == 0:
                break
            j += 1
        j += 1
        while j < len(code) and code[j].isspace():
            j += 1
        if j < len(code) and code[j] == "{":
            close = next((c for o, c in pairs if o == j), None)
            if close is not None:
                return code[j + 1:close]
    return None


def hook_findings(code, name):
    """What is wrong with hook `name` in stripped `code`: [] when it only reads has_work."""
    body = function_body(code, name)
    if body is None:
        return [f"{name}: no definition found"]
    findings = []
    if QUEUE_READ.search(body):
        findings.append(f"{name}: reads the queue (.pending) on the GUI thread")
    if not FLAG_LOAD.search(body):
        findings.append(f"{name}: does not check has_work.load(")
    return findings


def queue_changes(code):
    """(offset, mutator) for every change to the pending queue in stripped `code`."""
    return [(m.start(), m.group(1)) for m in QUEUE_CHANGE.finditer(code)]


def unflagged_changes(code):
    """Queue changes with no has_work.store( after them directly in the same block."""
    pairs = blocks(code) or []
    findings = []
    for pos, mutator in queue_changes(code):
        block = innermost(pairs, pos)
        end = block[1] if block else len(code)
        stores = [m.start() for m in FLAG_STORE.finditer(code, pos, end)]
        if not any(innermost(pairs, s) == block for s in stores):
            findings.append(f"line {line_of(code, pos)}: pending.{mutator}( has no has_work.store( "
                            "after it in the same block")
    return findings


def holds_lock(code, pairs, pos):
    """True when a lock on s.mu is declared before `pos` directly in a block around it."""
    for block in enclosing(pairs, pos):
        for m in LOCK.finditer(code, block[0], pos):
            if innermost(pairs, m.start()) == block:
                return True
    return False


def unlocked_stores(code):
    """has_work.store( calls in stripped `code` made without holding s.mu."""
    pairs = blocks(code) or []
    return [f"line {line_of(code, m.start())}: has_work.store( without s.mu"
            for m in FLAG_STORE.finditer(code) if not holds_lock(code, pairs, m.start())]


def unlocked_uses(code):
    """Uses of s.pending, s.states or s.results in stripped `code` made without holding s.mu."""
    pairs = blocks(code) or []
    return [f"line {line_of(code, m.start())}: s.{m.group(1)} without s.mu"
            for m in GUARDED_USE.finditer(code) if not holds_lock(code, pairs, m.start())]


@lru_cache(maxsize=None)
def header():
    """The stripped text of fable2_gui_lua.h."""
    return strip_comments_and_strings(HEADER.read_text(encoding="utf-8"))


FIXED_HOOK = """
extern "C" void Hook_82000000(PPCContext& ctx, uint8_t* base) {
  auto& s = S();
  if (s.armed.load(std::memory_order_relaxed) && !s.busy) {
    if (s.has_work.load(std::memory_order_acquire)) drain(ctx, base);
  }
  __imp__Hook_82000000(ctx, base);
}
"""
RACY_HOOK = FIXED_HOOK.replace("s.has_work.load(std::memory_order_acquire)", "!s.pending.empty()")


def describe_strip_comments_and_strings():
    def test_should_blank_comments_and_keep_line_numbers():
        text = "a(); // s.pending.empty()\n/* {\n } */ b();\n"

        expected = ("a(); " + " " * len("// s.pending.empty()") + "\n"
                    + " " * len("/* {") + "\n" + " " * len(" } */") + " b();\n")

        assert strip_comments_and_strings(text) == expected

    def test_should_blank_string_and_char_literals():
        text = 'f("has_work.store(\\"x\\")", \'{\');'

        assert strip_comments_and_strings(text) == "f(" + " " * 23 + ", " + " " * 3 + ");"

    def test_should_blank_raw_strings_with_braces():
        # The Lua prelude in wrap() is a raw string with unbalanced-looking { and end.
        text = 'auto k = R"LUA(\n__f2 = { orig = {}\n)LUA"; g();'

        assert strip_comments_and_strings(text) == "auto k = " + " " * 6 + "\n" + " " * 18 + "\n" + " " * 5 + "; g();"

    def test_should_blank_preprocessor_lines():
        assert strip_comments_and_strings('#include "a.h"\nint x;\n') == " " * 14 + "\nint x;\n"

    def test_should_keep_the_code_around_them():
        # Guard: a stripper that ate code would hide the very calls these tests look for.
        text = "s.pending.push_back(p); // done\ns.has_work.store(true);"

        assert strip_comments_and_strings(text).split() == ["s.pending.push_back(p);", "s.has_work.store(true);"]


def describe_function_body():
    def test_should_find_the_definition_and_skip_calls():
        code = "void f(int a);\nvoid g() { f(1); }\nvoid f(int a) { x(a); }"

        assert function_body(code, "f") == " x(a); "

    def test_should_keep_nested_blocks():
        assert function_body("void f() { if (a) { b(); } }", "f") == " if (a) { b(); } "

    def test_should_not_match_a_longer_name():
        # __imp__f(ctx) { ... } is the original, not the override named f.
        assert function_body("void __imp__f(int a) { x(a); }", "f") is None

    def test_should_return_none_for_a_missing_function():
        assert function_body("void g() { h(); }", "f") is None


def describe_hook_findings():
    def test_should_pass_a_hook_that_checks_has_work():
        assert hook_findings(FIXED_HOOK, "Hook_82000000") == []

    def test_should_report_a_hook_that_reads_the_queue():
        assert hook_findings(RACY_HOOK, "Hook_82000000") == [
            "Hook_82000000: reads the queue (.pending) on the GUI thread",
            "Hook_82000000: does not check has_work.load("]

    def test_should_report_a_queue_read_through_a_pointer():
        code = FIXED_HOOK.replace("drain(ctx, base);", "if (!st->pending.empty()) drain(ctx, base);")

        assert hook_findings(code, "Hook_82000000") == [
            "Hook_82000000: reads the queue (.pending) on the GUI thread"]

    def test_should_report_a_hook_that_never_checks_for_work():
        code = FIXED_HOOK.replace("if (s.has_work.load(std::memory_order_acquire)) ", "")

        assert hook_findings(code, "Hook_82000000") == ["Hook_82000000: does not check has_work.load("]

    def test_should_report_a_missing_hook():
        assert hook_findings(FIXED_HOOK, "Hook_82111111") == ["Hook_82111111: no definition found"]

    def test_should_ignore_a_comment_that_mentions_the_queue():
        code = strip_comments_and_strings(FIXED_HOOK.replace("auto& s", "// not s.pending.empty()\n  auto& s"))

        assert hook_findings(code, "Hook_82000000") == []


def describe_unflagged_changes():
    def test_should_pass_a_push_followed_by_a_store():
        code = "void f() { lock(); s.pending.push_back(p); s.has_work.store(true); }"

        assert unflagged_changes(code) == []

    def test_should_pass_several_changes_before_one_store():
        code = "void f() { s.pending.pop_front();\n s.pending.push_back(p);\n s.has_work.store(true); }"

        assert unflagged_changes(code) == []

    def test_should_report_a_push_without_a_store():
        code = "void f() {\n s.pending.push_back(p);\n}"

        assert unflagged_changes(code) == ["line 2: pending.push_back( has no has_work.store( after it in the same block"]

    def test_should_report_a_store_before_the_change():
        code = "void f() {\n s.has_work.store(true);\n s.pending.push_front(p);\n}"

        assert unflagged_changes(code) == ["line 3: pending.push_front( has no has_work.store( after it in the same block"]

    def test_should_report_a_store_on_only_one_path():
        code = "void f() {\n s.pending.pop_front();\n if (x) { s.has_work.store(false); }\n}"

        assert unflagged_changes(code) == ["line 2: pending.pop_front( has no has_work.store( after it in the same block"]

    def test_should_report_a_store_after_the_block_closes():
        code = "void f() {\n if (x) {\n s.pending.push_back(p);\n }\n s.has_work.store(true);\n}"

        assert unflagged_changes(code) == ["line 3: pending.push_back( has no has_work.store( after it in the same block"]

    def test_should_report_other_deque_changes_too():
        code = "void f() {\n s.pending.clear();\n}"

        assert unflagged_changes(code) == ["line 2: pending.clear( has no has_work.store( after it in the same block"]


def describe_unlocked_stores():
    def test_should_pass_a_store_after_the_lock_in_the_same_block():
        code = "void f() { std::lock_guard<std::mutex> lock(s.mu); s.has_work.store(true); }"

        assert unlocked_stores(code) == []

    def test_should_pass_a_store_under_a_lock_in_an_enclosing_block():
        code = "void f() { std::lock_guard<std::mutex> lock(s.mu);\n if (x) { s.has_work.store(true); } }"

        assert unlocked_stores(code) == []

    def test_should_pass_other_lock_types():
        code = "void f() { std::unique_lock lk{s.mu}; s.has_work.store(true); }"

        assert unlocked_stores(code) == []

    def test_should_report_a_store_without_a_lock():
        code = "void f() {\n s.has_work.store(true);\n}"

        assert unlocked_stores(code) == ["line 2: has_work.store( without s.mu"]

    def test_should_report_a_store_after_the_locked_block_closed():
        code = "void f() {\n { std::lock_guard<std::mutex> lock(s.mu); p = 1; }\n s.has_work.store(true);\n}"

        assert unlocked_stores(code) == ["line 3: has_work.store( without s.mu"]

    def test_should_report_a_store_before_the_lock():
        code = "void f() {\n s.has_work.store(true);\n std::lock_guard<std::mutex> lock(s.mu);\n}"

        assert unlocked_stores(code) == ["line 2: has_work.store( without s.mu"]

    def test_should_report_a_lock_on_another_mutex():
        code = "void f() {\n std::lock_guard<std::mutex> lock(a.mu);\n s.has_work.store(true);\n}"

        assert unlocked_stores(code) == ["line 3: has_work.store( without s.mu"]


def describe_unlocked_uses():
    def test_should_pass_a_use_under_the_lock():
        code = "void f() { std::lock_guard<std::mutex> lock(s.mu); n = s.states.size(); }"

        assert unlocked_uses(code) == []

    def test_should_report_a_use_without_the_lock():
        code = "void f() {\n n = s.pending.size();\n}"

        assert unlocked_uses(code) == ["line 2: s.pending without s.mu"]

    def test_should_ignore_another_objects_pending_flag():
        # run_auto's a.pending is gui_auto_chunk.h's own atomic, not this queue.
        assert unlocked_uses("void f() { if (a.pending.load()) g(); }") == []


def describe_fable2_gui_lua_header():
    # --- Guards: the checks below must be looking at the real code ----------

    def test_should_balance_its_braces():
        assert blocks(header()) is not None, "Expected the braces in fable2_gui_lua.h to balance"

    def test_should_find_the_get_element_hook():
        body = function_body(header(), "GameFace_LuaGetElement_82BB68D8") or ""

        assert "__imp__GameFace_LuaGetElement_82BB68D8(" in body, f"Expected the hook's body, got {body!r}"

    def test_should_find_the_get_attribute_hook():
        body = function_body(header(), "GameFace_LuaGetAttribute_82BB6CA0") or ""

        assert "__imp__GameFace_LuaGetAttribute_82BB6CA0(" in body, f"Expected the hook's body, got {body!r}"

    def test_should_find_the_set_attribute_hook():
        body = function_body(header(), "GameFace_LuaSetAttribute_82BB7100") or ""

        assert "__imp__GameFace_LuaSetAttribute_82BB7100(" in body, f"Expected the hook's body, got {body!r}"

    def test_should_change_the_queue_in_at_least_five_places():
        changes = queue_changes(header())

        assert len(changes) >= 5, f"Expected at least 5 queue changes, got {changes}"

    def test_should_store_the_flag_in_at_least_five_places():
        stores = FLAG_STORE.findall(header())

        assert len(stores) >= 5, f"Expected at least 5 has_work.store( calls, got {len(stores)}"

    # --- The rules -------------------------------------------------------

    def test_should_not_read_the_queue_in_the_get_element_hook():
        findings = hook_findings(header(), "GameFace_LuaGetElement_82BB68D8")

        assert findings == [], f"Expected the hook to check only has_work, got {findings}"

    def test_should_not_read_the_queue_in_the_get_attribute_hook():
        findings = hook_findings(header(), "GameFace_LuaGetAttribute_82BB6CA0")

        assert findings == [], f"Expected the hook to check only has_work, got {findings}"

    def test_should_not_read_the_queue_in_the_set_attribute_hook():
        findings = hook_findings(header(), "GameFace_LuaSetAttribute_82BB7100")

        assert findings == [], f"Expected the hook to check only has_work, got {findings}"

    def test_should_update_the_flag_after_every_queue_change():
        findings = unflagged_changes(header())

        assert findings == [], ("Expected has_work.store( after every queue change, or the GUI hooks "
                                f"miss queued commands; got {findings}")

    def test_should_hold_the_lock_for_every_flag_store():
        findings = unlocked_stores(header())

        assert findings == [], f"Expected every has_work.store( under s.mu, got {findings}"

    def test_should_hold_the_lock_for_every_queue_and_state_list_use():
        findings = unlocked_uses(header())

        assert findings == [], f"Expected s.pending, s.states and s.results only under s.mu, got {findings}"
