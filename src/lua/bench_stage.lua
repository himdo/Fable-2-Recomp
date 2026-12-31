-- bench_stage.lua: prepares the area for the in-game benchmark, one step at a
-- time (docs/feature/benchmark/technical.md). The host writes bench_run.lua
-- and runs this file with RunScript, on the world thread at the start of a
-- world update. It answers "[bench] <number> ok <text>" or "[bench] <number>
-- error <text>", which the host's cprint hook reads.
--
-- The steps change the area for good (nobody left, an exit gone), so "block"
-- comes first and the run always ends with "quit", which loads nothing back
-- and saves nothing.

-- Per scene: region and start (a marker) for Debug.LoadLevel; hero, dog and
-- dog_looks, where the two wait out of the camera's view; exits to remove and
-- doors to open; deserted, when nobody lives there; crowd, who joins and where.
-- A living scene keeps its people and hides the hero and the dog where they
-- stand, or at hero. Its fight is a battle: where, and the two sides.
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
  -- Memory Lane, the area behind a demon door.
  crowd = {
    region = "DemonDoors\\DunecrestDD",
    start = "DDStartFromDune",
    deserted = true,
    -- Right below the camera, which looks down the lane.
    hero = { 97.93, 110.06, 18.4 },
    dog = { 97.2, 111.6, 18.4 },
    dog_looks = { -0.951, 0.257, 0 },
    exits = {},
    doors = {},
    -- Rows of four from the front, 1.5 m apart, the rows 2.5 m. Further to the
    -- right is a slope, where they weren't visible in every launch. Guards,
    -- because villagers get random clothes.
    crowd = {
      record = "CreatureVillagerGuard",
      first = { 94.51, 112.51, 18.58 },
      next_in_row = { -0.386, -1.427 },
      next_row = { -2.378, 0.643 },
    },
  },
  bowerstone = { region = "BWSMarket", start = "PlayerStart", living = true },
  oldtown = { region = "BWSSlums", start = "BSStartFromBMkt", living = true },
  bloodstone = { region = "Bloodstone", start = "BloodstoneStartFromTreasureIsland", living = true },
  bowerlake = { region = "BowerLake", start = "QC060_PStart", living = true },
  brightwood = { region = "Brightwood", start = "Chapter3BigFarm", living = true },
  wraithmarsh = { region = "Wraithmarsh", start = "QC170_TempTeleportMarker", living = true },
  ["bowerlake-battle"] = {
    region = "BowerLake", start = "QC060_PStart", living = true, hero = { 200, 60, 30 },
    fight = { at = { 182, 98, 31 },
      { "CreatureBalverineSire", "CreatureBalverineSire", "CreatureBalverine", "CreatureBalverine" },
      { "CreatureHobbeElite", "CreatureHobbeElite", "CreatureHobbe", "CreatureHobbe",
        "CreatureHobbeCaster", "CreatureHobbeCaster", "CreatureHobbeLeader", "CreatureHobbeLeader" } },
  },
  ["brightwood-battle"] = {
    region = "Brightwood", start = "Chapter3BigFarm", living = true, hero = { 55, 285, 26.4 },
    fight = { at = { 51, 270, 25.9 },
      { "CreatureVillagerBandit", "CreatureVillagerBandit", "CreatureVillagerBandit",
        "CreatureVillagerBandit", "CreatureVillagerBanditElite", "CreatureVillagerBanditElite" },
      { "CreatureVillagerGuard", "CreatureVillagerGuard", "CreatureVillagerGuard",
        "CreatureVillagerGuard", "CreatureVillagerGuard" } },
  },
  ["wraithmarsh-battle"] = {
    region = "Wraithmarsh", start = "QC170_TempTeleportMarker", living = true, hero = { 285, 158, 28 },
    fight = { at = { 276, 176, 20.4 },
      { "CreatureLuciensSoldier", "CreatureLuciensSoldier", "CreatureLuciensSoldier",
        "CreatureLuciensSoldier", "CreatureLuciensSoldier" },
      { "CreatureHollowMan", "CreatureHollowMan", "CreatureHeadlessHollowMan",
        "CreatureHeadlessHollowMan", "CreatureBanshee", "CreatureBanshee" } },
  },
}

local f = loadfile("scripts/recomp/bench_run.lua")
if not f then return end
local got, number, name, step = pcall(f)
if not got or type(number) ~= "number" then return end

-- A step can be about some of the crowd: "people 6 10".
local action, first, last = tostring(step):match("^(%a+) ?(%d*) ?(%d*)$")
first, last = tonumber(first) or 1, tonumber(last) or 0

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

-- Guard number i: the name it is found by in a later step, and its place.
local function guard_name(i) return "F2BenchGuard" .. i end
local function guard_place(i)
  local c = scene.crowd
  local row, column = math.floor((i - 1) / 4), (i - 1) % 4
  return c.first[1] + column * c.next_in_row[1] + row * c.next_row[1],
         c.first[2] + column * c.next_in_row[2] + row * c.next_row[2],
         c.first[3]
