-- Copyright (C) 2026 GrizzlyOne95; LGPL-3.0-or-later
-- exu_aim.lua: scripted gunnery for AI hover tanks, built only on existing EXU
-- calls (no new native code).
--
--   local exu = require("exu")
--   local Aim = require("exu_aim")
--   local gunner = Aim.New(exu, tank, { shotSpeed = 200, difficulty = "normal" })
--   -- every Update:
--   gunner:SetTarget(player)
--   gunner:Update(dt, { throttle = 0.4 })   -- movement passes through unchanged
--   -- before Save, or to hand the tank back to stock AI:
--   gunner:Stop()
--
-- Three layers, each usable on its own:
--
--   Aim.NewController  steers and pitches a craft until its nose points along a
--                      wanted direction (a PD loop on yaw and pitch error).
--   Aim.NewBracket     picks a lead multiplier k for each shot: shots in front of
--                      a strafing target, then behind it, then a true lead when
--                      it hesitates or commits; optionally aims past the next
--                      reversal once it has seen how often the target reverses.
--   Aim.New            the game adapter: claims the tank with
--                      exu.ClaimVehicleControl, solves each shot with
--                      exu.ComputeFiringSolution, gates fire on aim error and
--                      exu.HasLineOfSight, and drives exu.SetVehicleControls.
--
-- The lead multiplier applies to the target's motion across the line of fire
-- only. Motion toward or away from the shooter is always led exactly (k = 1),
-- because overshooting range does not trap anyone.
--
-- Difficulty is reaction delay (the gunner sees the target's velocity late, so
-- it is slow to notice a reversal), aim error (a slowly wandering angular
-- offset), lead noise, a cap on steering effort, and how tightly it must be on
-- target before it fires. Presets are in Aim.DIFFICULTY.
--
-- Limits: single player only (vehicle control refuses network sessions);
-- hovercraft only; the weapons fire along the hull, so the craft itself must
-- turn and pitch onto the aim point. Steering and pitch signs are learned from
-- the craft's own response unless given. Shot speed, gravity and whether shots
-- inherit the shooter's velocity are options, read from the ODF where possible.
--
-- MODULE NAME: Redux's fallback asset searcher truncates module names to 11
-- characters on a Workshop install; "exu_aim" is 7.

local Aim = {}

Aim.VERSION = "0.1"

-- ---------------------------------------------------------------------------
-- Vector helpers on plain numbers. Inputs may be stock vector userdata or
-- {x, y, z} tables; outputs are tables, which every exu call here accepts.
-- ---------------------------------------------------------------------------

local sqrt, abs, atan2, max, min = math.sqrt, math.abs, math.atan2 or math.atan, math.max, math.min

local function V(x, y, z) return { x = x, y = y, z = z } end
local function Add(a, b) return V(a.x + b.x, a.y + b.y, a.z + b.z) end
local function Sub(a, b) return V(a.x - b.x, a.y - b.y, a.z - b.z) end
local function Scale(a, s) return V(a.x * s, a.y * s, a.z * s) end
local function Dot(a, b) return a.x * b.x + a.y * b.y + a.z * b.z end
local function Len(a) return sqrt(Dot(a, a)) end
local function Unit(a)
    local l = Len(a)
    if l < 1e-9 then return nil end
    return Scale(a, 1 / l)
end
local function Clamp(v, lo, hi) return v < lo and lo or (v > hi and hi or v) end

Aim.Vec = { New = V, Add = Add, Sub = Sub, Scale = Scale, Dot = Dot, Length = Len, Unit = Unit }

-- Craft axes from a stock matrix (right_x .. front_z). Redux is left-handed:
-- with front (0,0,1) and up (0,1,0), right is (1,0,0).
function Aim.Frame(m)
    return {
        right = V(m.right_x, m.right_y, m.right_z),
        up = V(m.up_x, m.up_y, m.up_z),
        front = V(m.front_x, m.front_y, m.front_z),
    }
end

