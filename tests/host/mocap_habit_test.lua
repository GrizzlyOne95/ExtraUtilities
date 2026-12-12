-- Host checks for Workshop/exu_mocap.lua and Workshop/exu_habit.lua. No game.
-- Run from the repository root: lua tests/host/mocap_habit_test.lua
--
-- 1. A scripted "player" fights a strafing tank; the recorder's records are
--    checked against what the script did (lead, legs, jump behind cover,
--    weapon switch, hits, being hit). EXU_MOCAP_LOG=path also writes them the
--    way BZLogger.txt does, for tools/mocap_profile.py.
-- 2. exu_habit drivers are checked against a profile: range keeping, strafe
--    legs, reversing when hit, jumping behind cover, weapons by range, and a
--    commander running two tanks. EXU_HABIT_PROFILE=path loads a profile made
--    by tools/mocap_profile.py from part 1's log and checks it carried over.

package.path = "Workshop/?.lua;tests/host/?.lua;" .. package.path
local Aim = require("exu_aim")
local Mocap = require("exu_mocap")
local Habit = require("exu_habit")
local Model = require("aim_model")
local V = Aim.Vec.New

local failures = 0
local function check(ok, message)
    if not ok then
        io.stderr:write("FAIL: " .. message .. "\n")
        failures = failures + 1
    end
end
local function near(a, b, tol) return type(a) == "number" and math.abs(a - b) <= tol end

-- ---------------------------------------------------------------------------
-- 1. Recorder
-- ---------------------------------------------------------------------------

local function MatrixFacing(pos, dir)
    local yaw, pitch = math.atan2(dir.x, dir.z), math.asin(math.max(-1, math.min(1, dir.y)))
    return Model.CraftMatrix({ yaw = yaw, pitch = pitch, pos = pos })
end