end
local function guard(i)
  local e = Debug.GetEntityWithName(guard_name(i))
  if not (e and e:IsAlive()) then error("guard " .. i .. " isn't there") end
  return e
end

local function fighter_name(side, i) return "F2BenchFighter" .. side .. "_" .. i end
-- The two sides stand face to face, 8 m apart, and go for each other with the
-- game's own AI. They can be hit but not killed, so the battle never thins out.
local function start_fight(fight)
  local sides = { {}, {} }
  for s, kinds in ipairs(fight) do
    for i, kind in ipairs(kinds) do
      local place = CVector3(fight.at[1] + (s == 1 and -4 or 4),
                             fight.at[2] + (i - (#kinds + 1) / 2) * 2, fight.at[3])
      place:SetZ(Navigation.GetBestHeightFor(place))
      local e = assert(Debug.CreateEntityAt(kind, fighter_name(s, i), place), kind)
      Creature.PlaceNear(e, place)
      Health.SetCantDie(e, true)
      sides[s][i] = e
    end
  end
  for s, side in ipairs(sides) do
    local foes = sides[3 - s]
    for i, e in ipairs(side) do
      Faction.AddTemporaryEntityRelationship(e, QuestManager.HeroEntity, EFactionStatus.FACTION_STATUS_NEUTRAL)
      for _, friend in ipairs(side) do
        if friend ~= e then
          Faction.AddTemporaryEntityRelationship(e, friend, EFactionStatus.FACTION_STATUS_ALLY)
        end
      end
      for _, foe in ipairs(foes) do
        Faction.AddTemporaryEntityRelationship(e, foe, EFactionStatus.FACTION_STATUS_ENEMY)
      end
      CombatRegister:SetScriptTarget(e, foes[(i - 1) % #foes + 1], true, true)
    end
  end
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
  -- Not every start marker of these can be found by its name.
  if scene.living then
    return tostring(select(2, GetLevelLoaded())):lower() == scene.region:lower() and "yes" or "no"
  end
  local start = Debug.GetEntityWithName(scene.start)
  if not (start and start:IsAlive()) then return "no" end
  local x, y = position(QuestManager.HeroEntity)
  local sx, sy = position(start)
  return math.abs(x - sx) < 5 and math.abs(y - sy) < 5 and "yes" or "no"
end

function STEPS.clear()
  Timing.SetTimeOfDay(12)
  Timing.SetTimeAsStopped(true)
  if scene.living then
    local hero = QuestManager.HeroEntity
    Breadcrumber.SetAsActive(GetBreadcrumbEntity(), false)
    for _, e in pairs({ hero, GetDog() }) do
      GraphicAppearance.SetAsDrawable(e, false)
      Combat.SetCanBeAttacked(e, false)
    end
    if scene.hero then Physics.TeleportToPosition(hero, vector(scene.hero)) end
    if scene.fight then start_fight(scene.fight) end
    return ""
  end
  if not scene.deserted then
    -- The first four also stop new ones from coming.
    ScriptFunction.TurnOffTransientsInLevel("Albion", scene.region, true)
    ScriptFunction.TurnOffGuardsInLevel("Albion", scene.region, true)
    ScriptFunction.TurnOffWhoresInLevel("Albion", scene.region, true)
    ScriptFunction.TurnOffCoachDriversAndShipCaptainsInLevel("Albion", scene.region, true)
    ScriptFunction.DebugPutVillageInLimbo()
  end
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

-- Guards first to last appear.
function STEPS.people()
  for i = first, last do
    Debug.CreateEntityAtPosition(scene.crowd.record, guard_name(i), CVector3(guard_place(i)))
  end
  return ""
end

-- Those guards stop thinking for themselves, so they stay where they are.
function STEPS.hold()
  for i = first, last do
    local e = guard(i)
    AIManager:ReplaceEntityBrain(e, "IdleBrain")
    ScriptFunction.DisableSimBehaviours(e)
    Navigation.StopMoving(e)
    Navigation.SetMovementPaused(e, true)
    Health.SetAsInvulnerable(e, true)
  end
  return ""
end

-- Everyone there. Guards first to last must still be in their places. A living
-- scene has no number to keep, only its fighters.
function STEPS.count()
  if scene.living then
    for s, kinds in ipairs(scene.fight or {}) do
      for i in ipairs(kinds) do
        local e = Debug.GetEntityWithName(fighter_name(s, i))
        if not (e and e:IsAlive()) then error("fighter " .. s .. "_" .. i .. " is gone") end
      end
    end
    return "0"
  end
  for i = first, last do
    local x, y = position(guard(i))
    local px, py = guard_place(i)
    if math.abs(x - px) > 1 or math.abs(y - py) > 1 then error("guard " .. i .. " walked away") end
  end
  return tostring(#others())
end

function STEPS.quit()
  Debug.QuitToFrontEnd()
  return ""
end

local ok, answer = false, "unknown scene or step"
if scene and STEPS[action] then ok, answer = pcall(STEPS[action]) end
pcall(cprint, "[bench] " .. number .. (ok and " ok " or " error ") .. tostring(answer))