-- Yaw error (positive: wanted direction is to the craft's right) and pitch
-- error (positive: above the nose), both in radians.
function Aim.AngleErrors(frame, dir)
    local r, u, f = Dot(dir, frame.right), Dot(dir, frame.up), Dot(dir, frame.front)
    return atan2(r, f), atan2(u, sqrt(r * r + f * f))
end

-- Unsigned angle between the nose and a direction, in radians.
function Aim.OffAxis(frame, dir)
    local c = Clamp(Dot(Unit(frame.front) or frame.front, dir), -1, 1)
    return math.acos(c)
end

-- ---------------------------------------------------------------------------
-- Aim controller
-- ---------------------------------------------------------------------------

local CONTROLLER_DEFAULTS = {
    yawGain = 2.2,        -- steer per radian of yaw error
    yawDamping = 0.25,    -- steer per rad/s of yaw-rate error
    pitchGain = 2.5,
    pitchDamping = 0.25,
    turnRate = 1.6,       -- rad/s of yaw per unit steer (live: steer 1 turned ~93 deg in 1 s)
    pitchTurnRate = 1.0,  -- rad/s of pitch per unit pitch input (rate mode only)
    feedForward = true,   -- add the aim point's own angular rate, so a moving aim point is tracked without lag
    maxFeedForward = 0.6, -- cap on the feed-forward share of a command
    feedForwardBlend = 0.3, -- smoothing of the aim point's angular rate (0..1, higher is faster)
    jumpAngle = 0.08,     -- a larger change of aim point in one step is a new aim point, not motion
    integral = 0.6,       -- steer per radian-second of error, removes what feed-forward misses
    maxIntegral = 0.25,
    integralZone = 0.1,   -- radians of error inside which the integral runs
    maxSteer = 1.0,       -- cap on |steer| (a difficulty knob)
    maxPitch = 1.0,
    steerSign = nil,      -- +1 / -1 when known; nil learns it from the response
    pitchSign = 1,        -- live: positive pitch raised the nose. Given, not learned: a nose-angle
                          -- axis lags its held angle, so its response cannot settle a sign.
    learnSamples = 6,     -- strong-command samples needed to settle a sign
    learnCommand = 0.35,  -- |command| that counts as a strong sample
    learnAccel = 0.5,     -- rad/s^2 of response that counts as a reading
    learnHold = 0.15,     -- seconds a command must keep its sign before its response counts
    trapAngle = 2.4,      -- radians of yaw error that, held for trapTime, mean the steer sign is wrong
    trapTime = 1.5,
    usePitch = true,
    -- Live: HoverCraft::Simulate sets craft->weaponPitch (+0x280) =
    -- inputs.pitch * 0.5 rad every frame, and Wingman::UpdateWeaponAim tilts
    -- the barrels by that angle relative to the hull. Setting pitch directly
    -- from pitchErr / weaponPitchScale aims the barrel immediately while the
    -- hull follows; set weaponPitchScale = 0 for a hull-fixed weapon.
    weaponPitchScale = 0.5,
    pitchHold = true,
    pitchHoldGain = 8.0,  -- command per radian-second of pitch error (when weaponPitchScale == 0)
}

local Controller = {}
Controller.__index = Controller

function Aim.NewController(opts)
    local c = setmetatable({}, Controller)
    for k, v in pairs(CONTROLLER_DEFAULTS) do c[k] = v end
    for k, v in pairs(opts or {}) do c[k] = v end
    c.steerVotes, c.pitchVotes = 0, 0
    c.steerCount, c.pitchCount = 0, 0
    c.yawSpeed, c.pitchSpeed = 0, 0
    return c
end

-- Settles an axis sign from how the craft answered the last command.
-- A positive command should speed up the error-reducing turn. The reading is
-- the change of turn rate, not the rate itself, and only once the command has
-- held its sign for learnHold: a craft still spinning from stock AI or from
-- the previous command (live: the first six frames after a claim) otherwise
-- votes for the wrong sign, and a wrong steer sign then holds the nose
-- pointing straight away from the target.
local function Learn(c, axis, command, held, accel)
    local signKey, votesKey, countKey = axis .. "Sign", axis .. "Votes", axis .. "Count"
    if c[signKey] ~= nil then return end
    if abs(command) < c.learnCommand or held < c.learnHold or abs(accel) < c.learnAccel then return end
    c[votesKey] = c[votesKey] + ((command > 0) == (accel > 0) and 1 or -1)
    c[countKey] = c[countKey] + 1
    if c[countKey] >= c.learnSamples then
        c[signKey] = c[votesKey] >= 0 and 1 or -1
    end
end

-- One control step. `frame` is the craft's current axes, `dir` the unit
-- direction the weapons should point along. Returns steer, pitch, yawError,
-- pitchError. Rates come from how far the nose moved since the last step, so
-- no angular-velocity convention is assumed.
function Controller:Step(dt, frame, dir)
    local yawErr, pitchErr = Aim.AngleErrors(frame, dir)
    local front = Unit(frame.front) or frame.front
    local live = self.prevFront and dt and dt > 1e-4
    if live then
        local d = Sub(front, self.prevFront)
        local yawSpeed, pitchSpeed = Dot(d, frame.right) / dt, Dot(d, frame.up) / dt
        if self.lastSteer then
            Learn(self, "steer", self.lastSteer, self.steerHeld or 0, (yawSpeed - self.yawSpeed) / dt)
        end
        if self.lastPitch then
            Learn(self, "pitch", self.lastPitch, self.pitchHeld or 0, (pitchSpeed - self.pitchSpeed) / dt)
        end
        self.yawSpeed, self.pitchSpeed = yawSpeed, pitchSpeed
        -- A wrong steer sign is stable facing away from the aim point; a right
        -- one cannot stay there. Held too long, the sign (learned, given or
        -- still the +1 assumption) is flipped and learning stops.
        if abs(yawErr) > self.trapAngle then
            self.trapped = (self.trapped or 0) + dt
            if self.trapped >= self.trapTime then
                self.steerSign, self.trapped, self.yawSum = -(self.steerSign or 1), 0, 0
                self.flips = (self.flips or 0) + 1
            end
        else
            self.trapped = 0
        end
    end
    self.prevFront = front

    -- The aim point's own angular rate, measured the same way as the craft's.
    local wantYaw, wantPitch = 0, 0
    if live and self.prevDir and self.feedForward then
        local d = Sub(dir, self.prevDir)
        if Len(d) < self.jumpAngle then
            local b = self.feedForwardBlend
            self.dirYawRate = (1 - b) * (self.dirYawRate or 0) + b * Dot(d, frame.right) / dt
            self.dirPitchRate = (1 - b) * (self.dirPitchRate or 0) + b * Dot(d, frame.up) / dt
        end
        wantYaw, wantPitch = self.dirYawRate or 0, self.dirPitchRate or 0
    end
    self.prevDir = dir

    if live then
        -- Integrate only near the aim point, so a big swing cannot wind it up.
        local limit = self.maxIntegral / max(self.integral, 1e-6)
        local function Accumulate(sum, err)
            if abs(err) > self.integralZone then return (sum or 0) * 0.5 end
            return Clamp((sum or 0) + err * dt, -limit, limit)
        end
        self.yawSum = Accumulate(self.yawSum, yawErr)
        self.pitchSum = Accumulate(self.pitchSum, pitchErr)
    end

    -- Until a sign is known, command as if positive; Learn flips it if wrong.
    local ss, ps = self.steerSign or 1, self.pitchSign or 1
    local ffYaw = Clamp(wantYaw / self.turnRate, -self.maxFeedForward, self.maxFeedForward)
    local steer = Clamp(ffYaw + self.yawGain * yawErr + self.yawDamping * (wantYaw - self.yawSpeed)
        + self.integral * (self.yawSum or 0), -self.maxSteer, self.maxSteer)
    local pitch = 0
    local barrelPitchErr = pitchErr
    if self.usePitch and (self.weaponPitchScale or 0) > 0 then
        pitch = Clamp(pitchErr / self.weaponPitchScale, -self.maxPitch, self.maxPitch)
        barrelPitchErr = pitchErr - pitch * self.weaponPitchScale
    elseif self.usePitch and self.pitchHold then
        if live then
            self.pitchCommand = Clamp((self.pitchCommand or 0) + self.pitchHoldGain * pitchErr * dt,
                -self.maxPitch, self.maxPitch)
        end
        pitch = self.pitchCommand or 0
    elseif self.usePitch then
        local ffPitch = Clamp(wantPitch / self.pitchTurnRate, -self.maxFeedForward, self.maxFeedForward)
        pitch = Clamp(ffPitch + self.pitchGain * pitchErr + self.pitchDamping * (wantPitch - self.pitchSpeed)
            + self.integral * (self.pitchSum or 0), -self.maxPitch, self.maxPitch)
    end
    local function Held(prev, held, now)
        if prev and now ~= 0 and (prev > 0) == (now > 0) then return (held or 0) + (dt or 0) end
        return 0
    end
    self.steerHeld = Held(self.lastSteer, self.steerHeld, steer)
    self.pitchHeld = Held(self.lastPitch, self.pitchHeld, pitch)
    self.lastSteer, self.lastPitch = steer, pitch
    return steer * ss, pitch * ps, yawErr, barrelPitchErr
end

function Controller:Reset()
    self.prevFront, self.prevDir, self.lastSteer, self.lastPitch = nil, nil, nil, nil
    self.yawSpeed, self.pitchSpeed, self.dirYawRate, self.dirPitchRate = 0, 0, 0, 0
    self.yawSum, self.pitchSum = 0, 0
    self.steerHeld, self.pitchHeld, self.pitchCommand, self.trapped = 0, 0, 0, 0
end

-- ---------------------------------------------------------------------------
-- Lead bracketing
-- ---------------------------------------------------------------------------

local BRACKET_DEFAULTS = {
    pattern = { 1.5, 0.25 }, -- k per shot while the target strafes
    hesitateK = 1.0,         -- k when the target is slow across the line of fire
    commitK = 1.0,           -- k when it has held one direction a long time
    moveSpeed = 3.0,         -- m/s across the line of fire that counts as moving
    commitTime = 2.5,        -- seconds in one direction that count as committed...
    commitFactor = 1.6,      -- ...or this many times its usual leg, if longer
    predictReversal = true,  -- aim past the next reversal once its rhythm is known
    minReversals = 2,        -- intervals observed before predicting
    intervalBlend = 0.35,    -- weight of the newest interval in the running mean
    maxIntervalSpread = 0.5, -- skip prediction when legs vary by more than this fraction
    bracketMinFlight = 0.8,  -- before any rhythm is known, shots faster than this get a true lead
}

local Bracket = {}
Bracket.__index = Bracket

function Aim.NewBracket(opts)
    local b = setmetatable({}, Bracket)
    for k, v in pairs(BRACKET_DEFAULTS) do b[k] = v end
    for k, v in pairs(opts or {}) do b[k] = v end
    b.index = 1
    b.direction = 0         -- -1, 0, +1 across the line of fire
    b.legStart = nil        -- time the current direction began
    b.lastReversal = nil
    b.intervals = 0
    b.meanInterval = nil
    b.meanDeviation = 0
    b.reversals = 0
    return b
end

-- Feed the target's speed across the line of fire (signed) at time t.
function Bracket:Observe(t, lateral)
    local dir = lateral > self.moveSpeed and 1 or (lateral < -self.moveSpeed and -1 or 0)
    if dir == 0 then return end
    if self.direction == 0 then
        self.direction, self.legStart = dir, t
        return
    end
    if dir ~= self.direction then
        self.reversals = self.reversals + 1
        if self.lastReversal then
            local interval = t - self.lastReversal
            if interval > 0.05 then
                if self.meanInterval then
                    local w = self.intervalBlend
                    self.meanDeviation = (1 - w) * self.meanDeviation + w * abs(interval - self.meanInterval)
                    self.meanInterval = (1 - w) * self.meanInterval + w * interval
                else
                    self.meanInterval = interval
                end
                self.intervals = self.intervals + 1
            end
        end
        self.lastReversal = t
        self.direction, self.legStart = dir, t
    end
end

-- Returns k, mode for a shot fired at time t with the given lateral speed and
-- an estimated flight time. Modes:
--   hesitate  slow across the line of fire: true lead
--   commit    one direction for a long time: true lead
--   lead      it will not reverse before the shot lands: true lead
--   predict   a regular rhythm says it reverses mid-flight: aim past the turn
--   bracket   it may reverse mid-flight: alternate ahead / behind
function Bracket:Choose(t, lateral, flightTime)
    if abs(lateral) <= self.moveSpeed or self.direction == 0 then
        return self.hesitateK, "hesitate"
    end
    local leg = self.legStart and (t - self.legStart) or 0
    local commitAfter = self.commitTime
    if self.meanInterval then commitAfter = max(commitAfter, self.meanInterval * self.commitFactor) end
    if leg >= commitAfter then
        return self.commitK, "commit"
    end
    flightTime = flightTime or 0
    if self.meanInterval and self.intervals >= self.minReversals then
        local untilReversal = self.meanInterval - leg
        local regular = self.meanDeviation <= self.maxIntervalSpread * self.meanInterval
        local margin = regular and 0 or self.meanDeviation
        if untilReversal - margin >= flightTime then
            return 1, "lead"
        end
        if regular and self.predictReversal and untilReversal > 0 and flightTime > 1e-3 then
            -- It runs on for untilReversal, then comes back at the same speed.
            return Clamp((2 * untilReversal - flightTime) / flightTime, -1, 1), "predict"
        end
        return self.pattern[self.index], "bracket"
    end
    -- No rhythm seen yet: only spread shots that are slow enough to be dodged.
    if flightTime < self.bracketMinFlight then
        return 1, "lead"
    end
    return self.pattern[self.index], "bracket"
end

-- Call once per shot actually fired; advances the bracket pattern.
function Bracket:OnShot()
    self.index = self.index % #self.pattern + 1
end

-- ---------------------------------------------------------------------------
-- Delayed perception
-- ---------------------------------------------------------------------------

local Tracker = {}
Tracker.__index = Tracker

-- Keeps recent target samples so the gunner can see velocity `delay` seconds
-- late. Position is extrapolated to now from the late velocity, so a reaction
-- delay costs nothing against a steady target and a lot against a reversal.
function Aim.NewTracker(delay)
    return setmetatable({ delay = delay or 0, samples = {} }, Tracker)
end

function Tracker:Push(t, pos, vel)
    local s = self.samples
    s[#s + 1] = { t = t, pos = V(pos.x, pos.y, pos.z), vel = V(vel.x, vel.y, vel.z) }
    -- Keep a little more than the delay.
    while #s > 2 and s[2].t < t - self.delay - 0.5 do table.remove(s, 1) end
end

function Tracker:Perceive(t)
    local s = self.samples
    if #s == 0 then return nil end
    local newest = s[#s]
    if self.delay <= 0 then return newest.pos, newest.vel end
    local want = t - self.delay
    local seen = s[1]
    for i = #s, 1, -1 do
        if s[i].t <= want then seen = s[i]; break end
    end
    local lag = newest.t - seen.t
    return Add(seen.pos, Scale(seen.vel, lag)), seen.vel
end

function Tracker:Clear() self.samples = {} end

-- ---------------------------------------------------------------------------
-- Difficulty
-- ---------------------------------------------------------------------------

-- reactionDelay: seconds the gunner's view of the target's velocity lags.
-- aimError: max angular offset in radians, wandering every errorPeriod seconds.
-- leadNoise: random spread added to each shot's k.
-- maxSteer: cap on steering effort (slower to swing between aim points).
-- fireSlack: it fires once the aim error is inside the target's angular size
--   times this (1 = only when the solution passes through the target).
Aim.DIFFICULTY = {
    easy   = { reactionDelay = 0.60, aimError = 0.050, errorPeriod = 0.8, leadNoise = 0.35, maxSteer = 0.6, fireSlack = 2.0, bracket = false },
    normal = { reactionDelay = 0.35, aimError = 0.025, errorPeriod = 1.0, leadNoise = 0.20, maxSteer = 0.8, fireSlack = 1.5, bracket = true },
    hard   = { reactionDelay = 0.20, aimError = 0.012, errorPeriod = 1.2, leadNoise = 0.10, maxSteer = 1.0, fireSlack = 1.2, bracket = true },
    ace    = { reactionDelay = 0.10, aimError = 0.004, errorPeriod = 1.5, leadNoise = 0.00, maxSteer = 1.0, fireSlack = 1.0, bracket = true },
}

-- ---------------------------------------------------------------------------
-- Solving one shot
-- ---------------------------------------------------------------------------

-- Splits a velocity into the parts along and across a horizontal line of fire.
-- `across` is the axis to the right of the line of fire (left-handed).
function Aim.SplitLateral(los, vel)
    local h = Unit(V(los.x, 0, los.z)) or V(0, 0, 1)
    local across = V(h.z, 0, -h.x)
    local lateral = Dot(vel, across)
    return lateral, across
end

-- Velocity to hand the solver for multiplier k: the across-line part scaled by
-- k, everything else exact.
function Aim.LeadVelocity(relVel, across, lateral, k)
    return Add(relVel, Scale(across, lateral * (k - 1)))
end

-- ---------------------------------------------------------------------------
-- Game adapter
-- ---------------------------------------------------------------------------

local Gunner = {}
Gunner.__index = Gunner

local function Global(name)
    local g = rawget(_G, name)
    return type(g) == "function" and g or nil
end

local function DefaultEnv()
    return {
        GetPosition = Global("GetPosition"),
        GetVelocity = Global("GetVelocity"),
        GetTransform = Global("GetTransform"),
        GetTime = Global("GetTime"),
        IsAlive = Global("IsAlive") or Global("IsValid"),
        GetCurAmmo = Global("GetCurAmmo"),
        GetWeaponClass = Global("GetWeaponClass"),
        OpenODF = Global("OpenODF"),
        GetODFString = Global("GetODFString"),
        GetODFFloat = Global("GetODFFloat"),
        random = math.random,
    }
end

-- Best-effort shot speed and ordnance lifeSpan from a slot's weapon and
-- ordnance ODFs ([WeaponClass] ordName, then [OrdnanceClass] shotSpeed and
-- lifeSpan). Returns nil when the ODF chain cannot be read; pass shotSpeed
-- explicitly then.
function Aim.ShotSpeedFromOdf(env, h, slot)
    env = env or DefaultEnv()
    if not (env.GetWeaponClass and env.OpenODF and env.GetODFString and env.GetODFFloat) then return nil end
    local weapon = env.GetWeaponClass(h, slot or 0)
    if not weapon or weapon == "" then return nil end
    local wodf = env.OpenODF(weapon)
    if not wodf then return nil end
    local ord, found = env.GetODFString(wodf, "WeaponClass", "ordName")
    if not found or not ord or ord == "" then return nil end
    local oodf = env.OpenODF(ord)
    if not oodf then return nil end
    local speed, ok = env.GetODFFloat(oodf, "OrdnanceClass", "shotSpeed")
    if not ok or not speed or speed <= 0 then return nil end
    local lifeSpan, hasLife = env.GetODFFloat(oodf, "OrdnanceClass", "lifeSpan")
    if not hasLife or not lifeSpan or lifeSpan <= 0 then lifeSpan = nil end
    return speed, lifeSpan
end

local GUNNER_DEFAULTS = {
    slot = 0,                -- hardpoint used for the muzzle position
    weaponMask = nil,        -- passed to SetVehicleControls when set
    shotSpeed = nil,         -- m/s; read from the ODF when nil
    gravity = 0,             -- m/s^2 for lobbed ordnance
    highArc = false,
    inheritVelocity = 0,     -- fraction of the shooter's velocity a shot keeps
    leadVertical = false,    -- hovercraft bob over terrain; extrapolating vel.y misses high/low
    targetRadius = 3.0,      -- metres, for the "inside the target" fire test
    maxRange = 400,          -- no fire beyond this
    checkLineOfSight = true,
    lineOfSightPeriod = 0.25,
    shotInterval = 0.5,      -- advance the bracket this often while firing if ammo can't be read
    timeout = 0.5,           -- vehicle control lease per update
    hold = false,            -- aim but never fire
    fireAngle = nil,         -- radians; when set, fires inside this aim error instead of the target-size test
}

-- Creates a gunner for an AI hovercraft. `exu` is the required EXU table
-- (mission scope has no global exu). Options: GUNNER_DEFAULTS above, a
-- difficulty name or table, `controller` and `bracket` option tables, and
-- `env` to replace stock globals (tests).
function Aim.New(exu, h, opts)
    assert(type(exu) == "table", "exu_aim: pass the exu table")
    opts = opts or {}
    local g = setmetatable({ exu = exu, handle = h }, Gunner)
    for k, v in pairs(GUNNER_DEFAULTS) do g[k] = v end
    local diff = opts.difficulty or "normal"
    if type(diff) == "string" then diff = assert(Aim.DIFFICULTY[diff], "exu_aim: unknown difficulty " .. diff) end
    g.difficulty = {}
    for k, v in pairs(Aim.DIFFICULTY.normal) do g.difficulty[k] = v end
    for k, v in pairs(diff) do g.difficulty[k] = v end
    for k, v in pairs(opts) do
        if k ~= "difficulty" and k ~= "controller" and k ~= "bracket" and k ~= "env" then g[k] = v end
    end
    g.env = opts.env or DefaultEnv()
    local cOpts = { maxSteer = g.difficulty.maxSteer }
    for k, v in pairs(opts.controller or {}) do cOpts[k] = v end
    if opts.env == nil and cOpts.steerSign == nil then cOpts.steerSign = -1 end
    g.controller = Aim.NewController(cOpts)
    g.useBracket = g.difficulty.bracket
    if opts.bracket == false then g.useBracket = false end
    g.bracketOptions = type(opts.bracket) == "table" and opts.bracket or nil
    g.bracket = Aim.NewBracket(g.bracketOptions)
    g.tracker = Aim.NewTracker(g.difficulty.reactionDelay)
    g.errYaw, g.errPitch, g.errFromYaw, g.errFromPitch, g.errStart = 0, 0, 0, 0, nil
    g.stats = { shots = 0, updates = 0, firing = 0, onTarget = 0, modes = {} }
    local odfSpeed, odfLife = Aim.ShotSpeedFromOdf(g.env, h, g.slot)
    g.shotSpeed = g.shotSpeed or odfSpeed
    g.lifeSpan = g.lifeSpan or odfLife
    if g.shotSpeed and g.lifeSpan and opts.maxRange == nil then
        g.maxRange = min(g.maxRange, g.shotSpeed * g.lifeSpan)
    end
    return g
end

function Gunner:SetTarget(target)
    if target ~= self.target then
        self.target = target
        self.tracker:Clear()
        self.bracket = Aim.NewBracket(self.bracketOptions)
        self.losClear, self.losTime = nil, nil
    end
end

function Gunner:Claim()
    if self.claimed then return true end
    local exu = self.exu
    if not (exu.HasVehicleControl and exu.HasVehicleControl()) then return false, "vehicle control unavailable" end
    local ok, reason = exu.ClaimVehicleControl(self.handle)
    if not ok then return false, reason end
    self.claimed = true
    self.controller:Reset()
    return true
end

-- Hands the tank back to stock AI. Call before Save; claims are not saved.
function Gunner:Stop()
    if self.claimed then self.exu.ReleaseVehicleControl(self.handle) end
    self.claimed = false
    self.controller:Reset()
end

-- Smoothly wandering aim error: a new random offset every errorPeriod, eased in.
function Gunner:AimErrorAt(t)
    local d = self.difficulty
    if (d.aimError or 0) <= 0 then return 0, 0 end
    local period = max(d.errorPeriod or 1, 0.05)
    if not self.errStart or t - self.errStart >= period then
        local r = self.env.random or math.random
        self.errFromYaw, self.errFromPitch = self.errYaw, self.errPitch
        self.errToYaw = (r() * 2 - 1) * d.aimError
        self.errToPitch = (r() * 2 - 1) * d.aimError
        self.errStart = t
    end
    local u = Clamp((t - self.errStart) / period, 0, 1)
    u = u * u * (3 - 2 * u)
    self.errYaw = self.errFromYaw + (self.errToYaw - self.errFromYaw) * u
    self.errPitch = self.errFromPitch + (self.errToPitch - self.errFromPitch) * u
    return self.errYaw, self.errPitch
end

local function Rotate(dir, frame, yaw, pitch)
    if yaw == 0 and pitch == 0 then return dir end
    local across = Unit(V(dir.z, 0, -dir.x)) or frame.right
    return Unit(Add(dir, Add(Scale(across, math.tan(yaw)), Scale(frame.up, math.tan(pitch))))) or dir
end

-- Works out where to point. Returns a table with dir, k, mode, flightTime and
-- intercept, or nil when no solution exists (out of range or outrun).
function Gunner:Solve(t, muzzle, ownVel, frame)
    local env, exu = self.env, self.exu
    local pos, vel = self.tracker:Perceive(t)
    if not pos then return nil end
    local relVel = Sub(vel, Scale(ownVel, self.inheritVelocity))
    if not self.leadVertical then relVel = V(relVel.x, 0, relVel.z) end
    local los = Sub(pos, muzzle)
    local lateral, across = Aim.SplitLateral(los, relVel)
    self.bracket:Observe(t, lateral)

    -- First pass with a true lead for the flight time the bracket needs.
    local _, _, flight = exu.ComputeFiringSolution(muzzle, pos, relVel, self.shotSpeed, self.gravity, self.highArc)
    if not flight then return nil end
    local k, mode = 1, "lead"
    if self.useBracket then k, mode = self.bracket:Choose(t, lateral, flight) end
    if (self.difficulty.leadNoise or 0) > 0 then
        if self.shotLeadNoise == nil then
            local r = env.random or math.random
            self.shotLeadNoise = (r() * 2 - 1) * self.difficulty.leadNoise
        end
        k = k + self.shotLeadNoise
    end
    local leadVel = Aim.LeadVelocity(relVel, across, lateral, k)
    local dir, intercept, flightTime = exu.ComputeFiringSolution(muzzle, pos, leadVel, self.shotSpeed, self.gravity, self.highArc)
    if not dir then return nil end
    local ey, ep = self:AimErrorAt(t)
    dir = Rotate(V(dir.x, dir.y, dir.z), frame, ey, ep)
    return { dir = dir, k = k, mode = mode, flightTime = flightTime, intercept = intercept,
             distance = Len(los), lateral = lateral }
end

function Gunner:LineOfSight(t, muzzle)
    if not self.checkLineOfSight or not self.exu.HasLineOfSight then return true end
    if self.losTime and t - self.losTime < self.lineOfSightPeriod then return self.losClear ~= false end
    local clear = self.exu.HasLineOfSight(muzzle, self.env.GetPosition(self.target), { self.handle, self.target })
    -- nil means the check is unavailable on this build: do not block fire on it.
    self.losClear, self.losTime = clear, t
    return clear ~= false
end

-- One update. `move` holds throttle/strafe/jump/turbo to pass through.
-- Returns true while it is driving the tank, or false, reason.
function Gunner:Update(dt, move)
    local env, exu, h = self.env, self.exu, self.handle
    if not (h and env.IsAlive(h)) then self:Stop(); return false, "gunner dead" end
    if not self.shotSpeed then self:Stop(); return false, "unknown shot speed" end
    local target = self.target
    if not (target and env.IsAlive(target)) then self:Stop(); return false, "no target" end
    local ok, reason = self:Claim()
    if not ok then return false, reason end

    local t = env.GetTime()
    self.tracker:Push(t, env.GetPosition(target), env.GetVelocity(target))
    local frame = Aim.Frame(env.GetTransform(h))
    local muzzle = (exu.GetWeaponMuzzlePosition and exu.GetWeaponMuzzlePosition(h, self.slot)) or env.GetPosition(h)
    muzzle = V(muzzle.x, muzzle.y, muzzle.z)
    local ownVel = env.GetVelocity(h)

    local sol = self:Solve(t, muzzle, ownVel, frame)
    local steer, pitch, fire = 0, 0, false
    self.stats.updates = self.stats.updates + 1
    if sol then
        local yawErr, pitchErr
        steer, pitch, yawErr, pitchErr = self.controller:Step(dt, frame, sol.dir)
        local aimFrame = frame
        local wpScale = self.controller.usePitch and (self.controller.weaponPitchScale or 0) or 0
        if wpScale > 0 then
            local wp = pitch * (self.controller.pitchSign or 1) * wpScale
            local cw, sw = math.cos(wp), math.sin(wp)
            aimFrame = {
                right = frame.right,
                front = Add(Scale(frame.front, cw), Scale(frame.up, sw)),
                up = Sub(Scale(frame.up, cw), Scale(frame.front, sw)),
            }
        end
        local off = Aim.OffAxis(aimFrame, sol.dir)
        local tolerance = self.fireAngle
            or math.atan(self.targetRadius * (self.difficulty.fireSlack or 1.5) / max(sol.distance, 1))
        local onTarget = off <= tolerance
        if onTarget then self.stats.onTarget = self.stats.onTarget + 1 end
        local inReach = sol.distance <= self.maxRange and (not self.lifeSpan or sol.flightTime <= self.lifeSpan)
        fire = onTarget and not self.hold and inReach and self:LineOfSight(t, muzzle)
        self.lastSolution, self.lastOffAxis, self.lastYawError, self.lastPitchError = sol, off, yawErr, pitchErr
    else
        self.controller:Reset()
        self.lastSolution, self.lastOffAxis, self.lastYawError, self.lastPitchError = nil, nil, nil, nil
    end
    self:CountShots(t, fire, sol)

    move = move or {}
    local controls = {
        steer = steer, pitch = pitch,
        throttle = move.throttle or 0, strafe = move.strafe or 0,
        jump = move.jump or false, turbo = move.turbo or false,
        fire = fire, timeout = self.timeout,
    }
    if self.weaponMask then controls.weaponMask = self.weaponMask end
    ok, reason = exu.SetVehicleControls(h, controls)
    if not ok then self.claimed = false; return false, reason end
    self.lastControls = controls
    return true
end

-- A drop in ammo is one shot fired. Without an ammo reading, firing time
-- stands in for shots at shotInterval.
function Gunner:CountShots(t, fire, sol)
    local ammo = self.env.GetCurAmmo and self.env.GetCurAmmo(self.handle)
    local shot = false
    if ammo then
        if self.lastAmmo and ammo < self.lastAmmo then shot = true end
        self.lastAmmo = ammo
    elseif fire then
        if not self.nextShotTime or t >= self.nextShotTime then
            shot = true
            self.nextShotTime = t + self.shotInterval
        end
    else
        self.nextShotTime = nil
    end
    if fire then self.stats.firing = self.stats.firing + 1 end
    if shot then
        self.stats.shots = self.stats.shots + 1
        local mode = self.lastShotMode or (sol and sol.mode) or "lead"
        self.stats.modes[mode] = (self.stats.modes[mode] or 0) + 1
        self.bracket:OnShot()
        self.shotLeadNoise = nil
    end
    -- The shot just counted left with the previous update's aim.
    self.lastShotMode = sol and sol.mode or nil
end

return Aim
