-- Live comparison for Workshop/exu_aim.lua: hit rate of one AI tank against a
-- strafing tank, stock AI versus the exu_aim gunner. Run it as
-- addon/lcbench/lcbench.lua with these lines prepended, then restore the file:
--
--   ExuDllPath = [[...\exu.dll]]
--   ExuAimPath = [[...\Workshop\exu_aim.lua]]
--   -- optional:
--   AimShooter = "svtank"      -- the gunner's ODF
--   AimTarget = "avtank"       -- the strafer's ODF
--   AimRange = 150             -- metres the strafer holds
--   AimLegs = "jitter"         -- "jitter" (0.8 to 2.0 s legs) or a number of seconds
--   AimPhaseTime = 45          -- seconds per phase
--   AimShotSpeed = nil         -- m/s if the ODF read fails
--
-- Phases: stock (Attack order), exu_normal, exu_hard, exu_ace. Each phase puts
-- both tanks back at their start, refills ammo and keeps the strafer at full
-- health so it never dies. The strafer is driven by vehicle control: it faces
-- the gunner, holds range and strafes, reversing on the schedule, never firing.
-- Marker lines go to BZLogger.txt as [EXUAIM].
--
-- Counting: a shot is one drop in the gunner's ammo between updates; a hit is
-- one drop in the strafer's health between updates while GetWhoShotMe names the
-- gunner. Several hits inside one update count once, so compare phases with
-- each other rather than reading the rates as exact.

local exu, Aim
local elapsed, phaseStart = 0.0, 0.0
local phases = { "stock", "exu_normal", "exu_hard", "exu_ace" }
local phaseIndex = 0
local shooter, target, gunner, strafer
local home, shooterHome, targetHome
local shots, hits, lastAmmo, lastHealth
local legEnd, legDir = 0, 1
local offSum, offCount, msSum, msCount = 0, 0, 0, 0
local yawSum, pitchSum = 0, 0
local started, done = false, false

local PHASE_TIME = rawget(_G, "AimPhaseTime") or 45
local RANGE = rawget(_G, "AimRange") or 150

local function Log(fmt, ...) print("[EXUAIM] " .. string.format(fmt, ...)) end

local function Ground(x, z)
    return SetVector(x, (GetTerrainHeightAndNormal(SetVector(x, 0, z))), z)
end

local function NextLeg()
    local legs = rawget(_G, "AimLegs") or "jitter"
    if type(legs) == "number" then return legs end
    return 0.8 + 1.2 * math.random()
end

local function Refill()
    SetCurAmmo(shooter, GetMaxAmmo(shooter))
    SetCurHealth(target, GetMaxHealth(target))
    lastAmmo, lastHealth = GetCurAmmo(shooter), GetCurHealth(target)
end

