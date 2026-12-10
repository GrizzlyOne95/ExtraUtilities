-- Live fixture for the exu vehicle control calls (ClaimVehicleControl,
-- SetVehicleControls, ReleaseVehicleControl). Run it as addon/lcbench/lcbench.lua
-- with a line "ExuDllPath = [[...\exu.dll]]" prepended, then restore the file.
--
-- One AI avtank: neutral claim (control arm), jump, throttle, strafe, steer, fire,
-- release to a stock Goto, and lease expiry. Other classes only log whether they
-- can be claimed. Marker lines go to BZLogger.txt as [VEHCTL].

local exu
local elapsed, stageTime = 0.0, 0.0
local stage = "start"
local tank, goal
local from, front, ammo, peak
local failures = 0

local function Log(fmt, ...) print("[VEHCTL] " .. string.format(fmt, ...)) end

local function At(base, dx, dz)
    local x, z = base.x + dx, base.z + dz
    return SetVector(x, (GetTerrainHeightAndNormal(SetVector(x, base.y, z))), z)
end

local function Height()
    local p = GetPosition(tank)
    return p.y - (GetTerrainHeightAndNormal(p))
end

local function SetStage(name)
    stage, stageTime = name, elapsed
    from, front, ammo, peak = GetPosition(tank), GetFront(tank), GetCurAmmo(tank), Height()
    Log("stage=%s t=%.2f height=%.2f", name, elapsed, peak)
end

local function Finish(verdict, why)
    Log("RESULT %s %s", verdict, why)
    stage = "done"
end

local function Check(ok, fmt, ...)
    if not ok then failures = failures + 1 end
    Log("%s %s", ok and "ok" or "BAD", string.format(fmt, ...))
end

-- Distance moved along the stage's starting front and right vectors.
local function Moved()
    local p = GetPosition(tank)
    local dx, dz = p.x - from.x, p.z - from.z
    return dx * front.x + dz * front.z, dx * front.z - dz * front.x
end

local function Drive(controls)
    local ok, reason = exu.SetVehicleControls(tank, controls)
    if not ok then Finish("FAIL", "SetVehicleControls: " .. tostring(reason)) end
end

function Start()
    local loader, message = package.loadlib(ExuDllPath, "luaopen_exu")
    assert(loader, message)
    loader()
    exu = assert(rawget(_G, "exu"))
    Log("EXU loaded from %s", ExuDllPath)
end

local neutralPeak = 0

function Update(dt)
    elapsed = elapsed + (dt or 0)
    local player = GetPlayerHandle()
    if stage == "done" or not player or not IsValid(player) then return end
    local dwell = elapsed - stageTime

    if stage == "start" then
        if elapsed < 3.0 then return end
        local p = GetPosition(player)
        tank = BuildObject("avtank", GetTeamNum(player), At(p, 60, 60))
        if not IsValid(tank) then return Finish("FIXTURE_FAIL", "no avtank") end
        Log("HasVehicleControl=%s player claim=%s", tostring(exu.HasVehicleControl()),
            tostring(exu.ClaimVehicleControl(player)))
        for i, odf in ipairs({ "avfigh", "avrckt", "svtank", "avturr", "avscav", "avapc", "avwalk" }) do
            local h = BuildObject(odf, GetTeamNum(player), At(p, -60 - 30 * i, 60))
            local ok, reason = exu.ClaimVehicleControl(h)
            Log("claim %s (%s) -> %s %s", odf, tostring(GetClassLabel(h)), tostring(ok), tostring(reason or ""))
            exu.ReleaseVehicleControl(h)
        end
        SetStage("settle")
        return
    end
    if not IsValid(tank) then return Finish("FIXTURE_FAIL", "tank died") end
    peak = math.max(peak, Height())

    if stage == "settle" and dwell > 4.0 then
        local ok, reason = exu.ClaimVehicleControl(tank)
        if not ok then return Finish("FAIL", "claim: " .. tostring(reason)) end
        SetStage("neutral")
    elseif stage == "neutral" then
        Drive({})
        if dwell > 1.5 then neutralPeak = peak; SetStage("jump") end
    elseif stage == "jump" then
        Drive({ jump = dwell < 1.0 })
        if dwell > 1.5 then
            Check(peak > neutralPeak + 2.0, "jump peak=%.2f neutral peak=%.2f", peak, neutralPeak)
            SetStage("land")
        end
    elseif stage == "land" then
        Drive({})
        if dwell > 4.0 then SetStage("throttle") end
    elseif stage == "throttle" then
        Drive({ throttle = 1 })
        if dwell > 2.0 then
            local f, r = Moved()
            Check(f > 10 and f > math.abs(r), "throttle=1 forward=%.1f right=%.1f", f, r)
            SetStage("brake")
        end
    elseif stage == "brake" then
        Drive({})
        if dwell > 3.0 then SetStage("strafe") end
    elseif stage == "strafe" then
        Drive({ strafe = 1 })
        if dwell > 2.0 then
            local f, r = Moved()
            Check(math.abs(r) > 8 and math.abs(r) > math.abs(f), "strafe=1 forward=%.1f right=%.1f", f, r)
            SetStage("steer")
        end
    elseif stage == "steer" then
        Drive({ steer = 1 })
        if dwell > 1.0 then
            local now = GetFront(tank)
            Check(now.x * front.x + now.z * front.z < 0.95, "steer=1 front dot=%.3f", now.x * front.x + now.z * front.z)
            SetStage("hold")
        end
    elseif stage == "hold" then
        Drive({})
        if dwell > 2.0 then
            Check(GetCurAmmo(tank) >= ammo, "fire=false ammo %.0f -> %.0f", ammo, GetCurAmmo(tank))
            SetStage("fire")
        end
    elseif stage == "fire" then
        Drive({ fire = true })
        if dwell > 2.0 then
            Check(GetCurAmmo(tank) < ammo, "fire=true ammo %.0f -> %.0f", ammo, GetCurAmmo(tank))
            local s = exu.GetVehicleControlState(tank)
            Log("applications=%s", tostring(s and s.applications))
            exu.ReleaseVehicleControl(tank)
            goal = At(GetPosition(tank), 120, 0)
            Goto(tank, goal, 1)
            SetStage("released")
        end
    elseif stage == "released" and dwell > 5.0 then
        local s = exu.GetVehicleControlState(tank)
        local gain = GetDistance(tank, goal)
        Check(s and not s.claimed and gain < 100, "released: claimed=%s distance to goal 120 -> %.1f",
            tostring(s and s.claimed), gain)
        Check(exu.ClaimVehicleControl(tank) == true, "claim again")
        Drive({ throttle = -1, timeout = 0.2 })
        if stage ~= "done" then SetStage("lease") end
    elseif stage == "lease" and dwell > 1.0 then
        local s = exu.GetVehicleControlState(tank)
        Check(s and not s.claimed, "lease expired: claimed=%s", tostring(s and s.claimed))
        Finish(failures == 0 and "PASS" or "FAIL", failures .. " failed checks")
    end
end

function CreateObject(h) end
function AddObject(h) end
function DeleteObject(h) end
