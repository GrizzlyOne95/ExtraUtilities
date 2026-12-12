-- exu_persist.lua
--
-- Remembers the EXU look a mission set, so it can be put back after a saved
-- game loads. Most EXU environment setters are not saved by the game: a load
-- restores the map's own fog, light and sky, and whatever the mission changed
-- is gone.
--
--   local Persist = require("exu_persist")
--   Persist.Record("SetFog", nil, 0.6, 0.6, 0.7, 200, 1500)   -- sets and remembers
--   function Save()  M.persist = Persist.Save(); return M end
--   function Load(s) M = s; Persist.Load(M.persist) end
--
-- Record calls the setter now and remembers its arguments under a key; a later
-- Record with the same setter and key replaces the earlier one. Load replays
-- what was remembered, oldest first.
--
-- Only setters on a fixed list are accepted:
--   * Persist.VISUAL: what this machine draws (fog, light, sun, sky). These
--     are replayed anywhere, multiplayer included, because each machine draws
--     its own scene.
--   * Persist.GAMEPLAY: setters that change play and are documented as not
--     saved. These are refused while IsNetGame() is true, because replaying
--     them on one machine would split the game state between machines.
-- Anything else is refused, so a typo or an unsafe setter fails loudly once
-- instead of being replayed blindly.
--
-- Weather: exu_weather owns fog and light while a weather profile is active.
-- Restore with Persist.Load first and Weather.Load second, so the weather
-- takes the mission's fog as its baseline.
--
-- MODULE NAME: on a Workshop install Redux's fallback asset searcher truncates
-- module names to 11 characters (see exu_weather.lua). "exu_persist" is 11.

local Persist = {}

local unpack = unpack or table.unpack

Persist.VERSION = "1.0"

Persist.VISUAL = {
    SetFog = true,
    SetAmbientLight = true,
    SetSunAmbient = true,
    SetSunDiffuse = true,
    SetSunSpecular = true,
    SetSunDirection = true,
    SetSunPowerScale = true,
    SetSunShadowFarDistance = true,
    SetSkyClearColor = true,
    SetSkyBox = true,
    SetSkyBoxEnabled = true,
}

Persist.GAMEPLAY = {
    -- Definitions/ExtraUtils.lua: "Not saved, so reapply after load."
    SetPortable = true,
    -- Definitions/ExtraUtils.lua: "a loaded game restores the ODF capacity".
    SetMaxScrapHold = true,
}

-- entries: array of { setter, key, args, n }, oldest first.
local entries = {}
local warned = {}

local function Warn(key, message)
    if warned[key] then
        return
    end
    warned[key] = true
    print("[exu_persist] " .. message)
end

-- `exu` is a global once something has required it; fall back to the loaded
-- module for a mission that only holds it in a local.
local function Exu()
    if type(exu) == "table" then
        return exu
    end
    local loaded = type(package) == "table" and package.loaded and package.loaded["exu"]
    if type(loaded) == "table" then
        return loaded
    end
    return nil
end

local function InNetGame()
    if type(IsNetGame) ~= "function" then
        return false
    end
    local ok, result = pcall(IsNetGame)
    return ok and result == true
end

local function Allowed(setter)
    if Persist.VISUAL[setter] then
        return true
    end
    if Persist.GAMEPLAY[setter] then
        if InNetGame() then
            Warn("net:" .. setter, setter .. " changes gameplay; not recorded or replayed in a net game")
            return false
        end
        return true
    end
    Warn("setter:" .. tostring(setter), "'" .. tostring(setter) .. "' is not on the persist list")
    return false
end

-- What LuaMission can save: plain values, object handles, and one level of
-- table for the setters that take a colour or vector table.
local function Saveable(value, depth)
    local kind = type(value)
    if kind == "nil" or kind == "number" or kind == "string" or kind == "boolean" then
        return true
    end
    if kind == "userdata" or kind == "lightuserdata" then
        return true
    end
    if kind == "table" and depth == 0 then
        for k, v in pairs(value) do
            if not Saveable(k, 1) or not Saveable(v, 1) or type(v) == "table" then
                return false
            end
        end
        return true
    end
    return false
