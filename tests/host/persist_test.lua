-- Host-side checks for Workshop/exu_persist.lua.
--
-- The module reaches the game only through the global `exu` table and the
-- stock IsNetGame / IsValid globals, so fakes of those exercise every decision
-- it makes. Needs no game and no exu.dll. Run it with any Lua 5.1+.

local modulePath = os.getenv("EXU_PERSIST_PATH") or "Workshop/exu_persist.lua"

local failures = 0

local function check(condition, message)
    if not condition then
        io.stderr:write("FAIL: " .. message .. "\n")
        failures = failures + 1
    end
end

local function makeFake()
    local self = { calls = {} }
    local function setter(name, result)
        return function(...)
            self.calls[#self.calls + 1] = { name = name, args = { ... }, n = select("#", ...) }
            return result
        end
    end
    self.api = {
        SetFog = setter("SetFog"),
        SetAmbientLight = setter("SetAmbientLight"),
        SetSkyBox = setter("SetSkyBox", true),
        SetSkyBoxEnabled = setter("SetSkyBoxEnabled"),
        SetSkyClearColor = setter("SetSkyClearColor", false),  -- unsupported build
        SetPortable = setter("SetPortable", true),
        SetGravity = setter("SetGravity"),
    }
    return self
end

local function loadPersist()
    local chunk, err = loadfile(modulePath)
    if chunk == nil then
        error("could not load " .. modulePath .. ": " .. tostring(err))
    end
    return chunk()
end

local function withGame(options, body)
    local fake = makeFake()
    _G.exu = fake.api
    _G.IsNetGame = function() return options.net == true end
    _G.IsValid = function(h) return options.valid == nil or options.valid[h] == true end
    body(loadPersist(), fake)
    _G.exu, _G.IsNetGame, _G.IsValid = nil, nil, nil
end

local function names(fake)
    local out = {}
    for i, call in ipairs(fake.calls) do out[i] = call.name end
    return table.concat(out, ",")
end

local function TestRecordCallsAndRemembers()
    withGame({}, function(Persist, f)
        check(Persist.Record("SetFog", nil, 0.6, 0.6, 0.7, 200, 1500) == true,
            "a visual setter is applied and accepted")
        check(#f.calls == 1 and f.calls[1].args[5] == 1500, "Record calls the setter now")
        check(Persist.Count() == 1, "the call is remembered")

        Persist.Record("SetFog", nil, 0.1, 0.1, 0.1, 50, 400)
        check(Persist.Count() == 1, "the same setter and key replaces the earlier call")

        check(Persist.Record("SetSkyClearColor", nil, 1, 0, 0) == false,
            "a setter that reports false is not remembered")
        check(Persist.Count() == 1, "the refused call left nothing behind")
    end)
end

local function TestUnlistedSetterIsRefused()
    withGame({}, function(Persist, f)
        check(Persist.Record("SetGravity", nil, 0, -5, 0) == false, "an unlisted setter is refused")
        check(Persist.Record("print", nil, "x") == false, "a non-exu name is refused")
        check(#f.calls == 0, "a refused setter is never called")
        check(Persist.Count() == 0, "nothing is remembered")
    end)
end

local function TestBadArgumentsAreRefused()
    withGame({}, function(Persist, f)
        check(Persist.Record("SetFog", nil, function() end) == false,
            "a function argument cannot be saved and is refused")
        check(Persist.Record("SetFog", nil, { r = 1, nested = { 1 } }) == false,
            "a nested table cannot be saved and is refused")
        check(#f.calls == 0, "nothing was applied for unsaveable arguments")
    end)
end

local function TestSaveLoadReplaysInOrder()
    local saved
    local handle = newproxy and newproxy(false) or io.stdout
    withGame({ valid = { [handle] = true } }, function(Persist, f)
        Persist.Record("SetSkyBox", nil, "my_sky", 5000)
        Persist.Record("SetFog", nil, { r = 0.5, g = 0.4, b = 0.3, start = 80, ending = 900 })
        Persist.Record("SetPortable", handle, handle, true)
        Persist.Record("SetSkyBoxEnabled", nil, false)
        Persist.Record("SetSkyBox", nil, "other_sky", nil, true)  -- moves to the end
        saved = Persist.Save()
    end)

    check(type(saved) == "table" and #saved.entries == 4, "Save lists every remembered call")

    withGame({ valid = { [handle] = true } }, function(Persist, f)
        check(Persist.Load(saved) == 4, "every call is replayed")
        check(names(f) == "SetFog,SetPortable,SetSkyBoxEnabled,SetSkyBox",
            "calls replay oldest first, a replaced call at its new place: " .. names(f))
        local fog = f.calls[1].args[1]
        check(type(fog) == "table" and fog.ending == 900, "a table argument survives the round trip")
        local sky = f.calls[4]
        check(sky.n == 3 and sky.args[2] == nil and sky.args[3] == true,
            "a nil in the middle of the arguments is kept in place")
        check(Persist.Count() == 4, "replayed calls are remembered for the next save")
    end)
end

local function TestGameplaySetterRefusedInNetGame()
    local handle = newproxy and newproxy(false) or io.stdout
    withGame({ net = true }, function(Persist, f)
        check(Persist.Record("SetPortable", handle, handle, true) == false,
            "a gameplay setter is refused in a net game")
        check(Persist.Record("SetFog", nil, 0.2, 0.2, 0.2, 10, 100) == true,
            "a visual setter is still allowed in a net game")
        check(names(f) == "SetFog", "only the visual setter was called")
    end)

    local saved
    withGame({ valid = { [handle] = true } }, function(Persist)
        Persist.Record("SetPortable", handle, handle, true)
        Persist.Record("SetAmbientLight", nil, 0.3, 0.3, 0.3)
        saved = Persist.Save()
    end)
    withGame({ net = true, valid = { [handle] = true } }, function(Persist, f)
        check(Persist.Load(saved) == 1, "Load in a net game skips gameplay setters")
        check(names(f) == "SetAmbientLight", "only the visual call was replayed")
    end)
end

local function TestDeadObjectIsSkipped()
    local handle = newproxy and newproxy(false) or io.stdout
    local saved
    withGame({ valid = { [handle] = true } }, function(Persist)
        Persist.Record("SetPortable", handle, handle, true)
        saved = Persist.Save()
    end)
    withGame({ valid = {} }, function(Persist, f)
        check(Persist.Load(saved) == 0, "a call on an object that no longer exists is skipped")
        check(#f.calls == 0, "the dead object's setter is not called")
    end)
end

local function TestLoadToleratesBadInput()
    withGame({}, function(Persist, f)
        check(Persist.Load(nil) == 0, "Load(nil) replays nothing")
        check(Persist.Load({ entries = { 7, { setter = "SetGravity", args = { 0 }, n = 1 },
                                         { setter = "SetFog" } } }) == 0,
            "damaged or unlisted entries are skipped")
        check(#f.calls == 0, "nothing was called for a damaged save")
    end)
end

local function TestMissingExuDoesNotCrash()
    _G.exu = nil
    local Persist = loadPersist()
    check(Persist.Record("SetFog", nil, 1, 1, 1, 1, 2) == false,
        "Record without EXU is refused rather than erroring")
end

TestRecordCallsAndRemembers()
TestUnlistedSetterIsRefused()
TestBadArgumentsAreRefused()
TestSaveLoadReplaysInOrder()
TestGameplaySetterRefusedInNetGame()
TestDeadObjectIsSkipped()
TestLoadToleratesBadInput()
TestMissingExuDoesNotCrash()

if failures > 0 then
    io.stderr:write(failures .. " persist check(s) failed\n")
    os.exit(1)
end

print("All persist checks passed.")
