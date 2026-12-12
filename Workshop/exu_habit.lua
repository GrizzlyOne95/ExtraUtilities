-- Copyright (C) 2026 GrizzlyOne95; LGPL-3.0-or-later
-- exu_habit.lua: drives enemy AI tanks the way a recorded player fought.
-- A profile (from tools/mocap_profile.py, or Habit.DEFAULT_PROFILE) sets the
-- range they hold, how they strafe and reverse, when they jump, which weapons
-- they use at which range, how they lead and how tightly they aim before
-- firing. Aim and fire go through exu_aim; movement goes through its `move`.
--
--   local exu = require("exu")
--   local Habit = require("exu_habit")
--   local profile = require("my_profile")   -- or Habit.DEFAULT_PROFILE
--   local commander = Habit.Commander(exu, profile, { difficulty = "hard" })
--   commander:Add(GetHandle("tank1"))
--   function Update(dt) commander:Update(dt) end
--
-- A commander runs any number of tanks, each with its own random rhythm so
-- they do not move in step. By default each one fights the player when the
-- player is an enemy, otherwise the nearest enemy; pass pickTarget to choose.
-- Single player only (vehicle control). Call commander:Stop() before Save.
--
-- MODULE NAME: 9 characters, inside the Workshop searcher's 11. Needs exu_aim
-- on the same path (or pass opts.aim).

local Habit = {}

Habit.VERSION = "0.1"

-- Used for anything a profile leaves out. Not from a recording: plausible
-- values for a competent player, to be replaced by a real profile.
Habit.DEFAULT_PROFILE = {
    range = { near = 70, preferred = 120, far = 180 },
    closeIn = 0.8,           -- throttle when beyond the far range
    backOff = -0.5,          -- throttle when inside the near range
    strafeShare = 0.75,      -- share of legs spent strafing rather than holding still
    strafe = 0.9,            -- strafe input while strafing
    legs = { 0.9, 1.2, 1.4, 1.7, 2.1, 2.6 },
    reverseOnHurt = 0.5,     -- chance of reversing straight after being hit
    jumpsPerMinute = 3,
    jumpBlockedShare = 0.6,  -- share of jumps made when the target was out of sight
    jumpAir = 0.9,           -- seconds the jump is held, at most
    fireAngle = nil,         -- radians of aim error it still fires at; nil uses the difficulty
    leadPattern = { 1.4, 0.4 },
    weapons = {},            -- { { from = metres, mask = weaponMask }, ... } sorted by `from`
}

local function Pick(profile, key)
    local v = profile and profile[key]
    if v == nil then return Habit.DEFAULT_PROFILE[key] end
    return v
end

local function Clamp(v, lo, hi) return v < lo and lo or (v > hi and hi or v) end

local function Global(name)
    local g = rawget(_G, name)
    return type(g) == "function" and g or nil
end

local Driver = {}
Driver.__index = Driver

-- One tank. opts: aim (the exu_aim module), difficulty, gunner (extra exu_aim
-- options), env (stock globals, for tests), random.
function Habit.New(exu, h, profile, opts)
    opts = opts or {}
    local Aim = opts.aim or require("exu_aim")
    local d = setmetatable({ exu = exu, handle = h, profile = profile or {} }, Driver)
    d.env = opts.env or {
        GetTime = Global("GetTime"), GetPosition = Global("GetPosition"), GetCurHealth = Global("GetCurHealth"),
        IsAlive = Global("IsAlive") or Global("IsValid"),
    }
    d.random = opts.random or (opts.env and opts.env.random) or math.random
    local gunnerOpts = { difficulty = opts.difficulty or "normal", env = opts.env }
    for k, v in pairs(opts.gunner or {}) do gunnerOpts[k] = v end
    local pattern = Pick(d.profile, "leadPattern")
    if type(pattern) == "table" and #pattern > 0 and gunnerOpts.bracket ~= false then
        gunnerOpts.bracket = gunnerOpts.bracket or { pattern = pattern }
    end
    -- A recorded aim error of about 0 (a very steady player) would never let
    -- it fire, so keep at least 0.01 rad.
    local fireAngle = gunnerOpts.fireAngle or Pick(d.profile, "fireAngle")
    gunnerOpts.fireAngle = fireAngle and math.max(fireAngle, 0.01) or nil
    d.gunner = Aim.New(exu, h, gunnerOpts)
    d.strafeDir = d.random() < 0.5 and -1 or 1
    d.legEnd, d.wantRange, d.rangeUntil = nil, nil, nil
    d.jumpUntil, d.jumpReady = nil, 0
    return d
end

function Driver:SetTarget(target) self.gunner:SetTarget(target) end
function Driver:Stop() self.gunner:Stop() end