end

local function Copy(value)
    if type(value) ~= "table" then
        return value
    end
    local out = {}
    for k, v in pairs(value) do
        out[k] = v
    end
    return out
end

local function KeyOf(setter, key)
    if key == nil then
        return setter
    end
    return setter .. "\0" .. tostring(key)
end

local function Find(setter, key)
    local wanted = KeyOf(setter, key)
    for i, entry in ipairs(entries) do
        if KeyOf(entry.setter, entry.key) == wanted then
            return i
        end
    end
    return nil
end

local function Apply(setter, args, n)
    local api = Exu()
    if api == nil or type(api[setter]) ~= "function" then
        Warn("missing:" .. setter, "this EXU build has no exu." .. setter)
        return false, nil
    end
    local ok, result = pcall(api[setter], unpack(args, 1, n))
    if not ok then
        Warn("error:" .. setter, "exu." .. setter .. " failed: " .. tostring(result))
        return false, nil
    end
    return true, result
end

--- Calls exu.<setter>(...) now and remembers the call for Load.
--- @param setter string an exu function name from Persist.VISUAL or Persist.GAMEPLAY
--- @param key any? tells calls to one setter apart (an object handle, a name); nil for one per setter
--- @return any the setter's result (true for a setter that returns nothing), or false when refused
function Persist.Record(setter, key, ...)
    if type(setter) ~= "string" or not Allowed(setter) then
        return false
    end

    local n = select("#", ...)
    local args = { ... }
    for i = 1, n do
        if not Saveable(args[i], 0) then
            Warn("args:" .. setter, setter .. " was given a value a saved game cannot hold")
            return false
        end
        args[i] = Copy(args[i])
    end
    if not Saveable(key, 1) then
        Warn("key:" .. setter, setter .. " was given a key a saved game cannot hold")
        return false
    end

    local ok, result = Apply(setter, args, n)
    -- A setter that reports false changed nothing, so there is nothing to keep.
    if not ok or result == false then
        return false
    end

    local index = Find(setter, key)
    if index ~= nil then
        table.remove(entries, index)
    end
    entries[#entries + 1] = { setter = setter, key = key, args = args, n = n }
    if result == nil then
        return true
    end
    return result
end

--- Forgets a recorded call, without changing what is on screen now.
--- @param setter string
--- @param key any?
function Persist.Forget(setter, key)
    local index = Find(setter, key)
    if index ~= nil then
        table.remove(entries, index)
    end
end

--- Forgets every recorded call.
function Persist.Clear()
    entries = {}
end

--- @return integer how many calls are remembered
function Persist.Count()
    return #entries
end

--- Returns what was recorded, for a mission's Save().
--- @return table
function Persist.Save()
    local list = {}
    for i, entry in ipairs(entries) do
        local args = {}
        for j = 1, entry.n do
            args[j] = Copy(entry.args[j])
        end
        list[i] = { setter = entry.setter, key = entry.key, args = args, n = entry.n }
    end
    return { version = 1, entries = list }
end

--- Replays a table from Persist.Save(), for a mission's Load(). Gameplay
--- setters are skipped in a net game, and so is a call whose object no longer
--- exists. The replayed calls are remembered again for the next save.
--- @param saved table|nil
--- @return integer how many calls were replayed
function Persist.Load(saved)
    entries = {}
    if type(saved) ~= "table" or type(saved.entries) ~= "table" then
        return 0
    end

    local replayed = 0
    for _, entry in ipairs(saved.entries) do
        local setter = type(entry) == "table" and entry.setter or nil
        local args = type(entry) == "table" and entry.args or nil
        local n = type(entry) == "table" and tonumber(entry.n) or nil
        if type(setter) == "string" and type(args) == "table" and n ~= nil then
            local first = args[1]
            local gone = (type(first) == "userdata" or type(first) == "lightuserdata")
                and type(IsValid) == "function" and not IsValid(first)
            if not gone and Persist.Record(setter, entry.key, unpack(args, 1, n)) ~= false then
                replayed = replayed + 1
            end
        end
    end
    return replayed
end

return Persist