local function EndPhase()
    local name = phases[phaseIndex]
    if not name then return end
    local rate = shots > 0 and hits / shots or 0
    local extra = ""
    if gunner then
        local s = gunner.stats
        local modes = {}
        for k, v in pairs(s.modes) do modes[#modes + 1] = k .. "=" .. v end
        table.sort(modes)
        extra = string.format(" onTarget=%.2f meanOff=%.2fdeg meanYaw=%.2fdeg meanPitch=%.2fdeg steerSign=%s"
            .. " flips=%d pitchSign=%s updateMs=%.3f modes=%s",
            s.updates > 0 and s.onTarget / s.updates or 0,
            offCount > 0 and math.deg(offSum / offCount) or -1,
            offCount > 0 and math.deg(yawSum / offCount) or -1,
            offCount > 0 and math.deg(pitchSum / offCount) or -1,
            tostring(gunner.controller.steerSign), gunner.controller.flips or 0, tostring(gunner.controller.pitchSign),
            msCount > 0 and msSum / msCount or -1, table.concat(modes, ","))
        gunner:Stop()
        gunner = nil
    end
    Log("RESULT phase=%s shots=%d hits=%d rate=%.3f%s", name, shots, hits, rate, extra)
end

local function StartPhase(index)
    EndPhase()
    phaseIndex = index
    local name = phases[index]
    if not name then
        exu.ReleaseVehicleControl(target)
        Log("DONE")
        done = true
        return
    end
    SetPosition(shooter, shooterHome)
    SetPosition(target, targetHome)
    SetVelocity(shooter, SetVector(0, 0, 0))
    SetVelocity(target, SetVector(0, 0, 0))
    shots, hits, offSum, offCount, msSum, msCount = 0, 0, 0, 0, 0, 0
    yawSum, pitchSum = 0, 0
    phaseStart = elapsed
    legEnd, legDir = elapsed + NextLeg(), 1
    if name == "stock" then
        Attack(shooter, target, 1)
    else
        local difficulty = name:gsub("^exu_", "")
        gunner = Aim.New(exu, shooter, { difficulty = difficulty, shotSpeed = rawget(_G, "AimShotSpeed") })
        gunner:SetTarget(target)
        Log("phase=%s shotSpeed=%s", name, tostring(gunner.shotSpeed))
    end
    Refill()
    Log("phase=%s start t=%.1f", name, elapsed)
end

-- The strafer faces the gunner, holds range and strafes on the schedule.
local function DriveStrafer(dt)
    if elapsed >= legEnd then legDir, legEnd = -legDir, elapsed + NextLeg() end
    local here, there = GetPosition(target), GetPosition(shooter)
    local dir = Aim.Vec.Unit(Aim.Vec.Sub(there, here))
    local steer = 0
    if dir then
        steer = strafer:Step(dt, Aim.Frame(GetTransform(target)), Aim.Vec.Unit(Aim.Vec.New(dir.x, 0, dir.z)) or dir)
    end
    local throttle = math.max(-1, math.min(1, (GetDistance(target, shooter) - RANGE) / 30))
    exu.SetVehicleControls(target, { steer = steer, throttle = throttle, strafe = legDir, fire = false, timeout = 0.5 })
end

function Start()
    local loader, message = package.loadlib(ExuDllPath, "luaopen_exu")
    assert(loader, message)
    loader()
    exu = assert(rawget(_G, "exu"))
    Aim = assert(loadfile(ExuAimPath))()
    Log("EXU loaded from %s, exu_aim %s", ExuDllPath, Aim.VERSION)
end

function Update(dt)
    elapsed = elapsed + (dt or 0)
    if done then return end
    local player = GetPlayerHandle()
    if not player or not IsValid(player) then return end

    if not started then
        if elapsed < 3.0 then return end
        if not exu.HasVehicleControl() then Log("RESULT FIXTURE_FAIL vehicle control unavailable"); done = true; return end
        home = GetPosition(player)
        -- Level ground at both ends: a hover tank's nose reaches only ~15 degrees
        -- up, and the first live run (target ~45 m higher at 150 m, and the
        -- gunner sliding downhill) put the target out of the hull's reach.
        local best
        for _, o in ipairs({ { 200, 200 }, { -200, 200 }, { 200, -200 }, { -200, -200 }, { 0, 300 }, { 300, 0 } }) do
            local sx, sz = home.x + o[1], home.z + o[2]
            local sh, sn = GetTerrainHeightAndNormal(SetVector(sx, 0, sz))
            for i = 0, 15 do
                local a = i * math.pi / 8
                local tx, tz = sx + RANGE * math.sin(a), sz + RANGE * math.cos(a)
                local th, tn = GetTerrainHeightAndNormal(SetVector(tx, 0, tz))
                local score = math.abs(th - sh) + 100 * ((1 - sn.y) + (1 - tn.y))
                if not best or score < best.score then best = { score = score, s = { sx, sz }, t = { tx, tz } } end
            end
        end
        shooterHome = Ground(best.s[1], best.s[2])
        targetHome = Ground(best.t[1], best.t[2])
        Log("geometry rise=%.1fm range=%d", targetHome.y - shooterHome.y, RANGE)
        shooter = BuildObject(rawget(_G, "AimShooter") or "svtank", 2, shooterHome)
        target = BuildObject(rawget(_G, "AimTarget") or "avtank", 3, targetHome)
        if not (IsValid(shooter) and IsValid(target)) then Log("RESULT FIXTURE_FAIL build"); done = true; return end
        local ok, reason = exu.ClaimVehicleControl(target)
        if not ok then Log("RESULT FIXTURE_FAIL claim strafer: %s", tostring(reason)); done = true; return end
        strafer = Aim.NewController({ usePitch = false, steerSign = -1 })
        started = true
        StartPhase(1)
        return
    end
    if not (IsAlive(shooter) and IsAlive(target)) then Log("RESULT FIXTURE_FAIL a tank died"); done = true; return end

    DriveStrafer(dt)
    if gunner then
        local t0 = GetTimeNow()
        local ok, reason = gunner:Update(dt)
        msSum, msCount = msSum + (GetTimeNow() - t0), msCount + 1
        if not ok then Log("gunner: %s", tostring(reason)) end
        if gunner.lastOffAxis then
            offSum, offCount = offSum + gunner.lastOffAxis, offCount + 1
            yawSum, pitchSum = yawSum + math.abs(gunner.lastYawError), pitchSum + math.abs(gunner.lastPitchError)
        end
    end

    local ammo, health = GetCurAmmo(shooter), GetCurHealth(target)
    if ammo < lastAmmo then shots = shots + 1 end
    if health < lastHealth and GetWhoShotMe(target) == shooter then hits = hits + 1 end
    Refill()

    if elapsed - phaseStart >= PHASE_TIME then StartPhase(phaseIndex + 1) end
end

function CreateObject(h) end
function AddObject(h) end
function DeleteObject(h) end
