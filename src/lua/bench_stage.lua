-- bench_stage.lua: prepares the area for the in-game benchmark, one step at a
-- time (docs/feature/benchmark/technical.md). The host writes bench_run.lua
-- and runs this file with RunScript, on the world thread at the start of a
-- world update. It answers "[bench] <number> ok <text>" or "[bench] <number>
-- error <text>", which the host's cprint hook reads.
--
-- The steps change the area for good (nobody left, an exit gone), so "block"
-- comes first and the run always ends with "quit", which loads nothing back
-- and saves nothing.

local SCENES = {
  market = {
    region = "BWSMarket",
    start = "BMktStartFromBL",
    -- Behind the start of the route, where the camera never looks. Not indoors:
    -- then the game drops the sky and the daylight from the whole town.
    hero = { 115.7, 105, 38.6 },
    dog = { 114.6, 104.5, 38.6 },
    dog_looks = { 0, 1, 0 },
    -- 9 m from the hero. It would show the journey to Bower Lake on screen.
    exits = { "BMktExitToBL" },
    -- The tavern's, at the end of the route.
    doors = { { 117.3, 285.0 } },
  },
}

local f = loadfile("scripts/recomp/bench_run.lua")
if not f then return end
local got, number, name, step = pcall(f)
if not got or type(number) ~= "number" then return end

local scene = SCENES[name]
local function vector(v) return CVector3(v[1], v[2], v[3]) end
local function position(entity)
  local p = entity:GetPosition()
  return p:GetX(), p:GetY(), p:GetZ()
end
local function all(kind, component)
  return SearchTools.GetSearchResults(
    SearchTools.FilterWithEC(SearchTools.StartNewSearch(kind), component.GetECType()))
end
-- Everyone but the hero and the dog: villagers, enemies and animals.
local function others()
  local found = {}
  for _, e in pairs(all("creature", Creature)) do
    if e ~= QuestManager.HeroEntity and not Dog.IsAvailable(e) then found[#found + 1] = e end
  end
  return found
end

local STEPS = {}

function STEPS.block()
  if not (QuestManager.HeroEntity and QuestManager.HeroEntity:IsAlive()) then return "no hero" end
  SetSavingAsAllowed(false)
  return "blocked"
end

function STEPS.load()
  Debug.LoadLevel("Albion", scene.region, scene.start)
  return ""
end

function STEPS.arrived()
  local start = Debug.GetEntityWithName(scene.start)
  if not (start and start:IsAlive()) then return "no" end
  local x, y = position(QuestManager.HeroEntity)
  local sx, sy = position(start)
  return math.abs(x - sx) < 5 and math.abs(y - sy) < 5 and "yes" or "no"
end

function STEPS.clear()
  Timing.SetTimeOfDay(12)
  Timing.SetTimeAsStopped(true)
  -- The first four also stop new ones from coming.
  ScriptFunction.TurnOffTransientsInLevel("Albion", scene.region, true)
  ScriptFunction.TurnOffGuardsInLevel("Albion", scene.region, true)
  ScriptFunction.TurnOffWhoresInLevel("Albion", scene.region, true)
  ScriptFunction.TurnOffCoachDriversAndShipCaptainsInLevel("Albion", scene.region, true)
  ScriptFunction.DebugPutVillageInLimbo()
  for _, exit in ipairs(scene.exits) do
    local e = Debug.GetEntityWithName(exit)
    if e and e:IsAlive() then e:Destroy() end
  end
  QuestManager.HeroEntity:SetPosition(vector(scene.hero))
  return ""
end

-- Whoever the game's own functions left behind, such as quest characters and
-- crows.
function STEPS.empty()
  local left = others()
  for _, e in ipairs(left) do
    pcall(function()
      local behaviour = AIManager:GetCurrentBehaviourInstance(e)
      if behaviour then behaviour:Terminate() end
    end)
    e:Destroy()
  end
  for _, door in pairs(all("object", Door)) do
    local x, y = position(door)
    for _, d in ipairs(scene.doors) do
      if math.abs(x - d[1]) < 2 and math.abs(y - d[2]) < 2 then Door.SetOpenImmediately(door, true) end
    end
  end
  ScriptFunction.DogTeleportToSitAtPosition(vector(scene.dog), { direction = vector(scene.dog_looks) })
  return tostring(#left)
end

function STEPS.count()
  return tostring(#others())
end

function STEPS.quit()
  Debug.QuitToFrontEnd()
  return ""
end

local ok, answer = false, "unknown scene or step"
if scene and STEPS[step] then ok, answer = pcall(STEPS[step]) end
pcall(cprint, "[bench] " .. number .. (ok and " ok " or " error ") .. tostring(answer))