function Driver:NextLeg(t)
    local legs = Pick(self.profile, "legs")
    local leg = (#legs > 0) and legs[math.floor(self.random() * #legs) + 1] or 1.5
    self.legEnd = t + leg * (0.85 + 0.3 * self.random())
    self.strafing = self.random() < (Pick(self.profile, "strafeShare") or 1)
end

function Driver:Reverse(t)
    self.strafeDir = -self.strafeDir
    self:NextLeg(t)
end

-- Weapon mask for a range from the profile's bands, or nil to keep the selection.
function Driver:WeaponFor(distance)
    local mask
    for _, b in ipairs(Pick(self.profile, "weapons") or {}) do
        if distance >= (b.from or 0) then mask = b.mask end
    end
    return mask
end

-- Movement for this update, from the profile. Exposed for tests.
function Driver:Move(t, distance, lineOfSight)
    local p = self.profile
    local r = Pick(p, "range")
    -- Re-pick the range it wants every few seconds, inside its usual band.
    if not self.rangeUntil or t >= self.rangeUntil then
        local near, far = r.near or 70, r.far or 180
        local pref = r.preferred or (near + far) / 2
        self.wantRange = pref + (self.random() - 0.5) * (far - near) * 0.5
        self.rangeUntil = t + 3 + 3 * self.random()
    end
    local throttle
    if distance > (r.far or math.huge) then
        throttle = Pick(p, "closeIn")
    elseif distance < (r.near or 0) then
        throttle = Pick(p, "backOff")
    else
        throttle = Clamp((distance - self.wantRange) / 40, -0.5, 0.5)
    end

    if not self.legEnd then self:NextLeg(t) end
    if t >= self.legEnd then self:Reverse(t) end
    local strafe = self.strafing and self.strafeDir * Pick(p, "strafe") or 0

    -- Jumps: mostly to see over cover, sometimes at random.
    local jump = false
    if self.jumpUntil and t < self.jumpUntil then
        jump = true
    elseif t >= self.jumpReady then
        local perMinute = Pick(p, "jumpsPerMinute") or 0
        local blockedShare = Pick(p, "jumpBlockedShare") or 0
        local chance
        if lineOfSight == false then
            chance = perMinute * blockedShare / 60 * 4      -- a lot likelier while blocked
        else
            chance = perMinute * (1 - blockedShare) / 60
        end
        if self.random() < chance * (self.dt or 1 / 30) then
            self.jumpUntil = t + math.min(Pick(p, "jumpAir") or 0.9, 1.5)
            self.jumpReady = t + 2.0
            jump = true
        end
    end
    return { throttle = Clamp(throttle or 0, -1, 1), strafe = Clamp(strafe, -1, 1), jump = jump }
end

-- Line of sight to the target, four times a second; nil when unknown.
function Driver:LineOfSight(t, target)
    if self.losTime and t - self.losTime < 0.25 then return self.losClear end
    local exu, env = self.exu, self.env
    self.losTime = t
    if not (exu.HasLineOfSight and env.GetPosition) then self.losClear = nil; return nil end
    local from = (exu.GetWeaponMuzzlePosition and exu.GetWeaponMuzzlePosition(self.handle, self.gunner.slot))
        or env.GetPosition(self.handle)
    self.losClear = exu.HasLineOfSight(from, env.GetPosition(target), { self.handle, target })
    return self.losClear
end

-- One update. Returns what the gunner's Update returns.
function Driver:Update(dt)
    local env, g = self.env, self.gunner
    self.dt = dt
    local t = env.GetTime()
    local target = g.target
    if not target then return g:Update(dt) end
    local health = env.GetCurHealth and env.GetCurHealth(self.handle)
    if health and self.lastHealth and health < self.lastHealth
        and self.random() < (Pick(self.profile, "reverseOnHurt") or 0) then
        self:Reverse(t)
    end
    self.lastHealth = health
    local sol = g.lastSolution
    local distance = sol and sol.distance or 150
    local los = self:LineOfSight(t, target)
    local move = self:Move(t, distance, los)
    local mask = self:WeaponFor(distance)
    if mask then g.weaponMask = mask end
    self.lastMove = move
    return g:Update(dt, move)
end

-- ---------------------------------------------------------------------------
-- Commander: several tanks under one profile.
-- ---------------------------------------------------------------------------

local Commander = {}
Commander.__index = Commander

-- opts: as Habit.New, plus pickTarget(handle) -> target handle.
function Habit.Commander(exu, profile, opts)
    opts = opts or {}
    local c = setmetatable({ exu = exu, profile = profile, opts = opts, drivers = {}, order = {} }, Commander)
    c.pickTarget = opts.pickTarget or function(h)
        local player = Global("GetPlayerHandle") and Global("GetPlayerHandle")()
        local isAlly = Global("IsAlly")
        if player and (not isAlly or not isAlly(h, player)) then return player end
        local nearest = Global("GetNearestEnemy")
        return nearest and nearest(h) or nil
    end
    return c
end

function Commander:Add(h)
    if self.drivers[h] then return self.drivers[h] end
    local d = Habit.New(self.exu, h, self.profile, self.opts)
    self.drivers[h] = d
    self.order[#self.order + 1] = h
    return d
end

function Commander:Remove(h)
    local d = self.drivers[h]
    if not d then return end
    d:Stop()
    self.drivers[h] = nil
    for i, x in ipairs(self.order) do if x == h then table.remove(self.order, i); break end end
end

-- Updates every tank; dead ones are dropped.
function Commander:Update(dt)
    local alive = (self.opts.env and self.opts.env.IsAlive) or Global("IsAlive") or Global("IsValid")
    for i = #self.order, 1, -1 do
        local h = self.order[i]
        if alive and not alive(h) then
            self:Remove(h)
        else
            local d = self.drivers[h]
            d:SetTarget(self.pickTarget(h))
            d:Update(dt)
        end
    end
end

-- Hands every tank back to stock AI (before Save; claims are not saved).
function Commander:Stop()
    for _, h in ipairs(self.order) do self.drivers[h]:Stop() end
end

return Habit