local lines = {}
do
    local s = { t = 0, ammo = 500, mask = 1, hp = { player = 1000, enemy = 1000 }, who = {} }
    s.player = { pos = V(0, 0, 0), vel = V(10, 0, 0) }
    s.enemy = { pos = V(0, 0, 150), vel = V(12, 0, 0) }
    s.front = V(0, 0, 1)
    local env = {
        GetPlayerHandle = function() return "player" end,
        IsValid = function() return true end,
        IsAlive = function(h) return s.hp[h] and s.hp[h] > 0 end,
        GetTime = function() return s.t end,
        GetPosition = function(h) return s[h].pos end,
        GetVelocity = function(h) return s[h].vel end,
        GetTransform = function() return MatrixFacing(s.player.pos, s.front) end,
        GetTerrainHeightAndNormal = function() return 0, V(0, 1, 0) end,
        GetCurHealth = function(h) return s.hp[h] end,
        GetCurAmmo = function() return s.ammo end,
        GetWeaponClass = function(_, slot) return slot == 0 and "gspstab" or (slot == 1 and "gmortar" or "") end,
        GetOdf = function(h) return h == "player" and "avtank" or "svtank" end,
        GetUserTarget = function() return "enemy" end,
        GetWhoShotMe = function(h) return s.who[h] end,
        IsDeployed = function() return false end,
        OpenODF = function(n) return n end,
        GetODFString = function(_, sec, key)
            if sec == "WeaponClass" and key == "ordName" then return "ord", true end
            return nil, false
        end,
        GetODFFloat = function(_, sec, key)
            if sec == "OrdnanceClass" and key == "shotSpeed" then return 100, true end
            return 0, false
        end,
    }
    local exu = {
        GetGameKey = function(k) return k == "W" or (k == "SPACE" and s.t >= 4.0 and s.t < 4.5) end,
        GetSelectedWeaponMask = function() return s.mask end,
        ComputeFiringSolution = Model.Solve,
        HasLineOfSight = function() return not (s.t >= 3.5 and s.t < 5.0) end,
    }
    local rec = Mocap.New(exu, { env = env, sink = function(line) lines[#lines + 1] = line end, session = "test" })
    local dt, nextShot = 1 / 30, 0.25
    while s.t < 20 do
        -- Player: strafes in 1.0 s legs, jumps at 4 s, switches to slot 1 at 6 s.
        local leg = math.floor(s.t / 1.0)
        local vy = (s.t >= 4.0 and s.t < 4.5) and 6 or ((s.player.pos.y > 0 and s.t >= 4.5) and -6 or 0)
        s.player.vel = V(leg % 2 == 0 and 10 or -10, vy, 0)
        if s.t >= 6 then s.mask = 2 end
        -- Enemy strafes in 1.5 s legs.
        s.enemy.vel = V(math.floor(s.t / 1.5) % 2 == 0 and 12 or -12, 0, 0)
        -- The player's nose: the k = 1.5 lead.
        local across = V(1, 0, 0)
        local lat = s.enemy.vel.x
        local lead = V(s.enemy.vel.x + across.x * lat * 0.5, 0, s.enemy.vel.z)
        s.front = Model.Solve(s.player.pos, s.enemy.pos, lead, 100) or s.front
        if s.t >= nextShot then
            s.ammo, nextShot = s.ammo - 1, nextShot + 0.5
            if math.floor(s.t / 0.5) % 3 == 0 then s.hp.enemy, s.who.enemy = s.hp.enemy - 10, "player" end
        end
        if math.abs(s.t - 1.9) < dt / 2 or math.abs(s.t - 7.9) < dt / 2 then
            s.hp.player, s.who.player = s.hp.player - 25, "enemy"
        end
        rec:Update(dt)
        for _, h in ipairs({ "player", "enemy" }) do
            local p, v = s[h].pos, s[h].vel
            s[h].pos = V(p.x + v.x * dt, math.max(0, p.y + v.y * dt), p.z + v.z * dt)
        end
        s.t = s.t + dt
    end
    rec:Finish()

    local kinds = {}
    for _, l in ipairs(lines) do
        check(l:match("^%[MOCAP%] %w+[^;]*;$") ~= nil, "record shape: " .. l)
        local kind = l:match("^%[MOCAP%] (%w+)")
        kinds[kind] = (kinds[kind] or 0) + 1
    end
    check(kinds.begin == 1 and kinds["end"] == 1, "one begin and one end record")
    check(near(kinds.s or 0, 200, 3), "10 samples a second for 20 s")
    check(near(kinds.shot or 0, 40, 1), "every shot recorded")
    check((kinds.hit or 0) >= 10, "hits credited to the player recorded")
    check(kinds.hurt == 2, "being hit recorded")
    check(kinds.jump == 1 and kinds.land == 1, "one jump and landing")
    check(kinds.weapon == 1, "weapon switch recorded")
    check(near(kinds.reverse or 0, 19, 1), "strafe reversals recorded")

    local ks, offs = {}, 0
    for _, l in ipairs(lines) do
        local k = l:match("^%[MOCAP%] shot .* k=([%-%d%.]+)")
        if k then ks[#ks + 1] = tonumber(k) end
    end
    local good = 0
    for _, k in ipairs(ks) do if near(k, 1.5, 0.11) then good = good + 1 end end
    check(#ks > 30 and good / #ks > 0.9, "implied lead recovers the player's k = 1.5 (" .. good .. "/" .. #ks .. ")")
    local jump = nil
    for _, l in ipairs(lines) do if l:match("^%[MOCAP%] jump") then jump = l end end
    check(jump and jump:match("blocked=true"), "the jump is marked as made behind cover")
    local sample = lines[10]
    check(sample:match(" keys=W") and sample:match(" tlos=true") and sample:match(" tr=1"), "sample carries keys, line of sight and range")

    local out = os.getenv("EXU_MOCAP_LOG")
    if out then
        local f = assert(io.open(out, "w"))
        for i, l in ipairs(lines) do
            -- BZLogger.txt: a timestamp, the print, and no line break after it.
            f:write(string.format("2026-12-11 15:00:%05.2f ", (i % 6000) / 100), l)
        end
        f:close()
    end
end

-- ---------------------------------------------------------------------------
-- 2. Habit driver
-- ---------------------------------------------------------------------------

local function Fixed(values)
    local i = 0
    return function() i = i % #values + 1; return values[i] end
end

do -- movement from a profile
    local profile = { range = { near = 80, preferred = 120, far = 160 }, closeIn = 0.9, backOff = -0.6,
        strafeShare = 1, strafe = 1, legs = { 1.0 }, jumpsPerMinute = 6, jumpBlockedShare = 1, jumpAir = 0.8,
        reverseOnHurt = 1, weapons = { { from = 0, mask = 1 }, { from = 150, mask = 2 } }, leadPattern = { 1.3, 0.5 } }
    local w = Model.World({ target = Model.StaticTarget(V(0, 0, 150)) })
    local d = Habit.New(w.exu, "shooter", profile, { env = w.env, aim = Aim, random = Model.Rng(5),
        gunner = { shotSpeed = 100 } })
    check(d.gunner.bracket.pattern[1] == 1.3, "lead pattern from the profile")
    local m = d:Move(0, 300, true)
    check(m.throttle == 0.9, "closes in beyond the far range")
    m = d:Move(0.1, 40, true)
    check(m.throttle == -0.6, "backs off inside the near range")
    -- Strafe legs: about 1.0 s each (0.85 to 1.15 with jitter).
    local flips, last, legs = 0, nil, {}
    local lastFlip = 0
    for i = 1, 300 do
        local t = i / 30
        local mv = d:Move(t, 120, true)
        local dir = mv.strafe > 0 and 1 or -1
        if last and dir ~= last then
            flips = flips + 1
            legs[#legs + 1] = t - lastFlip
            lastFlip = t
        end
        last = dir
    end
    check(flips >= 7 and flips <= 11, "strafe reverses about once a second (" .. flips .. ")")
    local ok = true
    for i = 2, #legs do if legs[i] < 0.8 or legs[i] > 1.25 then ok = false end end
    check(ok, "every leg within the profile's leg plus jitter")
    -- Jumps behind cover, not in the open.
    local openJumps, blockedJumps = 0, 0
    local dj = Habit.New(w.exu, "shooter", profile, { env = w.env, aim = Aim, random = Model.Rng(9), gunner = { shotSpeed = 100 } })
    for i = 1, 30 * 60 do
        dj.dt = 1 / 30
        local mv = dj:Move(i / 30, 120, true)
        if mv.jump and not dj.wasJump then openJumps = openJumps + 1 end
        dj.wasJump = mv.jump
    end
    for i = 1, 30 * 60 do
        dj.dt = 1 / 30
        local mv = dj:Move(60 + i / 30, 120, false)
        if mv.jump and not dj.wasJump then blockedJumps = blockedJumps + 1 end
        dj.wasJump = mv.jump
    end
    check(openJumps == 0 and blockedJumps >= 4, "jumps behind cover (" .. blockedJumps .. ") and not in the open (" .. openJumps .. ")")
    check(d:WeaponFor(100) == 1 and d:WeaponFor(200) == 2, "weapons by range")

    -- Integration: hit while strafing reverses, the weapon mask follows range.
    d:SetTarget("target")
    for _ = 1, 10 do d:Update(1 / 30); w.Step(1 / 30) end
    local before = d.strafeDir
    w.health.shooter = 0.8
    d:Update(1 / 30); w.Step(1 / 30)
    check(d.strafeDir == -before, "reverses straight after being hit")
    check(w.lastControls.weaponMask == 2 and w.lastControls.strafe ~= 0, "drives strafe and weapon mask")
end

do -- commander
    local claimed, set = {}, {}
    local alive = { a = true, b = true, p = true }
    local exu = {
        HasVehicleControl = function() return true end,
        ClaimVehicleControl = function(h) claimed[h] = true; return true end,
        ReleaseVehicleControl = function(h) claimed[h] = nil; return true end,
        SetVehicleControls = function(h, c) set[h] = c; return true end,
        ComputeFiringSolution = Model.Solve,
    }
    local env = {
        GetTime = function() return 1 end,
        IsAlive = function(h) return alive[h] end,
        GetPosition = function(h) return h == "p" and V(0, 0, 150) or V(h == "a" and -20 or 20, 0, 0) end,
        GetVelocity = function() return V(0, 0, 0) end,
        GetTransform = function() return Model.CraftMatrix({ yaw = 0, pitch = 0, pos = V(0, 0, 0) }) end,
        GetCurHealth = function() return 1 end,
        random = Model.Rng(3),
    }
    local cmd = Habit.Commander(exu, Habit.DEFAULT_PROFILE, { env = env, aim = Aim, gunner = { shotSpeed = 100 },
        pickTarget = function() return "p" end })
    cmd:Add("a"); cmd:Add("b")
    cmd:Update(1 / 30)
    check(claimed.a and claimed.b and set.a and set.b, "commander drives every tank")
    alive.b = false
    cmd:Update(1 / 30)
    check(#cmd.order == 1 and cmd.drivers.b == nil, "dead tanks are dropped")
    cmd:Stop()
    check(not claimed.a, "stop hands tanks back to stock AI")
end

do -- a profile made by tools/mocap_profile.py from part 1's log
    local path = os.getenv("EXU_HABIT_PROFILE")
    if path then
        local profile = assert(loadfile(path))()
        check(profile.version == 1, "profile version")
        check(near(profile.range.preferred, 150, 3), "preferred range carried over")
        check(near(profile.legs[math.ceil(#profile.legs / 2)], 1.0, 0.1), "strafe legs carried over")
        check(profile.leadPattern[1] >= 1.3 and profile.leadPattern[2] <= 1.7, "lead pattern carried over")
        check(profile.jumpBlockedShare == 1, "jump behind cover carried over")
        check(profile.reverseOnHurt == 1, "reversing when hit carried over")
        check(#profile.weapons >= 1, "weapons by range carried over")
        local w = Model.World({ target = Model.StaticTarget(V(0, 0, 150)) })
        local d = Habit.New(w.exu, "shooter", profile, { env = w.env, aim = Aim, random = Model.Rng(1), gunner = { shotSpeed = 100 } })
        d:SetTarget("target")
        local ok = d:Update(1 / 30)
        check(ok, "a recorded profile drives a tank")
        check(d.gunner.fireAngle and d.gunner.fireAngle >= 0.01, "a near-zero recorded aim error still lets it fire")
    end
end

if failures > 0 then
    io.stderr:write(failures .. " mocap/habit check(s) failed\n")
    os.exit(1)
end
print("OK: exu_mocap and exu_habit host checks")
