-- Live fixture for exu.TogglePower. Deployed by tools/Test-TowerPowerLive.ps1 as
-- addon/lcbench/lcbench.lua and restored afterwards. The harness prepends
-- ExuDllPath = [[...]].
--
-- Cluster A: power plant + gun tower + comm tower in range, and an unarmed enemy
-- scavenger beside the gun tower. Cluster B: gun tower + comm tower out of range.
-- Checks: stock state; forced false on A (unpowered, enemy takes no damage);
-- forced true on B (powered); nil on all (stock state and firing again).
-- Marker lines go to BZLogger.txt as [TOWERPWR].

local exu
local elapsed = 0.0
local stage = "start"
local stageTime = 0.0
local plant, gunA, commA, gunB, commB, enemy
local enemyStart

local kSettle = 2.0
local kWindow = 4.0

local function Log(fmt, ...)
    print("[TOWERPWR] " .. string.format(fmt, ...))
end

local function SetStage(name)
    stage = name
    stageTime = elapsed
    Log("stage=%s t=%.2f", name, elapsed)
end

local function Finish(verdict, fmt, ...)
    Log("RESULT %s %s", verdict, string.format(fmt, ...))
    SetStage("done")
end

local function At(base, dx, dz)
    local x, z = base.x + dx, base.z + dz
    local y = base.y
    if TerrainFindFloor then y = TerrainFindFloor(x, z) or y end
    return SetVector(x, y, z)
end

local function State()
    return string.format("gunA=%s commA=%s gunB=%s commB=%s",
        tostring(exu.IsPowered(gunA)), tostring(exu.IsPowered(commA)),
        tostring(exu.IsPowered(gunB)), tostring(exu.IsPowered(commB)))
end

local function Expect(a, b)
    return exu.IsPowered(gunA) == a and exu.IsPowered(commA) == a
        and exu.IsPowered(gunB) == b and exu.IsPowered(commB) == b
end

local function ArmEnemy()
    SetMaxHealth(enemy, 100000)
    SetCurHealth(enemy, 100000)
    Stop(enemy, 1)
    enemyStart = GetCurHealth(enemy)
end

local function EnemyDamage()
    return enemyStart - GetCurHealth(enemy)
end

local function Toggle(label, h, value)
    local ok = exu.TogglePower(h, value)
    Log("TogglePower(%s, %s) -> %s", label, tostring(value), tostring(ok))
    return ok == true
end

function Start()
    local loader, message = package.loadlib(ExuDllPath, "luaopen_exu")
    assert(loader, message)
    loader()
    exu = assert(rawget(_G, "exu"))
    Log("EXU loaded from %s", ExuDllPath)
end

function Update(dt)
    elapsed = elapsed + (dt or 0)
    local player = GetPlayerHandle()
    if not player or not IsValid(player) then return end
    local dwell = elapsed - stageTime

    if stage == "start" and elapsed > 3.0 then
        local p = GetPosition(player)
        local team = GetTeamNum(player)
        plant = BuildObject("abspow", team, At(p, 100, 100))
        gunA = BuildObject("abtowe", team, At(p, 130, 100))
        commA = BuildObject("abcomm", team, At(p, 100, 130))
        enemy = BuildObject("svscav", 2, At(p, 165, 100))
        gunB = BuildObject("abtowe", team, At(p, -260, 100))
        commB = BuildObject("abcomm", team, At(p, -260, 140))
        for _, h in ipairs({ plant, gunA, commA, enemy, gunB, commB }) do
            if not IsValid(h) then return Finish("FIXTURE_FAIL", "BuildObject failed") end
        end
        Log("labels gun=%s comm=%s plant=%s", GetClassLabel(gunA), GetClassLabel(commA), GetClassLabel(plant))
        local rejected = exu.TogglePower(player, true)
        Log("TogglePower(player, true) -> %s", tostring(rejected))
        if rejected ~= false then return Finish("FAIL", "TogglePower accepted a non-tower") end
        SetStage("stock")
    elseif stage == "stock" and dwell > kSettle then
        Log("stock %s", State())
        if not Expect(true, false) then return Finish("FIXTURE_FAIL", "stock power state wrong: %s", State()) end
        ArmEnemy()
        SetStage("stock_fire")
    elseif stage == "stock_fire" and dwell > kWindow then
        local damage = EnemyDamage()
        Log("stock firing damage=%.1f dist=%.1f", damage, GetDistance(gunA, enemy))
        if damage <= 0 then return Finish("FIXTURE_FAIL", "powered gun tower did not damage the enemy") end
        if not (Toggle("gunA", gunA, false) and Toggle("commA", commA, false)) then
            return Finish("FAIL", "TogglePower(false) returned false")
        end
        SetStage("off_settle")
    elseif stage == "off_settle" and dwell > kSettle then
        Log("forced off %s", State())
        if not Expect(false, false) then return Finish("FAIL", "forced false not applied: %s", State()) end
        ArmEnemy()
        SetStage("off_fire")
    elseif stage == "off_fire" and dwell > kWindow then
        local damage = EnemyDamage()
        Log("forced-off firing damage=%.1f dist=%.1f %s", damage, GetDistance(gunA, enemy), State())
        if damage > 0 then return Finish("FAIL", "unpowered gun tower still damaged the enemy (%.1f)", damage) end
        if not (Toggle("gunB", gunB, true) and Toggle("commB", commB, true)) then
            return Finish("FAIL", "TogglePower(true) returned false")
        end
        SetStage("on_settle")
    elseif stage == "on_settle" and dwell > kSettle then
        Log("forced on B, off A %s", State())
        if not (exu.IsPowered(gunB) == true and exu.IsPowered(commB) == true) then
            return Finish("FAIL", "forced true not applied: %s", State())
        end
        for _, pair in ipairs({ { "gunA", gunA }, { "commA", commA }, { "gunB", gunB }, { "commB", commB } }) do
            if not Toggle(pair[1], pair[2], nil) then return Finish("FAIL", "TogglePower(nil) returned false") end
        end
        SetStage("release_settle")
    elseif stage == "release_settle" and dwell > kSettle then
        Log("released %s", State())
        if not Expect(true, false) then return Finish("FAIL", "nil did not restore stock: %s", State()) end
        ArmEnemy()
        SetStage("release_fire")
    elseif stage == "release_fire" and dwell > kWindow then
        local damage = EnemyDamage()
        Log("released firing damage=%.1f %s", damage, State())
        if damage <= 0 then return Finish("FAIL", "released gun tower did not resume firing") end
        Finish("PASS", "off/on/nil verified on gun tower and comm tower")
    end
end

function CreateObject(h) end
function AddObject(h) end
function DeleteObject(h) end
