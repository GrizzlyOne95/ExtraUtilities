-- Host-side checks for tests/runtime/exu_selftest.lua and the self-test
-- contract of the runtime checks it runs.
--
-- The runner reaches the game only through the exu table and the stock globals
-- it is handed, so fakes of both walk it through gated, passing, failing,
-- multi-tick and broken checks. Needs no game; any Lua 5.1+ run from the repo
-- root.

local failures = 0

local function check(condition, message)
    if not condition then
        io.stderr:write("FAIL: " .. message .. "\n")
        failures = failures + 1
    end
end

local selftest = dofile("tests/runtime/exu_selftest.lua")

-- ---- Fakes ----------------------------------------------------------------

local function FakeExu(settings)
    local exu = { VERSION = "9.9.9", writes = {} }
    function exu.GetSettingBool(section, label, default)
        local value = settings[section .. "." .. label]
        if value == nil then return default, false end
        return value, true
    end
    function exu.GetEffectiveRenderProfile() return "enhanced" end
    function exu.WriteDiagnosticReport(text, newReport)
        assert(type(text) == "string", "text must be a string")
        assert(type(newReport) == "boolean", "newReport must be a boolean")
        exu.writes[#exu.writes + 1] = { text = text, newReport = newReport }
        return true
    end
    return exu
end

local function FakeEnv(options)
    options = options or {}
    local env = {}
    env.GetPlayerHandle = function()
        if options.noPlayer then return nil end
        return 42
    end
    env.IsValid = function(h) return h == 42 end
    env.IsNetGame = function() return options.net == true end
    env.GetMissionFilename = function() return options.mission or "lcbench.bzn" end
    return env
end

local function Lines(exu)
    local lines = {}
    for _, w in ipairs(exu.writes) do lines[#lines + 1] = w.text end
    return lines
end

local function Find(lines, prefix)
    for i, line in ipairs(lines) do
        if string.sub(line, 1, #prefix) == prefix then return i, line end
    end
    return nil
end

local function Drive(runner, ticks, dt)
    for _ = 1, ticks do
        runner:Update(dt or 0.5)
        if runner:Phase() == "done" or runner:Phase() == "off" then return end
    end
end

-- ---- Gates -----------------------------------------------------------------

do
    local on = { ["ExtraUtilities.SelfTest"] = true }
    check(not selftest.Gate(nil, "lcbench.bzn"), "gate: exu missing")
    local noApi = FakeExu(on)
    noApi.WriteDiagnosticReport = nil
    check(not selftest.Gate(noApi, "lcbench.bzn"), "gate: an older exu.dll without the API")
    check(not selftest.Gate(FakeExu({}), "lcbench.bzn"), "gate: setting absent is off")
    check(not selftest.Gate(FakeExu({ ["ExtraUtilities.SelfTest"] = false }), "lcbench.bzn"), "gate: setting false")
    local raising = FakeExu(on)
    raising.GetSettingBool = function() error("store unreadable") end
    check(not selftest.Gate(raising, "lcbench.bzn"), "gate: a raising setting read is off")
    check(not selftest.Gate(FakeExu(on), "misn02.bzn"), "gate: another mission")
    check(not selftest.Gate(FakeExu(on), nil), "gate: unknown mission")
    check(not selftest.Gate(FakeExu(on), "notlcbench.bzn"), "gate: a name that only ends in lcbench")
    check(selftest.Gate(FakeExu(on), "lcbench.bzn"), "gate: open on lcbench with the setting")
    check(selftest.Gate(FakeExu(on), "addon\\lcbench\\LCBENCH.BZN"), "gate: path and case of the mission name")

    -- A closed gate writes nothing at all and runs no check.
    local exu = FakeExu({})
    local loads = 0
    local printed = {}
    local runner = selftest.New(exu, {
        env = FakeEnv(), settle = 0, print = function(s) printed[#printed + 1] = s end,
        load = function() loads = loads + 1; return { Run = function() return { { "x", "PASS" } } end } end,
    })
    Drive(runner, 10)
    check(runner:Phase() == "off", "closed gate: runner is off")
    check(#exu.writes == 0, "closed gate: nothing written")
    check(loads == 0, "closed gate: no check loaded")
    check(#printed == 1 and string.find(printed[1], "not running", 1, true) ~= nil, "closed gate: one note in BZLogger")

    local wrongMap = FakeExu(on)
    local runner2 = selftest.New(wrongMap, { env = FakeEnv({ mission = "misn02.bzn" }), settle = 0, print = function() end })
    Drive(runner2, 5)
    check(runner2:Phase() == "off" and #wrongMap.writes == 0, "wrong mission: nothing written")
end

-- ---- A full run with fake checks -------------------------------------------

do
    local calls = {}
    local pendingTicks = 0
    local fakes = {
        good = { name = "good", needs = { "player" }, Run = function(exu, ctx)
            calls[#calls + 1] = "good"
            assert(ctx.player == 42 and type(ctx.state) == "table" and ctx.args.value == 7, "ctx")
            return { { "a", "PASS", "fine" }, { "b", "LOOK", "look\nat this" } }
        end },
        raises = { Run = function() calls[#calls + 1] = "raises"; error("boom") end },
        multi = { timeout = 10, Run = function(exu, ctx)
            calls[#calls + 1] = "multi"
            pendingTicks = ctx.ticks
            ctx.state.n = (ctx.state.n or 0) + 1
            if ctx.ticks < 3 then return nil end
            return { { "after_ticks", "PASS", "n=" .. ctx.state.n } }
        end },
        slow = { timeout = 1, Run = function() calls[#calls + 1] = "slow"; return nil end },
        noRun = { name = "noRun" },
        badNeeds = { needs = "player", Run = function() return {} end },
        net = { needs = { "singleplayer" }, Run = function() return { { "x", "PASS" } } end },
        odd = { needs = { "moon" }, Run = function() return { { "x", "PASS" } } end },
        badStatus = { Run = function() return { { "x", "MAYBE", "?" }, "not a table" } end },
        empty = { Run = function() return {} end },
    }
    local order = { "good", "raises", "multi", "slow", "noRun", "badNeeds", "missing", "net", "odd", "badStatus", "empty" }
    local exu = FakeExu({ ["ExtraUtilities.SelfTest"] = true })
    local printed = {}
    local runner = selftest.New(exu, {
        env = FakeEnv({ net = true }),
        settle = 2,
        checks = order,
        manual = { { "by_hand", "watched by a person" } },
        args = { good = { value = 7 } },
        print = function(s) printed[#printed + 1] = s end,
        load = function(name)
            local fake = fakes[name]
            if fake == nil then error("module '" .. name .. "' not found") end
            return fake
        end,
    })

    runner:Update(0.5)
    check(#exu.writes == 0, "settle: nothing before the settle time")
    Drive(runner, 200, 0.5)
    check(runner:Phase() == "done", "full run reaches done")

    local lines = Lines(exu)
    check(exu.writes[1].newReport == true, "first write starts the report")
    local restarts = 0
    for _, w in ipairs(exu.writes) do if w.newReport then restarts = restarts + 1 end end
    check(restarts == 1, "only the first write starts a report")
    check(lines[1] == "Mission: lcbench.bzn", "header: mission first")
    check(Find(lines, "Render profile: enhanced") ~= nil, "header: render profile")
    check(Find(lines, "Lua exu.VERSION: 9.9.9") ~= nil, "header: Lua-side version")
    check(Find(lines, "Network game: yes") ~= nil, "header: network game")
    check(Find(lines, "Checks: 11 automatic, 1 manual") ~= nil, "header: check counts")

    check(Find(lines, "PASS good/a: fine") ~= nil, "pass result")
    check(Find(lines, "LOOK good/b: look at this") ~= nil, "LOOK result, newline flattened")
    local _, raised = Find(lines, "FAIL raises: ")
    check(raised ~= nil and string.find(raised, "boom", 1, true) ~= nil, "a raising Run is a FAIL with its message")
    check(Find(lines, "PASS multi/after_ticks: n=3") ~= nil and pendingTicks == 3, "multi-tick check runs until it returns")
    local _, slow = Find(lines, "FAIL slow: timed out")
    check(slow ~= nil, "a check that never returns times out")
    check(Find(lines, "FAIL noRun: not a self-test check: has no Run function") ~= nil, "missing Run")
    check(Find(lines, "FAIL badNeeds: not a self-test check: needs is not a list") ~= nil, "bad needs")
    local _, missing = Find(lines, "FAIL missing: could not load: ")
    check(missing ~= nil, "a check that fails to load")
    check(Find(lines, "SKIP net: needs singleplayer") ~= nil, "unmet need is a SKIP")
    check(Find(lines, "SKIP odd: needs moon (unknown need)") ~= nil, "unknown need is a SKIP")
    check(Find(lines, "FAIL badStatus/x: malformed result status MAYBE") ~= nil, "unknown status is a FAIL")
    check(Find(lines, "FAIL badStatus: malformed result not a table") ~= nil, "non-table result is a FAIL")
    check(Find(lines, "FAIL empty: Run returned no results") ~= nil, "empty results are a FAIL")
    check(Find(lines, "SKIP by_hand: manual: watched by a person") ~= nil, "manual checks listed as SKIP")

    check(lines[#lines] == "SUMMARY fail=8", "last line is the summary, got " .. tostring(lines[#lines]))
    check(lines[#lines - 1] == "COUNTS pass=2 look=1 skip=3 fail=8", "counts line, got " .. tostring(lines[#lines - 1]))
    check(#printed == #lines, "every report line also printed")
    check(string.sub(printed[1], 1, #selftest.PREFIX) == selftest.PREFIX, "printed lines carry the prefix")

    -- One Run per tick: the checks ran in order and the multi-tick one took
    -- three ticks (good, raises, multi x3, then slow until its timeout).
    check(calls[1] == "good" and calls[2] == "raises" and calls[3] == "multi" and calls[5] == "multi"
        and calls[6] == "slow", "checks run in order, one Run per tick")

    -- More updates after done write nothing.
    local count = #exu.writes
    Drive(runner, 5)
    runner:Update(1)
    check(#exu.writes == count, "nothing written after done")
end

-- A failing write is noted once and the run carries on.
do
    local exu = FakeExu({ ["ExtraUtilities.SelfTest"] = true })
    local attempts = 0
    exu.WriteDiagnosticReport = function() attempts = attempts + 1; return false, "disk full" end
    local printed = {}
    local runner = selftest.New(exu, {
        env = FakeEnv(), settle = 0, checks = {}, manual = {},
        print = function(s) printed[#printed + 1] = s end,
    })
    Drive(runner, 10)
    local errors = 0
    for _, line in ipairs(printed) do
        if string.find(line, "WRITE ERROR disk full", 1, true) then errors = errors + 1 end
    end
    check(runner:Phase() == "done" and attempts > 1, "a failing write does not stop the run")
    check(errors == 1, "write error noted once")
end

-- Long details are cut, control characters replaced.
do
    local exu = FakeExu({ ["ExtraUtilities.SelfTest"] = true })
    local runner = selftest.New(exu, {
        env = FakeEnv(), settle = 0, checks = { "long" }, manual = {}, print = function() end,
        load = function() return { Run = function() return { { "x", "PASS", string.rep("d", 1000) .. "\0" } } end } end,
    })
    Drive(runner, 10)
    local _, line = Find(Lines(exu), "PASS long/x: ")
    check(line ~= nil and #line <= #"PASS long/x: " + selftest.MAX_DETAIL, "detail capped")
    check(line ~= nil and not string.find(line, "%z"), "NUL removed")
end

-- ---- Mission-script mode ---------------------------------------------------

do
    local exu = FakeExu({ ["ExtraUtilities.SelfTest"] = true })
    local env = FakeEnv()
    env.ExuDllPath = "C:\\fake\\exu.dll"
    env.package = { loadlib = function(path, symbol)
        if path == env.ExuDllPath and symbol == "luaopen_exu" then
            return function() env.exu = exu end
        end
        return nil, "wrong path"
    end }
    env.print = function() end
    env.require = function(name) error("module '" .. name .. "' not found") end
    setmetatable(env, { __index = _G })
    env._G = env
    local chunk
    if setfenv then
        chunk = assert(loadfile("tests/runtime/exu_selftest.lua"))
        setfenv(chunk, env)
    else
        chunk = assert(loadfile("tests/runtime/exu_selftest.lua", "t", env))
    end
    chunk()
    check(type(rawget(env, "Start")) == "function" and type(rawget(env, "Update")) == "function",
        "with ExuDllPath the file is a mission script")
    env.Start()
    for _ = 1, 40 do env.Update(0.5) end
    local lines = Lines(exu)
    check(exu.writes[1] ~= nil and exu.writes[1].newReport == true, "mission mode starts a report")
    check(lines[#lines] ~= nil and string.sub(lines[#lines], 1, 13) == "SUMMARY fail=", "mission mode finishes")
end

-- ---- The real runtime checks ------------------------------------------------

-- Every automatic check follows the contract and keeps its old entry point.
do
    for _, name in ipairs(selftest.CHECKS) do
        local ok, loaded = pcall(dofile, "tests/runtime/" .. name .. ".lua")
        check(ok, name .. " loads on the host: " .. tostring(loaded))
        if ok then
            check(selftest.ContractError(loaded) == nil,
                name .. " follows the contract: " .. tostring(selftest.ContractError(loaded)))
            check(loaded.name == name, name .. " carries its own name")
            local mt = getmetatable(loaded)
            local callable = (mt and type(mt.__call) == "function") or type(loaded.Update) == "function"
            check(callable, name .. " keeps its old entry point")
        end
    end
end

-- Every file in tests/runtime is either automatic or listed as manual, so a
-- new runtime check has to be classified.
do
    local known = { exu_selftest = true }
    for _, name in ipairs(selftest.CHECKS) do known[name] = true end
    for _, entry in ipairs(selftest.MANUAL) do
        check(not known[entry[1]], entry[1] .. " is listed once")
        known[entry[1]] = true
        check(type(entry[2]) == "string" and #entry[2] > 0, entry[1] .. " has a reason")
    end
    local listing = io.popen and io.popen("ls tests/runtime")
    if listing then
        local seen = 0
        for file in listing:lines() do
            local stem = string.match(file, "^(.-)%.lua$")
            if stem then
                seen = seen + 1
                check(known[stem], "tests/runtime/" .. file .. " is in exu_selftest.CHECKS or MANUAL")
                known[stem] = nil
            end
        end
        listing:close()
        check(seen > 0, "tests/runtime listing read")
        for stem in pairs(known) do
            check(false, "exu_selftest lists " .. stem .. ", which is not in tests/runtime")
        end
    end
end

-- bzx_paths_check against a fake path store: every comparison becomes a result.
do
    local paths, order = {}, {}
    local function remove(name)
        if paths[name] == nil then return false end
        paths[name] = nil
        for i, n in ipairs(order) do if n == name then table.remove(order, i) break end end
        return true
    end
    local exu = {
        AllPaths = function()
            local copy = {}
            for i, n in ipairs(order) do copy[i] = n end
            return copy
        end,
        BuildPath = function(name, ...)
            local points = { ... }
            if name == "" or paths[name] ~= nil or #points == 0 then return false end
            for _, p in ipairs(points) do if p.x ~= p.x then return false end end
            paths[name] = points
            order[#order + 1] = name
            return true
        end,
        AddPathPoint = function(name, point, index)
            local points = paths[name]
            if points == nil then return false end
            index = index or (#points + 1)
            if index < 1 or index > #points + 1 then return false end
            table.insert(points, index, point)
            return true
        end,
        RemovePathPoint = function(name, index)
            local points = paths[name]
            if points == nil or #points <= 1 then return false end
            index = index or #points
            if index < 1 or index > #points then return false end
            table.remove(points, index)
            return true
        end,
        RemovePath = remove,
    }
    local saved = { GetPathPointCount = GetPathPointCount, GetPosition = GetPosition,
        GetPlayerHandle = GetPlayerHandle, SetVector = SetVector, print = print }
    GetPathPointCount = function(name) return paths[name] and #paths[name] or 0 end
    GetPosition = function() return { x = 10, y = 0, z = 20 } end
    GetPlayerHandle = function() return 42 end
    SetVector = function(x, y, z) return { x = x, y = y, z = z } end
    print = function() end
    local paths_check = dofile("tests/runtime/bzx_paths_check.lua")
    local results = paths_check.Run(exu, { args = {} })
    for k, v in pairs(saved) do _G[k] = v end

    local passed, failed = 0, {}
    for _, r in ipairs(results) do
        if r[2] == "PASS" then passed = passed + 1 else failed[#failed + 1] = r[1] .. " " .. tostring(r[3]) end
    end
    check(#failed == 0, "bzx_paths_check on the fake store: " .. table.concat(failed, "; "))
    check(passed >= 25, "bzx_paths_check reports each comparison, got " .. passed)
    check(next(paths) == nil, "bzx_paths_check removes every path it built")
end

-- file_exists_check through its contract, on lcbench's own TRN by default.
do
    local present = { ["lcbench.trn"] = true, ["avtank.odf"] = true }
    local exu = {
        FileExists = function(name)
            assert(type(name) == "string", "name")
            if name == "" or string.sub(name, 1, 4) == "null" then return false end
            return present[name] == true
        end,
    }
    local saved = { UseItem = UseItem, print = print }
    UseItem = function(name) return present[name] and "data" or nil end
    print = function() end
    local fe = dofile("tests/runtime/file_exists_check.lua")
    local ok, results = pcall(fe.Run, exu, { args = {} })
    local okMissing = pcall(fe.Run, exu, { args = { stem = "misn2bcr", ext = ".des" } })
    for k, v in pairs(saved) do _G[k] = v end
    check(ok and results[1][2] == "PASS" and results[2][2] == "LOOK", "file_exists_check passes on lcbench.trn")
    check(not okMissing, "file_exists_check fails when the known file is absent")
end

if failures > 0 then
    io.stderr:write(failures .. " exu_selftest check(s) failed\n")
    os.exit(1)
end
print("All exu_selftest checks passed.")
