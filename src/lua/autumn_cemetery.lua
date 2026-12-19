-- autumn_cemetery.lua: lets the Bowerstone Cemetery change to its autumn
-- version after the Spire ([patches] fix_autumn_cemetery,
-- docs/fix/autumn_cemetery/).
--
-- The cemetery level has two versions (data/scenarios.list): the default one
-- and an autumn one for after the Spire. When the Spire's ten years end, the
-- gameflow script switches several regions to their later versions, the
-- cemetery among them, but it spells both names with an "e" where the level
-- list has an "a": level BWSCemetery for BWSCemetary, scenario CH3_Cemetery
-- for CH3_Cemetary. The call matches nothing, so the autumn version has never
-- loaded, on the console either.
--
-- This file does two things:
--   1. It wraps Layers.ActivateScenario so that call gets the right names.
--      The gameflow script looks Layers up by name each time it runs, so the
--      wrapper takes effect for every save that reaches the end of the Spire.
--   2. For a save that is already past that point, it activates the autumn
--      version now. The same gameflow step switches Bowerlake to its
--      "chapter3" version first, with no condition, so Bowerlake on chapter3
--      and the cemetery still on its default means that step ran with the
--      wrong names. It waits while the cemetery itself is loaded; the next
--      load runs this file again.
--
-- The host runs this file after every save load (a load clears the Lua
-- globals, and the wrapper with them). It registers nothing with the
-- GeneralScriptManager, so nothing of it ends up in a save. Running it again
-- doesn't stack wrappers.

local WORLD = "Albion"
local LEVEL = "BWSCemetary"        -- as data/scenarios.list spells it
local SCENARIO = "CH3_Cemetary"
local BAD_LEVEL = "bwscemetery"    -- what the gameflow script asks for
local BAD_SCENARIO = "ch3_cemetery"
local MARKER_LEVEL = "Bowerlake"   -- switched by the same gameflow step
local MARKER_SCENARIO = "chapter3"
local MARK = "__f2_autumn_cemetery_wrapper"

local function report(s)
  pcall(cprint, "[console] [autumn-cemetery] " .. s)
end

local function lower(v)
  if type(v) == "string" then return string.lower(v) end
  return nil
end

-- Our wrappers, keyed weakly, with the game's function each one calls. Kept
-- in the Lua registry when the debug library offers it.
local function known_table()
  local reg = nil
  if type(debug) == "table" and type(debug.getregistry) == "function" then
    local ok, r = pcall(debug.getregistry)
    if ok and type(r) == "table" then reg = r end
  end
  reg = reg or _G
  local k = rawget(reg, MARK)
  if type(k) ~= "table" then
    k = setmetatable({}, { __mode = "k" })
    rawset(reg, MARK, k)
  end
  return k
end

local function get_layers()
  local ok, l = pcall(function() return Layers end)
  if ok and type(l) == "table" then return l end
  return nil
end

-- Wraps Layers.ActivateScenario once. Returns the game's own function.
local function install(layers)
  local current = layers.ActivateScenario
  if type(current) ~= "function" then return nil, "Layers.ActivateScenario not found" end
  local known = known_table()
  local orig = known[current] or current
  if known[current] then return orig end  -- already wrapped

  local wrapper = function(world, level, scenario, ...)
    if lower(level) == BAD_LEVEL and lower(scenario) == BAD_SCENARIO then
      level, scenario = LEVEL, SCENARIO
      report("corrected the gameflow's cemetery call to " .. LEVEL .. " / " .. SCENARIO)
    end
    return orig(world, level, scenario, ...)
  end
  known[wrapper] = orig
  layers.ActivateScenario = wrapper
  if layers.ActivateScenario ~= wrapper then
    known[wrapper] = nil
    return nil, "Layers.ActivateScenario could not be replaced"
  end
  return orig
end

local function active_scenario(layers, level)
  local ok, s = pcall(layers.GetActiveScenarioForLevel, WORLD, level)
  if ok then return lower(s) end
  return nil
end

-- Activates the autumn version for a save that went through the Spire's end
-- with the wrong names.
local function catch_up(layers, orig)
  if active_scenario(layers, MARKER_LEVEL) ~= MARKER_SCENARIO then return "before the Spire's end" end
  local now = active_scenario(layers, LEVEL)
  if now == nil then return "cemetery version unknown" end
  if now == string.lower(SCENARIO) then return "already autumn" end
  local okl, loaded = pcall(IsLevelLoaded, LEVEL)
  if okl and loaded then return "waiting: the cemetery is loaded (next load)" end
  local ok, err = pcall(orig, WORLD, LEVEL, SCENARIO)
  if not ok then return "activating failed: " .. tostring(err) end
  local after = active_scenario(layers, LEVEL)
  return "activated for this save (now " .. tostring(after) .. ")"
end

local layers = get_layers()
if not layers then
  report("Layers not available")
else
  local orig, err = install(layers)
  if not orig then
    report(err)
  else
    local ok, result = pcall(catch_up, layers, orig)
    report(ok and result or ("check failed: " .. tostring(result)))
  end
end
